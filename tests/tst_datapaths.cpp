// Where GenXRace keeps its data, with and without --profile. Nothing here touches the real
// %LOCALAPPDATA%\GenXRace: paths are only compared, and ensureRoot() runs in a temporary folder.

#include "app/DataPaths.h"

#include <QDir>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest>

using genxrace::DataPaths;

class TestDataPaths : public QObject
{
    Q_OBJECT

private slots:
    void realRootIsLocalAppData()
    {
        const QString expected =
            QDir::cleanPath(qEnvironmentVariable("LOCALAPPDATA") + QStringLiteral("/GenXRace"));
        QCOMPARE(DataPaths::realRoot().toLower(), expected.toLower());
    }

    void noProfileUsesTheRealFolder()
    {
        const DataPaths paths = DataPaths::forProfile(QString());
        QVERIFY(paths.isValid());
        QVERIFY(!paths.isProfile());
        QVERIFY(paths.isRealRoot());
        QCOMPARE(paths.databaseFile(), DataPaths::realRoot() + QStringLiteral("/genxrace.db"));
        QCOMPARE(paths.settingsFile(), DataPaths::realRoot() + QStringLiteral("/settings.ini"));
        QCOMPARE(paths.windowTitle(), QStringLiteral("GenXRace"));
    }

    void profileHasItsOwnFolder()
    {
        const DataPaths paths = DataPaths::forProfile(QStringLiteral("dev"));
        QVERIFY(paths.isValid());
        QVERIFY(paths.isProfile());
        QVERIFY(!paths.isRealRoot());
        QCOMPARE(paths.root(), DataPaths::realRoot() + QStringLiteral("/profiles/dev"));
        QCOMPARE(paths.databaseFile(), paths.root() + QStringLiteral("/genxrace.db"));
        QCOMPARE(paths.settingsFile(), paths.root() + QStringLiteral("/settings.ini"));
        QCOMPARE(paths.windowTitle(), QStringLiteral("GenXRace (dev)"));
    }

    void profileNames_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<bool>("valid");
        QTest::newRow("dev") << "dev" << true;
        QTest::newRow("digits and dash") << "ui-test-2" << true;
        QTest::newRow("32 chars") << QString(32, QLatin1Char('a')) << true;
        QTest::newRow("33 chars") << QString(33, QLatin1Char('a')) << false;
        QTest::newRow("upper case") << "Dev" << false;
        QTest::newRow("space") << "my dev" << false;
        QTest::newRow("parent folder") << ".." << false;
        QTest::newRow("path") << "../real" << false;
        QTest::newRow("backslash") << "a\\b" << false;
        QTest::newRow("underscore") << "a_b" << false;
    }

    void profileNames()
    {
        QFETCH(QString, name);
        QFETCH(bool, valid);
        QCOMPARE(DataPaths::isValidProfileName(name), valid);
        QCOMPARE(DataPaths::forProfile(name).isValid(), valid);
        if (!valid) {
            QVERIFY(DataPaths::forProfile(name).databaseFile().isEmpty());
            QVERIFY(!DataPaths::forProfile(name).isRealRoot());
        }
    }

    void realRootIsRecognisedHoweverSpelled()
    {
        const QString spelled = DataPaths::realRoot().toUpper() + QStringLiteral("/profiles/../");
        QVERIFY(DataPaths::at(spelled).isRealRoot());
        QVERIFY(!DataPaths::at(DataPaths::realRoot() + QStringLiteral("/profiles/dev")).isRealRoot());
    }

    void ensureRootCreatesTheFolder()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const DataPaths paths = DataPaths::at(tmp.filePath(QStringLiteral("a/b")), QStringLiteral("t"));
        QVERIFY(!QFileInfo::exists(paths.root()));
        QVERIFY(paths.ensureRoot());
        QVERIFY(QFileInfo(paths.root()).isDir());
        QCOMPARE(paths.windowTitle(), QStringLiteral("GenXRace (t)"));
    }
};

QTEST_GUILESS_MAIN(TestDataPaths)
#include "tst_datapaths.moc"
