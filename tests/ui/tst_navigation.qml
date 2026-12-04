import QtQuick
import QtTest
import GenXRace

// The NavRail moves between Live, Review, Sessions and Settings, by mouse and by keyboard.
TestCase {
    id: testCase
    name: "Navigation"
    when: windowShown

    Main {
        id: app
    }

    function page(name) {
        const item = findChild(app.contentItem, name)
        verify(item, name + " exists")
        return item
    }

    function navButton(name) {
        const item = findChild(app.contentItem, name)
        verify(item, name + " exists")
        return item
    }

    function init() {
        // Every test starts on Live with the window ready.
        tryVerify(() => app.visible && app.contentItem.width > 0)
        mouseClick(navButton("navLive"))
        tryVerify(() => page("LivePage").visible)
    }

    function test_opensOnLive() {
        compare(app.title, "GenXRace")
        verify(page("LivePage").visible)
        verify(!page("ReviewPage").visible)
        compare(findChild(page("LivePage"), "pageTitle").text, "Live")
    }

    function test_clickDestination_data() {
        return [
            { tag: "Live", button: "navLive", page: "LivePage", title: "Live" },
            { tag: "Review", button: "navReview", page: "ReviewPage", title: "Session review" },
            { tag: "Sessions", button: "navSessions", page: "SessionsPage", title: "Sessions" },
            { tag: "Settings", button: "navSettings", page: "SettingsPage", title: "Settings" }
        ]
    }

    function test_clickDestination(data) {
        mouseClick(navButton(data.button))
        tryVerify(() => page(data.page).visible, 1000, data.page + " shows")
        compare(findChild(page(data.page), "pageTitle").text, data.title)

        // Only the chosen page is visible.
        for (const other of ["LivePage", "ReviewPage", "SessionsPage", "SettingsPage"]) {
            if (other !== data.page)
                verify(!page(other).visible, other + " is hidden")
        }
    }

    function test_keyboardSpaceOpensFocusedDestination() {
        // Keys go to the active window, so make the app window active first.
        app.requestActivate()
        tryVerify(() => app.active, 3000, "GenXRace window is active")

        const sessions = navButton("navSessions")
        sessions.forceActiveFocus(Qt.TabFocusReason)
        tryVerify(() => sessions.activeFocus)
        keyClick(Qt.Key_Space)
        tryVerify(() => page("SessionsPage").visible, 1000, "Space opens Sessions")

        keyClick(Qt.Key_Tab)
        tryVerify(() => navButton("navSettings").activeFocus, 1000, "Tab moves to Settings")
        keyClick(Qt.Key_Space)
        tryVerify(() => page("SettingsPage").visible, 1000, "Space opens Settings")
    }
}
