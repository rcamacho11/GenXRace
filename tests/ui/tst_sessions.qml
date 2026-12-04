import QtQuick
import QtTest
import GenXRace

// Sessions on the dev data set: the list, the personal best marker, the track filter, opening a
// review, and deleting one session through its menu and the confirm dialog.
TestCase {
    id: testCase
    name: "Sessions"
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
        App.filterIndex = 0
        mouseClick(item("navSessions"))
        tryVerify(() => item("SessionsPage").visible)
    }

    function test_listsEverySeededSession() {
        compare(App.sessionCount, uiProfile.sessions)
        const list = item("sessionList")
        tryCompare(list, "count", uiProfile.sessions)
        verify(findChild(list, "sessionRow0"), "first row is drawn")
    }

    function test_personalBestIsMarked() {
        const pbs = App.sessions.filter(s => s.isPb)
        verify(pbs.length > 0, "the dev data set holds personal bests")
        verify(findChild(item("sessionList"), "pbMarker"), "a personal best marker is shown")
    }

    function test_filterByTrack() {
        verify(App.trackFilters.length > 2, "more than one track to pick")
        const filter = item("trackFilter")
        const track = App.trackFilters[1].name
        filter.currentIndex = 1
        filter.activated(1)
        tryVerify(() => App.sessions.length > 0 && App.sessions.length < uiProfile.sessions)
        for (const s of App.sessions)
            compare(s.track, track)
        filter.currentIndex = 0
        filter.activated(0)
        tryCompare(App.sessions, "length", uiProfile.sessions)
    }

    function test_rowOpensReview() {
        const first = App.sessions[0]
        mouseClick(item("sessionRow0", item("sessionList")))
        tryVerify(() => item("ReviewPage").visible, 2000, "Review opens")
        compare(App.review.sessionId, first.id)
        verify(App.review.subtitle.indexOf(first.track) === 0, App.review.subtitle)
    }

    function test_zz_deleteOneSession() {
        const list = item("sessionList")
        const before = App.sessionCount
        const last = App.sessions[App.sessions.length - 1]
        list.positionViewAtEnd()
        let row = null
        tryVerify(() => (row = findChild(list, "sessionRow" + (App.sessions.length - 1))) !== null)
        const menuButton = findChild(row, "sessionMenu")
        verify(menuButton)
        mouseClick(menuButton)
        const del = findChild(menuButton, "menuDelete")
        verify(del, "Delete is in the menu")
        tryVerify(() => del.visible)
        mouseClick(del)
        const dialog = item("deleteDialog", item("SessionsPage"))
        tryVerify(() => dialog.opened)
        verify(dialog.body.indexOf(last.track) > 0, dialog.body)
        mouseClick(findChild(dialog.contentItem, "confirmAccept"))
        tryCompare(App, "sessionCount", before - 1)
        verify(App.sessions.every(s => s.id !== last.id), "the session is gone")
    }
}
