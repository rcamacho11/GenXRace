// genxrace-seed: resets a GenXRace profile to the dev data set.
//
//   genxrace-seed --profile dev
//
// Run by the software engineer (scripts\seed-dev.ps1 does it and starts GenXRace on the
// profile). Never shipped in a release install. See docs/testing.md.

#include "app/DataPaths.h"
#include "seed/Seeder.h"

#include <QCommandLineParser>
#include <QCoreApplication>

#include <cstdio>

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("genxrace-seed"));
    QCoreApplication::setApplicationVersion(QStringLiteral(GENXRACE_VERSION));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("Resets a GenXRace profile to the dev data set. The real data folder is never touched."));
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption profileOption(QStringLiteral("profile"),
                                           QStringLiteral("The profile to reset, for example dev."),
                                           QStringLiteral("name"));
    parser.addOption(profileOption);
    parser.process(app);

    const QString profile = parser.value(profileOption);
    if (!profile.isEmpty() && !genxrace::DataPaths::isValidProfileName(profile)) {
        std::fprintf(stderr, "%s\n", qPrintable(genxrace::DataPaths::profileNameRule()));
        return genxrace::Seeder::Refused;
    }

    QString message;
    const genxrace::Seeder::Result result =
        genxrace::Seeder::run(genxrace::DataPaths::forProfile(profile), &message);
    std::fprintf(result == genxrace::Seeder::Seeded ? stdout : stderr, "%s\n", qPrintable(message));
    return result;
}
