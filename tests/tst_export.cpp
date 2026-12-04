// SessionStore delete and history, and SessionExporter, on the dev data set in a temporary folder.

#include "app/DataPaths.h"
#include "seed/SeedData.h"
#include "seed/Seeder.h"
#include "store/Database.h"
#include "store/ProfileStore.h"
#include "store/SessionExporter.h"
#include "store/SessionStore.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QtTest>

using namespace genxrace;

namespace {

int count(Database &db, const QString &table)
{
    QSqlQuery q(db.connection());
    q.exec(QStringLiteral("SELECT count(*) FROM ") + table);
    q.next();
    return q.value(0).toInt();
}

} // namespace

class TestExport : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;
    DataPaths m_paths;

    std::unique_ptr<Database> seeded()
    {
        // A fresh copy of the seeded file for every test.
        const QString file = m_dir.filePath(QStringLiteral("copy-%1.db").arg(++m_copies));
        QFile::copy(m_paths.databaseFile(), file);
        auto db = std::make_unique<Database>();
        if (!db->open(file))
            qFatal("open failed: %s", qPrintable(db->lastError()));
        return db;
    }
    int m_copies = 0;

private slots:
    void initTestCase()
    {
        QVERIFY(m_dir.isValid());
        m_paths = DataPaths::at(m_dir.filePath(QStringLiteral("seed")), QStringLiteral("export-test"));
        QString message;
        QCOMPARE(Seeder::run(m_paths, &message), Seeder::Seeded);
        // Fold the WAL into the file so copies are complete.
        Database db;
        QVERIFY(db.open(m_paths.databaseFile()));
        QSqlQuery q(db.connection());
        QVERIFY(q.exec(QStringLiteral("PRAGMA wal_checkpoint(TRUNCATE)")));
    }

    void deleteSessionRemovesItsLaps()
    {
        auto db = seeded();
        SessionStore store(*db);
        const qint64 id = store.sessions().first().id;
        const int laps = store.laps(id).size();
        QVERIFY(laps > 0);
        const int before = count(*db, QStringLiteral("laps"));
        QVERIFY2(store.deleteSession(id), qPrintable(store.lastError()));
        QCOMPARE(count(*db, QStringLiteral("laps")), before - laps);
        QSqlQuery q(db->connection());
        QVERIFY(q.exec(QStringLiteral("SELECT count(*) FROM lap_samples WHERE lap_id NOT IN (SELECT id FROM laps)")));
        q.next();
        QCOMPARE(q.value(0).toInt(), 0);
        QVERIFY(!store.session(id));
        QVERIFY(!store.deleteSession(id));
    }

    void personalBestFallsBackAfterDelete()
    {
        auto db = seeded();
        SessionStore store(*db);
        // The session holding a personal best: deleting it moves the best to the next lap.
        SessionSummary holder;
        for (const SessionSummary &s : store.sessions()) {
            if (s.holdsPersonalBest && store.sessions(s.trackLayoutId).size() > 1) {
                holder = s;
                break;
            }
        }
        QVERIFY(holder.id > 0);
        const auto before = store.personalBest(holder.carId, holder.trackLayoutId);
        QVERIFY(before);
        QVERIFY(store.deleteSession(holder.id));
        const auto after = store.personalBest(holder.carId, holder.trackLayoutId);
        if (after)
            QVERIFY(after->timeMs >= before->timeMs && after->lapId != before->lapId);
    }

    void deleteAllKeepsDriverAndGoals()
    {
        auto db = seeded();
        SessionStore store(*db);
        ProfileStore profiles(*db);
        const int goals = profiles.goals().size();
        const int sessions = store.sessions().size();
        QCOMPARE(store.deleteAllSessions(), sessions);
        QCOMPARE(store.sessions().size(), 0);
        QCOMPARE(count(*db, QStringLiteral("laps")), 0);
        QCOMPARE(count(*db, QStringLiteral("calls")), 0);
        QCOMPARE(profiles.goals().size(), goals);
        QVERIFY(profiles.profile());
        QVERIFY(count(*db, QStringLiteral("cars")) > 0);
    }

    void exportWritesJsonAndCsv()
    {
        auto db = seeded();
        SessionStore store(*db);
        SessionExporter exporter(store);
        QTemporaryDir out;
        const SessionSummary s = store.sessions().first();
        QString error;
        const QStringList files = exporter.exportSession(s.id, out.path(), true, &error);
        QVERIFY2(!files.isEmpty(), qPrintable(error));
        const int laps = store.laps(s.id).size();
        QCOMPARE(files.size(), 2 + laps);

        QFile json(files.at(0));
        QVERIFY(json.open(QIODevice::ReadOnly));
        const QJsonObject root = QJsonDocument::fromJson(json.readAll()).object();
        QCOMPARE(root.value(QStringLiteral("format")).toString(), QStringLiteral("genxrace-session"));
        QCOMPARE(root.value(QStringLiteral("version")).toInt(), 1);
        QCOMPARE(root.value(QStringLiteral("car")).toObject().value(QStringLiteral("name")).toString(), s.carName);
        QCOMPARE(root.value(QStringLiteral("track")).toObject().value(QStringLiteral("name")).toString(), s.trackName);
        QCOMPARE(root.value(QStringLiteral("laps")).toArray().size(), laps);
        const QJsonObject lap = root.value(QStringLiteral("laps")).toArray().first().toObject();
        QVERIFY(lap.contains(QStringLiteral("sectors_ms")));
        QCOMPARE(lap.value(QStringLiteral("tyres")).toObject().size(), 4);

        QFile csv(files.at(1));
        QVERIFY(csv.open(QIODevice::ReadOnly));
        const QStringList rows = QString::fromUtf8(csv.readAll()).split(QStringLiteral("\r\n"), Qt::SkipEmptyParts);
        QCOMPARE(rows.size(), laps + 1);
        QVERIFY(rows.first().startsWith(QLatin1String("lap,time_ms,valid,invalid_reason,s1_ms")));

        QFile samples(files.at(2));
        QVERIFY(samples.open(QIODevice::ReadOnly));
        const QStringList sampleRows = QString::fromUtf8(samples.readAll()).split(QStringLiteral("\r\n"), Qt::SkipEmptyParts);
        QCOMPARE(sampleRows.size(), store.samples(store.laps(s.id).first().id)->sampleCount() + 1);
        QCOMPARE(sampleRows.first().split(QLatin1Char(',')).size(), 22);
    }

    void exportOnlyReads()
    {
        auto db = seeded();
        SessionStore store(*db);
        const QByteArray before = SeedData::checksum(*db);
        QTemporaryDir out;
        QVERIFY(!SessionExporter(store).exportAll(out.path(), false).isEmpty());
        QCOMPARE(SeedData::checksum(*db), before);
    }

    void historyBlockForClaude()
    {
        auto db = seeded();
        SessionStore store(*db);
        // The Ferrari at Spa has the most sessions in the dev data set.
        const auto layout = store.layoutId(QStringLiteral("spa"), QString());
        QVERIFY(layout);
        const QJsonObject h = store.historyBlock(QStringLiteral("ks_ferrari_488_gt3"), *layout);
        QCOMPARE(h.value(QStringLiteral("driver")).toObject().value(QStringLiteral("name")).toString(), QStringLiteral("Dev Driver"));
        QVERIFY(!h.value(QStringLiteral("goals")).toArray().isEmpty());
        for (const QJsonValue &g : h.value(QStringLiteral("goals")).toArray())
            QVERIFY(!g.toObject().value(QStringLiteral("title")).toString().isEmpty());
        const QJsonObject combo = h.value(QStringLiteral("this_combo")).toObject();
        QVERIFY(combo.value(QStringLiteral("sessions")).toInt() >= 3);
        QVERIFY(combo.value(QStringLiteral("personal_best_ms")).toInt() > 0);
        QVERIFY(combo.contains(QStringLiteral("last_session")));
        const QJsonArray recurring = h.value(QStringLiteral("recurring")).toArray();
        QVERIFY(!recurring.isEmpty());
        QVERIFY(recurring.size() <= 3);
        QVERIFY(recurring.first().toObject().value(QStringLiteral("avg_lost_s")).toDouble() > 0);
    }

    void notesAreSaved()
    {
        auto db = seeded();
        SessionStore store(*db);
        const qint64 id = store.sessions().first().id;
        QVERIFY(store.setNotes(id, QStringLiteral("Rear felt loose after lap 10")));
        QCOMPARE(store.session(id)->notes, QStringLiteral("Rear felt loose after lap 10"));
    }
};

QTEST_GUILESS_MAIN(TestExport)
#include "tst_export.moc"
