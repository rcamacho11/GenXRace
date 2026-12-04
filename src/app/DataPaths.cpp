#include "app/DataPaths.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>

namespace genxrace {

namespace {

QString cleanAbsolute(const QString &path)
{
    return QDir::cleanPath(QFileInfo(path).absoluteFilePath());
}

} // namespace

QString DataPaths::realRoot()
{
    QString base = qEnvironmentVariable("LOCALAPPDATA");
    if (base.isEmpty())
        base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    return cleanAbsolute(base + QStringLiteral("/GenXRace"));
}

bool DataPaths::isValidProfileName(const QString &name)
{
    static const QRegularExpression rule(QStringLiteral("^[a-z0-9-]{1,32}$"));
    return rule.match(name).hasMatch();
}

QString DataPaths::profileNameRule()
{
    return QStringLiteral("Profile names use a-z, 0-9 and -, 1 to 32 characters");
}

DataPaths DataPaths::forProfile(const QString &profile)
{
    if (profile.isEmpty())
        return at(realRoot());
    if (!isValidProfileName(profile))
        return DataPaths();
    return at(realRoot() + QStringLiteral("/profiles/") + profile, profile);
}

DataPaths DataPaths::at(const QString &root, const QString &profile)
{
    DataPaths paths;
    if (root.isEmpty() || (!profile.isEmpty() && !isValidProfileName(profile)))
        return paths;
    paths.m_root = cleanAbsolute(root);
    paths.m_profile = profile;
    return paths;
}

QString DataPaths::databaseFile() const
{
    return isValid() ? m_root + QStringLiteral("/genxrace.db") : QString();
}

QString DataPaths::settingsFile() const
{
    return isValid() ? m_root + QStringLiteral("/settings.ini") : QString();
}

bool DataPaths::isRealRoot() const
{
    return isValid() && m_root.compare(realRoot(), Qt::CaseInsensitive) == 0;
}

QString DataPaths::windowTitle() const
{
    return isProfile() ? QStringLiteral("GenXRace (%1)").arg(m_profile) : QStringLiteral("GenXRace");
}

bool DataPaths::ensureRoot() const
{
    return isValid() && QDir().mkpath(m_root);
}

} // namespace genxrace
