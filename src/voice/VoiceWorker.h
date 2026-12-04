#pragma once

#include "voice/AudioIo.h"
#include "voice/Speaker.h"
#include "voice/Transcriber.h"

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>
#include <QVariantMap>

#include <memory>

namespace genxrace {

// The voice thread: speaks, listens and transcribes. Idle until a button press or a call to speak.
class VoiceWorker : public QObject
{
    Q_OBJECT

public:
    explicit VoiceWorker(QObject *parent = nullptr);
    ~VoiceWorker() override;

    // models\ beside GenXRace.exe, or the repo's models\ when running from build\.
    static QString findModelsDir();

public slots:
    void init(const QString &modelsDir);
    // On: load Kokoro now, so the first call is not slowed by it. Off: stop and free it.
    void setEngineerOn(bool on);
    // Plays the first piece as soon as it is ready and builds the rest while it plays.
    void speak(qint64 id, const QString &text, int voiceId, double rate, double volume);
    // Builds a call's pieces into the cache while it waits in the queue, so it plays at once.
    void prepare(const QString &text, int voiceId, double rate);
    void stopSpeaking();
    // Hold the speech where it is, and carry on from there.
    void pauseSpeaking();
    void resumeSpeaking();
    void startListening(const QString &micDevice, bool beep);
    void stopListening(bool beep);
    void refreshDevices();

signals:
    void status(const QVariantMap &status);
    void spoke(qint64 id, bool spoken);
    void transcribed(const QString &text);
    void listenFailed(const QString &reason);
    void devices(const QStringList &microphones);

private:
    void publishStatus();
    // Builds one piece (of the call being spoken first, then of prepared calls), then queues
    // itself again while work is left, so stop and pause are never stuck behind a long sentence.
    void pump();
    void schedulePump();
    void cancelSpeech();

    struct Piece
    {
        QString text;
        int voiceId = 0;
        float speed = 1.0f;
    };

    std::unique_ptr<AudioOut> m_out;
    std::unique_ptr<MicCapture> m_mic;
    Speaker m_speaker;
    Transcriber m_transcriber;
    QTimer *m_poll = nullptr;
    qint64 m_speakingId = 0;
    // The call being said: pieces still to build, and how it is said.
    QStringList m_pieces;
    int m_voiceId = 0;
    float m_speed = 1.0f;
    float m_volume = 1.0f;
    bool m_started = false;
    int m_cachedPieces = 0;
    QElapsedTimer m_since;
    QList<Piece> m_prepare;
    bool m_pumpQueued = false;
};

} // namespace genxrace
