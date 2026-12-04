import QtQuick
import QtTest
import GenXRace

// The UI suite runs on the dev data set in a temporary profile, never on the real data.
// Checks on seeded rows in Sessions and Review come with those screens (plan steps 4 and 5).
TestCase {
    id: testCase
    name: "Profile"
    when: windowShown

    Main {
        id: app
        profileName: uiProfile.name
    }

    function test_titleShowsTheProfile() {
        compare(app.title, "GenXRace (ui-test)")
    }

    function test_profileIsSeeded() {
        compare(uiProfile.name, "ui-test")
        verify(uiProfile.databaseFile.indexOf("/ui-test/genxrace.db") > 0, uiProfile.databaseFile)
        compare(uiProfile.sessions, 9)
        verify(uiProfile.laps > 0)
    }
}
