#pragma once

#include <QString>
#include <QStringList>

#include <memory>
#include <vector>

namespace genxrace {

// Playback and microphone through miniaudio (docs/ai.md). Built without miniaudio, every call
// reports that audio is not available instead of failing the build.
class AudioOut
{
public:
    static constexpr int kRate = 24000; // Kokoro's rate; beeps are made at it too

    AudioOut();
    ~AudioOut();

    bool isAvailable() const;
    QString error() const { return m_error; }

    // Queues a whole utterance; plays at once. Samples are mono floats at rate.
    void playSpeech(const std::vector<float> &samples, int rate, float volume);
    // A call said piece by piece: begin drops what was playing, each append plays straight after
    // the last, and the speech only counts as finished once end has been called and it has run out.
    void beginSpeech();
    void appendSpeech(const std::vector<float> &samples, int rate, float volume);
    void appendSilence(int ms);
    void endSpeech();
    void stopSpeech();
    // Speaking while paused: the speech holds its place until it is resumed or stopped.
    bool isSpeaking() const;
    void setPaused(bool paused);
    bool isPaused() const;
    // A short tone over whatever is playing.
    void beep(float hz, int ms, float volume = 0.25f);

private:
    struct Impl;
    std::unique_ptr<Impl> d;
    QString m_error;
};

class MicCapture
{
public:
    static constexpr int kRate = 16000; // what whisper wants

    MicCapture();
    ~MicCapture();

    // Microphone names as Windows lists them, default first.
    static QStringList devices();

    // An empty name is the Windows default microphone. Records only between start and stop.
    bool start(const QString &deviceName);
    // Stops and returns what was recorded (16 kHz mono).
    std::vector<float> stop();
    bool isRecording() const;
    QString error() const { return m_error; }

private:
    struct Impl;
    std::unique_ptr<Impl> d;
    QString m_error;
};

} // namespace genxrace
