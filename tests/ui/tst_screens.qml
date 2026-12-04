import QtQuick
import QtTest
import GenXRace

// Saves every screen in light and dark to build\tests\screenshots\<page>-<theme>.png, and checks
// that each one is drawn in the right palette. Screenshots are compared with Figma by eye.
TestCase {
    id: testCase
    name: "Screens"
    when: windowShown

    Main {
        id: app
    }

    // The window's default size, put back after each resize.
    property int defaultW: 0
    property int defaultH: 0

    function initTestCase() {
        defaultW = app.width
        defaultH = app.height
    }

    function cleanup() {
        app.width = defaultW
        app.height = defaultH
    }

    function cleanupTestCase() {
        Qt.styleHints.colorScheme = Qt.ColorScheme.Light
    }

    function test_screen_data() {
        const pages = [
            { button: "navLive", page: "LivePage", file: "live" },
            { button: "navReview", page: "ReviewPage", file: "review" },
            { button: "navSessions", page: "SessionsPage", file: "sessions" },
            { button: "navSettings", page: "SettingsPage", file: "settings" }
        ]
        const rows = []
        for (const theme of ["light", "dark"]) {
            for (const p of pages)
                rows.push({ tag: p.file + "-" + theme, button: p.button, page: p.page,
                            file: p.file + "-" + theme, dark: theme === "dark" })
        }
        return rows
    }

    function test_screen(data) {
        Qt.styleHints.colorScheme = data.dark ? Qt.ColorScheme.Dark : Qt.ColorScheme.Light
        tryCompare(Theme, "dark", data.dark)

        mouseClick(findChild(app.contentItem, data.button))
        const page = findChild(app.contentItem, data.page)
        tryVerify(() => page.visible, 1000, data.page + " shows")
        waitForRendering(app.contentItem)

        const image = grabImage(app.contentItem)
        verify(image.width > 0 && image.height > 0, "screen grabbed")

        // The bottom right corner is empty page background on every screen.
        const corner = image.pixel(image.width - 4, image.height - 4)
        verify(Qt.colorEqual(corner, Theme.page),
               data.file + " corner is " + corner + ", expected page " + Theme.page)

        // save() throws, and so fails the test, when the file cannot be written.
        image.save(shotDir + "/" + data.file + ".png")
    }

    // Every visible Text under root that is cut short (wider than its box, with no elide or wrap),
    // anything that reaches past the right edge of the page, and anything that spills out of the
    // card it is in. Clipped areas inside a card (lists) are skipped: what is in them is cut on
    // purpose and can be scrolled to.
    function problems(root, page) {
        const out = []
        const reported = {}
        const pageRight = page.mapToItem(app.contentItem, page.width, 0).x
        function rectOf(it) {
            const p = it.mapToItem(app.contentItem, 0, 0)
            return { x: p.x, y: p.y, r: p.x + it.width, b: p.y + it.height }
        }
        function label(it) {
            return it.text !== undefined && typeof it.text === "string" && it.text.length > 0
                ? "\"" + it.text + "\"" : (it.objectName || String(it).split("(")[0])
        }
        function walk(it, card) {
            if (!it || !it.visible || it.opacity === 0)
                return
            if (it.width > 0 && it.height > 0) {
                const r = rectOf(it)
                const isText = it.text !== undefined && it.implicitWidth !== undefined && it.elide !== undefined
                if (isText && it.text.length > 0) {
                    const cut = it.elide === Text.ElideNone && it.wrapMode === Text.NoWrap
                        && it.implicitWidth > it.width + 1 && !it.clip
                    if (cut)
                        out.push("cut: " + label(it) + " " + Math.round(it.implicitWidth) + " > " + Math.round(it.width))
                    if (r.r > pageRight + 1)
                        out.push("past the page: " + label(it) + " right " + Math.round(r.r) + " > " + Math.round(pageRight))
                }
                if (card && card !== it) {
                    const c = rectOf(card)
                    const over = Math.max(c.x - r.x, r.r - c.r, c.y - r.y, r.b - c.b)
                    if (over > 1 && !reported[card.title]) {
                        reported[card.title] = true
                        out.push("out of the " + card.title + " card by " + Math.round(over) + " px: " + label(it))
                    }
                }
            }
            // A clipped list inside a card scrolls; the page's own scroll view does not count.
            if (it.clip && card)
                return
            const inCard = it.headerRight !== undefined && it.title !== undefined && it.title.length > 0 ? it : card
            for (let i = 0; i < it.children.length; ++i)
                walk(it.children[i], inCard)
        }
        walk(root, null)
        return out
    }

    // At the smallest window GenXRace allows, a size between that and the default, and the default,
    // nothing is cut off, pushed past the page or out of its card. Screenshots go to
    // <page>-min.png, <page>-mid.png and <page>-default.png (Review also <page>-...-map.png).
    function test_fitsWhenSmall_data() {
        const pages = [
            { button: "navLive", page: "LivePage", file: "live" },
            { button: "navReview", page: "ReviewPage", file: "review" },
            { button: "navSessions", page: "SessionsPage", file: "sessions" },
            { button: "navSettings", page: "SettingsPage", file: "settings" }
        ]
        const rows = []
        for (const size of [{ name: "min", w: app.minimumWidth, h: app.minimumHeight }, { name: "mid", w: 1300, h: 820 },
                            { name: "default", w: app.width, h: app.height }]) {
            for (const p of pages)
                rows.push({ tag: p.file + "-" + size.name, button: p.button, page: p.page,
                            file: p.file + "-" + size.name, w: size.w, h: size.h })
        }
        return rows
    }

    function test_fitsWhenSmall(data) {
        Qt.styleHints.colorScheme = Qt.ColorScheme.Light
        app.width = data.w
        app.height = data.h
        tryVerify(() => app.contentItem.width === data.w, 2000, "window at " + data.w)
        mouseClick(findChild(app.contentItem, data.button))
        const page = findChild(app.contentItem, data.page)
        tryVerify(() => page.visible, 1000, data.page + " shows")
        waitForRendering(app.contentItem)
        // Let layouts settle after the resize.
        wait(100)
        waitForRendering(app.contentItem)
        grabImage(app.contentItem).save(shotDir + "/" + data.file + ".png")
        // Review scrolls: the track map is further down.
        if (data.page === "ReviewPage") {
            const scroll = findChild(app.contentItem, "reviewScroll")
            const map = findChild(app.contentItem, "trackMapCard")
            scroll.contentItem.contentY = map.mapToItem(scroll.contentItem.contentItem, 0, 0).y - 20
            waitForRendering(app.contentItem)
            grabImage(app.contentItem).save(shotDir + "/" + data.file + "-map.png")
            scroll.contentItem.contentY = 0
        }
        const found = problems(page, page)
        verify(found.length === 0, data.file + ":
" + found.join("
"))
    }
}
