#include "engineer/EngineerBridge.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QStandardPaths>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace genxrace {

namespace {

constexpr int kTurnTimeoutMs = 120000;

} // namespace

EngineerBridge::EngineerBridge(QObject *parent)
    : QObject(parent)
{
    m_restartTimer.setSingleShot(true);
    connect(&m_restartTimer, &QTimer::timeout, this, [this] {
        if (m_enabled)
            launch();
    });
    m_turnTimer.setSingleShot(true);
    connect(&m_turnTimer, &QTimer::timeout, this, [this] {
        // No answer in time: give up on this message and start Claude Code again.
        if (m_inFlight)
            emit failed(m_inFlight->kind, QStringLiteral("Claude Code did not answer in time"), m_inFlight->meta);
        m_inFlight.reset();
        stopProcess();
        scheduleRestart();
    });

#ifdef Q_OS_WIN
    // A job that ends Claude Code when GenXRace ends, even if GenXRace crashes.
    HANDLE job = CreateJobObjectW(nullptr, nullptr);
    if (job) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits));
        m_job = job;
    }
#endif
}

EngineerBridge::~EngineerBridge()
{
    m_enabled = false;
    stopProcess();
#ifdef Q_OS_WIN
    if (m_job)
        CloseHandle(static_cast<HANDLE>(m_job));
#endif
}

QString EngineerBridge::findClaude(const QString &configured)
{
    if (!configured.isEmpty() && QFileInfo(configured).isExecutable())
        return configured;
    const QString local = QDir::home().filePath(QStringLiteral(".local/bin/claude.exe"));
    if (QFileInfo::exists(local))
        return QDir::toNativeSeparators(local);
    return QStandardPaths::findExecutable(QStringLiteral("claude"));
}

QStringList EngineerBridge::arguments() const
{
    QStringList args{QStringLiteral("-p"),
                     QStringLiteral("--input-format"), QStringLiteral("stream-json"),
                     QStringLiteral("--output-format"), QStringLiteral("stream-json"),
                     QStringLiteral("--verbose"),
                     QStringLiteral("--include-partial-messages")};
    if (!m_rulesFile.isEmpty())
        args << QStringLiteral("--append-system-prompt-file") << QDir::toNativeSeparators(m_rulesFile);
    args << QStringLiteral("--tools") << QString()
         << QStringLiteral("--strict-mcp-config")
         << QStringLiteral("--no-session-persistence")
         << QStringLiteral("--setting-sources") << QString();
    return args;
}

QString EngineerBridge::stateKey(State s)
{
    switch (s) {
    case State::Off:
        return QStringLiteral("off");
    case State::Starting:
        return QStringLiteral("starting");
    case State::Ready:
        return QStringLiteral("ready");
    case State::Busy:
        return QStringLiteral("busy");
    case State::Restarting:
        return QStringLiteral("restarting");
    case State::NeedsLogin:
        return QStringLiteral("needs_login");
    case State::Missing:
        return QStringLiteral("missing");
    }
    return QString();
}

void EngineerBridge::setState(State s, const QString &detail)
{
    if (s == m_state && detail == m_detail)
        return;
    m_state = s;
    m_detail = detail;
    emit stateChanged();
}

void EngineerBridge::setEnabled(bool on)
{
    if (on == m_enabled)
        return;
    m_enabled = on;
    if (on) {
        m_failures = 0;
        launch();
    } else {
        m_restartTimer.stop();
        m_queue.clear();
        m_inFlight.reset();
        stopProcess();
        setState(State::Off);
    }
}

void EngineerBridge::restart()
{
    m_failures = 0;
    m_restartTimer.stop();
    stopProcess();
    if (m_enabled)
        launch();
}

void EngineerBridge::setContext(const QJsonObject &context)
{
    m_context = context;
    m_contextPending = !context.isEmpty();
}

void EngineerBridge::send(const QString &kind, const QString &text, const QVariantMap &meta)
{
    if (!m_enabled)
        return;
    m_queue.append({kind, text, meta});
    pump();
}

void EngineerBridge::launch()
{
    stopProcess();
    if (m_program.isEmpty() || !QFileInfo::exists(m_program)) {
        setState(State::Missing, QStringLiteral("Claude Code was not found. Install it, then press Restart."));
        return;
    }
    QDir().mkpath(m_workDir);
    m_stream = EngineerStream();
    m_stderr.clear();

    m_process = new QProcess(this);
    m_process->setProgram(m_program);
    m_process->setArguments(arguments());
    m_process->setWorkingDirectory(m_workDir);
#ifdef Q_OS_WIN
    m_process->setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *a) {
        a->flags |= CREATE_NO_WINDOW;
    });
#endif
    connect(m_process, &QProcess::readyReadStandardOutput, this, &EngineerBridge::onStdout);
    connect(m_process, &QProcess::readyReadStandardError, this, [this] {
        m_stderr.append(m_process->readAllStandardError());
        if (m_stderr.size() > 16384)
            m_stderr = m_stderr.right(16384);
    });
    connect(m_process, &QProcess::finished, this, &EngineerBridge::onFinished);
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            setState(State::Missing, QStringLiteral("Claude Code could not start: %1").arg(m_process->errorString()));
    });
    setState(State::Starting);
    m_process->start();
    if (!m_process->waitForStarted(5000)) {
        if (m_state != State::Missing)
            setState(State::Missing, QStringLiteral("Claude Code could not start."));
        return;
    }
#ifdef Q_OS_WIN
    if (m_job) {
        HANDLE h = OpenProcess(PROCESS_SET_QUOTA | PROCESS_TERMINATE, FALSE, DWORD(m_process->processId()));
        if (h) {
            AssignProcessToJobObject(static_cast<HANDLE>(m_job), h);
            CloseHandle(h);
        }
    }
#endif
    // stream-json mode answers nothing until it is sent a message, so a started process is ready.
    setState(State::Ready);
    m_contextPending = !m_context.isEmpty();
    pump();
}

void EngineerBridge::stopProcess()
{
    m_turnTimer.stop();
    if (!m_process)
        return;
    QProcess *p = m_process;
    m_process = nullptr;
    p->disconnect(this);
    p->closeWriteChannel();
    if (!p->waitForFinished(1500)) {
        p->kill();
        p->waitForFinished(1500);
    }
    p->deleteLater();
}

void EngineerBridge::pump()
{
    if (!m_process || m_inFlight || m_queue.isEmpty() || (m_state != State::Ready && m_state != State::Busy))
        return;
    Pending next = m_queue.takeFirst();
    QString text = next.text;
    if (m_contextPending) {
        text = QStringLiteral("Session context:\n%1\n\n%2")
                   .arg(QString::fromUtf8(QJsonDocument(m_context).toJson(QJsonDocument::Compact)), text);
        m_contextPending = false;
    }
    m_inFlight = next;
    m_process->write(EngineerStream::userMessage(text));
    m_turnTimer.start(kTurnTimeoutMs);
    setState(State::Busy);
}

void EngineerBridge::onStdout()
{
    if (!m_process)
        return;
    const auto turns = m_stream.feed(m_process->readAllStandardOutput());
    for (const EngineerStream::Turn &t : turns) {
        m_turnTimer.stop();
        const std::optional<Pending> done = m_inFlight;
        m_inFlight.reset();
        if (t.needsLogin) {
            if (done)
                emit failed(done->kind, t.text, done->meta);
            m_queue.clear();
            stopProcess();
            setState(State::NeedsLogin,
                     QStringLiteral("Open a terminal, run claude and sign in with /login, then press Restart."));
            return;
        }
        m_failures = 0;
        if (done) {
            if (t.isError)
                emit failed(done->kind, t.text, done->meta);
            else
                emit reply(done->kind, t.text, done->meta);
        }
        setState(State::Ready);
    }
    pump();
}

void EngineerBridge::onFinished(int code, QProcess::ExitStatus)
{
    if (!m_process)
        return;
    const QString err = QString::fromUtf8(m_stderr + m_process->readAllStandardError());
    m_process->deleteLater();
    m_process = nullptr;
    m_turnTimer.stop();
    if (m_inFlight) {
        m_queue.prepend(*m_inFlight);
        m_inFlight.reset();
    }
    if (!m_enabled)
        return;
    if (EngineerStream::looksLikeLogin(err)) {
        m_queue.clear();
        setState(State::NeedsLogin,
                 QStringLiteral("Open a terminal, run claude and sign in with /login, then press Restart."));
        return;
    }
    Q_UNUSED(code);
    scheduleRestart();
}

void EngineerBridge::scheduleRestart()
{
    if (!m_enabled)
        return;
    // Backoff 2, 4, 8 s, then every 8 s.
    const int delay = 2000 << std::min(m_failures, 2);
    ++m_failures;
    setState(State::Restarting, QStringLiteral("Restarting in %1 s").arg(delay / 1000));
    m_restartTimer.start(delay);
}

} // namespace genxrace
