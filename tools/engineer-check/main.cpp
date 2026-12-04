// engineer-check: a hand check of the real Claude Code connection, never part of ctest (tests make
// no calls to Claude). Starts EngineerBridge exactly as GenXRace does, sends a session context and
// one lap summary, prints the debrief and how long it took, then stops Claude Code.
//
//   build\engineer-check.exe

#include "engineer/EngineerBridge.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTimer>

#include <cstdio>

using genxrace::EngineerBridge;

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QTemporaryDir work;
    const QString rules = work.filePath(QStringLiteral("coaching-rules.md"));
    {
        QFile src(QStringLiteral(":/genxrace/engineer/coaching-rules.md"));
        QFile dst(rules);
        if (!src.open(QIODevice::ReadOnly) || !dst.open(QIODevice::WriteOnly))
            return 1;
        dst.write(src.readAll());
    }

    EngineerBridge bridge;
    bridge.setProgram(EngineerBridge::findClaude());
    bridge.setWorkDir(work.path());
    bridge.setRulesFile(rules);
    std::printf("claude: %s\n", qPrintable(bridge.program()));

    const QJsonObject context{
        {QStringLiteral("type"), QStringLiteral("context")},
        {QStringLiteral("car"), QJsonObject{{QStringLiteral("id"), QStringLiteral("ks_ferrari_488_gt3")},
                                            {QStringLiteral("name"), QStringLiteral("Ferrari 488 GT3")},
                                            {QStringLiteral("class"), QStringLiteral("GT3")},
                                            {QStringLiteral("abs"), true},
                                            {QStringLiteral("tc"), true}}},
        {QStringLiteral("track"), QJsonObject{{QStringLiteral("id"), QStringLiteral("spa")},
                                              {QStringLiteral("name"), QStringLiteral("Spa")},
                                              {QStringLiteral("length_m"), 7004}}},
        {QStringLiteral("history"), QJsonObject{{QStringLiteral("goals"), QJsonArray{QJsonObject{
                                                    {QStringLiteral("focus"), QStringLiteral("braking")},
                                                    {QStringLiteral("title"), QStringLiteral("Trail braking into slow corners")},
                                                    {QStringLiteral("corner"), QStringLiteral("La Source")}}}}}},
    };
    bridge.setContext(context);
    const QJsonObject lap{
        {QStringLiteral("type"), QStringLiteral("lap")},
        {QStringLiteral("lap"), 4},
        {QStringLiteral("time_ms"), 139877},
        {QStringLiteral("best_ms"), 139412},
        {QStringLiteral("corners"), QJsonArray{QJsonObject{{QStringLiteral("name"), QStringLiteral("La Source")},
                                                           {QStringLiteral("lost_s"), 0.21},
                                                           {QStringLiteral("cause"), QStringLiteral("release")},
                                                           {QStringLiteral("detail"), QStringLiteral("Brake released 0.4 s sooner, 6 km/h slower at the apex")}}}},
        {QStringLiteral("ask"), QStringLiteral("Short spoken debrief, 2 sentences max, one priority for next lap.")},
    };

    QElapsedTimer timer;
    int code = 2;
    QObject::connect(&bridge, &EngineerBridge::stateChanged, &app, [&] {
        std::printf("state: %s %s\n", qPrintable(EngineerBridge::stateKey(bridge.state())), qPrintable(bridge.detail()));
        if (bridge.state() == EngineerBridge::State::NeedsLogin || bridge.state() == EngineerBridge::State::Missing)
            app.exit(3);
    });
    QObject::connect(&bridge, &EngineerBridge::reply, &app, [&](const QString &kind, const QString &text, const QVariantMap &) {
        std::printf("%s after %lld ms:\n%s\n", qPrintable(kind), timer.elapsed(), qPrintable(text));
        code = 0;
        app.quit();
    });
    QObject::connect(&bridge, &EngineerBridge::failed, &app, [&](const QString &, const QString &error, const QVariantMap &) {
        std::printf("failed: %s\n", qPrintable(error));
        app.exit(4);
    });
    QTimer::singleShot(150000, &app, [&] {
        std::printf("no answer in 150 s\n");
        app.exit(5);
    });

    timer.start();
    bridge.setEnabled(true);
    bridge.send(QStringLiteral("debrief"), QString::fromUtf8(QJsonDocument(lap).toJson(QJsonDocument::Compact)));
    const int result = app.exec();
    bridge.setEnabled(false);
    return result == 0 ? code : result;
}
