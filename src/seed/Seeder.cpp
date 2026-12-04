#include "seed/Seeder.h"

#include "app/DataPaths.h"
#include "seed/SeedData.h"
#include "store/Database.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

namespace genxrace {

Seeder::Result Seeder::run(const DataPaths &paths, QString *message)
{
    QString scratch;
    if (!message)
        message = &scratch;

    if (!paths.isValid() || !paths.isProfile()) {
        *message = QStringLiteral("genxrace-seed only writes to a profile, try --profile dev");
        return Refused;
    }
    // A profile can never resolve to the real folder; this guards against a future change that
    // breaks that.
    if (paths.isRealRoot()) {
        *message = QStringLiteral("Refused: %1 is the real GenXRace data folder").arg(QDir::toNativeSeparators(paths.root()));
        return Refused;
    }
    if (!paths.ensureRoot()) {
        *message = QStringLiteral("Cannot create %1").arg(QDir::toNativeSeparators(paths.root()));
        return Failed;
    }

    // SQLite keeps the file open without delete sharing, so on Windows a database that GenXRace
    // has open cannot be deleted. Delete it first: if that fails, nothing has changed yet.
    const QString db = paths.databaseFile();
    if (QFileInfo::exists(db) && !QFile::remove(db)) {
        *message = QStringLiteral("Close GenXRace on this profile first (%1 is in use)").arg(QDir::toNativeSeparators(db));
        return InUse;
    }
    QStringList leftovers = {db + QStringLiteral("-wal"), db + QStringLiteral("-shm")};
    const QDir dir(paths.root());
    for (const QString &f : dir.entryList({QStringLiteral("genxrace.db.bak-v*")}, QDir::Files))
        leftovers << dir.filePath(f);
    for (const QString &f : leftovers) {
        if (QFileInfo::exists(f) && !QFile::remove(f)) {
            *message = QStringLiteral("Close GenXRace on this profile first (%1 is in use)").arg(QDir::toNativeSeparators(f));
            return InUse;
        }
    }

    Database database;
    if (!database.open(db)) {
        *message = QStringLiteral("Cannot create %1: %2").arg(QDir::toNativeSeparators(db), database.lastError());
        return Failed;
    }
    QString error;
    if (!SeedData::write(database, &error)) {
        *message = QStringLiteral("Seeding failed: %1").arg(error);
        return Failed;
    }

    const SeedCounts c = SeedData::counts(database);
    *message = QStringLiteral("Seeded profile \"%1\" at %2\n"
                              "  %3 sessions, %4 laps (%5 invalid), %6 with samples, %7 corner results, %8 calls, %9 goals")
                   .arg(paths.profile(), QDir::toNativeSeparators(db))
                   .arg(c.sessions)
                   .arg(c.laps)
                   .arg(c.invalidLaps)
                   .arg(c.samples)
                   .arg(c.cornerResults)
                   .arg(c.calls)
                   .arg(c.goals);
    return Seeded;
}

} // namespace genxrace
