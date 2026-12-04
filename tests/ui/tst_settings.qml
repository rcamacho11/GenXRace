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
