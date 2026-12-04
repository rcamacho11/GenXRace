# GenXRace

GenXRace is a lightweight Windows race engineer for the original Assetto Corsa (AC). It reads AC telemetry, speaks short corner-by-corner advice while you drive, answers push-to-talk questions through Claude Code, and reviews each session with graphs.

Spell the name exactly **GenXRace** everywhere: UI, docs, issues, commit messages.

## Read these first

| Topic | File |
|---|---|
| The plan: 12 commits, verification, scope | [docs/plan.md](docs/plan.md) |
| C++ core: telemetry, content, laps, storage, coaching | [docs/backend.md](docs/backend.md) |
| QML app: structure, pages, components, theme | [docs/frontend.md](docs/frontend.md) |
| Claude Code, speech in, speech out, coaching rules | [docs/ai.md](docs/ai.md) |
| Database: schema, migrations, delete, export, history for Claude | [docs/database.md](docs/database.md) |
| Race knowledge: driving, tyres, racecraft, what drivers need (source for coaching-rules.md) | [docs/race-knowledge.md](docs/race-knowledge.md) |
| Design system, screens, voice behaviour, icon | [docs/ui-ux.md](docs/ui-ux.md) |
| Budgets and how they are measured | [docs/performance.md](docs/performance.md) |
| Known bugs, risks and open items | [docs/bugs.md](docs/bugs.md) |
| Testing: gates, test-first bug fixes, UI tests, screenshots, dev profile and seed data | [docs/testing.md](docs/testing.md) |

Design doc (screens and diagrams): https://claude.ai/artifact/X8rbxTtJneBsPpNxpafQiU

## Ground rules

- **Lightweight first.** GenXRace must not cost AC frame rate. Below-normal process priority, no heavy work on the UI thread, nothing polled faster than it needs to be. See [docs/performance.md](docs/performance.md).
- **Algorithm before AI.** Anything code can work out (corner calls, lap deltas, tyre windows, when to speak) is done in C++. Claude handles lap debriefs and the driver's questions only. Claude is never on the path of a live call.
- **Everything local except Claude.** Audio, raw telemetry and sessions stay on the machine. Only lap summaries and transcribed questions go to Claude, under the user's own login.
- **Read-only on AC.** Never write anything into the Assetto Corsa folder.
- **All cars, classes and tracks.** Never hardcode car or track lists; read them from the install, DLC and mods included.
- **Race engineer switch.** Off means no calls, no push-to-talk, and Claude Code stopped. Lap recording, Review and Sessions keep working.

## Stack

- C++17, Qt 6.8.3 (`C:\Qt\6.8.3\msvc2022_64`): Quick, Controls (Material style), Sql (QSQLITE), Svg, Network. The kit has no Charts, Graphs or Multimedia; do not add them.
- MSVC 14.44 (VS 2022 Build Tools), Windows SDK 10.0.26100, CMake 4.4.4, Ninja 1.13.2.
- SDL3 (joysticks, wheels, button boxes), Win32 Raw Input (keyboards), miniaudio (mic and playback), whisper.cpp `base.en` (speech to text), sherpa-onnx with Kokoro (text to speech).
- Claude Code 2.1.332 at `C:\Users\nacho\.local\bin\claude.exe`, started headless in stream-json mode.

## Build and test

These exist once the matching commit lands:

```powershell
.\build.ps1                 # commit 1: loads vcvars64, configures with Ninja, builds, runs windeployqt
ctest --test-dir build      # commit 1: unit tests and the Qt Quick Test UI suite
.\scripts\test.ps1          # both gates, then where the UI screenshots went
.\scripts\seed-dev.ps1      # the user runs this, never Claude: resets the dev profile and starts GenXRace on it
.\scripts\fetch-deps.ps1    # commit 8: pinned SDL3, miniaudio, sherpa-onnx, whisper.cpp and models
```

`build/`, `third_party/` and `models/` are git-ignored. The repo sits on the OneDrive Desktop, so pause OneDrive sync for `build/`.

Gates: `build.ps1` and `ctest` only. `ctest` includes `tst_ui`, the Qt Quick Test UI suite that stands in for Playwright. There is no CI (no remote) and no pixel comparison of screenshots. Never report a missing gate as passing. How to test, and the bug rule (failing test first), are in [docs/testing.md](docs/testing.md).

Development data: `GenXRace.exe --profile dev` keeps everything in `%LOCALAPPDATA%\GenXRace\profiles\dev\`. Claude never runs `genxrace-seed`, `seed-dev.ps1` or the app on a profile, and never opens a database.

## Project layout (target)

```
CMakeLists.txt  build.ps1  scripts/fetch-deps.ps1, test.ps1, seed-dev.ps1
assets/         genxrace-icon.svg, genxrace-icon-dark.svg, genxrace-app-icon.svg, make-icons.js,
                make-ico.ps1, genxrace.ico, genxrace-app-icon.png, fonts/
engineer/       coaching-rules.md (appended to Claude's system prompt)
qml/            Theme.qml, components/, pages/
src/
  app/          main.cpp, AppController, Settings, DataPaths
  telemetry/    AcSharedMemory.h, TelemetryReader, SessionState
  content/      ContentCatalog, AcJson, SectionsIni, FastLaneAi
  laps/         LapRecorder
  store/        Database, migrations/, SessionStore, ProfileStore, LapSamples, SessionExporter
  seed/         SeedData, Seeder (dev data set; linked by genxrace-seed and the tests only)
  coach/        CornerMap, CoachEngine, SpeechScheduler
  voice/        InputBinder, MicCapture, Transcriber, Speaker
  engineer/     EngineerBridge
tools/seed/     genxrace-seed.exe (dev tool, never shipped)
tests/          Qt Test targets; ui/ (Qt Quick Test); fixtures/ (copies of real AC files, recorded laps)
docs/
```

## Workflow

The user's global flow applies: issue, plan, design doc, approval, then one commit per plan step.

- Git and the tracker are read-only for Claude. Make the edits, then print the exact `git add <paths>` and `git commit -m "..."` for the user, and wait for "next".
- Commit messages: conventional commits, `<type>(<scope>): <description>`, one line, no trailing period.
- No code before the design is approved. If the work needs something the plan did not show, say so first.

## Writing and design rules

- No em dashes and no emojis anywhere: UI text, docs, commits.
- Colours only from `qml/Theme.qml` tokens, mirrored in the Figma collection "genxrace". Icons only from Material Symbols Rounded. Type is Titillium Web.
- UI copy is plain and short. Spoken calls name the corner first and give one action.
- Corner names come from the track's `data/sections.ini`; use them exactly as written there.
