import QtQuick
import QtTest
import GenXRace

// Live: the race engineer switch turns the feed and push-to-talk off and back on.
TestCase {
    id: testCase
    name: "Live"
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
        mouseClick(item("navLive"))
        tryVerify(() => item("LivePage").visible)
    }

    function cleanup() {
        App.engineerOn = true
    }

    function test_tilesAreThere() {
        for (const name of ["tileCurrent", "tileLast", "tileBest", "tileTheoretical"])
            verify(item(name).visible, name)
        compare(item("acChip").text, "Waiting for Assetto Corsa")
    }

    function test_engineerSwitchOff() {
        const sw = item("engineerSwitch")
        verify(sw.checked)
        verify(!item("engineerOffState").visible)
        mouseClick(sw)
        tryCompare(App, "engineerOn", false)
        tryVerify(() => item("engineerOffState").visible)
        compare(item("engineerChip").text, "Engineer off")
        compare(item("pttText").text, "Push-to-talk is off while the race engineer is off")
        mouseClick(sw)
        tryCompare(App, "engineerOn", true)
        tryVerify(() => !item("engineerOffState").visible)
    }

    function test_switchFollowsTheSettingAfterAClick() {
        const sw = item("engineerSwitch")
        mouseClick(sw)
        tryCompare(App, "engineerOn", false)
        App.engineerOn = true
        tryCompare(sw, "checked", true)
        App.engineerOn = false
        tryCompare(sw, "checked", false)
    }

    function test_offScreenshot() {
        App.engineerOn = false
        tryVerify(() => item("engineerOffState").visible)
        waitForRendering(app.contentItem)
        grabImage(app.contentItem).save(shotDir + "/live-engineer-off-light.png")
    }
}
