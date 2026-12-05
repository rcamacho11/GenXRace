# Frontend (QML)

Qt Quick with Qt Quick Controls in the Material style, light theme. The QML layer only displays state and sends user actions; all logic is in C++ and exposed through `AppController` as properties, models and invokables.

## Structure

```
qml/
  Main.qml                 ApplicationWindow, NavRail + StackLayout of pages; a Loader for the HUD
  Hud.qml                  the HUD over AC: its own see-through window, always on top
  Theme.qml                singleton: colour tokens, type scale, radii, spacing
  components/
    NavRail.qml            logo, Live, Review, Sessions, Settings
    StatusChip.qml         icon + label on a 14% tint of its tone
    Card.qml               white surface, 16 px radius, hairline border, uppercase title
    StatTile.qml           label, big value, tone-coloured sub line
    SectorBar.qml          S1 S2 S3 with best / improved / live colours
    EngineerFeedItem.qml   coach, engineer or you, with meta and time
    TyreCell.qml           core temp in window tone, pressure, wear
    PushToTalkBar.qml      idle, listening, off
    EngineerSwitch.qml     the race engineer on/off switch in the Live header
    LapChart.qml           wraps the C++ LapChartItem
    TraceChart.qml         wraps the C++ TraceChartItem
    MaterialIcon.qml       Text with the Material Symbols Rounded font
    PageHeader.qml         page title and subtitle, chips or buttons on the right
    HudNextCorner.qml      HUD: the corner ahead (sections.ini name) and its last call
    HudTelemetry.qml       HUD: speed, throttle and brake traces, this lap against the best lap
    HudCaptions.qml        HUD: the driver's question and what the engineer is saying
  pages/
    LivePage.qml  ReviewPage.qml  SessionsPage.qml  SettingsPage.qml
    BindButtonDialog.qml
```

Each Figma layer in the design is named after the QML component it becomes, so a screen can be checked against the frame layer by layer.

## Pages

| Page | Shows | Driven by |
|---|---|---|
| Live | Header chips and the Race engineer switch, session strip (car, track, weather, temps, grip, session time), four stat tiles (current lap and delta, last, best, theoretical best), sector bar, engineer feed, tyres, push-to-talk bar | `AppController.live` (10 Hz), `feedModel`, `tyreModel` |
| Review | Best, theoretical best, average, consistency tiles; lap times chart; trace chart with Speed / Brake / Throttle segmented button; where the time went table; engineer debrief, whose Play aloud turns into Pause while it plays; Track map card (`TrackMap`, `TrackMapDetail`, `TrackMapItem`) between the charts and the bottom row, from `review.trackMap`, which also carries `reference` (the AI line), `marks` (off-line points) and per corner `line` (rows, close-up outline and reference); the AI line is read once per layout and kept (`debriefPlayback`: idle, playing, paused; `playDebrief`, `pauseDebrief`, `stopDebrief`); the page scrolls under its header | `reviewModel` for the selected session |
| Sessions | List of saved sessions, filter by track | `sessionsModel` |
| Settings | Push-to-talk binding, microphone, beep; voice, preview, volume, rate; engineer verbosity and toggles; appearance; HUD (Show HUD, Layout, Position, Captions, Telemetry, Next corner); AC folder; Claude Code status and Restart | `settings`, `engineer` |
| Bind button dialog | "Press the button you want for push-to-talk", detected device and button | `inputBinder.capture()` |

The Live page has three states: normal, listening (push-to-talk held), and race engineer off (empty feed state, push-to-talk bar disabled).

## HUD window

`Hud.qml` is a second top-level `Window`, made by a `Loader` in `Main.qml` while `settings.hudOn` is true. It is not drawn inside AC: it is a desktop window over AC, so it works with AC in windowed or borderless mode, not in exclusive fullscreen.

- Flags `Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.WindowTransparentForInput | Qt.WindowDoesNotAcceptFocus` and `transientParent: null`: clicks go through to AC, it never takes the focus, and it stays up while the main window is minimised.
- Shown only while `hud.hasSession` is true and at least one panel is on. It hugs its panels, at `hudPosition` (Top left, Top centre, Top right, Bottom centre) on the primary display, 24 px in from the edge.
- `hudLayout`: `stacked` is one column, `side` is one strip (Next corner, telemetry, captions).
- Always the dark tokens (`Theme.hud`), panel fill the dark `surface` at `Theme.hudOpacity` (72%).
- Telemetry reuses `TraceChartItem` with `pointCount` set to `hud.points`, so this lap so far fills only the part of the lap driven, and `referenceDashed` for the best lap.
- Captions come and go as `AppController` decides (see [ai.md](ai.md) for speech); the panel fades out over 200 ms and then takes no space.

Driven by `AppController.hud`: `hasSession`, `corner`, `lastCall`, `points`, `marks`, `lapSpeed`, `lapThrottle`, `lapBrake`, `bestSpeed`, `bestThrottle`, `bestBrake`, `speedMax`, `speed`, `throttle`, `brake`, `engineer`, `driver`. The plain C++ behind it is `src/app/HudState.h`.

## Theme

`Theme.qml` holds the tokens. The same names exist as Figma variables in the collection "genxrace".

| Token | Value | Use |
|---|---|---|
| `page` | `#F3F5F0` | Window background |
| `surface` | `#FFFFFF` | Cards, rail |
| `surface2` | `#EBEFE7` | Quiet fills, disabled bar |
| `border` | `#D8DED3` | Hairlines |
| `ink` | `#1F2421` | Main text |
| `ink2` | `#5B635D` | Secondary text |
| `muted` | `#8A918B` | Labels, captions |
| `accent` | `#7FA86A` | Matcha: bars, valid laps |
| `accentStrong` | `#4F7A3C` | Filled buttons, active icons, text on light |
| `accentSoft` | `#E2ECDA` | Tonal buttons, active nav pill |
| `onAccent` | `#FFFFFF` | Text on accentStrong |
| `grey` | `#9BA39C` | Matching grey: comparison trace, live sector |
| `greySoft` | `#E6E9E6` | Out and in laps |
| `good` | `#3E9A72` | Personal best, healthy tyre |
| `warning` | `#C08A2E` | Slower lap, tyre out of window |
| `critical` | `#C2536A` | Time lost, cut lap, brake trace |
| `best` | `#8E7CC3` | Session best (the F1 purple, pastel) |

Material style is set with `QQuickStyle::setStyle("Material")`, `Material.theme: Material.Light`, `Material.accent: Theme.accentStrong`.

Type: Titillium Web (400, 600, 700) bundled. Numbers use tabular figures (`font.features: { "tnum": 1 }`). Icons: Material Symbols Rounded font, referenced by ligature name through `MaterialIcon.qml`.

## Charts

Qt 6.8.3 here has no Charts or Graphs module, so `LapChartItem` and `TraceChartItem` are C++ `QQuickItem`s that build `QSGGeometryNode` line strips and rectangles. They redraw only when their model changes, never on a timer.

## Update rates

- Live values are pushed to QML at most 10 times per second, batched into one property change.
- When the window is minimised or hidden, updates to the main window stop entirely; the backend keeps recording.
- The HUD has its own path: while it is on, `hud` is rebuilt on every 10 Hz live update whatever the main window is doing. The best lap's traces are rebuilt once per session or new best lap, not on each update.

## App icon

Outline helmet, side view, with one circle of binary (X in ASCII, `01011000`) between the back of the shell and the visor; white on a matcha rounded square for the app icon (see [ui-ux.md](ui-ux.md#icon)). `genxrace-app-icon.svg` (the green square) in the NavRail and rendered to `genxrace.ico` for the exe and window.
