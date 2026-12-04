#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

namespace genxrace {

// Reads Claude Code's stream-json output: one JSON object per line. Text deltas are collected per
// message, and the final "result" event ends a turn. Pure parsing, so it is unit tested without
// a process.
class EngineerStream
{
public:
    struct Turn
    {
        QString text;
        bool isError = false;
        bool needsLogin = false;
    };

    // Feeds raw stdout bytes. Returns the turns that ended in them.
    QList<Turn> feed(const QByteArray &bytes);

    // Text streamed so far in the turn that has not ended.
    QString partial() const { return m_partial; }
    bool sawInit() const { return m_sawInit; }

    // True when Claude Code's message says the login is missing or expired.
    static bool looksLikeLogin(const QString &text);

    // A user message for stream-json input, one line with the newline.
    static QByteArray userMessage(const QString &text);

private:
    QByteArray m_buffer;
    QString m_partial;
    QString m_assistant;
    bool m_sawInit = false;
};

} // namespace genxrace
