#include "content/SectionsIni.h"

#include <QFile>
#include <QMap>
#include <QRegularExpression>
#include <QSet>

namespace genxrace {

QList<CornerInfo> SectionsIni::parse(const QByteArray &text)
{
    static const QRegularExpression header(QStringLiteral("^\\[SECTION_(\\d+)\\]$"),
                                           QRegularExpression::CaseInsensitiveOption);
    QMap<int, CornerInfo> byNo;
    QSet<int> hasIn;
    QSet<int> hasOut;
    int current = -1;
    const QStringList lines = QString::fromUtf8(text).split(QLatin1Char('\n'));
    for (QString line : lines) {
        line = line.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char(';')))
            continue;
        const auto m = header.match(line);
        if (m.hasMatch()) {
            current = m.captured(1).toInt();
            byNo[current].cornerNo = current;
            continue;
        }
        if (line.startsWith(QLatin1Char('['))) {
            current = -1;
            continue;
        }
        const qsizetype eq = line.indexOf(QLatin1Char('='));
        if (current < 0 || eq < 0)
            continue;
        const QString key = line.left(eq).trimmed().toUpper();
        const QString value = line.mid(eq + 1).trimmed();
        CornerInfo &c = byNo[current];
        if (key == QLatin1String("IN")) {
            c.startPos = value.toDouble();
            hasIn.insert(current);
        } else if (key == QLatin1String("OUT")) {
            c.endPos = value.toDouble();
            hasOut.insert(current);
        } else if (key == QLatin1String("TEXT")) {
            c.name = value;
        }
    }
    QList<CornerInfo> corners;
    for (auto it = byNo.cbegin(); it != byNo.cend(); ++it) {
        CornerInfo c = it.value();
        if (!hasIn.contains(it.key()) || !hasOut.contains(it.key()))
            continue;
        if (c.startPos < 0 || c.startPos > 1 || c.endPos < 0 || c.endPos > 1)
            continue;
        if (c.name.isEmpty())
            c.name = QStringLiteral("Turn %1").arg(c.cornerNo + 1);
        c.source = QStringLiteral("sections_ini");
        corners.append(c);
    }
    return corners;
}

QList<CornerInfo> SectionsIni::readFile(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return parse(f.readAll());
}

} // namespace genxrace
