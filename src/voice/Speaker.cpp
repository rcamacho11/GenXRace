#include "voice/Speaker.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>

#include <cmath>
#include <cstring>

#ifdef GENXRACE_HAVE_SHERPA
#include "sherpa-onnx/c-api/c-api.h"
#endif

namespace genxrace {

QList<Speaker::Voice> Speaker::voices()
{
    // Kokoro v1.0 speaker ids 0 to 27 are the English voices.
    static const struct
    {
        int id;
        const char *key;
        const char *label;
    } table[] = {
        {16, "am_michael", "Michael (American, male)"},   {11, "am_adam", "Adam (American, male)"},
        {12, "am_echo", "Echo (American, male)"},         {13, "am_eric", "Eric (American, male)"},
        {14, "am_fenrir", "Fenrir (American, male)"},     {15, "am_liam", "Liam (American, male)"},
        {17, "am_onyx", "Onyx (American, male)"},         {18, "am_puck", "Puck (American, male)"},
        {3, "af_heart", "Heart (American, female)"},      {2, "af_bella", "Bella (American, female)"},
        {6, "af_nicole", "Nicole (American, female)"},    {9, "af_sarah", "Sarah (American, female)"},
        {10, "af_sky", "Sky (American, female)"},         {0, "af_alloy", "Alloy (American, female)"},
        {7, "af_nova", "Nova (American, female)"},        {26, "bm_george", "George (British, male)"},
        {27, "bm_lewis", "Lewis (British, male)"},        {24, "bm_daniel", "Daniel (British, male)"},
        {25, "bm_fable", "Fable (British, male)"},        {21, "bf_emma", "Emma (British, female)"},
        {22, "bf_isabella", "Isabella (British, female)"}, {20, "bf_alice", "Alice (British, female)"},
        {23, "bf_lily", "Lily (British, female)"},
    };
    QList<Voice> list;
    for (const auto &v : table)
        list.append({v.id, QString::fromLatin1(v.key), QString::fromLatin1(v.label)});
    return list;
}

Speaker::Speaker(const QString &modelDir)
    : m_dir(modelDir)
{
}

Speaker::~Speaker()
{
    unload();
}

bool Speaker::warmUp()
{
    if (isLoaded())
        return true;
    if (!load())
        return false;
    // The first inference sets up the graph and is several times slower than the rest.
    synthesize(QStringLiteral("Ready."), kDefaultVoice, 1.0f);
    return isLoaded();
}

void Speaker::unload()
{
#ifdef GENXRACE_HAVE_SHERPA
    if (m_tts)
        SherpaOnnxDestroyOfflineTts(m_tts);
#endif
    m_tts = nullptr;
    m_cache.clear();
    m_cacheOrder.clear();
    m_cacheBytes = 0;
}

QStringList Speaker::pieces(const QString &text)
{
    static const QRegularExpression pause(QStringLiteral("(?<=[:;,.!?])\\s+"));
    QStringList out;
    for (const QString &p : text.split(pause, Qt::SkipEmptyParts)) {
        const QString t = p.trimmed();
        if (!t.isEmpty())
            out.append(t);
    }
    return out;
}

int Speaker::pauseAfterMs(const QString &piece)
{
    if (piece.isEmpty())
        return 0;
    const QChar last = piece.back();
    if (last == u'.' || last == u'!' || last == u'?')
        return 250;
    if (last == u':' || last == u',' || last == u';')
        return 120;
    return 40;
}

QString Speaker::cacheKey(const QString &text, int voiceId, float speed)
{
    return QStringLiteral("%1|%2|%3").arg(voiceId).arg(int(std::lround(speed * 100))).arg(text);
}

bool Speaker::isCached(const QString &text, int voiceId, float speed) const
{
    return m_cache.contains(cacheKey(text, voiceId, speed));
}

std::vector<float> Speaker::piece(const QString &text, int voiceId, float speed, bool *fromCache)
{
    const QString key = cacheKey(text, voiceId, speed);
    const auto it = m_cache.constFind(key);
    if (it != m_cache.constEnd()) {
        if (fromCache)
            *fromCache = true;
        m_cacheOrder.removeOne(key);
        m_cacheOrder.append(key);
        return it.value();
    }
    if (fromCache)
        *fromCache = false;
    std::vector<float> audio = synthesize(text, voiceId, speed);
    if (audio.empty())
        return audio;

    // Kokoro pads each piece with silence; the pause between pieces is added by the player.
    constexpr float kQuiet = 0.01f;
    size_t from = 0;
    size_t to = audio.size();
    while (from < to && std::abs(audio[from]) < kQuiet)
        ++from;
    while (to > from && std::abs(audio[to - 1]) < kQuiet)
        --to;
    const size_t keep = size_t(m_rate) / 50; // 20 ms either side so words are not clipped
    from = from > keep ? from - keep : 0;
    to = std::min(audio.size(), to + keep);
    audio = std::vector<float>(audio.begin() + from, audio.begin() + to);

    const qint64 bytes = qint64(audio.size() * sizeof(float));
    while (!m_cacheOrder.isEmpty() && m_cacheBytes + bytes > kCacheLimitBytes) {
        const QString old = m_cacheOrder.takeFirst();
        m_cacheBytes -= qint64(m_cache.value(old).size() * sizeof(float));
        m_cache.remove(old);
    }
    m_cache.insert(key, audio);
    m_cacheOrder.append(key);
    m_cacheBytes += bytes;
    return audio;
}

void Speaker::setModelDir(const QString &dir)
{
    m_dir = dir;
}

QString Speaker::missingFile() const
{
#ifndef GENXRACE_HAVE_SHERPA
    return QStringLiteral("sherpa-onnx (run scripts\\fetch-deps.ps1 and build again)");
#else
    const QDir dir(m_dir);
    for (const char *f : {"model.onnx", "voices.bin", "tokens.txt", "lexicon-us-en.txt"}) {
        if (m_dir.isEmpty() || !QFileInfo::exists(dir.filePath(QLatin1String(f))))
            return QDir::toNativeSeparators(dir.filePath(QLatin1String(f)));
    }
    return QString();
#endif
}

bool Speaker::load()
{
#ifdef GENXRACE_HAVE_SHERPA
    if (m_tts)
        return true;
    if (!isAvailable()) {
        m_error = QStringLiteral("Missing %1").arg(missingFile());
        return false;
    }
    const QDir dir(m_dir);
    const QByteArray model = QDir::toNativeSeparators(dir.filePath(QStringLiteral("model.onnx"))).toUtf8();
    const QByteArray voices = QDir::toNativeSeparators(dir.filePath(QStringLiteral("voices.bin"))).toUtf8();
    const QByteArray tokens = QDir::toNativeSeparators(dir.filePath(QStringLiteral("tokens.txt"))).toUtf8();
    const QByteArray lexicon = QDir::toNativeSeparators(dir.filePath(QStringLiteral("lexicon-us-en.txt"))).toUtf8();

    SherpaOnnxOfflineTtsConfig config;
    std::memset(&config, 0, sizeof(config));
    config.model.kokoro.model = model.constData();
    config.model.kokoro.voices = voices.constData();
    config.model.kokoro.tokens = tokens.constData();
    config.model.kokoro.lexicon = lexicon.constData();
    config.model.kokoro.length_scale = 1.0f;
    config.model.num_threads = kThreads;
    config.model.provider = "cpu";
    config.max_num_sentences = 1;
    m_tts = SherpaOnnxCreateOfflineTts(&config);
    if (!m_tts) {
        m_error = QStringLiteral("Kokoro did not load");
        return false;
    }
    m_rate = SherpaOnnxOfflineTtsSampleRate(m_tts);
    return true;
#else
    m_error = missingFile();
    return false;
#endif
}

std::vector<float> Speaker::synthesize(const QString &text, int voiceId, float speed)
{
    std::vector<float> out;
#ifdef GENXRACE_HAVE_SHERPA
    if (!load())
        return out;
    const QByteArray utf8 = text.toUtf8();
    SherpaOnnxGenerationConfig gen;
    std::memset(&gen, 0, sizeof(gen));
    gen.sid = voiceId;
    gen.speed = speed;
    gen.silence_scale = 0.2f;
    const SherpaOnnxGeneratedAudio *audio =
        SherpaOnnxOfflineTtsGenerateWithConfig(m_tts, utf8.constData(), &gen, nullptr, nullptr);
    if (!audio) {
        m_error = QStringLiteral("Kokoro could not say that");
        return out;
    }
    out.assign(audio->samples, audio->samples + audio->n);
    m_rate = audio->sample_rate;
    SherpaOnnxDestroyOfflineTtsGeneratedAudio(audio);
#else
    Q_UNUSED(text);
    Q_UNUSED(voiceId);
    Q_UNUSED(speed);
#endif
    return out;
}

} // namespace genxrace
