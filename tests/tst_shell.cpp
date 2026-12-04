// The app shell: bundled fonts, theme tokens (light and dark), the main window and the icon.

#include "app/Fonts.h"

#include <QFontDatabase>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QStyleHints>
#include <QtQml/qqmlextensionplugin.h>
#include <QtTest>

Q_IMPORT_QML_PLUGIN(GenXRacePlugin)

namespace {

struct Token
{
    const char *name;
    const char *light;
    const char *dark;
};

// The table in the design doc, "Theme tokens, light and dark".
const Token kTokens[] = {
    {"page", "#F3F5F0", "#181818"},         {"surface", "#FFFFFF", "#222222"},
    {"surface2", "#EBEFE7", "#2C2C2C"},     {"border", "#D8DED3", "#393939"},
    {"ink", "#1F2421", "#EDEDED"},          {"ink2", "#5B635D", "#B5B5B5"},
    {"muted", "#8A918B", "#8C8C8C"},        {"accent", "#7FA86A", "#8FBA78"},
    {"accentStrong", "#4F7A3C", "#A8CF92"}, {"accentSoft", "#E2ECDA", "#33402C"},
    {"onAccent", "#FFFFFF", "#15200F"},     {"grey", "#9BA39C", "#8F8F8F"},
    {"greySoft", "#E6E9E6", "#474747"},     {"good", "#3E9A72", "#5CC193"},
    {"warning", "#C08A2E", "#DDA950"},      {"critical", "#C2536A", "#E57F92"},
    {"best", "#8E7CC3", "#AE9CE4"},         {"scrim", "#1F2421", "#000000"},
    {"surfaceRaised", "#FFFFFF", "#303030"},
};

QColor paletteColor(QObject *theme, const char *palette, const char *token)
{
    const QVariantMap map = theme->property(palette).toMap();
    return QColor(map.value(QString::fromLatin1(token)).toString());
}

} // namespace

class TestShell : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QQuickStyle::setStyle(QStringLiteral("Material"));
        QVERIFY(genxrace::registerFonts());
    }

    void fontsAreBundled()
    {
        const QStringList families = QFontDatabase::families();
        QVERIFY(families.contains(genxrace::kTextFamily));
        QVERIFY(families.contains(genxrace::kIconFamily));

        const QStringList styles = QFontDatabase::styles(genxrace::kTextFamily);
        QVERIFY2(styles.contains(QStringLiteral("Regular")), qPrintable(styles.join(',')));
        QVERIFY2(styles.contains(QStringLiteral("SemiBold")), qPrintable(styles.join(',')));
        QVERIFY2(styles.contains(QStringLiteral("Bold")), qPrintable(styles.join(',')));
        QCOMPARE(QGuiApplication::font().family(), genxrace::kTextFamily);
    }

    void themeTokens()
    {
        QQmlEngine engine;
        auto *theme = engine.singletonInstance<QObject *>("GenXRace", "Theme");
        QVERIFY(theme);

        for (const Token &t : kTokens) {
            QCOMPARE(paletteColor(theme, "lightPalette", t.name), QColor(t.light));
            QCOMPARE(paletteColor(theme, "darkPalette", t.name), QColor(t.dark));
            // Every token is exposed as a property bound to the active palette.
            const char *active = theme->property("dark").toBool() ? t.dark : t.light;
            QCOMPARE(theme->property(t.name).value<QColor>(), QColor(active));
        }
        QCOMPARE(theme->property("lightPalette").toMap().size(), int(std::size(kTokens)));
        QCOMPARE(theme->property("darkPalette").toMap().size(), int(std::size(kTokens)));
    }

    void themeFollowsColorScheme()
    {
        QQmlEngine engine;
        auto *theme = engine.singletonInstance<QObject *>("GenXRace", "Theme");
        QVERIFY(theme);

        // The offscreen platform cannot switch colour schemes; ctest runs this function again
        // on the windows platform as tst_shell_colorscheme.
        if (QGuiApplication::platformName() == QLatin1String("offscreen"))
            QSKIP("Run by tst_shell_colorscheme on the windows platform");

        QStyleHints *hints = QGuiApplication::styleHints();
        hints->setColorScheme(Qt::ColorScheme::Dark);
        QCOMPARE(hints->colorScheme(), Qt::ColorScheme::Dark);
        QTRY_VERIFY(theme->property("dark").toBool());
        QCOMPARE(theme->property("page").value<QColor>(), QColor("#181818"));

        hints->setColorScheme(Qt::ColorScheme::Light);
        QTRY_VERIFY(!theme->property("dark").toBool());
        QCOMPARE(theme->property("page").value<QColor>(), QColor("#F3F5F0"));
    }

    void mainWindowLoadsWithoutWarnings()
    {
        QQmlApplicationEngine engine;
        QList<QQmlError> warnings;
        connect(&engine, &QQmlEngine::warnings, this,
                [&](const QList<QQmlError> &w) { warnings << w; });

        engine.loadFromModule("GenXRace", "Main");
        QCOMPARE(engine.rootObjects().size(), 1);

        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QCOMPARE(window->title(), QStringLiteral("GenXRace"));

        auto *rail = window->findChild<QQuickItem *>(QStringLiteral("navRail"));
        auto *pages = window->findChild<QQuickItem *>(QStringLiteral("pages"));
        QVERIFY(rail);
        QVERIFY(pages);
        QCOMPARE(rail->width(), 96.0);

        const char *pageNames[] = {"LivePage", "ReviewPage", "SessionsPage", "SettingsPage"};
        for (int i = 0; i < 4; ++i) {
            rail->setProperty("currentIndex", i);
            QCOMPARE(pages->property("currentIndex").toInt(), i);
            auto *page = window->findChild<QQuickItem *>(QString::fromLatin1(pageNames[i]));
            QVERIFY2(page, pageNames[i]);
            QVERIFY(page->isVisible());
        }

        auto *logo = window->findChild<QQuickItem *>(QStringLiteral("railLogo"));
        QVERIFY(logo);
        QTRY_COMPARE(logo->property("status").toInt(), 1); // Image.Ready

        QString text;
        for (const QQmlError &e : warnings)
            text += e.toString() + QLatin1Char('\n');
        QVERIFY2(warnings.isEmpty(), qPrintable(text));
    }

    void appIconHasEverySize()
    {
        const QIcon icon(QStringLiteral(":/qt/qml/GenXRace/assets/genxrace.ico"));
        const QList<QSize> sizes = icon.availableSizes();
        for (int n : {16, 24, 32, 48, 64, 128, 256})
            QVERIFY2(sizes.contains(QSize(n, n)), qPrintable(QString::number(n)));
    }
};

QTEST_MAIN(TestShell)
#include "tst_shell.moc"
