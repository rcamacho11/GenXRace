import QtQuick
import QtTest
import GenXRace

// Review on the dev data set: tiles, the lap chart, picking a lap, the trace channels, where the
// time went, and notes.
TestCase {
    id: testCase
    name: "Review"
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
        mouseClick(item("navReview"))
        tryVerify(() => item("ReviewPage").visible)
        // Each test starts at the top of the page.
        item("reviewScroll").contentItem.contentY = 0
        waitForRendering(app.contentItem)
    }

    function test_opensOnTheNewestSession() {
        verify(App.review.hasSession)
        compare(App.review.sessionId, App.sessions[0].id)
        verify(item("reviewBest").value.indexOf(":") > 0, item("reviewBest").value)
        verify(App.review.laps.length > 0)
        verify(App.review.corners.length > 0, "where the time went has rows")
    }

    function test_clickingABarPicksTheLap() {
        const chart = item("lapChart")
        const laps = App.review.laps
        const target = laps[0].lap
        tryVerify(() => chart.height > 50, 2000, "the lap chart is laid out")
        mouseClick(chart, chart.barCenter(0), chart.height - 5)
        tryCompare(App.review, "selectedLap", target)
    }

    function test_traceChannels() {
        const trace = item("traceChart")
        const speed = trace.values.length
        verify(speed > 100, "the speed trace has points")
        mouseClick(item("traceBrake"))
        tryCompare(trace, "maxValue", 100)
        mouseClick(item("traceSpeed"))
        tryVerify(() => trace.maxValue > 100)
    }

    // A long debrief was laid out on one line and clipped by its card.
    readonly property string longDebrief: "Your pace is there: lap 4 and lap 6 were within a tenth. The time you are leaving is in the two heavy stops. At Hawthorn Hill and Paddock Hill Bend you brake early and then release too fast, so the car is slow at the apex. Next run, move the Hawthorn Hill brake point 10 to 15 metres later and hold a little brake to the apex. The front left is running hot after Clark Curve; if it stays over 92 C, take 0.2 psi out of it. Sheene Curve is costing you four tenths on exit because you coast before the throttle. Pick up the throttle earlier and let the car run out to the kerb. Overall the laps are consistent and the gains are in the braking zones, not the fast corners."

    function cardOf(it) {
        let card = it
        while (card && card.title === undefined)
            card = card.parent
        return card
    }

    function test_longDebriefIsShownInFull() {
        const text = item("debriefText")
        text.text = longDebrief
        const card = cardOf(text)
        verify(card, "the debrief sits in a card")
        // The layout settles over the next frames; measure what is drawn.
        waitForRendering(app.contentItem)
        waitForRendering(app.contentItem)
        verify(text.lineCount > 3, "the debrief wraps, lines: " + text.lineCount)
        const left = text.mapToItem(card, 0, 0).x
        verify(left + text.width <= card.width, "text " + text.width + " px fits its " + card.width + " px card")
        verify(text.mapToItem(card, 0, 0).y + text.height <= card.height, "the card is as tall as its text")

        // The page scrolls to the end of the debrief and its buttons.
        const flick = item("reviewScroll").contentItem
        flick.contentY = Math.max(0, flick.contentHeight - flick.height)
        waitForRendering(app.contentItem)
        const play = item("playAloud")
        const bottom = play.mapToItem(flick, 0, play.height).y
        verify(bottom <= flick.height, "Play aloud is in view after scrolling: " + bottom + " of " + flick.height)
        verify(text.mapToItem(flick, 0, text.height).y <= flick.height, "the end of the debrief is in view")
        flick.contentY = 0
        text.text = Qt.binding(() => App.review.debrief ?? "")
    }

    // Play aloud turns into Pause while the debrief plays, and back. The UI tests run without a voice,
    // so the end of the debrief is covered in tst_voice.
    // Scroll the Review page so an item is in view, the way the driver would before clicking it.
    function scrollTo(it) {
        const flick = item("reviewScroll").contentItem
        const top = it.mapToItem(flick.contentItem, 0, 0).y
        flick.contentY = Math.max(0, Math.min(top - 40, flick.contentHeight - flick.height))
        waitForRendering(app.contentItem)
    }

    function test_playAloudTurnsIntoPause() {
        const button = item("playAloud")
        scrollTo(button)
        compare(App.debriefPlayback, "idle")
        compare(button.text, "Play aloud")
        mouseClick(button)
        tryCompare(App, "debriefPlayback", "playing")
        compare(button.text, "Pause")
        compare(button.iconName, "pause")
        mouseClick(button)
        tryCompare(App, "debriefPlayback", "paused")
        compare(button.text, "Play aloud")
        compare(button.iconName, "play_arrow")
        mouseClick(button)
        tryCompare(App, "debriefPlayback", "playing")
        // Leaving Review stops it.
        mouseClick(item("navLive"))
        tryCompare(App, "debriefPlayback", "idle")
    }

    // The track map data for the selected lap of the seeded session.
    function test_trackMapData() {
        const map = App.review.trackMap
        verify(map, "review has a track map")
        compare(map.title, "Track map, lap " + App.review.selectedLap)
        verify(map.hasOutline, "the seeded lap has positions")
        verify(map.outline.length > 100, "outline points: " + map.outline.length)
        verify(map.corners.length > 0, "corners on the map")
        const ratings = ["fastest", "good", "okay", "bad", "none"]
        let rated = 0
        for (const c of map.corners) {
            verify(ratings.indexOf(c.rating) >= 0, c.name + ": " + c.rating)
            verify(c.end > c.start, c.name + " has a length")
            compare(c.metrics.length, 3)
            if (c.rating !== "none")
                ++rated
        }
        verify(rated > 0, "the seed saves corner times, so corners are rated")
        verify(map.sectors.length > 0, "sectors on the map")
        compare(map.sectors[map.sectors.length - 1].end, 1)
    }

    // The Track map card: it shows the lap's line, Sectors switches the panel, hovering names a corner.
    function test_trackMapCard() {
        const card = item("trackMapCard")
        const map = item("trackMap")
        verify(card.visible)
        verify(!item("trackMapEmpty").visible, "the seeded lap has a line, so no empty state")
        compare(card.title, "Track map, lap " + App.review.selectedLap)
        tryVerify(() => map.width > 100 && map.height > 100, 2000, "the map is laid out")
        scrollTo(map)

        const corners = App.review.trackMap.corners
        const title = item("trackMapDetailTitle")
        // Hover the middle of the first corner's stretch of line.
        const at = map.segmentCenter(0)
        mouseMove(map, at.x, at.y)
        tryCompare(map, "hoveredIndex", 0)
        compare(title.text, corners[0].name)

        mouseClick(item("trackMapSectors"))
        tryVerify(() => title.text.indexOf("Sector ") === 0, 2000, "the panel shows a sector: " + title.text)
        mouseClick(item("trackMapCorners"))
        tryVerify(() => title.text.indexOf("Sector ") !== 0)
    }

    // The UI tests have no Assetto Corsa install, so there is no AI line and no line close-up.
    function test_noAiLineWithoutTheInstall() {
        compare(App.review.trackMap.reference.length, 0)
        compare(App.review.trackMap.marks.length, 0)
        verify(!item("trackMapLine").visible)
    }

    Component {
        id: detailWithLine
        TrackMapDetail {
            width: 420
            segment: ({
                name: "Bus Stop", rating: "bad", ratingLabel: "Bad", summary: "Lap 3",
                metrics: [], calls: [],
                line: {
                    off: true,
                    rows: [{ label: "Turn-in", value: "On the line", off: false },
                           { label: "Apex", value: "2.8 m outside", off: true },
                           { label: "Exit", value: "0.6 m inside", off: false }],
                    outline: [{ x: 0, z: 0, pos: 0 }, { x: 40, z: 10, pos: 0.01 }, { x: 60, z: 50, pos: 0.02 }],
                    reference: [{ x: 0, z: 2 }, { x: 38, z: 14 }, { x: 58, z: 52 }],
                    marks: [{ x: 38, z: 14 }]
                }
            })
        }
    }

    // A corner with line data shows the close-up and the three distances, the off one in red.
    function test_lineCloseUp() {
        const panel = createTemporaryObject(detailWithLine, app.contentItem)
        verify(panel)
        const view = findChild(panel, "trackMapLine")
        verify(view && view.visible, "the line close-up shows")
        compare(view.line.rows.length, 3)
        verify(panel.implicitHeight > 200)
    }

    function test_notesAreSaved() {
        const notes = item("sessionNotes")
        notes.text = "Rear felt loose after lap 3"
        notes.editingFinished()
        tryCompare(App.review, "notes", "Rear felt loose after lap 3")
    }
}
