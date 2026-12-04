#pragma once

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

#include <vector>

struct SherpaOnnxOfflineTts;

namespace genxrace {

// Text to speech with Kokoro multi-lang v1.0 through the sherpa-onnx C API (docs/ai.md). The
// model loads when the race engineer switch turns on (warmUp), or on the first call to speak if
// that came first, and runs on 2 threads. unload frees it when the switch goes off.
class Speaker
{
public:
    struct Voice
    {
        int id;        // Kokoro speaker id
        QString key;   // am_michael
        QString label; // Michael (American, male)
    };

    static constexpr int kThreads = 2;
    static constexpr int kDefaultVoice = 16; // am_michael

    // The English voices of Kokoro v1.0.
    static QList<Voice> voices();

    explicit Speaker(const QString &modelDir = QString());
    ~Speaker();
    Speaker(const Speaker &) = delete;
    Speaker &operator=(const Speaker &) = delete;

    // The model folder, for example models\kokoro-multi-lang-v1_0.
    void setModelDir(const QString &dir);
    // Empty when every file is there; otherwise the first missing file, for Settings.
    QString missingFile() const;
    bool isAvailable() const { return missingFile().isEmpty(); }

    // Loads the model and runs one short phrase through it, so the first real call is not the
    // slow one. False when the model is missing or does not load.
    bool warmUp();
    // Frees the model.
    void unload();
    bool isLoaded() const { return m_tts != nullptr; }

    // Mono samples at sampleRate(). speed 1 is normal; above is faster.
    std::vector<float> synthesize(const QString &text, int voiceId, float speed);

    // A call split where a speaker would pause (after : , ; . ! ?), so the first piece can play
    // while the rest is built. "Bus Stop: brake 10 metres later." is "Bus Stop:" and the rest.
    static QStringList pieces(const QString &text);
    // The pause to leave after a piece, in milliseconds.
    static int pauseAfterMs(const QString &piece);
    // One piece, from the cache when it was said before with this voice and speed, otherwise built
    // and kept. Leading and trailing silence is trimmed. Empty when Kokoro fails.
    std::vector<float> piece(const QString &text, int voiceId, float speed, bool *fromCache = nullptr);
    bool isCached(const QString &text, int voiceId, float speed) const;
    qint64 cacheBytes() const { return m_cacheBytes; }
    // About 2.5 minutes of speech; the least recently used pieces go first.
    static constexpr qint64 kCacheLimitBytes = 16 * 1024 * 1024;
    int sampleRate() const { return m_rate; }
    QString error() const { return m_error; }

private:
    bool load();
    static QString cacheKey(const QString &text, int voiceId, float speed);

    QString m_dir;
    const SherpaOnnxOfflineTts *m_tts = nullptr;
    int m_rate = 24000;
    QString m_error;
    QHash<QString, std::vector<float>> m_cache;
    QStringList m_cacheOrder; // least recently used first
    qint64 m_cacheBytes = 0;
};

} // namespace genxrace
