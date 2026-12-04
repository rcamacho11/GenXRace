#include "voice/VoiceWorker.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>

namespace genxrace {

VoiceWorker::VoiceWorker(QObject *parent)
    : QObject(parent)
{
}

VoiceWorker::~VoiceWorker() = default;

QString VoiceWorker::findModelsDir()
{
    const QDir exe(QCoreApplication::applicationDirPath());
    for (const QString &candidate : {exe.filePath(QStringLiteral("models")), exe.filePath(QStringLiteral("../models")),
                                     exe.filePath(QStringLiteral("../../models"))}) {
        if (QFileInfo(candidate).isDir())
            return QDir::cleanPath(candidate);
    }
    return QDir::cleanPath(exe.filePath(QStringLiteral("models")));
}

void VoiceWorker::init(const QString &modelsDir)
{
    const QDir dir(modelsDir);
    m_speaker.setModelDir(dir.filePath(QStringLiteral("kokoro-multi-lang-v1_0")));
    m_transcriber.setModelFile(dir.filePath(QStringLiteral("ggml-base.en.bin")));
    m_out = std::make_unique<AudioOut>();
    m_mic = std::make_unique<MicCapture>();
    m_poll = new QTimer(this);
    m_poll->setInterval(50);
    connect(m_poll, &QTimer::timeout, this, [this] {
        if (m_out && !m_out->isSpeaking() && m_speakingId) {
            const qint64 id = m_speakingId;
            m_speakingId = 0;
            m_poll->stop();
            emit spoke(id, true);
        }
    });
    publishStatus();
    refreshDevices();
}

void VoiceWorker::setEngineerOn(bool on)
{
    if (on) {
        if (m_speaker.isAvailable() && !m_speaker.isLoaded()) {
            QElapsedTimer timer;
            timer.start();
            if (m_speaker.warmUp())
                qInfo("Kokoro loaded in %lld ms", timer.elapsed());
            publishStatus();
        }
        return;
    }
    stopSpeaking();
    m_prepare.clear();
    m_speaker.unload();
}

void VoiceWorker::publishStatus()
{
    QVariantMap s;
    s.insert(QStringLiteral("ttsMissing"), m_speaker.missingFile());
    s.insert(QStringLiteral("sttMissing"), m_transcriber.missingFile());
    s.insert(QStringLiteral("audioOut"), m_out && m_out->isAvailable());
    s.insert(QStringLiteral("audioError"), m_out ? m_out->error() : QString());
    emit status(s);
}

void VoiceWorker::refreshDevices()
{
    emit devices(MicCapture::devices());
}

void VoiceWorker::speak(qint64 id, const QString &text, int voiceId, double rate, double volume)
{
    const QStringList pieces = Speaker::pieces(text);
    if (!m_out || !m_out->isAvailable() || !m_speaker.isAvailable() || (m_mic && m_mic->isRecording())
        || pieces.isEmpty()) {
        emit spoke(id, false);
        return;
    }
    // A new call replaces the one being said.
    if (m_speakingId)
        emit spoke(m_speakingId, false);
    cancelSpeech();
    m_speakingId = id;
    m_pieces = pieces;
    m_voiceId = voiceId;
    m_speed = float(rate);
    m_volume = float(volume);
    m_started = false;
    m_cachedPieces = 0;
    m_since.start();
    m_out->beginSpeech();
    // The first piece now, not behind whatever is queued.
    pump();
}

void VoiceWorker::prepare(const QString &text, int voiceId, double rate)
{
    if (!m_speaker.isAvailable())
        return;
    for (const QString &p : Speaker::pieces(text)) {
        if (!m_speaker.isCached(p, voiceId, float(rate)))
            m_prepare.append({p, voiceId, float(rate)});
    }
    schedulePump();
}

void VoiceWorker::schedulePump()
{
    if (m_pumpQueued || (m_pieces.isEmpty() && m_prepare.isEmpty()))
        return;
    m_pumpQueued = true;
    QMetaObject::invokeMethod(this, [this] {
        m_pumpQueued = false;
        pump();
    }, Qt::QueuedConnection);
}

void VoiceWorker::pump()
{
    if (!m_pieces.isEmpty() && m_speakingId) {
        const QString text = m_pieces.takeFirst();
        bool cached = false;
        const std::vector<float> samples = m_speaker.piece(text, m_voiceId, m_speed, &cached);
        if (samples.empty() && !m_started) {
            // Nothing said yet: the call fails as before.
            const qint64 id = m_speakingId;
            cancelSpeech();
            m_speakingId = 0;
            emit spoke(id, false);
            publishStatus();
            return;
        }
        if (cached)
            ++m_cachedPieces;
        m_out->appendSpeech(samples, m_speaker.sampleRate(), m_volume);
        if (!m_pieces.isEmpty())
            m_out->appendSilence(Speaker::pauseAfterMs(text));
        if (!m_started) {
            m_started = true;
            qInfo("Speech started after %lld ms", m_since.elapsed());
        }
        if (m_pieces.isEmpty()) {
            m_out->endSpeech();
            qInfo("Speech built in %lld ms, %d of its pieces from the cache", m_since.elapsed(), m_cachedPieces);
        }
        m_poll->start();
    } else if (!m_prepare.isEmpty()) {
        const Piece p = m_prepare.takeFirst();
        m_speaker.piece(p.text, p.voiceId, p.speed);
    }
    schedulePump();
}

void VoiceWorker::cancelSpeech()
{
    m_pieces.clear();
    if (m_out)
        m_out->stopSpeech();
}

void VoiceWorker::stopSpeaking()
{
    cancelSpeech();
}

void VoiceWorker::pauseSpeaking()
{
    if (m_out)
        m_out->setPaused(true);
}

void VoiceWorker::resumeSpeaking()
{
    if (m_out)
        m_out->setPaused(false);
}

void VoiceWorker::startListening(const QString &micDevice, bool beep)
{
    if (!m_mic)
        return;
    // Stop talking so the microphone does not hear the engineer.
    cancelSpeech();
    if (!m_mic->start(micDevice)) {
        emit listenFailed(m_mic->error());
        return;
    }
    if (beep && m_out)
        m_out->beep(880, 90);
}

void VoiceWorker::stopListening(bool beep)
{
    if (!m_mic || !m_mic->isRecording())
        return;
    const std::vector<float> samples = m_mic->stop();
    if (beep && m_out)
        m_out->beep(660, 90);
    if (!m_transcriber.isAvailable()) {
        emit listenFailed(QStringLiteral("Missing %1").arg(m_transcriber.missingFile()));
        return;
    }
    const QString text = m_transcriber.transcribe(samples);
    if (text.isEmpty()) {
        emit listenFailed(m_transcriber.error().isEmpty() ? QStringLiteral("Nothing heard") : m_transcriber.error());
        return;
    }
    emit transcribed(text);
}

} // namespace genxrace
