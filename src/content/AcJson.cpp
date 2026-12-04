#include "content/AcJson.h"

#include <QFile>
#include <QJsonDocument>
#include <QStringDecoder>

namespace genxrace {

QByteArray AcJson::repair(const QByteArray &input)
{
    QByteArray text = input;
    if (text.startsWith("\xEF\xBB\xBF"))
        text.remove(0, 3);

    // Files saved in a Windows code page are not valid UTF-8; reading them as Latin-1 keeps
    // every character instead of failing the parse.
    QStringDecoder utf8(QStringDecoder::Utf8);
    const QString decoded = utf8.decode(text);
    if (utf8.hasError())
        text = QString::fromLatin1(text).toUtf8();

    QByteArray out;
    out.reserve(text.size());
    bool inString = false;
    for (qsizetype i = 0; i < text.size(); ++i) {
        const char c = text.at(i);
        if (inString) {
            if (c == '\\' && i + 1 < text.size()) {
                out.append(c);
                out.append(text.at(++i));
                continue;
            }
            if (c == '"')
                inString = false;
            out.append(static_cast<unsigned char>(c) < 0x20 ? ' ' : c);
            continue;
        }
        if (c == '"') {
            inString = true;
        } else if (c == '}' || c == ']') {
            // Drop a trailing comma: walk back over the whitespace already written.
            qsizetype j = out.size() - 1;
            while (j >= 0 && (out.at(j) == ' ' || out.at(j) == '\t' || out.at(j) == '\r' || out.at(j) == '\n'))
                --j;
            if (j >= 0 && out.at(j) == ',')
                out.remove(j, 1);
        }
        out.append(c);
    }
    return out;
}

QJsonObject AcJson::parse(const QByteArray &text, QString *error)
{
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(repair(text), &parseError);
    if (!doc.isObject()) {
        if (error)
            *error = parseError.errorString();
        return {};
    }
    return doc.object();
}

QJsonObject AcJson::readFile(const QString &path, QString *error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("Cannot read %1").arg(path);
        return {};
    }
    QString parseError;
    QJsonObject obj = parse(f.readAll(), &parseError);
    if (obj.isEmpty() && error)
        *error = QStringLiteral("%1: %2").arg(path, parseError);
    return obj;
}

} // namespace genxrace
