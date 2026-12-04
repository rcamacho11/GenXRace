// The two voice models, round trip and without speakers or a microphone: Kokoro says a call,
// whisper.cpp writes it back down. Skipped when the models from scripts/fetch-deps.ps1 are not
// there. Also the push-to-talk binding text, and the microphone opening and closing.

#include "voice/AudioIo.h"
#include "voice/InputBinder.h"
#include "voice/Speaker.h"
#include "voice/Transcriber.h"
#include "voice/VoiceWorker.h"

#include <QDir>
#include <QElapsedTimer>
#include <QtTest>

#include <cmath>

using namespace genxrace;

namespace {

QString modelsDir()
{
    return QDir::cleanPath(QStringLiteral(GENXRACE_FIXTURES "/../../models"));
}

// Linear resampling to whisper's 16 kHz.
std::vector<float> to16k(const std::vector<float> &in, int rate)
{
    const double ratio = double(rate) / 16000.0;
    std::vector<float> out(size_t(in.size() / ratio));
    for (size_t i = 0; i < out.size(); ++i)
        out[i] = in[std::min(in.size() - 1, size_t(i * ratio))];
    return out;
}

} // namespace

class TestVoice : public QObject
{
    Q_OBJECT

private slots:
    void bindingRoundTrip()
    {
        InputBinding b;
        b.kind = QStringLiteral("joystick");
        b.guid = QStringLiteral("030000006d04000072c2000000000000");
        b.device = QStringLiteral("Logitech G923 Racing Wheel");
        b.button = 4;
        const InputBinding back = InputBinding::parse(b.serialize());
        QVERIFY(back.matches(b));
        QCOMPARE(back.device, b.device);
        QCOMPARE(b.buttonText(), QStringLiteral("Button 5"));
        QCOMPARE(b.fullText(), QStringLiteral("Logitech G923 Racing Wheel, button 5"));
        QVERIFY(!InputBinding::parse(QString()).isValid());
    }

    void sameButtonOnAnotherDeviceDoesNotMatch()
    {
        InputBinding a = InputBinding::parse(QStringLiteral("joystick|guid-a|4|Wheel"));
        InputBinding b = InputBinding::parse(QStringLiteral("joystick|guid-b|4|Button box"));
        QVERIFY(!a.matches(b));
    }

    void missingModelsAreNamed()
    {
        Speaker speaker(QStringLiteral("C:/nowhere"));
        QVERIFY(!speaker.isAvailable());
        QVERIFY(!speaker.missingFile().isEmpty());
        Transcriber t(QStringLiteral("C:/nowhere/ggml-base.en.bin"));
        QVERIFY(!t.isAvailable());
    }

    void kokoroSaysACallAndWhisperHearsIt()
    {
        Speaker speaker(QDir(modelsDir()).filePath(QStringLiteral("kokoro-multi-lang-v1_0")));
        Transcriber transcriber(QDir(modelsDir()).filePath(QStringLiteral("ggml-base.en.bin")));
        if (!speaker.isAvailable() || !transcriber.isAvailable())
            QSKIP("Voice models not fetched (scripts/fetch-deps.ps1)");

        QElapsedTimer timer;
        timer.start();
        const std::vector<float> audio =
            speaker.synthesize(QStringLiteral("Bus Stop: brake eight metres later."), Speaker::kDefaultVoice, 1.0f);
        const qint64 ttsMs = timer.restart();
        QVERIFY2(!audio.empty(), qPrintable(speaker.error()));
        const double seconds = double(audio.size()) / speaker.sampleRate();
        QVERIFY2(seconds > 1.0 && seconds < 8.0, qPrintable(QString::number(seconds)));
        double peak = 0;
        for (float s : audio)
            peak = std::max(peak, double(std::abs(s)));
        QVERIFY(peak > 0.05);

        const QString text = transcriber.transcribe(to16k(audio, speaker.sampleRate())).toLower();
        const qint64 sttMs = timer.elapsed();
        qInfo("Kokoro %lld ms for %.1f s of speech; whisper %lld ms: \"%s\"", ttsMs, seconds, sttMs, qPrintable(text));
        QVERIFY2(text.contains(QLatin1String("brake")), qPrintable(text));
        QVERIFY2(text.contains(QLatin1String("later")), qPrintable(text));
    }

    // Kokoro is loaded and warmed when the race engineer switch turns on, so a call does not pay
    // for loading the model, and it is freed again when the switch goes off.
    void warmedUpKokoroSkipsTheLoad()
    {
        Speaker speaker(QDir(modelsDir()).filePath(QStringLiteral("kokoro-multi-lang-v1_0")));
        if (!speaker.isAvailable())
            QSKIP("Voice models not fetched (scripts/fetch-deps.ps1)");
        QVERIFY(!speaker.isLoaded());
        QElapsedTimer timer;
        timer.start();
        QVERIFY2(speaker.warmUp(), qPrintable(speaker.error()));
        const qint64 loadMs = timer.restart();
        QVERIFY(speaker.isLoaded());
        const std::vector<float> audio =
            speaker.synthesize(QStringLiteral("Bus Stop: brake eight metres later."), Speaker::kDefaultVoice, 1.0f);
        const qint64 callMs = timer.elapsed();
        QVERIFY(!audio.empty());
        qInfo("Kokoro load and warm-up %lld ms; then a whole call %lld ms", loadMs, callMs);
        QVERIFY2(callMs < loadMs, "a call after the warm-up is quicker than loading");
        speaker.unload();
        QVERIFY(!speaker.isLoaded());
    }

    // A call is split where a speaker would pause, so the corner name can play first.
    void callsSplitWhereASpeakerPauses()
    {
        QCOMPARE(Speaker::pieces(QStringLiteral("Bus Stop: brake 10 metres later.")),
                 QStringList({QStringLiteral("Bus Stop:"), QStringLiteral("brake 10 metres later.")}));
        QCOMPARE(Speaker::pieces(QStringLiteral("Good lap. Coast 0.3 s less, then go.")),
                 QStringList({QStringLiteral("Good lap."), QStringLiteral("Coast 0.3 s less,"), QStringLiteral("then go.")}));
        QCOMPARE(Speaker::pieces(QStringLiteral("  ")), QStringList());
        QVERIFY(Speaker::pauseAfterMs(QStringLiteral("Good lap.")) > Speaker::pauseAfterMs(QStringLiteral("Bus Stop:")));
    }

    // Budget (issue 1): with Kokoro warm, the first piece of a call never said before is ready
    // within 1.5 s (about 0.95 s measured on an idle machine, so there is room for AC's load), and
    // a piece said before comes from the cache within 20 ms. Corner names are built when the track
    // loads and calls while they wait in the queue, so most calls start from the cache.
    void firstPieceIsReadyWithinBudget()
    {
        Speaker speaker(QDir(modelsDir()).filePath(QStringLiteral("kokoro-multi-lang-v1_0")));
        if (!speaker.isAvailable())
            QSKIP("Voice models not fetched (scripts/fetch-deps.ps1)");
        QVERIFY(speaker.warmUp());
        const QStringList pieces = Speaker::pieces(QStringLiteral("Bus Stop: brake eight metres later."));
        QElapsedTimer timer;
        timer.start();
        bool cached = true;
        const std::vector<float> first = speaker.piece(pieces.first(), Speaker::kDefaultVoice, 1.0f, &cached);
        const qint64 firstMs = timer.restart();
        QVERIFY(!first.empty());
        QVERIFY(!cached);
        const std::vector<float> again = speaker.piece(pieces.first(), Speaker::kDefaultVoice, 1.0f, &cached);
        const qint64 againMs = timer.elapsed();
        QVERIFY(cached);
        QCOMPARE(again.size(), first.size());
        QVERIFY(speaker.cacheBytes() > 0);
        qInfo("First piece %lld ms, %.2f s long; from the cache %lld ms", firstMs,
              double(first.size()) / speaker.sampleRate(), againMs);
        QVERIFY2(firstMs < 1500, qPrintable(QString::number(firstMs)));
        QVERIFY2(againMs < 20, qPrintable(QString::number(againMs)));
        // Another voice is another entry.
        QVERIFY(!speaker.isCached(pieces.first(), 11, 1.0f));
        speaker.unload();
        QCOMPARE(speaker.cacheBytes(), qint64(0));
    }

    // Speech said piece by piece is not finished while more pieces are on the way.
    void openSpeechWaitsForMorePieces()
    {
        AudioOut out;
        if (!out.isAvailable())
            QSKIP("No playback device on this computer");
        out.beginSpeech();
        out.appendSpeech(std::vector<float>(AudioOut::kRate / 10, 0.0f), AudioOut::kRate, 0.0f);
        QTest::qWait(400);
        QVERIFY2(out.isSpeaking(), "ran out of samples but more are coming");
        out.appendSilence(100);
        out.endSpeech();
        QTRY_VERIFY_WITH_TIMEOUT(!out.isSpeaking(), 3000);
        // Stopped while a piece is being built: the late piece is not played.
        out.beginSpeech();
        out.stopSpeech();
        out.appendSpeech(std::vector<float>(AudioOut::kRate, 0.0f), AudioOut::kRate, 0.0f);
        QVERIFY(!out.isSpeaking());
    }

    // Push-to-talk crashed GenXRace on the first press: the microphone was opened with an audio
    // context that was freed straight away, and the capture thread called into it.
    void micStartsAndStopsTwice()
    {
        if (MicCapture::devices().isEmpty())
            QSKIP("No microphone on this computer");
        MicCapture mic;
        for (int press = 0; press < 2; ++press) {
            QVERIFY2(mic.start(QString()), qPrintable(mic.error()));
            QVERIFY(mic.isRecording());
            // Let the capture thread run while this thread's stack is reused.
            QTest::qWait(300);
            const std::vector<float> recorded = mic.stop();
            QVERIFY(!mic.isRecording());
            QVERIFY2(!recorded.empty(), "the microphone delivered audio");
        }
    }

    // Pause holds the debrief where it is; it finishes only after it is resumed.
    void pausedSpeechHoldsItsPlace()
    {
        AudioOut out;
        if (!out.isAvailable())
            QSKIP("No playback device on this computer");
        // Half a second of silence stands in for speech, so the test makes no sound.
        out.playSpeech(std::vector<float>(AudioOut::kRate / 2, 0.0f), AudioOut::kRate, 0.0f);
        QVERIFY(out.isSpeaking());
        QTest::qWait(100);
        out.setPaused(true);
        QVERIFY(out.isPaused());
        // Longer than what is left: speech that kept playing would be over by now.
        QTest::qWait(800);
        QVERIFY2(out.isSpeaking(), "paused speech is not finished");
        out.setPaused(false);
        QVERIFY(!out.isPaused());
        QTRY_VERIFY_WITH_TIMEOUT(!out.isSpeaking(), 3000);
        // Pausing finished speech does nothing.
        out.setPaused(true);
        QVERIFY(!out.isPaused());
    }

    void silenceIsNotAQuestion()
    {
        Transcriber transcriber(QDir(modelsDir()).filePath(QStringLiteral("ggml-base.en.bin")));
        if (!transcriber.isAvailable())
            QSKIP("whisper model not fetched");
        // A tap of the button: under a third of a second.
        QVERIFY(transcriber.transcribe(std::vector<float>(3000, 0.0f)).isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestVoice)
#include "tst_voice.moc"
