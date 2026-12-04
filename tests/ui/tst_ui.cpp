// Qt Quick Test runner for the GenXRace UI suite. Runs every tests/ui/tst_*.qml file against
// the real Main.qml, with the same fonts, style and colour scheme the app starts with, on the
// dev data set seeded into a temporary profile. The real %LOCALAPPDATA%\GenXRace\genxrace.db
// must be unchanged at the end, or the run fails.

#include "app/AppController.h"
#include "app/DataPaths.h"
#include "app/Fonts.h"
#include "seed/SeedData.h"
#include "seed/Seeder.h"
#include "store/Database.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickStyle>
#include <QStyleHints>
#include <QTemporaryDir>
#include <QVariantMap>
#include <QtQml/qqmlextensionplugin.h>
#include <QtQuickTest>

#include <memory>

Q_IMPORT_QML_PLUGIN(GenXRacePlugin)

namespace {

QString realDatabaseState()
{
    const QFileInfo info(genxrace::DataPaths::forProfile(QString()).databaseFile());
    if (!info.exists())
        return QStringLiteral("missing");
    return QStringLiteral("%1 bytes, modified %2").arg(info.size()).arg(info.lastModified().toString(Qt::ISODateWithMs));
}

} // namespace

class Setup : public QObject
{
    Q_OBJECT

public slots:
    void applicationAvailable()
    {
        m_realBefore = realDatabaseState();

        QGuiApplication::styleHints()->setColorScheme(Qt::ColorScheme::Light);
        QQuickStyle::setStyle(QStringLiteral("Material"));
        if (!genxrace::registerFonts())
            qFatal("GenXRace fonts did not load");

        // The dev data set in a temporary profile, the same one genxrace-seed writes.
        m_tmp = std::make_unique<QTemporaryDir>();
        if (!m_tmp->isValid())
            qFatal("No temporary folder for the UI test profile");
        m_paths = genxrace::DataPaths::at(m_tmp->filePath(QStringLiteral("ui-test")), QStringLiteral("ui-test"));
        QString message;
        if (genxrace::Seeder::run(m_paths, &message) != genxrace::Seeder::Seeded)
            qFatal("Seeding the UI test profile failed: %s", qPrintable(message));
    }

    void qmlEngineAvailable(QQmlEngine *engine)
    {
        // Screenshots of every screen, overwritten on each run. See docs/testing.md.
        const QString shots = QStringLiteral(GENXRACE_SCREENSHOT_DIR);
        QDir().mkpath(shots);
        engine->rootContext()->setContextProperty(QStringLiteral("shotDir"), shots);

        // The App singleton runs on the seeded profile with the database only: no telemetry,
        // no Claude Code, no audio and no input devices in a test.
        genxrace::AppController::Options options;
        options.paths = m_paths;
        genxrace::AppController::configure(options);

        // What the tests know about their profile. Opened the way the app will open it.
        genxrace::Database db;
        if (!db.open(m_paths.databaseFile()))
            qFatal("Cannot open the UI test profile: %s", qPrintable(db.lastError()));
        const genxrace::SeedCounts counts = genxrace::SeedData::counts(db);
        engine->rootContext()->setContextProperty(
            QStringLiteral("uiProfile"),
            QVariantMap{{QStringLiteral("name"), m_paths.profile()},
                        {QStringLiteral("databaseFile"), m_paths.databaseFile()},
                        {QStringLiteral("sessions"), counts.sessions},
                        {QStringLiteral("laps"), counts.laps}});
    }

    void cleanupTestCase()
    {
        const QString after = realDatabaseState();
        if (after != m_realBefore)
            qFatal("The real genxrace.db changed during the UI tests: was %s, now %s",
                   qPrintable(m_realBefore), qPrintable(after));
    }

private:
    std::unique_ptr<QTemporaryDir> m_tmp;
    genxrace::DataPaths m_paths;
    QString m_realBefore;
};

QUICK_TEST_MAIN_WITH_SETUP(tst_ui, Setup)

#include "tst_ui.moc"
