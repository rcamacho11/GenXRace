#include "voice/Transcriber.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>

#ifdef GENXRACE_HAVE_WHISPER
#include "whisper.h"
#endif

namespace genxrace {

namespace {

#ifdef GENXRACE_HAVE_WHISPER
void quietLog(enum ggml_log_level, const char *, void *)
{
}
#endif

} // namespace

Transcriber::Transcriber(const QString &modelFile)
    : m_file(modelFile)
{
}

Transcriber::~Transcriber()
{
#ifdef GENXRACE_HAVE_WHISPER
    if (m_ctx)
        whisper_free(m_ctx);
#endif
}

void Transcriber::setModelFile(const QString &file)
{
    m_file = file;
}

QString Transcriber::missingFile() const
{
#ifndef GENXRACE_HAVE_WHISPER
    return QStringLiteral("whisper.cpp (run scripts\\fetch-deps.ps1 and build again)");
#else
    if (m_file.isEmpty() || !QFileInfo::exists(m_file))
        return QDir::toNativeSeparators(m_file.isEmpty() ? QStringLiteral("models/ggml-base.en.bin") : m_file);
    return QString();
#endif
}

bool Transcriber::load()
{
#ifdef GENXRACE_HAVE_WHISPER
    if (m_ctx)
        return true;
    if (!isAvailable()) {
        m_error = QStringLiteral("Missing %1").arg(missingFile());
        return false;
    }
    whisper_log_set(&quietLog, nullptr);
    whisper_context_params params = whisper_context_default_params();
    params.use_gpu = false;
    m_ctx = whisper_init_from_file_with_params(QDir::toNativeSeparators(m_file).toUtf8().constData(), params);
    if (!m_ctx) {
        m_error = QStringLiteral("The whisper model did not load");
        return false;
    }
    return true;
#else
    m_error = missingFile();
    return false;
#endif
}

QString Transcriber::transcribe(const std::vector<float> &samples)
{
#ifdef GENXRACE_HAVE_WHISPER
    // Under a third of a second is a tap, not a question.
    if (samples.size() < 16000 / 3)
        return QString();
    if (!load())
        return QString();
    whisper_full_params p = whisper_full_default_params(WHISPER_SAMPLING_GREEDY);
    p.n_threads = kThreads;
    p.language = "en";
    p.translate = false;
    p.no_timestamps = true;
    p.print_progress = false;
    p.print_realtime = false;
    p.print_special = false;
    p.print_timestamps = false;
    p.suppress_blank = true;
    p.single_segment = false;
    // Racing words help it spell the corner names and jargon.
    p.initial_prompt = "Race engineer, lap, corner, braking, apex, throttle, tyres, psi, sector.";
    if (whisper_full(m_ctx, p, samples.data(), int(samples.size())) != 0) {
        m_error = QStringLiteral("whisper could not transcribe");
        return QString();
    }
    QString text;
    const int n = whisper_full_n_segments(m_ctx);
    for (int i = 0; i < n; ++i)
        text += QString::fromUtf8(whisper_full_get_segment_text(m_ctx, i));
    text = text.trimmed();
    // whisper writes these for silence or noise.
    static const QRegularExpression noise(QStringLiteral("^[\\[(].*[\\])]$"));
    if (noise.match(text).hasMatch())
        return QString();
    return text;
#else
    Q_UNUSED(samples);
    return QString();
#endif
}

} // namespace genxrace
