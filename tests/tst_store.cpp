// The database tests from docs/database.md, each on a fresh file in a QTemporaryDir, never on
// the real genxrace.db.

#include "store/Database.h"
#include "store/LapSamples.h"
#include "store/ProfileStore.h"
#include "store/SessionStore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSqlError>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QtTest>

#include <limits>

using namespace genxrace;

namespace {

QVariant scalar(const Database &db, const QString &sql)
{
    QSqlQuery q(db.connection());
    if (!q.exec(sql) || !q.next()) {
        qWarning("%s: %s", qPrintable(sql), qPrintable(q.lastError().text()));
        return {};
    }
    return q.value(0);
}

bool run(const Database &db, const QString &sql)
{
    QSqlQuery q(db.connection());
    if (!q.exec(sql)) {
        qWarning("%s: %s", qPrintable(sql), qPrintable(q.lastError().text()));
        return false;
    }
    return true;
}

// One car on one layout, so sessions and laps have something to point at.
bool insertCombo(const Database &db)
{
    return run(db, "INSERT INTO cars (car_id, name, car_class, first_seen_at) "
                   "VALUES ('ks_ferrari_488_gt3', 'Ferrari 488 GT3', 'GT3', 0)")
        && run(db, "INSERT INTO track_layouts (id, track_id, layout, name, length_m) "
                   "VALUES (1, 'spa', '', 'Spa', 7004)")
        && run(db, "INSERT INTO corners (id, track_layout_id, corner_no, name, start_pos, end_pos, source) "
                   "VALUES (1, 1, 0, 'La Source', 0.038, 0.068, 'sections_ini')");
}

bool insertSession(const Database &db, int id)
{
    return run(db, QStringLiteral("INSERT INTO sessions (id, car_id, track_layout_id, session_type, started_at) "
                                  "VALUES (%1, 'ks_ferrari_488_gt3', 1, 'practice', %1)").arg(id));
}

bool insertLap(const Database &db, int id, int session, int lapNo, int timeMs, bool valid, qint64 at)
{
    return run(db, QStringLiteral("INSERT INTO laps (id, session_id, lap_no, time_ms, valid, invalid_reason, completed_at) "
                                  "VALUES (%1, %2, %3, %4, %5, %6, %7)")
                       .arg(id).arg(session).arg(lapNo).arg(timeMs).arg(valid ? 1 : 0)
                       .arg(valid ? QStringLiteral("NULL") : QStringLiteral("'tyres_out'"))
                       .arg(at));
}

bool insertSectors(const Database &db, int lap, std::initializer_list<int> times)
{
    int n = 0;
    for (int t : times) {
        if (!run(db, QStringLiteral("INSERT INTO lap_sectors (lap_id, sector_no, time_ms) VALUES (%1, %2, %3)")
                         .arg(lap).arg(n++).arg(t)))
            return false;
    }
    return true;
}

SessionStart spaStart(qint64 at)
{
    SessionStart s;
    s.car = {QStringLiteral("ks_ferrari_488_gt3"), QStringLiteral("Ferrari 488 GT3"), QStringLiteral("Ferrari"),
             QStringLiteral("GT3")};
    s.layout = {QStringLiteral("spa"), QString(), QStringLiteral("Spa"), 7004, QStringLiteral("Belgium")};
    s.corners = {{0, QStringLiteral("La Source"), 0.038, 0.068}, {1, QStringLiteral("Eau Rouge"), 0.137, 0.154}};
    s.startedAt = at;
    return s;
}

LapRecord fullLap(int lapNo, int timeMs, qint64 at)
{
    LapRecord lap;
    lap.lapNo = lapNo;
    lap.timeMs = timeMs;
    lap.completedAt = at;
    lap.fuelUsedL = 3.1;
    lap.sectorsMs = {timeMs / 3, timeMs / 3, timeMs - 2 * (timeMs / 3)};
    for (const char *w : {"FL", "FR", "RL", "RR"})
        lap.tyres.append({QString::fromLatin1(w), 85, 96, 84, 86, 88, 27.6, 0.98});
    lap.samples = LapSamples(8);
    for (int i = 0; i < 8; ++i)
        lap.samples.set(LapSamples::Speed, i, 100.0f + float(i));
    CornerResult c;
    c.cornerNo = 0;
    c.timeLostMs = 180;
    c.timeMs = 5210;
    c.brakePointM = 120;
    c.cause = QStringLiteral("brake_point");
    lap.corners = {c};
    Call call;
    call.cornerNo = 0;
    call.at = at;
    call.source = QStringLiteral("coach");
    call.kind = QStringLiteral("call");
    call.text = QStringLiteral("La Source, brake later");
    call.spoken = true;
    lap.calls = {call};
    return lap;
}

void writeFile(const QString &path, const QByteArray &text)
{
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(text);
}

} // namespace

class TestStore : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_tmp;
    int m_n = 0;

    QString freshFile() { return m_tmp.filePath(QStringLiteral("db%1/genxrace.db").arg(++m_n)); }

    // A migrations folder holding 0001_init.sql plus the extra files given.
    QString migrationsWith(const QList<QPair<QString, QByteArray>> &extra)
    {
        const QString dir = m_tmp.filePath(QStringLiteral("migrations%1").arg(++m_n));
        QDir().mkpath(dir);
        QFile::copy(Database::defaultMigrationsDir() + QStringLiteral("/0001_init.sql"),
                    dir + QStringLiteral("/0001_init.sql"));
        for (const auto &e : extra)
            writeFile(dir + QLatin1Char('/') + e.first, e.second);
        return dir;
    }

private slots:
    void initTestCase() { QVERIFY(m_tmp.isValid()); }

    void splitKeepsQuotesAndTriggers()
    {
        const QStringList s = Database::splitStatements(
            "-- a comment; with a semicolon\n"
            "CREATE TABLE t (a TEXT DEFAULT 'x;y');\n"
            "CREATE TRIGGER tr AFTER INSERT ON t BEGIN UPDATE t SET a = 'z'; END;\n"
            "INSERT INTO t VALUES ('it''s');");
        QCOMPARE(s.size(), 3);
        QVERIFY(s.at(0).contains(QStringLiteral("'x;y'")));
        QVERIFY(s.at(1).endsWith(QStringLiteral("END")));
        QVERIFY(s.at(2).contains(QStringLiteral("'it''s'")));
    }

    void emptyFileMigratesToLatest()
    {
        Database db;
        QVERIFY2(db.open(freshFile()), qPrintable(db.lastError()));
        QCOMPARE(db.schemaVersion(), 2);
        QCOMPARE(Database::latestVersion(), 2);
        QCOMPARE(scalar(db, "SELECT count(*) FROM pragma_table_info('corner_results') WHERE name = 'time_ms'").toInt(), 1);
        QVERIFY(!db.isReadOnly());

        QCOMPARE(scalar(db, "PRAGMA foreign_keys").toInt(), 1);
        QCOMPARE(scalar(db, "PRAGMA journal_mode").toString(), QStringLiteral("wal"));
        QCOMPARE(scalar(db, "PRAGMA auto_vacuum").toInt(), 2); // incremental

        for (const char *table : {"cars", "track_layouts", "corners", "sessions", "laps", "lap_sectors",
                                  "lap_tyres", "lap_samples", "corner_results", "calls",
                                  "driver_profile", "goals"}) {
            QCOMPARE(scalar(db, QStringLiteral("SELECT count(*) FROM sqlite_schema WHERE type = 'table' AND name = '%1'")
                                    .arg(QLatin1String(table))).toInt(), 1);
        }
        for (const char *view : {"v_personal_best", "v_best_sectors", "v_theoretical_best"}) {
            QCOMPARE(scalar(db, QStringLiteral("SELECT count(*) FROM sqlite_schema WHERE type = 'view' AND name = '%1'")
                                    .arg(QLatin1String(view))).toInt(), 1);
        }
        QCOMPARE(scalar(db, "SELECT count(*) FROM driver_profile").toInt(), 1);
    }

    void reopeningDoesNotMigrateAgain()
    {
        const QString file = freshFile();
        {
            Database db;
            QVERIFY(db.open(file));
        }
        Database db;
        QVERIFY2(db.open(file), qPrintable(db.lastError()));
        QCOMPARE(db.schemaVersion(), 2);
        QCOMPARE(scalar(db, "SELECT count(*) FROM driver_profile").toInt(), 1);
        QVERIFY(!QFileInfo::exists(file + QStringLiteral(".bak-v1")));
    }

    void deletingSessionRemovesEverythingUnderIt()
    {
        Database db;
        QVERIFY(db.open(freshFile()));
        QVERIFY(insertCombo(db));
        QVERIFY(insertSession(db, 1));
        QVERIFY(insertLap(db, 1, 1, 1, 140000, true, 10));
        QVERIFY(insertSectors(db, 1, {40000, 60000, 40000}));
        QVERIFY(run(db, "INSERT INTO lap_tyres (lap_id, wheel, core_avg_c, core_max_c, psi_avg) VALUES (1, 'FL', 85, 95, 27.5)"));
        QVERIFY(run(db, "INSERT INTO lap_samples (lap_id, format, step_m, sample_count, data) VALUES (1, 1, 5, 0, x'00')"));
        QVERIFY(run(db, "INSERT INTO corner_results (lap_id, corner_id, time_lost_ms) VALUES (1, 1, 120)"));
        QVERIFY(run(db, "INSERT INTO calls (session_id, lap_id, corner_id, at, source, kind, text) "
                        "VALUES (1, 1, 1, 11, 'coach', 'call', 'La Source, brake later')"));

        QVERIFY(run(db, "DELETE FROM sessions WHERE id = 1"));
        for (const char *table : {"laps", "lap_sectors", "lap_tyres", "lap_samples", "corner_results", "calls"})
            QCOMPARE(scalar(db, QStringLiteral("SELECT count(*) FROM %1").arg(QLatin1String(table))).toInt(), 0);
        // The catalog stays, so history keeps its names.
        QCOMPARE(scalar(db, "SELECT count(*) FROM corners").toInt(), 1);
    }

    void foreignKeysAreEnforced()
    {
        Database db;
        QVERIFY(db.open(freshFile()));
        QSqlQuery q(db.connection());
        QVERIFY(!q.exec("INSERT INTO laps (session_id, lap_no, time_ms, valid, completed_at) VALUES (99, 1, 1, 1, 0)"));
    }

    void personalBestIgnoresFasterInvalidAndTiesGoEarlier()
    {
        Database db;
        QVERIFY(db.open(freshFile()));
        QVERIFY(insertCombo(db));
        QVERIFY(insertSession(db, 1));
        QVERIFY(insertLap(db, 1, 1, 1, 141000, true, 100));
        QVERIFY(insertLap(db, 2, 1, 2, 139500, true, 200));  // the best, earlier
        QVERIFY(insertLap(db, 3, 1, 3, 139500, true, 300));  // tied, later
        QVERIFY(insertLap(db, 4, 1, 4, 135000, false, 400)); // faster but invalid

        QCOMPARE(scalar(db, "SELECT lap_id FROM v_personal_best").toInt(), 2);
        QCOMPARE(scalar(db, "SELECT time_ms FROM v_personal_best").toInt(), 139500);
        QCOMPARE(scalar(db, "SELECT count(*) FROM v_personal_best").toInt(), 1);
    }

    void theoreticalBestSumsBestSectorsAcrossLaps()
    {
        Database db;
        QVERIFY(db.open(freshFile()));
        QVERIFY(insertCombo(db));
        QVERIFY(insertSession(db, 1));
        QVERIFY(insertLap(db, 1, 1, 1, 140000, true, 100));
        QVERIFY(insertSectors(db, 1, {40000, 61000, 39000}));
        QVERIFY(insertLap(db, 2, 1, 2, 140500, true, 200));
        QVERIFY(insertSectors(db, 2, {39500, 60000, 41000}));
        QVERIFY(insertLap(db, 3, 1, 3, 130000, false, 300)); // invalid sectors never count
        QVERIFY(insertSectors(db, 3, {30000, 50000, 30000}));

        QCOMPARE(scalar(db, "SELECT time_ms FROM v_theoretical_best").toInt(), 39500 + 60000 + 39000);
        QCOMPARE(scalar(db, "SELECT sectors FROM v_theoretical_best").toInt(), 3);
    }

    void secondProfileRowIsRefused()
    {
        Database db;
        QVERIFY(db.open(freshFile()));
        QSqlQuery q(db.connection());
        QVERIFY(!q.exec("INSERT INTO driver_profile (id, updated_at) VALUES (2, 0)"));
        QVERIFY(!q.exec("INSERT INTO driver_profile (id, updated_at) VALUES (1, 0)"));
        QCOMPARE(scalar(db, "SELECT count(*) FROM driver_profile").toInt(), 1);
    }

    void newerFileOpensReadOnly()
    {
        const QString file = freshFile();
        {
            Database db;
            QVERIFY(db.open(file));
            QVERIFY(run(db, "PRAGMA user_version = 99"));
        }
        Database db;
        QVERIFY2(db.open(file), qPrintable(db.lastError()));
        QVERIFY(db.isReadOnly());
        QCOMPARE(db.schemaVersion(), 99);
        QCOMPARE(scalar(db, "SELECT count(*) FROM driver_profile").toInt(), 1);
        QSqlQuery q(db.connection());
        QVERIFY(!q.exec("UPDATE driver_profile SET display_name = 'x'"));
    }

    void migratingAnExistingFileKeepsTheLastTwoBackups()
    {
        const QString file = freshFile();
        const QString v1 = migrationsWith({});
        {
            Database db;
            QVERIFY(db.open(file, v1));
            QVERIFY(run(db, "UPDATE driver_profile SET display_name = 'Before'"));
        }
        QVERIFY(!QFileInfo::exists(file + ".bak-v0")); // a new file has nothing to back up

        QList<QPair<QString, QByteArray>> extra;
        for (int v = 2; v <= 4; ++v) {
            extra.append({QStringLiteral("%1_add_t%2.sql").arg(v, 4, 10, QLatin1Char('0')).arg(v),
                          QStringLiteral("CREATE TABLE t%1 (a INTEGER) STRICT;").arg(v).toUtf8()});
            Database db;
            QVERIFY2(db.open(file, migrationsWith(extra)), qPrintable(db.lastError()));
            QCOMPARE(db.schemaVersion(), v);
            QVERIFY2(QFileInfo::exists(file + QStringLiteral(".bak-v%1").arg(v - 1)), qPrintable(QString::number(v)));
        }
        // Backups of versions 2 and 3 are kept, version 1 is gone.
        QVERIFY(!QFileInfo::exists(file + ".bak-v1"));
        QVERIFY(QFileInfo::exists(file + ".bak-v2"));
        QVERIFY(QFileInfo::exists(file + ".bak-v3"));

        // A backup is a whole, readable database.
        Database backup;
        QVERIFY2(backup.open(file + ".bak-v3", v1), qPrintable(backup.lastError()));
        QCOMPARE(scalar(backup, "SELECT display_name FROM driver_profile").toString(), QStringLiteral("Before"));
    }

    // Laps saved before corner times existed keep their results and read back with no time.
    void versionOneLapsKeepTheirCornerResults()
    {
        const QString file = freshFile();
        {
            Database db;
            QVERIFY(db.open(file, migrationsWith({})));
            QCOMPARE(db.schemaVersion(), 1);
            QVERIFY(insertCombo(db));
            QVERIFY(insertSession(db, 1));
            QVERIFY(insertLap(db, 1, 1, 1, 140000, true, 10));
            QVERIFY(run(db, "INSERT INTO corner_results (lap_id, corner_id, time_lost_ms, cause) VALUES (1, 1, 120, 'brake_point')"));
        }
        Database db;
        QVERIFY2(db.open(file), qPrintable(db.lastError()));
        QCOMPARE(db.schemaVersion(), 2);
        QVERIFY(QFileInfo::exists(file + ".bak-v1"));
        SessionStore store(db);
        const QList<CornerResultRow> rows = store.cornerResults(1);
        QCOMPARE(rows.size(), 1);
        QCOMPARE(rows.first().result.timeLostMs, 120);
        QVERIFY(!rows.first().result.timeMs);
        QVERIFY(store.cornerTimes(1).isEmpty());
    }

    void failedMigrationLeavesTheFileAsItWas()
    {
        const QString file = freshFile();
        {
            Database db;
            QVERIFY(db.open(file, migrationsWith({})));
        }
        Database db;
        QVERIFY(!db.open(file, migrationsWith({{"0002_broken.sql", "CREATE TABLE ok (a INTEGER);\nNOT SQL AT ALL;"}})));
        QVERIFY(db.lastError().contains(QStringLiteral("Migration 2 failed")));
        db.close();

        Database again;
        QVERIFY(again.open(file, migrationsWith({})));
        QCOMPARE(again.schemaVersion(), 1);
        QCOMPARE(scalar(again, "SELECT count(*) FROM sqlite_schema WHERE name = 'ok'").toInt(), 0);
    }

    void samplesRoundTripBitForBit()
    {
        LapSamples s(1401);
        for (int ch = 0; ch < LapSamples::kChannels; ++ch) {
            for (int i = 0; i < s.sampleCount(); ++i)
                s.set(ch, i, float(ch * 1000 + i) / 7.0f);
        }
        s.set(LapSamples::Steering, 3, -0.0f);
        s.set(LapSamples::Gear, 4, -1.0f);
        s.set(LapSamples::SlipFL, 5, std::numeric_limits<float>::quiet_NaN());

        const QByteArray blob = s.encode();
        QVERIFY(blob.size() < LapSamples::kChannels * 1401 * 4); // compressed
        const auto back = LapSamples::decode(1, LapSamples::kStepM, 1401, blob);
        QVERIFY(back);
        QVERIFY(*back == s);

        QVERIFY(!LapSamples::decode(2, 5, 1401, blob));   // unknown format
        QVERIFY(!LapSamples::decode(1, 5, 1400, blob));   // wrong count
        QTest::ignoreMessage(QtWarningMsg, "qUncompress: Input data is corrupted");
        QVERIFY(!LapSamples::decode(1, 5, 1401, "junk")); // not a blob
    }

    void lapIsWrittenWholeAndReadBack()
    {
        Database db;
        QVERIFY(db.open(freshFile()));
        SessionStore store(db);
        const auto session = store.startSession(spaStart(1000));
        QVERIFY2(session, qPrintable(store.lastError()));
        const auto lapId = store.addLap(*session, fullLap(1, 140100, 2000));
        QVERIFY2(lapId, qPrintable(store.lastError()));

        QCOMPARE(scalar(db, "SELECT count(*) FROM lap_sectors").toInt(), 3);
        QCOMPARE(scalar(db, "SELECT count(*) FROM lap_tyres").toInt(), 4);
        QCOMPARE(scalar(db, "SELECT count(*) FROM corner_results").toInt(), 1);
        QCOMPARE(scalar(db, "SELECT count(*) FROM calls WHERE lap_id IS NOT NULL").toInt(), 1);
        QCOMPARE(scalar(db, "SELECT name FROM corners c JOIN corner_results r ON r.corner_id = c.id").toString(),
                 QStringLiteral("La Source"));
        const QList<CornerResultRow> results = store.cornerResults(*lapId);
        QCOMPARE(results.size(), 1);
        QCOMPARE(results.first().result.timeMs, std::optional<int>(5210));
        const QList<CornerTimeRow> times = store.cornerTimes(*session);
        QCOMPARE(times.size(), 1);
        QCOMPARE(times.first().lapId, *lapId);
        QCOMPARE(times.first().cornerNo, 0);
        QCOMPARE(times.first().timeMs, 5210);

        const auto samples = store.samples(*lapId);
        QVERIFY(samples);
        QVERIFY(*samples == fullLap(1, 140100, 2000).samples);

        const QList<LapRow> laps = store.laps(*session);
        QCOMPARE(laps.size(), 1);
        QCOMPARE(laps.first().sectorsMs, (QList<int>{46700, 46700, 46700}));

        QVERIFY(store.endSession(*session, 3000, 4));
        const auto summary = store.session(*session);
        QVERIFY(summary);
        QCOMPARE(summary->trackName, QStringLiteral("Spa"));
        QCOMPARE(summary->laps, 1);
        QCOMPARE(summary->bestMs, std::optional<int>(140100));
        QCOMPARE(summary->endedAt, std::optional<qint64>(3000));
        QVERIFY(summary->holdsPersonalBest);
        QVERIFY(store.databaseSizeBytes() > 0);
    }

    void failedLapWriteLeavesNothingBehind()
    {
        Database db;
        QVERIFY(db.open(freshFile()));
        SessionStore store(db);
        const auto session = store.startSession(spaStart(1000));
        QVERIFY(session);

        LapRecord lap = fullLap(1, 140000, 2000);
        lap.corners.first().cornerNo = 42; // no such corner; fails after the lap row is written
        QVERIFY(!store.addLap(*session, lap));
        QVERIFY(store.lastError().contains(QStringLiteral("No corner 42")));
        for (const char *table : {"laps", "lap_sectors", "lap_tyres", "lap_samples", "corner_results", "calls"})
            QCOMPARE(scalar(db, QStringLiteral("SELECT count(*) FROM %1").arg(QLatin1String(table))).toInt(), 0);

        QVERIFY(store.addLap(*session, fullLap(1, 140000, 2000)));
        QVERIFY(!store.addLap(*session, fullLap(1, 139000, 2100))); // lap numbers are unique per session
        QCOMPARE(scalar(db, "SELECT count(*) FROM laps").toInt(), 1);
    }

    void catalogIsWrittenOnce()
    {
        Database db;
        QVERIFY(db.open(freshFile()));
        SessionStore store(db);
        QVERIFY(store.startSession(spaStart(1000)));
        SessionStart renamed = spaStart(2000);
        renamed.car.name = QStringLiteral("Renamed by a mod");
        QVERIFY(store.startSession(renamed));
        QCOMPARE(scalar(db, "SELECT count(*) FROM cars").toInt(), 1);
        QCOMPARE(scalar(db, "SELECT name FROM cars").toString(), QStringLiteral("Ferrari 488 GT3"));
        QCOMPARE(scalar(db, "SELECT count(*) FROM track_layouts").toInt(), 1);
        QCOMPARE(scalar(db, "SELECT count(*) FROM corners").toInt(), 2);
    }

    void sessionListIsNewestFirstAndMarksThePersonalBest()
    {
        Database db;
        QVERIFY(db.open(freshFile()));
        SessionStore store(db);
        const auto older = store.startSession(spaStart(1000));
        const auto newer = store.startSession(spaStart(5000));
        QVERIFY(older && newer);
        QVERIFY(store.addLap(*older, fullLap(1, 139000, 1100)));
        QVERIFY(store.addLap(*newer, fullLap(1, 141000, 5100)));
        LapRecord invalid = fullLap(2, 130000, 5200);
        invalid.valid = false;
        invalid.invalidReason = QStringLiteral("tyres_out");
        QVERIFY(store.addLap(*newer, invalid));

        const QList<SessionSummary> list = store.sessions();
        QCOMPARE(list.size(), 2);
        QCOMPARE(list.at(0).id, *newer);
        QVERIFY(!list.at(0).holdsPersonalBest);
        QCOMPARE(list.at(0).validLaps, 1);
        QCOMPARE(list.at(0).laps, 2);
        QVERIFY(list.at(1).holdsPersonalBest);

        const auto layout = store.layoutId(QStringLiteral("spa"), QString());
        QVERIFY(layout);
        QCOMPARE(store.sessions(*layout).size(), 2);
        QCOMPARE(store.sessions(*layout + 100).size(), 0);
        QCOMPARE(store.personalBest(QStringLiteral("ks_ferrari_488_gt3"), *layout)->timeMs, 139000);
        QCOMPARE(store.theoreticalBest(QStringLiteral("ks_ferrari_488_gt3"), *layout), std::optional<int>(139000));
    }

    void profileAndGoals()
    {
        Database db;
        QVERIFY(db.open(freshFile()));
        ProfileStore profiles(db);
        QVERIFY(profiles.setProfile(QStringLiteral("Sam"), QStringLiteral("club"), QStringLiteral("new to GT3"), 50));
        QCOMPARE(profiles.profile()->displayName, QStringLiteral("Sam"));
        QCOMPARE(profiles.profile()->updatedAt, 50);
        // Not one of the four experience levels.
        QVERIFY(!profiles.setProfile(QStringLiteral("Sam"), QStringLiteral("legend"), QString(), 60));

        Goal g;
        g.focus = QStringLiteral("braking");
        g.title = QStringLiteral("Trail braking into slow corners");
        g.createdAt = 100;
        const auto id = profiles.addGoal(g);
        QVERIFY2(id, qPrintable(profiles.lastError()));
        g.title = QStringLiteral("Consistent sectors");
        g.focus = QStringLiteral("consistency");
        g.status = QStringLiteral("dropped");
        QVERIFY(profiles.addGoal(g));

        QCOMPARE(profiles.goals().size(), 2);
        QCOMPARE(profiles.goals(true).size(), 1);
        QVERIFY(!profiles.goals().at(0).closedAt);
        QVERIFY(profiles.goals().at(1).closedAt);

        QVERIFY(profiles.setGoalStatus(*id, QStringLiteral("done"), 200));
        QCOMPARE(profiles.goals(true).size(), 0);
        QCOMPARE(profiles.goals().at(0).closedAt, std::optional<qint64>(200));
        QVERIFY(profiles.setGoalStatus(*id, QStringLiteral("active"), 300));
        QVERIFY(!profiles.goals().at(0).closedAt);
        QVERIFY(!profiles.setGoalStatus(999, QStringLiteral("done"), 300));
    }
};

QTEST_GUILESS_MAIN(TestStore)
#include "tst_store.moc"
