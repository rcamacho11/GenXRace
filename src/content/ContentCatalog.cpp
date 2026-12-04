#include "content/ContentCatalog.h"

#include "content/AcJson.h"
#include "content/SectionsIni.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QMutexLocker>
#include <QRegularExpression>
#include <QSettings>

namespace genxrace {

namespace {

QString nativeJoin(const QString &a, const QString &b)
{
    return QDir(a).filePath(b);
}

QString prettyFolderName(const QString &id)
{
    QString s = id;
    if (s.startsWith(QLatin1String("ks_")))
        s = s.mid(3);
    s.replace(QLatin1Char('_'), QLatin1Char(' '));
    QStringList words = s.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    for (QString &w : words)
        w[0] = w.at(0).toUpper();
    return words.join(QLatin1Char(' '));
}

} // namespace

QStringList ContentCatalog::steamLibraries(const QByteArray &vdf)
{
    // "path"		"C:\\Program Files (x86)\\Steam"
    static const QRegularExpression pathLine(QStringLiteral("\"path\"\\s+\"([^\"]+)\""));
    QStringList libraries;
    auto it = pathLine.globalMatch(QString::fromUtf8(vdf));
    while (it.hasNext()) {
        QString p = it.next().captured(1);
        p.replace(QLatin1String("\\\\"), QLatin1String("\\"));
        libraries.append(QDir::cleanPath(p));
    }
    return libraries;
}

bool ContentCatalog::isInstall(const QString &folder)
{
    if (folder.isEmpty())
        return false;
    const QDir dir(folder);
    return dir.exists(QStringLiteral("content/cars")) && dir.exists(QStringLiteral("content/tracks"));
}

QString ContentCatalog::findInstall(const QString &configured)
{
    if (isInstall(configured))
        return QDir::cleanPath(configured);

    QStringList candidates;
#ifdef Q_OS_WIN
    const QSettings steam(QStringLiteral("HKEY_CURRENT_USER\\Software\\Valve\\Steam"), QSettings::NativeFormat);
    const QString steamPath = steam.value(QStringLiteral("SteamPath")).toString();
    if (!steamPath.isEmpty()) {
        candidates.append(steamPath);
        QFile vdf(nativeJoin(steamPath, QStringLiteral("steamapps/libraryfolders.vdf")));
        if (vdf.open(QIODevice::ReadOnly))
            candidates.append(steamLibraries(vdf.readAll()));
    }
    candidates.append(QStringLiteral("C:/Program Files (x86)/Steam"));
    candidates.append(QStringLiteral("C:/Program Files/Steam"));
#endif
    for (const QString &library : std::as_const(candidates)) {
        const QString ac = nativeJoin(library, QStringLiteral("steamapps/common/assettocorsa"));
        if (isInstall(ac))
            return QDir::cleanPath(ac);
    }
    return QString();
}

QString ContentCatalog::classFromTags(const QStringList &tags, const QString &acClass)
{
    QStringList t;
    for (QString tag : tags) {
        tag = tag.trimmed().toLower();
        if (tag.startsWith(QLatin1Char('#')))
            tag = tag.mid(1);
        t.append(tag);
    }
    auto has = [&](std::initializer_list<const char *> names) {
        for (const char *n : names) {
            const QString name = QString::fromLatin1(n);
            for (const QString &tag : t) {
                if (tag == name)
                    return true;
            }
        }
        return false;
    };
    if (has({"gt3", "gte-gt3"}))
        return QStringLiteral("GT3");
    if (has({"gt4"}))
        return QStringLiteral("GT4");
    if (has({"gt2", "gte"}))
        return QStringLiteral("GT2");
    if (has({"lmp1", "lmp2", "lmp3", "lmp", "prototype c", "prototype"}))
        return QStringLiteral("LMP");
    if (has({"f138", "sf15t", "sf70h", "f1", "formula 1", "formula"}))
        return QStringLiteral("F1");
    if (has({"drift"}))
        return QStringLiteral("Drift");
    if (has({"vintage"}))
        return QStringLiteral("Vintage");
    if (acClass.compare(QLatin1String("street"), Qt::CaseInsensitive) == 0)
        return QStringLiteral("Street");
    return QStringLiteral("Race");
}

ContentCatalog::ContentCatalog(const QString &installDir)
    : m_root(installDir)
{
}

void ContentCatalog::setInstallDir(const QString &dir)
{
    QMutexLocker lock(&m_mutex);
    m_root = dir;
    m_cars.clear();
}

QString ContentCatalog::trackDir(const QString &trackId) const
{
    return nativeJoin(m_root, QStringLiteral("content/tracks/") + trackId);
}

ContentCatalog::Counts ContentCatalog::counts() const
{
    Counts c;
    if (!isValid())
        return c;
    const QDir cars(nativeJoin(m_root, QStringLiteral("content/cars")));
    c.cars = int(cars.entryList(QDir::Dirs | QDir::NoDotAndDotDot).size());
    const QDir tracks(nativeJoin(m_root, QStringLiteral("content/tracks")));
    const QStringList trackIds = tracks.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    c.tracks = int(trackIds.size());
    for (const QString &id : trackIds) {
        const int n = int(layouts(id).size());
        c.layouts += n == 0 ? 1 : n;
    }
    return c;
}

CarInfo ContentCatalog::car(const QString &carId) const
{
    {
        QMutexLocker lock(&m_mutex);
        const auto it = m_cars.constFind(carId);
        if (it != m_cars.constEnd())
            return it.value();
    }
    CarInfo info;
    info.carId = carId;
    const QJsonObject json =
        AcJson::readFile(nativeJoin(m_root, QStringLiteral("content/cars/%1/ui/ui_car.json").arg(carId)));
    info.name = json.value(QStringLiteral("name")).toString().trimmed();
    if (info.name.isEmpty())
        info.name = prettyFolderName(carId);
    info.brand = json.value(QStringLiteral("brand")).toString().trimmed();
    QStringList tags;
    for (const QJsonValue &v : json.value(QStringLiteral("tags")).toArray())
        tags.append(v.toString());
    info.carClass = classFromTags(tags, json.value(QStringLiteral("class")).toString());

    QMutexLocker lock(&m_mutex);
    m_cars.insert(carId, info);
    return info;
}

QStringList ContentCatalog::layouts(const QString &trackId) const
{
    QStringList result;
    const QDir ui(nativeJoin(trackDir(trackId), QStringLiteral("ui")));
    for (const QString &sub : ui.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        if (QFileInfo::exists(ui.filePath(sub + QStringLiteral("/ui_track.json"))))
            result.append(sub);
    }
    return result;
}

LayoutInfo ContentCatalog::layout(const QString &trackId, const QString &layout) const
{
    LayoutInfo info;
    info.trackId = trackId;
    info.layout = layout;
    const QString ui = layout.isEmpty()
        ? nativeJoin(trackDir(trackId), QStringLiteral("ui/ui_track.json"))
        : nativeJoin(trackDir(trackId), QStringLiteral("ui/%1/ui_track.json").arg(layout));
    const QJsonObject json = AcJson::readFile(ui);
    info.name = json.value(QStringLiteral("name")).toString().trimmed();
    if (info.name.isEmpty())
        info.name = prettyFolderName(trackId) + (layout.isEmpty() ? QString() : QStringLiteral(", ") + layout);
    // "length": "7004", sometimes "7004 m" or "7.004 km".
    const QString length = json.value(QStringLiteral("length")).toVariant().toString().trimmed().toLower();
    static const QRegularExpression number(QStringLiteral("([0-9]+(?:[.,][0-9]+)?)"));
    const auto m = number.match(length);
    if (m.hasMatch()) {
        double v = m.captured(1).replace(QLatin1Char(','), QLatin1Char('.')).toDouble();
        if (length.contains(QLatin1String("km")) || v < 100)
            v *= 1000;
        info.lengthM = v;
    }
    info.country = json.value(QStringLiteral("country")).toString().trimmed();
    return info;
}

QList<CornerInfo> ContentCatalog::sections(const QString &trackId, const QString &layout) const
{
    const QString path = layout.isEmpty()
        ? nativeJoin(trackDir(trackId), QStringLiteral("data/sections.ini"))
        : nativeJoin(trackDir(trackId), QStringLiteral("%1/data/sections.ini").arg(layout));
    return SectionsIni::readFile(path);
}

QString ContentCatalog::fastLanePath(const QString &trackId, const QString &layout) const
{
    const QString path = layout.isEmpty()
        ? nativeJoin(trackDir(trackId), QStringLiteral("ai/fast_lane.ai"))
        : nativeJoin(trackDir(trackId), QStringLiteral("%1/ai/fast_lane.ai").arg(layout));
    return QFileInfo::exists(path) ? path : QString();
}

QStringList ContentCatalog::weatherPresets() const
{
    return QDir(nativeJoin(m_root, QStringLiteral("content/weather"))).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
}

} // namespace genxrace
