# UI and UX

## Direction

Modern and calm, in the spirit of an F1 timing page, in a light matcha pastel with a matching grey. Material 3 components and Material Symbols Rounded icons only. Titillium Web for all type.

Design doc with every screen and diagram: https://claude.ai/artifact/X8rbxTtJneBsPpNxpafQiU
Figma file "GenXRace", page "GenXRace / Screens", built by `C:\Users\nacho\OneDrive\Documents\figma-plugin\scripts\genxrace\` (`icons.js`, `logo.js`, `lib.js`, `screens.js`).

The same page holds the "Assets" frame, right of the screens, built by `assets.js` (with `logos.js` for the outline logo renders): logos, every colour token with its light and dark hex and meaning, fonts and type scale, radii, the icons as `Icon/<ligature>` components, and each UI component as a light set and a `Dark / ` set. New screens are built from instances of these. Run order: `icons.js logo.js logos.js lib.js assets.js`. Re-running `assets.js` replaces the frame and detaches placed instances; `screens.js` leaves it alone.

## Principles

- **The driver is not looking.** While driving, everything important is spoken. The screen is for between runs.
- **One thing per call.** Corner name first, one action, one number. "Bus Stop: brake 8 metres later."
- **Never talk under braking.** Calls wait for a straight with at least 3 seconds before the next braking zone.
- **State is visible at a glance.** Chips for AC and engineer status, colour for sector state, tone for tyre windows.
- **Fits from the smallest window up.** The window can go down to 1180x760; nothing is cut off or spills out of its card at any size from there. Chart legends wrap, the track map's panel narrows to 300 px, and tyre cells drop to one line (wheel, temperature, pressure) when the window is short. `tst_ui` checks this at three sizes.
- **Nothing blocks.** A missing model or a missing Claude login switches off one feature and says exactly what to fix.
- **Plain words.** Name things the way a driver would. No jargon the user did not ask for.

## Screens

| Screen | Purpose |
|---|---|
| LivePage | Timing, sectors, tyres and the engineer feed; the Race engineer switch; the push-to-talk bar |
| LivePage, listening | Push-to-talk held: bar turns solid green, "Listening. Release to send." |
| LivePage, race engineer off | Empty feed state "Race engineer is off", push-to-talk bar greyed |
| ReviewPage | Tiles, lap times chart, trace against best lap, track map (Corners or Sectors, each coloured Fastest, Good, Okay or Bad against your best this session, hover for its time, data and what the engineer said; with the layout's `fast_lane.ai` in the install, the AI racing line is drawn thin over the lap in ink, the places the car was off it are marked in critical, and a corner's panel shows a close-up of both lines with how far off the lap was at turn-in, apex and exit), where the time went, engineer debrief. The page scrolls under its header |
| SessionsPage | Saved sessions with track, car, class chip, best lap, date |
| SettingsPage | Push-to-talk, microphone, voice, engineer, appearance, HUD, AC folder, Claude Code |
| HUD | A see-through window over AC, always dark: Next corner (sections.ini name and its last call), Telemetry (speed, throttle and brake against distance, this lap against your best lap, as on Review), Captions. Stacked or Side by side; Top left, Top centre, Top right or Bottom centre. Clicks go through to the game. Shown only during a session |
| Bind button dialog | Press any button on any device to make it push-to-talk |

## Colour meaning

| Meaning | Token |
|---|---|
| Session best (lap or sector) | `best` (pastel purple) |
| Personal best, healthy | `good` |
| Slower, needs attention | `warning` |
| Time lost, cut lap | `critical` |
| Live, comparison | `grey` |
| Primary action, active | `accentStrong` |

Full token table in [frontend.md](frontend.md#theme).

## Components (Material 3)

Navigation rail, status chips, cards, stat tiles, filled / tonal / outlined / text buttons, segmented button, switch, slider, outlined select fields, dialog with scrim. Radii: cards 16 px, tiles 14 px, chips and buttons fully rounded, dialog 28 px.

## Voice UX

- Default verbosity "Normal": at most one coach call per corner per lap, plus Claude's lap debrief. "Quiet" keeps only the biggest gain per lap. "Detailed" allows a second cause per corner.
- Optional beep on push-to-talk press and release.
- Push-to-talk works with any button on any device: wheel, button box, controller or keyboard. The binding survives replugging (stored by device GUID).
- The Engineer feed shows every spoken line with its source (Coach, Engineer, You), so nothing said is lost.
- HUD captions: a line shows for as long as the voice speaks it, then fades out. With no voice it stays for its reading time (0.4 s a word, at least 3 s). A push-to-talk question stays until its answer has been spoken, or 15 s with no answer. Race engineer off: no captions; telemetry and next corner keep going.

## Icon

Signed off by the user on 2026-11-29. An outline racing helmet in side view, facing right, in the shape of Lando Norris's 2025 helmet: rounded crown, wide visor running to the front edge, flat bottom edge. White lines only, not a filled logo. No livery lines or swirls.

The one mark is a circle of binary on the left side of the shell, halfway between the back edge and the visor, at visor height: X in ASCII, `01011000`, twice round, evenly spaced. Nothing touches the shell or visor outline.

The green square version (`genxrace-app-icon.svg`) is the logo everywhere: NavRail, design doc header, exe, taskbar and window. Three colourways, all built by `assets/make-icons.js`:
- `genxrace-icon.svg`: `ink` (#1F2421) lines on transparent, kept for any place a plain outline is needed.
- `genxrace-icon-dark.svg`: white lines on transparent, for dark surfaces.
- `genxrace-app-icon.svg`: white lines on an `accent` (#7FA86A) rounded square (radius 56 of 256), used in the NavRail and the design doc header, and rendered to `genxrace.ico` (16 to 256 px) for the exe, taskbar and window.

At 32 px and below the circle reads as a dotted ring; the helmet and visor still read clearly.

