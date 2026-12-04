#include "app/AppController.h"
#include "app/DataPaths.h"
#include "app/Fonts.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QStyleHints>
#include <QtQml/qqmlextensionplugin.h>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

Q_IMPORT_QML_PLUGIN(GenXRacePlugin)

int main(int argc, char *argv[])
{
#ifdef Q_OS_WIN
    // Assetto Corsa wins any contention for the CPU (docs/performance.md).
    SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
#endif

    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral("GenXRace"));
    QGuiApplication::setApplicationDisplayName(QStringLiteral("GenXRace"));
    QGuiApplication::setOrganizationName(QStringLiteral("GenXRace"));
    QGuiApplication::setApplicationVersion(QStringLiteral(GENXRACE_VERSION));

    // --profile <name> keeps all data in its own folder, so development never touches the
    // driver's real history. See docs/testing.md.
    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("GenXRace, a race engineer for Assetto Corsa"));
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption profileOption(
        QStringLiteral("profile"),
        QStringLiteral("Keep data in %LOCALAPPDATA%\\GenXRace\\profiles\\<name> instead of the real folder."),
        QStringLiteral("name"));
    parser.addOption(profileOption);
    parser.process(app);

    const genxrace::DataPaths dataPaths =
        genxrace::DataPaths::forProfile(parser.value(profileOption));
    if (!dataPaths.isValid()) {
        qCritical("%s", qPrintable(genxrace::DataPaths::profileNameRule()));
        return 2;
    }

    QGuiApplication::setWindowIcon(QIcon(QStringLiteral(":/qt/qml/GenXRace/assets/genxrace.ico")));

    // GenXRace opens in the light theme until the Appearance setting says otherwise.
    QGuiApplication::styleHints()->setColorScheme(Qt::ColorScheme::Light);

    genxrace::registerFonts();
    QQuickStyle::setStyle(QStringLiteral("Material"));

    genxrace::AppController::Options options;
    options.paths = dataPaths;
    options.telemetry = true;
    options.engineer = true;
    options.voice = true;
    options.input = true;
    options.applyTheme = true;
    genxrace::AppController::configure(options);

    QQmlApplicationEngine engine;
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app,
        [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.setInitialProperties({{QStringLiteral("profileName"), dataPaths.profile()}});
    engine.loadFromModule("GenXRace", "Main");

    return app.exec();
}
