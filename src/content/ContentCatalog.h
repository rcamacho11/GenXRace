#pragma once

#include "store/SessionStore.h"

#include <QHash>
#include <QMutex>
#include <QString>
#include <QStringList>

#include <optional>

namespace genxrace {

// Reads cars, tracks and corners from the Assetto Corsa install. Read-only: nothing is ever
// written into the AC folder. Every file is optional; a missing or broken one falls back to the
// folder name, so mods with odd content still load.
class ContentCatalog
{
public:
    struct Counts
    {
        int cars = 0;
        int tracks = 0;   // track folders
        int layouts = 0;  // drivable layouts, a single-layout track counts as one
    };

    // Where AC is installed: the settings value first, then Steam (registry SteamPath and every
    // library in steamapps\libraryfolders.vdf). Empty when none is found.
    static QString findInstall(const QString &configured);
    // The Steam libraries listed in a libraryfolders.vdf.
    static QStringList steamLibraries(const QByteArray &vdf);
    // True when folder looks like an AC install (content\cars and content\tracks exist).
    static bool isInstall(const QString &folder);

    // GenXRace class from ui_car.json tags and class: GT3, GT4, GT2, LMP, F1, Drift, Vintage,
    // Street or Race.
    static QString classFromTags(const QStringList &tags, const QString &acClass);

    explicit ContentCatalog(const QString &installDir = QString());

    void setInstallDir(const QString &dir);
    QString installDir() const { return m_root; }
    bool isValid() const { return isInstall(m_root); }

    Counts counts() const;

    // Car and layout as the database stores them. Missing files fall back to the folder name.
    CarInfo car(const QString &carId) const;
    LayoutInfo layout(const QString &trackId, const QString &layout) const;
    // sections.ini corners, or an empty list when the layout has none.
    QList<CornerInfo> sections(const QString &trackId, const QString &layout) const;
    // The AI line file for a layout, or empty when there is none.
    QString fastLanePath(const QString &trackId, const QString &layout) const;
    // Layout folder names under content\tracks\<track>\ui, empty for a single-layout track.
    QStringList layouts(const QString &trackId) const;
    // Weather preset folder names under content\weather.
    QStringList weatherPresets() const;

private:
    QString trackDir(const QString &trackId) const;

    QString m_root;
    mutable QMutex m_mutex;
    mutable QHash<QString, CarInfo> m_cars;
};

} // namespace genxrace
