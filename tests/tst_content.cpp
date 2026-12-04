// Reading the Assetto Corsa install: tolerant JSON, sections.ini, layouts, fast_lane.ai, classes.
// Every file here is a copy of a real AC file in tests/fixtures/ac; the install is never read.

#include "coach/CornerMap.h"
#include "content/AcJson.h"
#include "content/ContentCatalog.h"
#include "content/FastLaneAi.h"
#include "content/SectionsIni.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtTest>

namespace {

const QString kFixtures = QStringLiteral(GENXRACE_FIXTURES "/ac");

QByteArray readFixture(const QString &rel)
{
    QFile f(kFixtures + QLatin1Char('/') + rel);
    if (!f.open(QIODevice::ReadOnly))
        qFatal("Missing fixture %s", qPrintable(rel));
    return f.readAll();
}

// The TEXT values exactly as the file writes them, in file order.
QStringList textValues(const QByteArray &ini)
{
    QStringList names;
    for (const QByteArray &line : ini.split('\n')) {
        const QString l = QString::fromUtf8(line).trimmed();
        if (l.startsWith(QLatin1String("TEXT="), Qt::CaseInsensitive))
            names.append(l.mid(5).trimmed());
    }
    return names;
}

// An install laid out like AC's: <root>/content/cars and <root>/content/tracks, built from the
// fixture copies.
bool makeInstall(const QString &root)
{
    QDirIterator it(kFixtures, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString src = it.next();
        const QString rel = QDir(kFixtures).relativeFilePath(src);
        const QString dst = root + QStringLiteral("/content/") + rel;
        QDir().mkpath(QFileInfo(dst).path());
        if (!QFile::copy(src, dst))
            return false;
    }
    return true;
}

} // namespace

class TestContent : public QObject
{
    Q_OBJECT

private slots:
    void spaSectionsKeepNamesAndPositions()
    {
        const QByteArray ini = readFixture(QStringLiteral("tracks/spa/data/sections.ini"));
        const QList<genxrace::CornerInfo> corners = genxrace::SectionsIni::parse(ini);
        const QStringList names = textValues(ini);
        QCOMPARE(corners.size(), int(ini.count("[SECTION_")));
        QVERIFY(!corners.isEmpty());
        for (int i = 0; i < corners.size(); ++i) {
            if (!names.value(i).isEmpty())
                QCOMPARE(corners.at(i).name, names.at(i));
            QVERIFY2(corners.at(i).startPos >= 0 && corners.at(i).endPos <= 1, qPrintable(corners.at(i).name));
            QCOMPARE(corners.at(i).source, QStringLiteral("sections_ini"));
        }
        // The first section of Spa runs from 0.038 to 0.068 (docs/backend.md).
        QCOMPARE(corners.first().startPos, 0.038);
        QCOMPARE(corners.first().endPos, 0.068);
    }

    void emptyTextBecomesTurnN()
    {
        const auto corners = genxrace::SectionsIni::parse("[SECTION_11]\nIN=0.5\nOUT=0.6\nTEXT=\n");
        QCOMPARE(corners.size(), 1);
        QCOMPARE(corners.first().name, QStringLiteral("Turn 12"));
    }

    void abarthJsonWithRawLineBreaksParses()
    {
        const QByteArray raw = readFixture(QStringLiteral("cars/abarth500/ui/ui_car.json"));
        // The file as AC ships it has a raw line break inside the description string...
        const qsizetype desc = raw.indexOf("\"description\"");
        QVERIFY(desc >= 0);
        const qsizetype open = raw.indexOf('"', raw.indexOf(':', desc));
        const qsizetype close = raw.indexOf("\",", open + 1);
        QVERIFY2(raw.mid(open, close - open).contains('\n'), "fixture is expected to hold a raw line break");
        // ...and AcJson reads it with every control character turned into a space.
        QString error;
        const QJsonObject obj = genxrace::AcJson::parse(raw, &error);
        QVERIFY2(!obj.isEmpty(), qPrintable(error));
        QVERIFY(!obj.value(QStringLiteral("name")).toString().isEmpty());
        const QString description = obj.value(QStringLiteral("description")).toString();
        QVERIFY(!description.isEmpty());
        for (const QChar c : description)
            QVERIFY2(c.unicode() >= 0x20, "control character left in the description");
    }

    void repairDropsBomAndTrailingCommas()
    {
        const QByteArray text = "\xEF\xBB\xBF{\"name\": \"A\", \"tags\": [\"gt3\", ], }";
        const QJsonObject obj = genxrace::AcJson::parse(text);
        QCOMPARE(obj.value(QStringLiteral("name")).toString(), QStringLiteral("A"));
        QCOMPARE(obj.value(QStringLiteral("tags")).toArray().size(), 1);
    }

    void classFromTags_data()
    {
        QTest::addColumn<QStringList>("tags");
        QTest::addColumn<QString>("acClass");
        QTest::addColumn<QString>("expected");
        QTest::newRow("gt3") << QStringList{"#GTE-GT3", "rwd", "gt3"} << "race" << "GT3";
        QTest::newRow("gt4") << QStringList{"#GT4", "mid-engine"} << "race" << "GT4";
        QTest::newRow("lmp1") << QStringList{"lmp1"} << "race" << "LMP";
        QTest::newRow("f1") << QStringList{"#f138"} << "race" << "F1";
        QTest::newRow("vintage") << QStringList{"vintage"} << "race" << "Vintage";
        QTest::newRow("drift") << QStringList{"#drift"} << "street" << "Drift";
        QTest::newRow("street") << QStringList{"fwd"} << "street" << "Street";
        QTest::newRow("race") << QStringList{"semislick"} << "race" << "Race";
    }

    void classFromTags()
    {
        QFETCH(QStringList, tags);
        QFETCH(QString, acClass);
        QFETCH(QString, expected);
        QCOMPARE(genxrace::ContentCatalog::classFromTags(tags, acClass), expected);
    }

    void fixtureCarsGetTheirClass()
    {
        QTemporaryDir dir;
        QVERIFY(makeInstall(dir.path()));
        genxrace::ContentCatalog catalog(dir.path());
        QVERIFY(catalog.isValid());
        QCOMPARE(catalog.car(QStringLiteral("ks_ferrari_488_gt3")).carClass, QStringLiteral("GT3"));
        QCOMPARE(catalog.car(QStringLiteral("ks_porsche_cayman_gt4_clubsport")).carClass, QStringLiteral("GT4"));
        QCOMPARE(catalog.car(QStringLiteral("abarth500")).carClass, QStringLiteral("Street"));
        // A car with no ui_car.json still has a name.
        QCOMPARE(catalog.car(QStringLiteral("ks_missing_mod")).name, QStringLiteral("Missing Mod"));
    }

    void brandsHatchHasTwoLayouts()
    {
        QTemporaryDir dir;
        QVERIFY(makeInstall(dir.path()));
        genxrace::ContentCatalog catalog(dir.path());
        QCOMPARE(catalog.layouts(QStringLiteral("ks_brands_hatch")), (QStringList{"gp", "indy"}));
        QVERIFY(catalog.layouts(QStringLiteral("spa")).isEmpty());

        for (const QString layout : {QStringLiteral("gp"), QStringLiteral("indy")}) {
            const auto info = catalog.layout(QStringLiteral("ks_brands_hatch"), layout);
            QVERIFY2(!info.name.isEmpty(), qPrintable(layout));
            QVERIFY2(info.lengthM > 1000, qPrintable(layout));
            const QByteArray ini = readFixture(QStringLiteral("tracks/ks_brands_hatch/%1/data/sections.ini").arg(layout));
            QCOMPARE(catalog.sections(QStringLiteral("ks_brands_hatch"), layout).size(), int(ini.count("[SECTION_")));
        }
        const auto spa = catalog.layout(QStringLiteral("spa"), QString());
        QCOMPARE(spa.lengthM, 7004.0);
        const auto counts = catalog.counts();
        QCOMPARE(counts.cars, 4);
        QCOMPARE(counts.tracks, 2);
        QCOMPARE(counts.layouts, 3);
    }

    void steamLibrariesAreRead()
    {
        const QByteArray vdf = "\"libraryfolders\"\n{\n\t\"0\"\n\t{\n\t\t\"path\"\t\t\"C:\\\\Program Files (x86)\\\\Steam\"\n\t}\n"
                               "\t\"1\"\n\t{\n\t\t\"path\"\t\t\"D:\\\\SteamLibrary\"\n\t}\n}\n";
        const QStringList libs = genxrace::ContentCatalog::steamLibraries(vdf);
        QCOMPARE(libs.size(), 2);
        QCOMPARE(libs.at(1), QStringLiteral("D:/SteamLibrary"));
    }

    void spaFastLaneHeader()
    {
        QString error;
        const auto ai = genxrace::FastLaneAi::parse(readFixture(QStringLiteral("tracks/spa/ai/fast_lane.ai")), &error);
        QVERIFY2(ai, qPrintable(error));
        QCOMPARE(ai->version(), 7);
        QCOMPARE(ai->points().size(), 4470);
        QVERIFY(ai->hasSpeeds());
        // The AI line is about the length of the lap.
        QVERIFY2(std::abs(ai->lengthM() - 7004) < 300, qPrintable(QString::number(ai->lengthM())));
    }

    void unknownFastLaneVersionIsRefused()
    {
        QByteArray data(64, 0);
        data[0] = 9;
        QString error;
        QVERIFY(!genxrace::FastLaneAi::parse(data, &error));
        QVERIFY(error.contains(QLatin1String("version 9")));
    }

    void cornersFromAiLineWhenNoSections()
    {
        const auto ai = genxrace::FastLaneAi::parse(readFixture(QStringLiteral("tracks/spa/ai/fast_lane.ai")));
        QVERIFY(ai);
        const auto map = genxrace::CornerMap::build({}, ai, 7004);
        QVERIFY2(map.corners().size() >= 8, qPrintable(QString::number(map.corners().size())));
        QCOMPARE(map.corners().first().name, QStringLiteral("Turn 1"));
        QCOMPARE(map.infos().first().source, QStringLiteral("fast_lane_ai"));
        for (const auto &c : map.corners())
            QVERIFY(c.endM > c.startM);
    }

    void straightsAreNotCoached()
    {
        const auto corners = genxrace::SectionsIni::parse(readFixture(QStringLiteral("tracks/spa/data/sections.ini")));
        const auto map = genxrace::CornerMap::build(corners, std::nullopt, 7004);
        for (const auto &c : map.corners()) {
            if (c.name.contains(QLatin1String("Straight"), Qt::CaseInsensitive))
                QVERIFY2(!c.coached, qPrintable(c.name));
        }
    }
};

QTEST_GUILESS_MAIN(TestContent)
#include "tst_content.moc"
