// genxrace-seed and the dev data set, always in a QTemporaryDir. The real data folder is only
// ever passed in to check that it is refused before anything is touched.

#include "app/DataPaths.h"
#include "seed/SeedData.h"
#include "seed/Seeder.h"
#include "store/Database.h"
#include "store/LapSamples.h"
#include "store/SessionStore.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QtTest>

#include <cmath>

using namespace genxrace;

namespace {

QVariant scalar(const Database &db, const QString &sql)
{
    QSqlQuery q(db.connection());
    return q.exec(sql) && q.next() ? q.value(0) : QVariant();
}

struct RealFolderState
{
    bool exists;
    qint64 size;
    QDateTime modified;
};

RealFolderState realDatabaseState()
{
    const QFileInfo info(DataPaths::forProfile(QString()).databaseFile());
    return {info.exists(), info.exists() ? info.size() : 0,
            info.exists() ? info.lastModified() : QDateTime()};
}

} // namespace

class TestSeed : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_tmp;

    DataPaths profileIn(const QString &name) { return DataPaths::at(m_tmp.filePath(name), name); }

private slots:
    void initTestCase() { QVERIFY(m_tmp.isValid()); }

    void sameRowsEveryRun()
    {
        QByteArray first;
        SeedCounts firstCounts;
        for (const char *name : {"run-a", "run-b"}) {
            QString message;
            QCOMPARE(Seeder::run(profileIn(QString::fromLatin1(name)), &message), Seeder::Seeded);
            Database db;
            QVERIFY(db.open(profileIn(QString::fromLatin1(name)).databaseFile()));
            const QByteArray sum = SeedData::checksum(db);
            const SeedCounts c = SeedData::counts(db);
            if (first.isEmpty()) {
                first = sum;
                firstCounts = c;
                qInfo("%s", qPrintable(message));
            } else {
                QCOMPARE(sum, first);
                QCOMPARE(c.laps, firstCounts.laps);
                QCOMPARE(c.calls, firstCounts.calls);
            }
        }
    }

    void reseedingResetsTheProfileAndKeepsSettings()
    {
        const DataPaths paths = profileIn(QStringLiteral("reset"));
        QCOMPARE(Seeder::run(paths, nullptr), Seeder::Seeded);
        QByteArray before;
        {
            Database db;
            QVERIFY(db.open(paths.databaseFile()));
            before = SeedData::checksum(db);
            QVERIFY(QSqlQuery(db.connection()).exec(QStringLiteral("DELETE FROM sessions")));
        }
        QFile settings(paths.settingsFile());
        QVERIFY(settings.open(QIODevice::WriteOnly));
        settings.write("[engineer]\nenabled=false\n");
        settings.close();
        QFile stale(paths.databaseFile() + QStringLiteral(".bak-v0"));
        QVERIFY(stale.open(QIODevice::WriteOnly));
        stale.close();

        QCOMPARE(Seeder::run(paths, nullptr), Seeder::Seeded);
        Database db;
        QVERIFY(db.open(paths.databaseFile()));
        QCOMPARE(SeedData::checksum(db), before);
        QVERIFY(QFileInfo::exists(paths.settingsFile()));
        QVERIFY(!QFileInfo::exists(paths.databaseFile() + QStringLiteral(".bak-v0")));
    }

    void theDataSetCoversEveryScreen()
    {
        const DataPaths paths = profileIn(QStringLiteral("cover"));
        QCOMPARE(Seeder::run(paths, nullptr), Seeder::Seeded);
        Database db;
        QVERIFY(db.open(paths.databaseFile()));
        SessionStore store(db);

        const SeedCounts c = SeedData::counts(db);
        QCOMPARE(c.sessions, 9);
        QCOMPARE(c.goals, 5);
        QVERIFY(c.laps >= 60);
        QCOMPARE(c.samples, c.laps - 1); // every lap except the incomplete one
        QVERIFY(c.cornerResults > c.laps * 4);

        // Driver, cars, tracks and corners, from the real files.
        QCOMPARE(scalar(db, "SELECT display_name FROM driver_profile").toString(), QStringLiteral("Dev Driver"));
        QCOMPARE(scalar(db, "SELECT count(*) FROM cars").toInt(), 4);
        QCOMPARE(scalar(db, "SELECT name FROM cars WHERE car_id = 'abarth500'").toString(),
                 QStringLiteral("Abarth 500 EsseEsse"));
        QCOMPARE(scalar(db, "SELECT count(*) FROM track_layouts WHERE track_id = 'ks_brands_hatch'").toInt(), 2);
        QCOMPARE(scalar(db, "SELECT length_m FROM track_layouts WHERE track_id = 'spa'").toDouble(), 7004.0);
        QCOMPARE(scalar(db, "SELECT c.name FROM corners c JOIN track_layouts t ON t.id = c.track_layout_id "
                            "WHERE t.track_id = 'spa' AND c.corner_no = 0").toString(), QStringLiteral("La Source"));
        QCOMPARE(scalar(db, "SELECT count(*) FROM corners WHERE name = 'Hawtorns Bend'").toInt(), 1);
        QCOMPARE(scalar(db, "SELECT count(*) FROM corners WHERE name = 'Turn 12'").toInt(), 1);

        // Sessions of every kind.
        for (const char *type : {"practice", "qualify", "race", "hotlap"})
            QVERIFY2(scalar(db, QStringLiteral("SELECT count(*) FROM sessions WHERE session_type = '%1'").arg(QLatin1String(type))).toInt() > 0, type);
        QCOMPARE(scalar(db, "SELECT count(*) FROM sessions WHERE ended_at IS NULL").toInt(), 1);
        QCOMPARE(scalar(db, "SELECT count(*) FROM sessions WHERE engineer_on = 0").toInt(), 1);
        QCOMPARE(scalar(db, "SELECT count(*) FROM calls c JOIN sessions s ON s.id = c.session_id WHERE s.engineer_on = 0").toInt(), 0);
        QVERIFY(scalar(db, "SELECT count(*) FROM sessions WHERE position_finish IS NOT NULL").toInt() >= 2);
        QVERIFY(scalar(db, "SELECT count(*) FROM sessions WHERE notes <> ''").toInt() >= 1);

        // Invalid laps of every reason, and corner causes and call kinds of every kind.
        for (const char *reason : {"tyres_out", "pit_lane", "incomplete"})
            QVERIFY2(scalar(db, QStringLiteral("SELECT count(*) FROM laps WHERE invalid_reason = '%1'").arg(QLatin1String(reason))).toInt() > 0, reason);
        for (const char *cause : {"brake_point", "release", "min_speed", "throttle", "coast", "lockup", "wheelspin"})
            QVERIFY2(scalar(db, QStringLiteral("SELECT count(*) FROM corner_results WHERE cause = '%1'").arg(QLatin1String(cause))).toInt() > 0, cause);
        for (const char *kind : {"call", "debrief", "answer", "question"})
            QVERIFY2(scalar(db, QStringLiteral("SELECT count(*) FROM calls WHERE kind = '%1'").arg(QLatin1String(kind))).toInt() > 0, kind);
        QVERIFY(scalar(db, "SELECT count(*) FROM calls WHERE spoken = 0").toInt() > 0);
        for (const char *status : {"active", "done", "dropped"})
            QVERIFY2(scalar(db, QStringLiteral("SELECT count(*) FROM goals WHERE status = '%1'").arg(QLatin1String(status))).toInt() > 0, status);

        // Spa in the 488: the personal best is the earlier of two tied laps, and an invalid
        // lap is faster than it.
        const auto spa = store.layoutId(QStringLiteral("spa"), QString());
        QVERIFY(spa);
        const auto pb = store.personalBest(QStringLiteral("ks_ferrari_488_gt3"), *spa);
        QVERIFY(pb);
        QCOMPARE(scalar(db, QStringLiteral("SELECT count(*) FROM laps l JOIN sessions s ON s.id = l.session_id "
                                           "WHERE s.car_id = 'ks_ferrari_488_gt3' AND s.track_layout_id = %1 "
                                           "AND l.valid = 1 AND l.time_ms = %2").arg(*spa).arg(pb->timeMs)).toInt(), 2);
        QCOMPARE(scalar(db, QStringLiteral("SELECT lap_no FROM laps WHERE id = %1").arg(pb->lapId)).toInt(), 2);
        QVERIFY(scalar(db, QStringLiteral("SELECT min(time_ms) FROM laps WHERE valid = 0 AND invalid_reason = 'tyres_out'")).toInt() < pb->timeMs);
        QVERIFY(store.theoreticalBest(QStringLiteral("ks_ferrari_488_gt3"), *spa) <= pb->timeMs);

        // Lap times a club driver would do (generated, so only roughly right). A real club lap
        // of Spa in a GT3 car is about 2:18.
        QString times;
        QSqlQuery q(db.connection());
        q.exec(QStringLiteral("SELECT t.name, c.name, min(l.time_ms) FROM laps l JOIN sessions s ON s.id = l.session_id "
                              "JOIN cars c ON c.car_id = s.car_id JOIN track_layouts t ON t.id = s.track_layout_id "
                              "WHERE l.valid = 1 GROUP BY 1, 2"));
        while (q.next())
            times += QStringLiteral("\n  %1, %2: %3 s").arg(q.value(0).toString(), q.value(1).toString()).arg(q.value(2).toInt() / 1000.0);
        qInfo("Best laps:%s", qPrintable(times));

        const int spaBest = pb->timeMs;
        QVERIFY2(spaBest > 125000 && spaBest < 160000, qPrintable(QString::number(spaBest)));
        const auto samples = store.samples(pb->lapId);
        QVERIFY(samples);
        QCOMPARE(samples->sampleCount(), 1401);
        QVERIFY(std::abs(samples->value(LapSamples::LapTimeMs, 1400) - float(pb->timeMs)) < 5.0f);
    }

    void noProfileIsRefused()
    {
        QString message;
        QCOMPARE(Seeder::run(DataPaths::at(m_tmp.filePath(QStringLiteral("plain"))), nullptr), Seeder::Refused);
        QCOMPARE(Seeder::run(DataPaths(), &message), Seeder::Refused);
        QVERIFY(message.contains(QStringLiteral("--profile dev")));
        QVERIFY(!QFileInfo::exists(m_tmp.filePath(QStringLiteral("plain"))));
    }

    void theRealFolderIsRefusedBeforeAnythingIsTouched()
    {
        const RealFolderState before = realDatabaseState();
        QString message;
        // The real folder, as itself and dressed up as a profile.
        QCOMPARE(Seeder::run(DataPaths::forProfile(QString()), &message), Seeder::Refused);
        QCOMPARE(Seeder::run(DataPaths::at(DataPaths::realRoot(), QStringLiteral("dev")), &message), Seeder::Refused);
        QVERIFY(message.contains(QStringLiteral("real GenXRace data folder")));
        const RealFolderState after = realDatabaseState();
        QCOMPARE(after.exists, before.exists);
        QCOMPARE(after.size, before.size);
        QCOMPARE(after.modified, before.modified);
    }

    void aProfileInUseIsLeftAlone()
    {
        const DataPaths paths = profileIn(QStringLiteral("busy"));
        QCOMPARE(Seeder::run(paths, nullptr), Seeder::Seeded);
        Database open; // GenXRace running on the profile
        QVERIFY(open.open(paths.databaseFile()));
        const QByteArray before = SeedData::checksum(open);

        QString message;
        QCOMPARE(Seeder::run(paths, &message), Seeder::InUse);
        QVERIFY(message.contains(QStringLiteral("Close GenXRace")));
        QCOMPARE(SeedData::checksum(open), before);
    }
};

QTEST_GUILESS_MAIN(TestSeed)
#include "tst_seed.moc"
