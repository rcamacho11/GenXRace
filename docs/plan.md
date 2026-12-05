# GenXRace plan: App: no live race engineer for Assetto Corsa

This mirrors the working plan at `C:\Users\nacho\.claude\plans\genxrace-live-race-engineer.md`. Status: waiting for approval. Priority High, Weight 50 hours, label `feature`.

Topic docs: [backend](backend.md), [frontend](frontend.md), [AI](ai.md), [UI and UX](ui-ux.md), [performance](performance.md), [bugs and risks](bugs.md).

## 1. Branch name (do not create yet)

`live-race-engineer`, off the default branch of the new local repo at `C:\Users\nacho\OneDrive\Desktop\GenXRace`.

There is no tracker, so there is no issue number to prefix. The repo does not exist yet and `init.defaultBranch` is not set in the global git config, so `git init` will name the default branch `master` unless you pass `-b`.

Commands for the user to run (this folder already holds the docs, so they become the first commit):

```powershell
cd C:\Users\nacho\OneDrive\Desktop\GenXRace
git init -b main
git add CLAUDE.md docs
git commit -m "docs: add project guide and planning docs"
git switch -c live-race-engineer
```

## 2. Visual design

- Design doc: https://claude.ai/artifact/X8rbxTtJneBsPpNxpafQiU
- Figma: file "GenXRace", page "GenXRace / Screens": LivePage, LivePage / Listening, ReviewPage, SessionsPage, SettingsPage, SettingsPage / Bind button, linked as a click-through starting on LivePage. Link to be added once you paste it.
- Screen scripts: `C:\Users\nacho\OneDrive\Documents\figma-plugin\scripts\genxrace\` (`icons.js`, `logo.js`, `lib.js`, `screens.js`). `logo.js` holds the 512 px render of `assets/genxrace-app-icon.svg` (green square) for the NavRail; regenerate it when the icon changes.

## 3. Context

The problem: nothing turns Assetto Corsa telemetry into spoken coaching, answers questions mid-session, or reviews the session afterwards.

What exists to build on, all read this session:
- Install at `C:\Program Files (x86)\Steam\steamapps\common\assettocorsa`: 180 car folders, 21 track folders.
- `content/cars/<car>/ui/ui_car.json`: `name`, `brand`, `class` (`race` 75, `street` 103), `tags` (for example `gt3`, `#gte-gt3`, `#gt4`, `lmp1`, `#f138`, `vintage`), `specs`.
- `content/tracks/<track>/ui/[<layout>/]ui_track.json`: `name`, `length`, `country`, `run`.
- `content/tracks/<track>/[<layout>/]data/sections.ini`: named corners by normalised position (`IN`, `OUT`, `TEXT`), for example Spa `La Source` 0.038 to 0.068. Present in 35 track or layout folders.
- `content/tracks/<track>/[<layout>/]ai/fast_lane.ai`: the AI racing line, version 7 header, 4470 points at Spa. It serves as a reference before the driver has a lap of their own.
- `content/weather`: 7 visual presets, no rain. Custom Shaders Patch is not installed (no `extension` folder).
- Telemetry: shared memory pages `acpmf_physics`, `acpmf_graphics`, `acpmf_static`. The `sdk` folder has no shared memory header, so the struct layout comes from the published AC shared memory reference and is checked against live values in step 3.
- Claude Code 2.1.332 at `C:\Users\nacho\.local\bin\claude.exe` supports `-p`, `--input-format stream-json`, `--output-format stream-json`, `--include-partial-messages`, `--append-system-prompt-file`, `--tools`, `--setting-sources`, `--strict-mcp-config` and `--no-session-persistence`.
- Qt 6.8.3 `msvc2022_64` has Quick, Controls Material, Sql (`qsqlite.dll`), Svg and Network. It has no Charts, Graphs or Multimedia, so charts are custom scene graph items and audio uses miniaudio.

Intended outcome: every Goal in the issue.

There is no code yet, so there is no precedent in a repo to reuse. The precedents are the AC file formats above, Claude Code's own stream-json mode, and the Material 3 component set the Figma screens use.

## 4. Design

A C++17 Qt Quick app, Material style, light matcha theme. One telemetry thread reads shared memory at 60 Hz while on track and 0.5 Hz otherwise. An analysis thread turns each corner into one ranked call, and a scheduler speaks it only on a straight. `claude.exe` starts with the app as a hidden child process in stream-json mode. It gets the coaching rules and the car, track and conditions, then a summary after every lap, and the driver's questions from push-to-talk. Speech in (whisper.cpp) and out (Kokoro through sherpa-onnx) run on this computer. The app runs at below-normal priority.

Design doc with every visual: https://claude.ai/artifact/X8rbxTtJneBsPpNxpafQiU

## 5. Critical files

New project, so every file is new. These are the ones that carry the risk:
- `src/telemetry/AcSharedMemory.h`: packed struct layout (`#pragma pack(4)`). A wrong offset gives plausible-looking garbage, so step 3 verifies it against the in-game HUD.
- `src/content/ContentCatalog.cpp`: install discovery, JSON with comments and stray characters (the Abarth `ui_car.json` has raw line breaks inside strings), and `sections.ini` per layout.
- `src/coach/CoachEngine.cpp`: metrics and thresholds; the only place advice is decided.
- `src/coach/SpeechScheduler.cpp`: the rule that nothing is spoken under braking.
- `src/engineer/EngineerBridge.cpp`: process start, line framing, restart and backoff.
- `engineer/coaching-rules.md`: what Claude is told.
- `src/store/migrations/0001_init.sql` and `src/store/Database.cpp`: the schema and the migration runner. A wrong cascade or a missing `foreign_keys = ON` loses or orphans history, so both are unit tested on a temporary file before any real session is saved.
- `qml/Theme.qml`: the tokens shared with the Figma collection "genxrace".

## 6. Plan, one commit per step

### 1. `chore(app): add Qt Quick app shell with GenXRace theme and build script`
- `CMakeLists.txt`, `build.ps1` (loads `vcvars64.bat`, configures with Ninja against `C:\Qt\6.8.3\msvc2022_64`, builds, runs `windeployqt`).
- `qml/Theme.qml` with the tokens from the design doc. Titillium Web and Material Symbols Rounded fonts bundled as resources.
- App icon: `assets/genxrace-app-icon.svg` (outline helmet in side view with one circle of binary, X in ASCII; app icon is white on a matcha `accent` rounded square; all three SVGs and `make-icons.js` are already in `assets/`), rendered to `assets/genxrace.ico` (16 to 256 px) for the exe, taskbar and window, and used as the NavRail logo.
- `NavRail.qml`, `StatusChip.qml`, `Card.qml`, `StatTile.qml` and four empty pages.
- Qt Test target and `ctest` wiring so later steps have a unit test gate.
- `.gitignore` for `build/`, `third_party/`, `models/`. Build output goes to `build/` inside the repo, so OneDrive sync is paused for that folder (README says how).
- Why first: it gives a running window and a gate before any logic.

### 2. `feat(content): read cars, tracks and corners from the Assetto Corsa install`
- `ContentCatalog`: install folder from `settings.ini`, then Steam registry and `libraryfolders.vdf`, else Settings asks to Browse (startup diagram).
- Tolerant JSON reading for `ui_car.json` and `ui_track.json`. Class taken from `class` plus tags (GT3, GT4, GT2, LMP, F1, vintage, street).
- `sections.ini` and `fast_lane.ai` parsed per layout.
- Settings page Assetto Corsa card shows the counts.
- Unit tests against copies of real files: Spa sections, the Abarth JSON with raw line breaks, a layout track (Brands Hatch `gp` and `indy`).

### 3. `feat(telemetry): read Assetto Corsa shared memory and drive the Live page`
- `AcSharedMemory.h` structs, `TelemetryReader` on its own thread, session state machine (states diagram).
- Live page bound to real values: car, track, conditions, lap and sector times, tyres.
- Process set to below-normal priority.
- Check by hand on track: lap time, speed, gear and tyre temperatures match the AC HUD.

### 4. `feat(laps): record laps every 5 metres and save sessions`
- `LapRecorder` resamples by distance (speed, throttle, brake, steering, gear, rpm, tyre temperatures and pressures, wheel slip, position). Validity comes from tyres out.
- Already in place from the testing branch (see [testing.md](testing.md)): `src/store/Database` (pragmas, numbered migrations by `PRAGMA user_version` after a `VACUUM INTO` backup, read-only when the file is newer), `src/store/migrations/0001_init.sql`, `SessionStore` (session start and end, one transaction per lap, session list, personal and theoretical bests), `ProfileStore` (driver profile and goals), `LapSamples` (format 1), `DataPaths` and `--profile`. This step wires them into the app: `LapRecorder` writes through `SessionStore`, and the app opens `DataPaths::databaseFile()` at start.
- `SessionStore` gains Delete (one session, all sessions, then `PRAGMA incremental_vacuum`) and the history block. `corner_results` and `calls` are filled from steps 6 and 11.
- `SessionExporter`: a session or all sessions to JSON plus laps CSV, optional samples CSV per lap, into a folder the driver picks.
- Sessions page: list with car, track, date, best lap and personal best marker; filter by track; per-session menu with Export and Delete (confirm dialog); Delete all and Export all; database size.
- Settings page: Driver card (name, experience, notes for the engineer) and Goals card (add, mark done, drop).
- Live page best-lap tile and delta use `v_personal_best` across sessions, not just this session.
- Unit tests: resampling and lap split on a recorded fixture; delete and the export fixture from `docs/database.md`, each on a temporary file. The other database tests are already in `tst_store`.
- UI tests: Sessions and Settings show the seeded dev data set in `tst_ui` (list, personal best marker, filter, driver card, goals).

### 5. `feat(review): add session review with lap and trace charts`
- `LapChart` and `TraceChart` as `QQuickItem` scene graph items, so there is no new Qt module.
- Review page: tiles, lap chart, speed, brake and throttle traces against the best lap, and the corner table.
- Opens after a session ends and from Sessions.
- Session notes field on Review, saved to `sessions.notes`. Personal best and theoretical best tiles read the views.

### 6. `feat(coach): work out corner calls against the best lap`
- `CornerMap`: corners from `sections.ini`, or from braking zones on `fast_lane.ai` when a track has none. Braking zones from the AI line serve as the first-lap reference.
- `CoachEngine`: brake point, peak brake, release time, minimum speed, throttle point, time to full throttle, coasting, lockups and wheelspin per corner. Each cause is turned into time lost, and the top one becomes a call.
- Thresholds per class (an ABS car is not told about lockups the same way as a car without ABS).
- Calls appear in the Live feed as text.
- Unit tests: fixture laps with a known early brake point and a known slow release produce the right call and nothing else.

### 7. `docs(engineer): add the coaching rules Claude starts with`
- `engineer/coaching-rules.md`, distilled from `docs/race-knowledge.md` (section 9 says what goes in), plus per-class notes and the JSON shapes Claude will receive, including the `history` block.
- Why its own commit: you review what Claude is told before it is wired in.

### 8. `feat(voice): speak calls with Kokoro on straights only`
- `scripts/fetch-deps.ps1` downloads pinned sherpa-onnx, miniaudio and the Kokoro model into `third_party/` and `models/`.
- `Speaker` and `SpeechScheduler` (coaching CFG): nothing while braking or above 30 degrees of steering, at least 3 seconds to the next braking zone, stale calls dropped.
- Voice card: voice list, Preview, volume and rate.

### 9. `feat(input): bind push-to-talk to any button on any device`
- `InputBinder`: SDL3 joysticks with background events, plus Raw Input with `RIDEV_INPUTSINK` for keyboards. Devices are stored by GUID and button index, so the binding survives replugging.
- Bind button dialog and Push-to-talk card.

### 10. `feat(voice): transcribe push-to-talk with whisper.cpp`
- `MicCapture` (miniaudio, 16 kHz mono, only while held) and `Transcriber` (whisper.cpp `base.en`, loaded on first use, then kept).
- Push-to-talk bar listening state, beep option, microphone picker.

### 11. `feat(engineer): start Claude Code with the app and route laps and questions`
- `EngineerBridge`: starts `claude -p --input-format stream-json --output-format stream-json --append-system-prompt-file engineer/coaching-rules.md --tools "" --strict-mcp-config` with no window, from a working folder under `%LOCALAPPDATA%\GenXRace\engineer` so no project `CLAUDE.md` is picked up.
- Connection state machine with backoff and a login-needed state.
- Lap summary JSON after each valid lap, with `pb_ms` and the delta to it; questions with a live snapshot; replies go to the scheduler.
- Context message at start gains the `history` block from `docs/database.md`: driver profile, active goals, this car and layout's personal and theoretical best, last session, and the 3 corners losing most time over the last 5 sessions. Built by `SessionStore` queries, not by Claude.
- Claude's debriefs and answers, and the driver's transcribed questions, are saved to `calls`.
- Claude Code card with status and Restart.
- Race engineer switch (`EngineerSwitch.qml`) in the Live page header. Off stops the Claude Code process, clears and blocks the speech queue, ignores push-to-talk, and shows the off state in the feed. Lap recording, Review and Sessions are unaffected. Corner metrics are still worked out, so Review's "where the time went" still fills in. The choice is saved in `settings.ini`, and at start-up Claude Code is not launched when the switch is off (startup diagram).

### 12. `perf(app): keep GenXRace out of Assetto Corsa's way`
- UI updates capped at 10 Hz and stopped while minimised. The 0.5 Hz poll off track is checked. Whisper and Kokoro thread counts are capped.
- README records the measured numbers: idle and on-track CPU, RAM, and AC fps with and without the app on the same lap.

### Coaching rules outline (step 7)

- Priorities: one change at a time, the biggest time first, about one call per corner per lap, and never during a braking zone.
- Braking: the brake point is set from a repeatable marker. Peak pressure comes early. Release progressively into the apex (trail braking), more in cars that need rotation and less in high-downforce cars at speed. With ABS, brake at the edge of ABS rather than deep in it.
- Corner: minimum speed and its position. A late apex in slow corners leading onto straights. Overslowing then early throttle is a sign that entry was too cautious, so build entry speed gradually.
- Exit: time to full throttle matters more than top speed. Roll on as the steering unwinds, and treat wheelspin or traction control intervention as too much too soon.
- Consistency: lap spread and repeatable reference points before chasing tenths.
- Tyres: temperature and pressure windows per class, and how to bring a hot tyre back (less entry speed, smoother release). GT3 hot pressures around 27 to 28 psi are a starting window for Claude to refine per car.
- Endurance: lift and coast when fuel or tyres matter, and traffic.
- Car and track knowledge: Claude may use what it knows about the car, track and conditions, but says when advice is general rather than from this driver's data.
- Output style: short and spoken, corner name first, one action, numbers in metres and km/h.

Sources read for this outline: [Trail braking, Wikipedia](https://www.wikipedia.org/wiki/Trail_braking), [Virtual Racing School braking technique](https://virtualracingschool.com/academy/iracing-career-guide/second-season/braking-technique/), [Mazda Motorsports trail braking tip](https://www.mazdamotorsports.com/2020/03/17/driving-tip-3-trail-braking/), [Track Titan Ferrari 296 GT3 analysis](https://www.tracktitan.io/post/ferrari-296-gt3-zolder-hot-lap-analysis), [Porsche GT3 R onboarding guide](https://discourse.weareopen.coop/news/porsche-gt3-r-onboarding-guide), [F1 performance ratings, throttle](https://www.formula1.com/en/latest/article/race-performance-ratings-explained-throttle.4otgmX2Bp3zcqlFyXpNEHW), [RACER IndyCar data](https://racer.com/2023/03/02/indycar-tech-download-decoding-the-data/), [Coach Dave lift and coast](https://coachdaveacademy.com/tutorials/mastering-lift-and-coast-how-to-save-fuel-without-sacrificing-speed/), [Porsche WEC tyre management](https://newsroom.porsche.com/en/2025/motorsports/porsche-fia-wec-race-1-qatar-tyre-management-38720.html). Step 7 reads these pages in full before writing the file.

## 7. Verification

Real gates, per step:
- Build: `build.ps1` (step 1 onward).
- Unit tests: `ctest` from step 1, with content, recorder and coach tests added in steps 2, 4 and 6. `tst_datapaths`, `tst_store` and `tst_seed` came with the testing branch.
- UI tests: `tst_ui`, Qt Quick Test against the real `Main.qml` on the seeded dev data set, with screenshots in `build\tests\screenshots`. Each step that changes a screen adds checks to it. See [testing.md](testing.md).

Missing gates, not reported as passing:
- No CI: there is no remote or pipeline. This gets its own issue.
- No Playwright: GenXRace is a Qt desktop app, so Qt Quick Test (`tst_ui`) takes its place. Screenshots are compared with the Figma frames by eye, not pixel by pixel.
- No canary: this is a local desktop app.

Issue Goals, checked by hand in AC:
- App start shows Engineer ready with no terminal window.
- Live values appear within 1 second of leaving the pits, in a GT3 car and a street car, on a DLC track and a layout track.
- A deliberately early brake at one corner produces that corner's call on the next straight, and nothing is spoken while braking.
- Holding the bound wheel button, asking a question and releasing gets a spoken answer.
- Turning the race engineer off in the Live header stops `claude.exe` (gone from Task Manager), silences calls and push-to-talk, and the laps still show in Review. Turning it back on brings back Engineer ready, and the choice survives a restart.
- After the session, Review shows the lap chart and traces, and Sessions reopens it.
- After a restart of GenXRace, Sessions still lists every earlier session, and the Live best-lap tile shows the personal best from an earlier session on the same car and layout.
- Deleting one session removes it and its laps from Sessions and Review, and the personal best falls back to the next best lap. Delete all empties Sessions but keeps the Driver and Goals cards. Export writes the JSON and CSV files to the chosen folder.
- With a goal active and the race engineer on, the first thing Claude says about a corner in that goal refers to it (the history block reached Claude).
- AC fps with and without GenXRace is within 1 fps on the same lap, and average CPU is under 2 percent (step 12 numbers).

Only you can check: whether the voice sounds natural, whether the advice is right for how you drive, and whether calls come at comfortable moments.

## 8. Out of scope

- ACC, AC EVO and other sims
- In-game overlay or AC Python app (the HUD from issue #13 is a separate desktop window over AC, not drawn by AC; exclusive fullscreen is not supported)
- Cloud speech services
- Reference laps from other drivers, or any external setup or lap database
- Changes to car setups or any AC files
- GitHub remote
