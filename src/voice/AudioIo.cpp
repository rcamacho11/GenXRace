#include "voice/AudioIo.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>

#ifdef GENXRACE_HAVE_MINIAUDIO
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#include "miniaudio.h"
#endif

namespace genxrace {

namespace {

// Linear resampling, enough for speech.
std::vector<float> resample(const std::vector<float> &in, int fromRate, int toRate)
{
    if (fromRate == toRate || in.empty())
        return in;
    const double ratio = double(fromRate) / toRate;
    const size_t n = size_t(in.size() / ratio);
    std::vector<float> out(n);
    for (size_t i = 0; i < n; ++i) {
        const double src = i * ratio;
        const size_t a = std::min(in.size() - 1, size_t(src));
        const size_t b = std::min(in.size() - 1, a + 1);
        const double t = src - a;
        out[i] = float(in[a] * (1 - t) + in[b] * t);
    }
    return out;
}

} // namespace

#ifdef GENXRACE_HAVE_MINIAUDIO

struct AudioOut::Impl
{
    ma_device device{};
    bool ok = false;
    std::mutex mutex;
    std::vector<float> speech;
    size_t speechPos = 0;
    std::vector<float> fx;
    size_t fxPos = 0;
    std::atomic<bool> speaking{false};
    // More pieces are on the way: running out of samples is a gap, not the end.
    bool open = false;
    // Paused speech plays silence and keeps its place; beeps still play.
    bool paused = false;

    static void callback(ma_device *dev, void *out, const void *, ma_uint32 frames)
    {
        auto *self = static_cast<Impl *>(dev->pUserData);
        auto *o = static_cast<float *>(out);
        std::lock_guard<std::mutex> lock(self->mutex);
        for (ma_uint32 i = 0; i < frames; ++i) {
            float v = 0;
            if (!self->paused && self->speechPos < self->speech.size())
                v += self->speech[self->speechPos++];
            if (self->fxPos < self->fx.size())
                v += self->fx[self->fxPos++];
            o[i] = std::clamp(v, -1.0f, 1.0f);
        }
        if (self->speechPos >= self->speech.size() && !self->open)
            self->speaking = false;
    }
};

AudioOut::AudioOut()
    : d(std::make_unique<Impl>())
{
    ma_device_config cfg = ma_device_config_init(ma_device_type_playback);
    cfg.playback.format = ma_format_f32;
    cfg.playback.channels = 1;
    cfg.sampleRate = kRate;
    cfg.dataCallback = &Impl::callback;
    cfg.pUserData = d.get();
    if (ma_device_init(nullptr, &cfg, &d->device) != MA_SUCCESS) {
        m_error = QStringLiteral("No playback device");
        return;
    }
    d->ok = true;
}

AudioOut::~AudioOut()
{
    if (d->ok)
        ma_device_uninit(&d->device);
}

bool AudioOut::isAvailable() const
{
    return d->ok;
}

void AudioOut::playSpeech(const std::vector<float> &samples, int rate, float volume)
{
    if (!d->ok)
        return;
    std::vector<float> s = resample(samples, rate, kRate);
    for (float &v : s)
        v *= volume;
    {
        std::lock_guard<std::mutex> lock(d->mutex);
        d->speech = std::move(s);
        d->speechPos = 0;
        d->paused = false;
        d->open = false;
        d->speaking = !d->speech.empty();
    }
    if (!ma_device_is_started(&d->device))
        ma_device_start(&d->device);
}

void AudioOut::beginSpeech()
{
    if (!d->ok)
        return;
    {
        std::lock_guard<std::mutex> lock(d->mutex);
        d->speech.clear();
        d->speechPos = 0;
        d->paused = false;
        d->open = true;
        d->speaking = true;
    }
    if (!ma_device_is_started(&d->device))
        ma_device_start(&d->device);
}

void AudioOut::appendSpeech(const std::vector<float> &samples, int rate, float volume)
{
    if (!d->ok)
        return;
    std::vector<float> s = resample(samples, rate, kRate);
    for (float &v : s)
        v *= volume;
    std::lock_guard<std::mutex> lock(d->mutex);
    if (!d->open)
        return; // stopped while this piece was being built
    d->speech.insert(d->speech.end(), s.begin(), s.end());
}

void AudioOut::appendSilence(int ms)
{
    if (!d->ok || ms <= 0)
        return;
    std::lock_guard<std::mutex> lock(d->mutex);
    if (d->open)
        d->speech.insert(d->speech.end(), size_t(kRate) * size_t(ms) / 1000, 0.0f);
}

void AudioOut::endSpeech()
{
    if (!d->ok)
        return;
    std::lock_guard<std::mutex> lock(d->mutex);
    d->open = false;
    if (d->speechPos >= d->speech.size())
        d->speaking = false;
}

void AudioOut::stopSpeech()
{
    if (!d->ok)
        return;
    std::lock_guard<std::mutex> lock(d->mutex);
    d->speech.clear();
    d->speechPos = 0;
    d->paused = false;
    d->open = false;
    d->speaking = false;
}

bool AudioOut::isSpeaking() const
{
    return d->ok && d->speaking.load();
}

void AudioOut::setPaused(bool paused)
{
    if (!d->ok)
        return;
    std::lock_guard<std::mutex> lock(d->mutex);
    // Only speech that has not finished can be paused.
    d->paused = paused && d->speaking.load();
}

bool AudioOut::isPaused() const
{
    if (!d->ok)
        return false;
    std::lock_guard<std::mutex> lock(d->mutex);
    return d->paused;
}

void AudioOut::beep(float hz, int ms, float volume)
{
    if (!d->ok)
        return;
    const int n = kRate * ms / 1000;
    std::vector<float> tone(n);
    for (int i = 0; i < n; ++i) {
        // A short fade at both ends so the tone does not click.
        const float env = std::min({1.0f, i / 240.0f, (n - i) / 240.0f});
        tone[i] = volume * env * float(std::sin(2 * 3.14159265358979 * hz * i / kRate));
    }
    {
        std::lock_guard<std::mutex> lock(d->mutex);
        d->fx = std::move(tone);
        d->fxPos = 0;
    }
    if (!ma_device_is_started(&d->device))
        ma_device_start(&d->device);
}

struct MicCapture::Impl
{
    ma_device device{};
    bool open = false;
    // The device keeps a pointer to its context and calls through it on the capture thread, so
    // the context lives as long as this object, not just for the call that opens the device.
    ma_context context{};
    bool haveContext = false;
    std::mutex mutex;
    std::vector<float> buffer;

    static void callback(ma_device *dev, void *, const void *in, ma_uint32 frames)
    {
        auto *self = static_cast<Impl *>(dev->pUserData);
        const auto *f = static_cast<const float *>(in);
        std::lock_guard<std::mutex> lock(self->mutex);
        // At most 60 s, so a stuck button cannot fill memory.
        if (self->buffer.size() < size_t(kRate) * 60)
            self->buffer.insert(self->buffer.end(), f, f + frames);
    }
};

MicCapture::MicCapture()
    : d(std::make_unique<Impl>())
{
}

MicCapture::~MicCapture()
{
    // The device first: it uses the context until it is closed.
    if (d->open)
        ma_device_uninit(&d->device);
    if (d->haveContext)
        ma_context_uninit(&d->context);
}

QStringList MicCapture::devices()
{
    QStringList names;
    ma_context ctx;
    if (ma_context_init(nullptr, 0, nullptr, &ctx) != MA_SUCCESS)
        return names;
    ma_device_info *playback = nullptr;
    ma_device_info *capture = nullptr;
    ma_uint32 nPlayback = 0;
    ma_uint32 nCapture = 0;
    if (ma_context_get_devices(&ctx, &playback, &nPlayback, &capture, &nCapture) == MA_SUCCESS) {
        for (ma_uint32 i = 0; i < nCapture; ++i) {
            const QString name = QString::fromUtf8(capture[i].name);
            if (capture[i].isDefault)
                names.prepend(name);
            else
                names.append(name);
        }
    }
    ma_context_uninit(&ctx);
    return names;
}

bool MicCapture::start(const QString &deviceName)
{
    if (d->open) {
        ma_device_uninit(&d->device);
        d->open = false;
    }
    {
        std::lock_guard<std::mutex> lock(d->mutex);
        d->buffer.clear();
    }
    if (!d->haveContext)
        d->haveContext = ma_context_init(nullptr, 0, nullptr, &d->context) == MA_SUCCESS;
    ma_device_id id{};
    bool haveId = false;
    if (d->haveContext && !deviceName.isEmpty()) {
        ma_device_info *playback = nullptr;
        ma_device_info *capture = nullptr;
        ma_uint32 nPlayback = 0;
        ma_uint32 nCapture = 0;
        if (ma_context_get_devices(&d->context, &playback, &nPlayback, &capture, &nCapture) == MA_SUCCESS) {
            for (ma_uint32 i = 0; i < nCapture; ++i) {
                if (QString::fromUtf8(capture[i].name) == deviceName) {
                    id = capture[i].id;
                    haveId = true;
                }
            }
        }
    }
    ma_device_config cfg = ma_device_config_init(ma_device_type_capture);
    cfg.capture.format = ma_format_f32;
    cfg.capture.channels = 1;
    cfg.capture.pDeviceID = haveId ? &id : nullptr;
    cfg.sampleRate = kRate;
    cfg.dataCallback = &Impl::callback;
    cfg.pUserData = d.get();
    const bool ok = ma_device_init(d->haveContext ? &d->context : nullptr, &cfg, &d->device) == MA_SUCCESS;
    if (!ok) {
        m_error = QStringLiteral("The microphone could not be opened");
        return false;
    }
    d->open = true;
    if (ma_device_start(&d->device) != MA_SUCCESS) {
        m_error = QStringLiteral("The microphone could not be started");
        ma_device_uninit(&d->device);
        d->open = false;
        return false;
    }
    return true;
}

std::vector<float> MicCapture::stop()
{
    if (d->open) {
        ma_device_uninit(&d->device);
        d->open = false;
    }
    std::lock_guard<std::mutex> lock(d->mutex);
    std::vector<float> out;
    out.swap(d->buffer);
    return out;
}

bool MicCapture::isRecording() const
{
    return d->open;
}

#else // no miniaudio

struct AudioOut::Impl
{
};
AudioOut::AudioOut()
    : d(std::make_unique<Impl>())
    , m_error(QStringLiteral("Built without miniaudio"))
{
}
AudioOut::~AudioOut() = default;
bool AudioOut::isAvailable() const { return false; }
void AudioOut::playSpeech(const std::vector<float> &, int, float) {}
void AudioOut::beginSpeech() {}
void AudioOut::appendSpeech(const std::vector<float> &, int, float) {}
void AudioOut::appendSilence(int) {}
void AudioOut::endSpeech() {}
void AudioOut::stopSpeech() {}
bool AudioOut::isSpeaking() const { return false; }
void AudioOut::setPaused(bool) {}
bool AudioOut::isPaused() const { return false; }
void AudioOut::beep(float, int, float) {}

struct MicCapture::Impl
{
};
MicCapture::MicCapture()
    : d(std::make_unique<Impl>())
    , m_error(QStringLiteral("Built without miniaudio"))
{
}
MicCapture::~MicCapture() = default;
QStringList MicCapture::devices() { return {}; }
bool MicCapture::start(const QString &) { return false; }
std::vector<float> MicCapture::stop() { return {}; }
bool MicCapture::isRecording() const { return false; }

#endif

} // namespace genxrace
