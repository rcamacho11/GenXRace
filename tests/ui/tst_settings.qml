import QtQuick
import QtTest
import GenXRace

// Settings on the dev data set: the driver card, goals (add, mark done), the engineer and
// appearance choices.
TestCase {
    id: testCase
    name: "Settings"
    when: windowShown

    Main {
        id: app
        profileName: uiProfile.name
    }

    function item(name, root) {
        const it = findChild(root ?? app.contentItem, name)
        verify(it, name + " exists")
        return it
    }

    function init() {
        tryVerify(() => app.visible && app.contentItem.width > 0)
        mouseClick(item("navSettings"))
        tryVerify(() => item("SettingsPage").visible)
    }

    function cleanupTestCase() {
        Qt.styleHints.colorScheme = Qt.ColorScheme.Light
    }

    function test_driverCardShowsTheProfile() {
        compare(item("driverName").text, App.driver.name)
        verify(App.driver.name.length > 0, "the dev driver has a name")
        verify(item("driverNotes").text.length > 0, "notes for the engineer are shown")
    }

    function test_goalsAreListed() {
        verify(App.goals.length >= 5, "the dev data set has five goals")
        verify(findChild(item("goalsCard"), "goal0"), "first goal is drawn")
    }

    function test_addAndCompleteAGoal() {
        const before = App.goals.length
        const field = item("goalNew")
        field.text = "Brake later into Les Combes"
        // The Goals card sits below the fold of the scrolling page: press Enter in the field.
        field.accepted()
        tryCompare(App.goals, "length", before + 1)
        const added = App.goals.find(g => g.title === "Brake later into Les Combes")
        verify(added, "the goal was added")
        compare(added.status, "active")
        App.setGoalStatus(added.id, "done")
        tryVerify(() => App.goals.find(g => g.id === added.id).status === "done")
    }

    function test_verbosityIsSaved() {
        mouseClick(item("verbosityQuiet"))
        tryCompare(App.settings, "verbosity", "quiet")
        mouseClick(item("verbosityNormal"))
        tryCompare(App.settings, "verbosity", "normal")
    }

    // The HUD card (issue #13): every control writes its setting. The card sits below the fold,
    // so the controls are driven through their own signals.
    function test_hudCardSavesEachChoice() {
        const card = item("hudCard")
        compare(App.settings.hudOn, false, "off until it is switched on")
        verify(!item("hudLayoutPicker").enabled, "choices wait for Show HUD")

        const show = item("hudSwitch")
        show.toggle()
        show.toggled()
        tryCompare(App.settings, "hudOn", true)
        verify(item("hudLayoutPicker").enabled)
        verify(item("hudLoader").active, "the HUD window is made")
        // No AC session in the test profile: nothing is drawn over the desktop.
        verify(!item("hudLoader").item.visible)

        item("hudLayoutPicker").activated(1)
        tryCompare(App.settings, "hudLayout", "side")
        compare(item("hudLayoutPicker").currentIndex, 1)
        item("hudPositionPicker").activated(3)
        tryCompare(App.settings, "hudPosition", "bottomCentre")
        compare(item("hudPositionPicker").currentIndex, 3)
        for (const key of ["Captions", "Telemetry", "Corner"]) {
            const sw = item("hud" + key + "Switch")
            verify(sw.checked, key + " is on by default")
            sw.toggle()
            sw.toggled()
            tryCompare(App.settings, "hud" + key, false)
            sw.toggle()
            sw.toggled()
            tryCompare(App.settings, "hud" + key, true)
        }

        const flick = item("settingsScroll").contentItem
        flick.contentY = Math.max(0, card.mapToItem(flick.contentItem, 0, 0).y - 24)
        // The switches animate to their new state.
        wait(600)
        grabImage(app.contentItem).save(shotDir + "/settings-hud.png")
        flick.contentY = 0
        App.setSetting("hudLayout", "stacked")
        App.setSetting("hudPosition", "topLeft")
        App.setSetting("hudOn", false)
        tryCompare(App.settings, "hudOn", false)
        verify(!item("hudLoader").active)
    }

    function test_themeSwitchesAtOnce() {
        mouseClick(item("themeDark"))
        tryCompare(Theme, "dark", true)
        mouseClick(item("themeLight"))
        tryCompare(Theme, "dark", false)
    }

    function test_bindDialogWaitsForAButton() {
        mouseClick(item("bindChange"))
        const dialog = item("bindDialog", item("SettingsPage"))
        tryVerify(() => dialog.opened)
        verify(!findChild(dialog.contentItem, "bindAccept").enabled, "nothing to accept before a button is pressed")
        mouseClick(findChild(dialog.contentItem, "bindCancel"))
        tryVerify(() => !dialog.visible)
    }
}
