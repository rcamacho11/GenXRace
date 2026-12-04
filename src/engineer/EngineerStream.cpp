#include "engineer/EngineerStream.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace genxrace {

bool EngineerStream::looksLikeLogin(const QString &text)
{
    const QString t = text.toLower();
    return t.contains(QLatin1String("/login")) || t.contains(QLatin1String("not logged in"))
        || t.contains(QLatin1String("invalid api key")) || t.contains(QLatin1String("please log in"))
        || t.contains(QLatin1String("authentication")) || t.contains(QLatin1String("oauth token"));
}

QByteArray EngineerStream::userMessage(const QString &text)
{
    const QJsonObject msg{
        {QStringLiteral("type"), QStringLiteral("user")},
        {QStringLiteral("message"),
         QJsonObject{{QStringLiteral("role"), QStringLiteral("user")},
                     {QStringLiteral("content"),
                      QJsonArray{QJsonObject{{QStringLiteral("type"), QStringLiteral("text")},
                                             {QStringLiteral("text"), text}}}}}}};
    return QJsonDocument(msg).toJson(QJsonDocument::Compact) + '\n';
}

QList<EngineerStream::Turn> EngineerStream::feed(const QByteArray &bytes)
{
    QList<Turn> turns;
    m_buffer.append(bytes);
    qsizetype nl;
    while ((nl = m_buffer.indexOf('\n')) >= 0) {
        const QByteArray line = m_buffer.left(nl).trimmed();
        m_buffer.remove(0, nl + 1);
        if (line.isEmpty())
            continue;
        const QJsonDocument doc = QJsonDocument::fromJson(line);
        if (!doc.isObject())
            continue;
        const QJsonObject o = doc.object();
        const QString type = o.value(QStringLiteral("type")).toString();
        if (type == QLatin1String("system")) {
            if (o.value(QStringLiteral("subtype")).toString() == QLatin1String("init"))
                m_sawInit = true;
        } else if (type == QLatin1String("stream_event")) {
            const QJsonObject ev = o.value(QStringLiteral("event")).toObject();
            if (ev.value(QStringLiteral("type")).toString() == QLatin1String("content_block_delta")) {
                const QJsonObject delta = ev.value(QStringLiteral("delta")).toObject();
                if (delta.value(QStringLiteral("type")).toString() == QLatin1String("text_delta"))
                    m_partial += delta.value(QStringLiteral("text")).toString();
            }
        } else if (type == QLatin1String("assistant")) {
            QString text;
            for (const QJsonValue &c : o.value(QStringLiteral("message")).toObject().value(QStringLiteral("content")).toArray()) {
                const QJsonObject block = c.toObject();
                if (block.value(QStringLiteral("type")).toString() == QLatin1String("text"))
                    text += block.value(QStringLiteral("text")).toString();
            }
            if (!text.isEmpty())
                m_assistant += (m_assistant.isEmpty() ? QString() : QStringLiteral(" ")) + text;
        } else if (type == QLatin1String("result")) {
            Turn t;
            t.isError = o.value(QStringLiteral("is_error")).toBool()
                || o.value(QStringLiteral("subtype")).toString().startsWith(QLatin1String("error"));
            t.text = o.value(QStringLiteral("result")).toString();
            if (t.text.isEmpty())
                t.text = !m_assistant.isEmpty() ? m_assistant : m_partial;
            t.text = t.text.trimmed();
            t.needsLogin = t.isError && looksLikeLogin(t.text);
            turns.append(t);
            m_partial.clear();
            m_assistant.clear();
        }
    }
    return turns;
}

} // namespace genxrace
