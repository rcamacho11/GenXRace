#pragma once

#include "engineer/EngineerStream.h"

#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QProcess>
#include <QTimer>
#include <QVariantMap>

namespace genxrace {

// Runs Claude Code as a hidden child process in stream-json mode and routes lap summaries and
// questions to it (docs/ai.md). Lives on the main thread.
//
//   claude -p --input-format stream-json --output-format stream-json --verbose
//          --include-partial-messages --append-system-prompt-file coaching-rules.md
//          --tools "" --strict-mcp-config --no-session-persistence --setting-sources ""
//
// It runs from its own working folder (%LOCALAPPDATA%\GenXRace\engineer) with no tools, so no
// project CLAUDE.md or tool reaches it. One message at a time; the rest wait in a queue.
class EngineerBridge : public QObject
{
    Q_OBJECT

public:
    enum class State { Off, Starting, Ready, Busy, Restarting, NeedsLogin, Missing };
    Q_ENUM(State)

    explicit EngineerBridge(QObject *parent = nullptr);
    ~EngineerBridge() override;

    // Where claude.exe is: the given path, then %USERPROFILE%\.local\bin\claude.exe, then PATH.
    static QString findClaude(const QString &configured = QString());

    void setProgram(const QString &path) { m_program = path; }
    QString program() const { return m_program; }
    void setWorkDir(const QString &dir) { m_workDir = dir; }
    void setRulesFile(const QString &path) { m_rulesFile = path; }
    QStringList arguments() const;

    State state() const { return m_state; }
    static QString stateKey(State s);
    QString detail() const { return m_detail; }

    // On starts Claude Code; off stops it and drops anything queued.
    void setEnabled(bool on);
    bool isEnabled() const { return m_enabled; }
    void restart();

    // Sent ahead of the next message, once, so a session's car, track, conditions and history
    // reach Claude before its first lap or question.
    void setContext(const QJsonObject &context);

    // kind is "debrief" or "answer"; meta comes back with the reply.
    void send(const QString &kind, const QString &text, const QVariantMap &meta = {});
    int queued() const { return int(m_queue.size()); }

signals:
    void stateChanged();
    void reply(const QString &kind, const QString &text, const QVariantMap &meta);
    void failed(const QString &kind, const QString &error, const QVariantMap &meta);

private:
    struct Pending
    {
        QString kind;
        QString text;
        QVariantMap meta;
    };

    void setState(State s, const QString &detail = QString());
    void launch();
    void stopProcess();
    void pump();
    void onStdout();
    void onFinished(int code, QProcess::ExitStatus status);
    void scheduleRestart();

    QString m_program;
    QString m_workDir;
    QString m_rulesFile;
    bool m_enabled = false;
    State m_state = State::Off;
    QString m_detail;
    QProcess *m_process = nullptr;
    void *m_job = nullptr;
    EngineerStream m_stream;
    QByteArray m_stderr;
    QList<Pending> m_queue;
    std::optional<Pending> m_inFlight;
    QJsonObject m_context;
    bool m_contextPending = false;
    int m_failures = 0;
    QTimer m_restartTimer;
    QTimer m_turnTimer;
};

} // namespace genxrace
