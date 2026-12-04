#pragma once

#include <QByteArray>
#include <QString>

namespace genxrace {

class Database;

// Row counts of a seeded database, printed by genxrace-seed and checked by tst_seed.
struct SeedCounts
{
    int sessions = 0;
    int laps = 0;
    int invalidLaps = 0;
    int samples = 0;
    int cornerResults = 0;
    int calls = 0;
    int goals = 0;
};

// The dev data set (docs/testing.md, "Dev profile and genxrace-seed").
//
// Built from copies of real Assetto Corsa files in tests/fixtures/ac (cars, track names,
// lengths and corners from sections.ini) and written through ProfileStore and SessionStore, so
// the blobs, cascades and personal best views are the real ones. The laps are generated, not
// recorded: speed, brake and throttle are shaped by the corner positions. Every run writes the
// same rows, so tests can rely on them.
class SeedData
{
public:
    // The fixtures built into genxrace-seed (Qt resources).
    static QString defaultFixturesDir();

    // Writes the data set into an open database that has no sessions yet.
    static bool write(Database &db, QString *error, const QString &fixturesDir = defaultFixturesDir());

    static SeedCounts counts(const Database &db);

    // SHA-256 over every row of every table, in key order. Equal checksums mean equal data.
    static QByteArray checksum(const Database &db);
};

} // namespace genxrace
