#pragma once

#include <QString>

#include <vector>

struct whisper_context;

namespace genxrace {

// Speech to text with whisper.cpp base.en (docs/ai.md). The model loads on the first press and
// stays loaded; it runs on 2 threads and only while transcribing.
class Transcriber
{
public:
    static constexpr int kThreads = 2;

    explicit Transcriber(const QString &modelFile = QString());
    ~Transcriber();
    Transcriber(const Transcriber &) = delete;
    Transcriber &operator=(const Transcriber &) = delete;

    void setModelFile(const QString &file);
    // Empty when the model is there; otherwise the missing file, for Settings.
    QString missingFile() const;
    bool isAvailable() const { return missingFile().isEmpty(); }

    // 16 kHz mono samples in, the words out. Empty when nothing was said.
    QString transcribe(const std::vector<float> &samples);
    QString error() const { return m_error; }

private:
    bool load();

    QString m_file;
    whisper_context *m_ctx = nullptr;
    QString m_error;
};

} // namespace genxrace
