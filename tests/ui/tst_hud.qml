import QtQuick
import QtTest
import GenXRace

// The HUD window over AC (issue #13), fed directly: panels follow their settings, Stacked and
// Side by side, captions only while something is said, and the window never takes input.
TestCase {
    id: testCase
    name: "Hud"
    when: windowShown

    function lap(n, f) {
        const out = []
        for (let i = 0; i < n; ++i)
            out.push(f(i))
        return out
    }

    readonly property var session: ({
        hasSession: true,
        corner: "Les Combes",
        lastCall: "brake ten metres later, then carry the speed to the apex.",
        points: 300,
        marks: [0.05, 0.3, 0.6],
        speedMax: 300,
        lapSpeed: lap(120, i => 150 + 100 * Math.sin(i / 12)),
        lapThrottle: lap(120, i => i % 40 < 30 ? 100 : 0),
        lapBrake: lap(120, i => i % 40 >= 32 ? 80 : 0),
        bestSpeed: lap(300, i => 155 + 100 * Math.sin(i / 12)),
        bestThrottle: lap(300, i => i % 40 < 31 ? 100 : 0),
        bestBrake: lap(300, i => i % 40 >= 33 ? 85 : 0),
        speed: 214,
        throttle: 100,
        brake: 0,
        engineer: "Les Combes: brake ten metres later, then carry the speed to the apex.",
        driver: ""
    })
    readonly property var all: ({
        hudOn: true, hudLayout: "stacked", hudPosition: "topLeft",
        hudCaptions: true, hudTelemetry: true, hudCorner: true
    })

    function plus(base, change) {
        return Object.assign({}, base, change)
    }

    Hud {
        id: hud
        hudData: testCase.session
        settings: testCase.all
    }

    function item(name) {
        const it = findChild(hud.contentItem, name)
        verify(it, name + " exists")
        return it
    }

    function init() {
        hud.hudData = session
        hud.settings = all
        tryVerify(() => hud.visible && hud.width > 0)
    }

    function test_flagsKeepInputWithAc() {
        verify(hud.flags & Qt.WindowTransparentForInput, "clicks pass through to AC")
        verify(hud.flags & Qt.WindowDoesNotAcceptFocus, "never takes the focus")
        verify(hud.flags & Qt.WindowStaysOnTopHint, "stays over AC")
        verify(hud.flags & Qt.FramelessWindowHint, "no frame")
        compare(hud.transientParent, null)
    }

    function test_panelsFollowTheirSettings() {
        verify(item("hudCorner").visible)
        verify(item("hudTelemetry").visible)
        tryVerify(() => item("hudCaptions").visible)
        compare(item("hudCornerName").text, "Les Combes")

        hud.settings = plus(all, { hudCorner: false })
        verify(!item("hudCorner").visible)
        hud.settings = plus(all, { hudTelemetry: false })
        verify(!item("hudTelemetry").visible)
        hud.settings = plus(all, { hudCaptions: false })
        tryVerify(() => !item("hudCaptions").visible)
        // All three off: nothing to show, no window.
        hud.settings = plus(all, { hudCorner: false, hudTelemetry: false, hudCaptions: false })
        tryVerify(() => !hud.visible)
    }

    function test_noWindowOutsideASession() {
        hud.hudData = plus(session, { hasSession: false })
        verify(!hud.visible)
    }

    function test_layouts() {
        hud.settings = plus(all, { hudLayout: "stacked" })
        tryVerify(() => item("hudCaptions").visible)
        waitForRendering(hud.contentItem)
        const stacked = { w: hud.width, h: hud.height }
        const corner = item("hudCorner")
        const telemetry = item("hudTelemetry")
        verify(telemetry.y > corner.y, "telemetry under the next corner")
        compare(telemetry.x, corner.x)
        wait(300)
        grabImage(hud.contentItem).save(shotDir + "/hud-stacked.png")

        hud.settings = plus(all, { hudLayout: "side" })
        waitForRendering(hud.contentItem)
        verify(hud.width > stacked.w, "side by side is wider than stacked")
        verify(hud.height < stacked.h, "and shorter")
        verify(telemetry.x > corner.x, "telemetry right of the next corner")
        compare(telemetry.y, corner.y)
        wait(300)
        grabImage(hud.contentItem).save(shotDir + "/hud-side.png")
    }

    function test_positions() {
        const s = Qt.application.screens[0]
        hud.settings = plus(all, { hudPosition: "topLeft" })
        compare(hud.x, s.virtualX + 24)
        compare(hud.y, s.virtualY + 24)
        hud.settings = plus(all, { hudPosition: "topRight" })
        compare(hud.x, s.virtualX + s.width - hud.width - 24)
        hud.settings = plus(all, { hudPosition: "topCentre" })
        compare(hud.x, s.virtualX + (s.width - hud.width) / 2)
        hud.settings = plus(all, { hudPosition: "bottomCentre" })
        compare(hud.y, s.virtualY + s.height - hud.height - 24)
    }

    function test_captionsOnlyWhileSomethingIsSaid() {
        hud.hudData = plus(session, { engineer: "", driver: "" })
        tryVerify(() => !item("hudCaptions").visible, 1000, "faded out and gone")
        verify(!item("hudDivider2").visible)
        const without = hud.height

        hud.hudData = plus(session, { engineer: "", driver: "How are my front tyres?" })
        tryVerify(() => item("hudCaptions").visible)
        verify(item("hudDriverLine").visible)
        verify(!item("hudEngineerLine").visible)
        verify(hud.height > without, "the HUD grows for the caption")
    }

    // Race engineer off: AppController sends no captions; telemetry and next corner stay.
    function test_engineerOff() {
        hud.hudData = plus(session, { engineer: "", driver: "" })
        tryVerify(() => !item("hudCaptions").visible, 1000)
        verify(item("hudCorner").visible)
        verify(item("hudTelemetry").visible)
        wait(300)
        grabImage(hud.contentItem).save(shotDir + "/hud-engineer-off.png")
    }

    function test_tracesAreDrawn() {
        const speed = item("hudSpeed")
        compare(findChild(speed, "hudValue").text, "214 km/h")
        const trace = findChild(speed, "hudTrace")
        compare(trace.values.length, 120)
        compare(trace.reference.length, 300)
        compare(trace.pointCount, 300)
        // No best lap yet: this lap alone.
        hud.hudData = plus(session, { bestSpeed: [], bestThrottle: [], bestBrake: [] })
        compare(trace.reference.length, 0)
        compare(trace.values.length, 120)
    }
}
