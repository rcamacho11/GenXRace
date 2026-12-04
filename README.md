<div align="center">

<img src="assets/genxrace-app-icon.png" alt="GenXRace app icon: an outline racing helmet on a matcha green square" width="112">

# GenXRace

**A race engineer in your ear for Assetto Corsa.**<br>
It reads the telemetry, calls one fix per corner on the next straight, answers your questions over push-to-talk, and shows you where the time went once you pit.

C++17 · Qt 6 Quick · SQLite · whisper.cpp · Kokoro · Claude

![Status: in development](https://img.shields.io/badge/status-in%20development-4F7A3C)
![Windows](https://img.shields.io/badge/Windows-10%20%7C%2011-0078D4?logo=windows&logoColor=white)
![C++17](https://img.shields.io/badge/C%2B%2B-17-00599C?logo=cplusplus&logoColor=white)
![Qt 6.8](https://img.shields.io/badge/Qt-6.8-41CD52?logo=qt&logoColor=white)
![SQLite](https://img.shields.io/badge/SQLite-STRICT%20tables-003B57?logo=sqlite&logoColor=white)
![CMake](https://img.shields.io/badge/CMake-Ninja-064F8C?logo=cmake&logoColor=white)
![Tests](https://img.shields.io/badge/tests-12%20Qt%20Test%20targets%20%C2%B7%207%20UI%20suites-7FA86A)
![Local first](https://img.shields.io/badge/audio%20and%20telemetry-stay%20local-8E7CC3)
![License: MIT](https://img.shields.io/badge/license-MIT-blue)

[Overview](#overview) · [Screens](#screens) · [How it works](#how-it-works) · [Data model](#data-model) · [Design](#design) · [Quick start](#quick-start) · [Testing](#testing) · [Design notes](#design-notes-and-limitations) · [Wiki](https://github.com/rcamacho11/GenXRace/wiki)

</div>

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/assets/readme/screens/review-dark.png">
    <img src="docs/assets/readme/screens/review-light.png" alt="GenXRace Review page: best lap, theoretical best, average and consistency tiles, a lap times chart, a speed trace against the best lap named by corner, and the track map" width="100%">
  </picture>
</p>

---

## Overview

Sim racers get faster with a coach, but a coach is either a person you pay or a wall of graphs you read after the session. GenXRace sits between the two: it watches every corner while you drive, works out where you lost time against your own best lap, and tells you one thing to change, by name, before you reach the next braking zone.

| | |
|---|---|
| **What it is** | A lightweight Windows desktop app that turns Assetto Corsa telemetry into spoken, corner-by-corner coaching and a post-session review |
| **Who it's for** | Assetto Corsa drivers who want to find time on their own, from first track days to league racers, without a human coach or a data engineer |
| **What you hear** | "Bus Stop: brake 8 metres later." Corner name first, one action, one number. Never under braking |
| **What you can ask** | Hold any wheel, button box, controller or keyboard button and ask: "Why am I slow out of La Source?" |
| **Where it runs** | Entirely on your PC. Speech in and out are local models; only short lap summaries and your typed-out questions go to Claude, under your own login |
| **Cars and tracks** | All of them. Read from your install at runtime, DLC and mods included. Nothing is hardcoded |
| **Cost to your frame rate** | Measured at 0.09 % of total CPU on track, at below-normal priority |
| **Tested** | 12 Qt Test targets, including a simulated Assetto Corsa that drives three laps of Spa, plus a Qt Quick Test UI suite at three window sizes in light and dark |

### The design question

> How do you give a driver useful coaching at 250 km/h without distracting them, without costing the game frame rate, and without sending their data anywhere?

Three answers shaped everything else:

1. **Algorithm before AI.** Anything code can work out (corner calls, lap deltas, tyre windows, when it is safe to speak) is done in C++ and is deterministic. Claude is never on the path of a live call; it writes the lap debrief and answers open questions. If Claude is slow or offline, coaching still works.
2. **The driver is not looking.** Everything important is spoken. The screen is for between runs.
3. **Lightweight first.** One telemetry thread at 60 Hz on track and 0.5 Hz in the menus, no polling faster than it needs, no heavy work on the UI thread, writes only at lap end.

## Features

| Feature | Status |
|---|---|
| Finds the Assetto Corsa install through Steam, reads every car, track, layout and corner name | Done |
| Live timing: current, last, best and theoretical best lap, sectors, tyres, session strip | Done |
| Laps recorded every 5 metres and saved to a local SQLite history | Done |
| Corner analysis against your best lap: brake point, release, minimum speed, throttle, coasting, lockups, wheelspin, gear | Done |
| Racing line check against the track's AI line at turn-in, apex and exit | Done |
| Spoken calls with Kokoro text to speech, only on a straight with 3 s before the next braking zone | Done |
| Push-to-talk on any button of any device, transcribed locally with whisper.cpp | Done |
| Lap debriefs and answers from Claude, with the driver's history and goals as context | Done |
| Session review: lap chart, speed, brake and throttle traces, coloured track map, "where the time went" table | Done |
| Sessions list, notes, driver profile and goals, CSV export, delete | Done |
| Light and dark theme that follows Windows | Done |
| Frame rate and idle CPU measured with Assetto Corsa running | Next |
| Installer and signed release | Planned |

## Screens

Captured by the Qt Quick Test UI suite on its seeded dev data set (`ctest --test-dir build -R tst_ui`).

<table>
  <tr>
    <td width="50%"><img src="docs/assets/readme/screens/live-light.png" alt="Live page waiting for Assetto Corsa, with the race engineer switch on"></td>
    <td width="50%"><img src="docs/assets/readme/screens/review-default-map.png" alt="Review page scrolled to the track map, a corner selected with its time and data"></td>
  </tr>
  <tr>
    <td align="center"><b>Live</b>: timing, sectors, tyres, the engineer feed and push-to-talk</td>
    <td align="center"><b>Track map</b>: every corner coloured against your best, with what the engineer said</td>
  </tr>
  <tr>
    <td width="50%"><img src="docs/assets/readme/screens/sessions-light.png" alt="Sessions page listing saved sessions with track, car, class and best lap"></td>
    <td width="50%"><img src="docs/assets/readme/screens/settings-light.png" alt="Settings page with push-to-talk, microphone, voice, engineer and Assetto Corsa folder"></td>
  </tr>
  <tr>
    <td align="center"><b>Sessions</b>: your history by track and car</td>
    <td align="center"><b>Settings</b>: push-to-talk, voice, engineer, AC folder</td>
  </tr>
</table>

<details>
<summary><b>More screens</b>: dark theme and the race engineer switched off</summary>
<br>
<img src="docs/assets/readme/screens/live-dark.png" alt="Live page in the dark theme">
<img src="docs/assets/readme/screens/live-engineer-off-light.png" alt="Live page with the race engineer switched off and push-to-talk greyed out">
<img src="docs/assets/readme/screens/sessions-dark.png" alt="Sessions page in the dark theme">
<img src="docs/assets/readme/screens/settings-dark.png" alt="Settings page in the dark theme">
</details>

## How it works

### Architecture

Four threads, each with one job. Cross-thread traffic is queued Qt signals carrying small value types, so nothing ever blocks the telemetry thread.

```mermaid
flowchart LR
  AC["Assetto Corsa<br/>shared memory"] -->|60 Hz read-only| T
  subgraph T["Telemetry thread"]
    TR[TelemetryReader] --> SS[SessionState]
    TR --> LR[LapRecorder]
  end
  subgraph A["Analysis thread"]
    CM[CornerMap] --> CE[CoachEngine]
    RL[RacingLine] --> CE
    CE --> SCH[SpeechScheduler]
  end
  subgraph V["Voice thread"]
    IB[InputBinder] --> MIC[MicCapture]
    MIC --> WH["Transcriber<br/>whisper.cpp"]
    SP["Speaker<br/>Kokoro"]
  end
  subgraph M["Main thread"]
    APP[AppController] --> QML["QML pages"]
    EB[EngineerBridge]
    ST[(SessionStore<br/>SQLite)]
  end
  LR -->|lap done| CE
  LR -->|lap done| ST
  SCH -->|one call| SP
  WH -->|question| EB
  CE -->|lap summary| EB
  EB <-->|stream-json| CL["Claude<br/>headless child process"]
  EB -->|debrief, answer| SCH
  TR -->|10 Hz batched| APP
```

### Data flow

What goes where, and what never leaves the machine.

```mermaid
flowchart TB
  D([Driver])
  AC([Assetto Corsa])
  CL([Claude])
  subgraph PC["Your PC"]
    P1["1 Read telemetry<br/>and content"]
    P2["2 Record laps<br/>every 5 m"]
    P3["3 Analyse corners<br/>against best lap"]
    P4["4 Schedule and<br/>speak calls"]
    P5["5 Transcribe<br/>push-to-talk"]
    P6["6 Review and<br/>export"]
    DB[("genxrace.db")]
    INI[("settings.ini")]
  end
  AC -- "shared memory, content files" --> P1
  P1 -- frames --> P2
  P2 -- "lap samples" --> P3
  P2 -- "laps, sectors, tyres" --> DB
  P3 -- "corner results" --> DB
  P3 -- "ranked call" --> P4
  P4 -- "spoken call" --> D
  D -- "voice, held button" --> P5
  P5 -- "question text" --> CL
  P3 -- "lap summary JSON" --> CL
  CL -- "debrief, answer" --> P4
  DB -- "history" --> P6
  P6 -- "charts, CSV" --> D
  INI -. "bindings, voice, AC path" .-> P1
```

Raw telemetry, audio and the database never leave the PC. Claude sees a few hundred bytes per lap.

### A lap, from apex to your ear

```mermaid
sequenceDiagram
  participant AC as Assetto Corsa
  participant TR as TelemetryReader
  participant CE as CoachEngine
  participant SCH as SpeechScheduler
  participant SP as Speaker
  participant EB as EngineerBridge
  participant CL as Claude
  AC->>TR: physics and graphics pages, 60 Hz
  TR->>CE: cornerDone(lap, corner, samples)
  CE->>CE: measure against best lap, rank causes
  alt lost 0.05 s or more
    CE->>SCH: enqueue("Bus Stop: brake 8 metres later.")
    loop every 100 ms
      SCH->>SCH: braking? steering over 30 deg? under 3 s to next brake zone?
    end
    SCH->>SP: speak, on the straight
  end
  TR->>CE: lapCompleted(lap)
  CE->>EB: lap summary JSON
  EB->>CL: stdin, stream-json
  CL-->>EB: "Two sentences, one priority"
  EB->>SCH: debrief, spoken on the next straight
```

### Session state

```mermaid
stateDiagram-v2
  [*] --> WaitingForAc
  WaitingForAc --> InMenu: shared memory appears
  InMenu --> InPits: session loads
  InMenu --> Replay
  Replay --> InMenu
  InPits --> OutLap: leave the pit lane
  OutLap --> FlyingLap: cross the line
  FlyingLap --> FlyingLap: lap done, recorded
  FlyingLap --> InPits: pit lane
  FlyingLap --> Paused
  Paused --> FlyingLap
  InPits --> InMenu: back to menu
  InMenu --> WaitingForAc: AC closed
  note right of FlyingLap: calls only here, with the race engineer on
```

The Claude connection has its own states (Off, Starting, Ready, Busy, Restarting with 2, 4, 8 s backoff, Needs login). The race engineer switch moves any of them to Off and stops the process.

### Core classes

```mermaid
classDiagram
  class TelemetryReader {
    +start()
    +stop()
    +setDeltaReference(LapSamples)
    lapCompleted(LapRecord)
    cornerDone(lapNo, corner, samples)
  }
  class LapRecorder {
    +reset(trackLengthM, sectorCount)
    +currentLapNo() int
  }
  class ContentCatalog {
    +car(carId) CarInfo
    +layout(trackId, layout) LayoutInfo
    +fastLanePath(trackId, layout) QString
  }
  class CornerMap
  class RacingLine
  class CoachEngine {
    +setCorners(CornerMap)
    +setProfile(CoachProfile)
    +measure(lap, corner) CornerMetrics
    +analyzeCorner(lap, reference, corner) CornerAnalysis
  }
  class SpeechScheduler {
    +enqueue(SpeechItem) id
    +tick(DriveState) SpeechItem
    +setEnabled(bool)
  }
  class Speaker {
    +warmUp() bool
    +unload()
  }
  class Transcriber {
    +transcribe(samples) QString
  }
  class InputBinder {
    +beginCapture()
    +setBinding(InputBinding)
  }
  class EngineerBridge {
    +setEnabled(bool)
    +setContext(QJsonObject)
    +send(kind, text, meta)
    +restart()
  }
  class SessionStore {
    +addLap(sessionId, LapRecord)
    +addCall(sessionId, Call)
    +sessions() List~SessionSummary~
    +sessionDetail(id) SessionDetail
  }
  TelemetryReader *-- LapRecorder
  ContentCatalog ..> CornerMap : sections.ini
  ContentCatalog ..> RacingLine : fast_lane.ai
  CoachEngine o-- CornerMap
  CoachEngine ..> RacingLine
  CoachEngine ..> SpeechScheduler : CoachCall
  SpeechScheduler ..> Speaker
  InputBinder ..> Transcriber
  Transcriber ..> EngineerBridge : question
  EngineerBridge ..> SpeechScheduler : reply
  TelemetryReader ..> SessionStore : LapRecord
```

<details>
<summary><b>What GenXRace sends Claude</b>: one lap summary</summary>
<br>

```json
{"type":"lap","lap":7,"time_ms":139877,"best_ms":139412,"sectors_ms":[42310,63020,34547],
 "corners":[{"name":"Bus Stop","lost_s":0.21,"cause":"brake_point","detail":"braked 8 m before best lap"}],
 "tyres":{"FL":{"core_c":94,"psi":28.1,"wear":0.96},"FR":{"core_c":87,"psi":27.6,"wear":0.97}},
 "calls_spoken":["Bus Stop: brake 8 metres later."],
 "ask":"Short spoken debrief, 2 sentences max, one priority for next lap."}
```

Claude runs headless with no tools, a fixed system prompt of coaching rules ([`engineer/coaching-rules.md`](engineer/coaching-rules.md)), and no session persistence. Details in the [AI page](docs/ai.md).
</details>

## Data model

One SQLite file per profile, `STRICT` tables, foreign keys on, WAL mode. Written at session start, once per lap in one transaction, and at session end. Never per tick. Personal bests are views over `laps`, so deleting a session can never leave a stale best behind.

```mermaid
erDiagram
  cars ||--o{ sessions : "driven in"
  track_layouts ||--o{ sessions : "driven at"
  track_layouts ||--o{ corners : has
  sessions ||--o{ laps : contains
  sessions ||--o{ calls : "said in"
  laps ||--o{ lap_sectors : splits
  laps ||--o{ lap_tyres : "per wheel"
  laps ||--|| lap_samples : "every 5 m"
  laps ||--o{ corner_results : measured
  corners ||--o{ corner_results : at
  laps |o--o{ calls : about
  corners |o--o{ calls : about
  cars |o--o{ goals : "applies to"
  track_layouts |o--o{ goals : "applies to"
  corners |o--o{ goals : "applies to"

  cars { TEXT car_id PK
         TEXT name
         TEXT brand
         TEXT car_class }
  track_layouts { INTEGER id PK
                  TEXT track_id
                  TEXT layout
                  REAL length_m }
  corners { INTEGER id PK
            INTEGER track_layout_id FK
            INTEGER corner_no
            TEXT name
            TEXT source }
  sessions { INTEGER id PK
             TEXT car_id FK
             INTEGER track_layout_id FK
             TEXT session_type
             INTEGER started_at
             INTEGER engineer_on }
  laps { INTEGER id PK
         INTEGER session_id FK
         INTEGER lap_no
         INTEGER time_ms
         INTEGER valid }
  lap_sectors { INTEGER lap_id PK
                INTEGER sector_no PK
                INTEGER time_ms }
  lap_tyres { INTEGER lap_id PK
              TEXT wheel PK
              REAL core_avg_c
              REAL psi_avg }
  lap_samples { INTEGER lap_id PK
                REAL step_m
                BLOB data }
  corner_results { INTEGER lap_id PK
                   INTEGER corner_id PK
                   INTEGER time_lost_ms
                   REAL brake_point_m
                   TEXT cause }
  calls { INTEGER id PK
          INTEGER session_id FK
          TEXT source
          TEXT kind
          TEXT text }
  driver_profile { INTEGER id PK
                   TEXT display_name
                   TEXT experience }
  goals { INTEGER id PK
          TEXT focus
          TEXT title
          TEXT status }
```

Views: `v_personal_best`, `v_best_sectors`, `v_theoretical_best`. Full schema, migrations, delete, export and what Claude is allowed to see from history: [database page](docs/database.md).

## Design

Modern and calm, in the spirit of an F1 timing page, in a light matcha pastel with a matching grey, and a dark theme that follows Windows. Material 3 components, Material Symbols Rounded icons, Titillium Web for all type, tabular figures for every number.

**Colour carries meaning, the same way on every screen:**

| Token | Hex | Means |
|---|---|---|
| `best` | `#8E7CC3` | Session best, lap or sector (the F1 purple, pastel) |
| `good` | `#3E9A72` | Personal best, tyre in its window |
| `warning` | `#C08A2E` | Slower, tyre out of window |
| `critical` | `#C2536A` | Time lost, cut lap |
| `accent` | `#7FA86A` | Matcha: valid laps, the brand |
| `grey` | `#9BA39C` | Comparison trace, live sector |

**The icon** is an outline racing helmet in side view, with one ring of binary on the shell: `01011000`, the letter X in ASCII, twice round.

**Voice rules:** corner name first, one action, one number. Each cause has 3 to 6 wordings so the same advice does not sound the same lap after lap. Every line spoken also lands in the Engineer feed with its source (Coach, Engineer, You), so nothing said is lost.

More in [UI and UX](docs/ui-ux.md) and [frontend](docs/frontend.md).

## Tech stack

| Layer | Choice | Why |
|---|---|---|
| Language | C++17, MSVC 2022 | Predictable cost next to a running game |
| UI | Qt 6.8 Quick, Controls (Material style) | GPU scene graph, declarative QML, light on CPU |
| Charts | Custom `QQuickItem`s on the scene graph | The Qt kit has no Charts module; redraw only on model change |
| Storage | SQLite through Qt Sql, `STRICT` tables, WAL | One local file, no server, typed columns |
| Telemetry | Win32 file mappings, read-only | Assetto Corsa's own shared memory, no plugin in the game folder |
| Input | SDL3 (wheels, button boxes, controllers), Win32 Raw Input (keyboards) | Push-to-talk on any button, survives replugging |
| Audio | miniaudio | Mic capture and playback in one header, no Qt Multimedia |
| Speech to text | whisper.cpp `base.en` | Local, private, about 2.7 s cold |
| Text to speech | Kokoro through sherpa-onnx | The most natural local voice; first piece in about 0.95 s |
| Engineer | Claude, headless in stream-json mode | Judgement across laps; never on the live path |
| Build | CMake, Ninja, PowerShell scripts | One command build and deploy |

## Quick start

### Prerequisites

- Windows 10 or 11 with [Assetto Corsa](https://store.steampowered.com/app/244210/) (the original) installed through Steam
- Visual Studio 2022 Build Tools (MSVC 14.44, Windows SDK 10.0.26100)
- Qt 6.8.3 for `msvc2022_64` (Quick, Controls, Sql, Svg, Network)
- CMake 4.4 or later and Ninja on `PATH`
- Optional: the [Claude Code CLI](https://docs.claude.com/en/docs/claude-code/overview), signed in, for lap debriefs and push-to-talk answers

### Build and run

```powershell
git clone https://github.com/rcamacho11/GenXRace.git
cd GenXRace
.\scripts\fetch-deps.ps1    # once: SDL3, miniaudio, whisper.cpp, sherpa-onnx and the voice models
.\build.ps1                 # Release build into build\, Qt runtime deployed next to GenXRace.exe
.\build\GenXRace.exe
```

Without `fetch-deps.ps1` the app still builds and runs: voice and push-to-talk switch themselves off and Settings names what is missing. Without Claude, corner calls still work; debriefs and answers say "Needs login".

### Use it

1. Start GenXRace, then Assetto Corsa. The Live page picks the session up by itself.
2. In **Settings**, next to Push-to-talk press **Change** and push the wheel or button-box button you want for push-to-talk.
3. Drive. After your first clean lap, calls start on the straights.
4. Hold push-to-talk and ask anything: "What should I change at Eau Rouge?"
5. Pit and open **Review** to see the laps, the traces against your best and the track map, corner by corner.

### Install

```powershell
.\scripts\package.ps1 -Shortcut
```

Builds Release and puts a self-contained copy in `%LOCALAPPDATA%\Programs\GenXRace` (Qt runtime, SDL3, sherpa-onnx, the whisper and Kokoro models; about 570 MB) with a desktop shortcut. `-Dest <folder>` puts it elsewhere.

<details>
<summary><b>Build options and the dev profile</b></summary>
<br>

```powershell
.\build.ps1 -Config Debug   # Debug build
.\build.ps1 -Clean          # remove build\ first
.\scripts\seed-dev.ps1      # reset %LOCALAPPDATA%\GenXRace\profiles\dev\ with sample data and start GenXRace on it
.\build\GenXRace.exe --profile dev
```

`--profile <name>` keeps everything in its own folder, so you can work with data on every screen without touching your real history. If the repo sits in a OneDrive folder, pause sync while building so `build\` is not uploaded.

After changing the icon, regenerate the SVGs, `genxrace.ico` and the PNG:

```powershell
node assets\make-icons.js
powershell -File assets\make-ico.ps1
```

Material Symbols Rounded is cut from the 15 MB variable font to its default instance (1.8 MB, every ligature kept):

```powershell
python -m fontTools.varLib.instancer "MaterialSymbolsRounded[FILL,GRAD,opsz,wght].ttf" FILL=0 wght=400 GRAD=0 opsz=24 -o assets\fonts\MaterialSymbolsRounded.ttf
```
</details>

## Testing

```powershell
ctest --test-dir build      # unit tests, the live path against a simulated AC, and the UI tests
.\scripts\test.ps1          # build, then ctest, then where the screenshots went
.\build\engineer-check.exe  # hand check: one lap summary to the real Claude and its debrief
```

- **Unit:** 12 Qt Test targets covering content parsing (against copies of real AC files, including a `ui_car.json` with raw line breaks), lap resampling, corner metrics and calls, racing line, the database and migrations, export, voice budgets and the Claude bridge with a fake process.
- **Live path:** `tst_live` writes Assetto Corsa's real shared memory names and drives three laps of Spa through the whole pipeline in about 90 seconds.
- **UI:** `tst_ui` (Qt Quick Test) clicks and keys through every page on seeded data and checks at three window sizes that no text is cut short and nothing spills out of its card. It saves the screenshots above.
- **Bugs get a failing test first,** then the fix.

Not automated yet, and listed as such: frame rate and idle CPU with Assetto Corsa running. See [testing](docs/testing.md) and [performance](docs/performance.md).

## Performance

| Measure | Budget | Measured |
|---|---|---|
| CPU on track, backend | under 2 % | 0.09 % of total CPU (16 logical processors), `tst_live` at 60 Hz |
| Kokoro first call, model load included | | 4.7 s for 2.3 s of speech |
| Kokoro cached call | under 20 ms | under 1 ms |
| whisper first question, model load included | | 2.7 s |
| Claude lap debrief | | 8.3 s, off the live path |
| AC frame rate with and without GenXRace | within 1 fps | not measured yet |
| RAM without voice models | under 120 MB | not measured yet |

## Project layout

```text
GenXRace/
├── src/
│   ├── app/          main, AppController, DataPaths, chart and track map items
│   ├── telemetry/    shared memory structs, TelemetryReader, SessionState
│   ├── content/      ContentCatalog, AcJson, SectionsIni, FastLaneAi
│   ├── laps/         LapRecorder
│   ├── coach/        CornerMap, RacingLine, CoachEngine, SpeechScheduler
│   ├── voice/        InputBinder, AudioIo, Transcriber, Speaker
│   ├── engineer/     EngineerBridge, EngineerStream
│   ├── store/        Database, migrations, SessionStore, SessionExporter
│   └── seed/         dev data set for the tests and the dev profile
├── qml/              Main, Theme, components/, pages/
├── engineer/         coaching-rules.md, the engineer's system prompt
├── tests/            Qt Test targets, ui/ (Qt Quick Test), fixtures/ (real AC files)
├── tools/            genxrace-seed, engineer-check
├── scripts/          fetch-deps, test, seed-dev, package
├── assets/           icons, fonts
└── docs/             the wiki source
```

## Design notes and limitations

- **Calls are code, not a model.** The same lap gives the same call every time, which makes it testable and instant. Claude adds judgement on top and can be switched off without losing coaching.
- **Read-only on the game.** GenXRace never writes into the Assetto Corsa folder and needs no in-game app or plugin.
- **The first lap has no reference.** Until you set a clean lap, the AI racing line gives braking zones and the line, not speeds.
- **Windows only.** Assetto Corsa's shared memory and the input stack are Win32.
- **Known gaps:** frame rate and idle CPU still need a measured run with the game open; there is no CI yet. Tracked in [bugs and risks](docs/bugs.md).

## Documentation

The full docs live in the [wiki](https://github.com/rcamacho11/GenXRace/wiki) and in [`docs/`](docs): [backend](docs/backend.md) · [frontend](docs/frontend.md) · [AI and voice](docs/ai.md) · [database](docs/database.md) · [race knowledge](docs/race-knowledge.md) · [UI and UX](docs/ui-ux.md) · [performance](docs/performance.md) · [testing](docs/testing.md) · [bugs and risks](docs/bugs.md) · [plan](docs/plan.md)

## License

[MIT](LICENSE). Bundled fonts keep their own licenses: Titillium Web under the SIL Open Font License 1.1 ([`assets/fonts/OFL-TitilliumWeb.txt`](assets/fonts/OFL-TitilliumWeb.txt)) and Material Symbols Rounded under Apache 2.0 ([`assets/fonts/LICENSE-MaterialSymbols.txt`](assets/fonts/LICENSE-MaterialSymbols.txt)). Assetto Corsa is a trademark of Kunos Simulazioni; GenXRace is an independent project and is not affiliated with it.
