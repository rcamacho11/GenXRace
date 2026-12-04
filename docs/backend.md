# Backend (C++ core)

Everything that is not drawing or speech-model inference: reading AC, recording laps, storing sessions, and working out coaching calls. C++17 on Qt Core, no extra Qt modules beyond Sql.

## Threads

| Thread | Owns | Rate |
|---|---|---|
| Telemetry | `TelemetryReader`, `LapRecorder`, `TyreMonitor`, `SessionState` | 60 Hz while AC status is LIVE, 0.5 Hz otherwise |
| Analysis | `CornerMap`, `CoachEngine`, `SpeechScheduler` | Event driven: corner exit and lap end; scheduler ticks every 100 ms |
| Voice | `InputBinder`, `MicCapture`, `Transcriber`, `Speaker` | Idle until a button press or a call to speak |
| Main | `EngineerBridge`, `SessionStore`, `Settings`, QML | UI and process I/O |

Cross-thread traffic uses queued Qt signals with small value types. Nothing blocks the telemetry thread.

The process runs at `BELOW_NORMAL_PRIORITY_CLASS`, set at start-up.

## Assetto Corsa install (`ContentCatalog`)

Finding the folder, in order (startup diagram in the design doc):
1. `settings.ini` value `ac/installPath`.
2. Steam path from `HKCU\Software\Valve\Steam` (`SteamPath`), then every library listed in `steamapps\libraryfolders.vdf`, looking for `steamapps\common\assettocorsa`.
3. Otherwise the Settings page asks the user to Browse.

Found on this machine: `C:\Program Files (x86)\Steam\steamapps\common\assettocorsa`, 180 car folders, 21 track folders.

What is read, once per session and cached:

| File | Fields used | Notes |
|---|---|---|
| `content/cars/<car>/ui/ui_car.json` | `name`, `brand`, `class`, `tags`, `specs` | Not strict JSON: some files hold raw line breaks inside strings (the Abarth 500 EsseEsse). `AcJson` repairs control characters before parsing |
| `content/tracks/<track>/ui/[<layout>/]ui_track.json` | `name`, `length`, `country`, `run` | Layout folders exist for multi-layout tracks, for example `ks_brands_hatch/gp` and `ks_brands_hatch/indy` |
| `content/tracks/<track>/[<layout>/]data/sections.ini` | `[SECTION_n]` `IN`, `OUT`, `TEXT` | Corner names by normalised lap position. Present in 35 track or layout folders. Spa: `La Source` 0.038 to 0.068 |
| `content/tracks/<track>/[<layout>/]ai/fast_lane.ai` | Header (version 7, point count), points (position, distance) and per-point extra data | The AI racing line. Used as a first-lap reference and to find braking zones when `sections.ini` is missing |
| `content/weather/<preset>` | Folder name only | 7 visual presets, no rain. No Custom Shaders Patch installed |

Class detection: the `class` field is only `race` (75) or `street` (103), so the class shown to the driver comes from tags: `gt3`, `#gte-gt3`, `#gt4`, `gt2`, `lmp1`, `#lmp1`, `#lmp3`, `prototype c`, `#f138`, `#sf15t`, `vintage`, `#drift`, falling back to `class`.

The car and track ids come from `acpmf_static` (`carModel`, `track`, `trackConfiguration`) and map onto these folders.

## Telemetry (`TelemetryReader`)

AC publishes three named file mappings. GenXRace opens them read-only (`OpenFileMappingW` with `FILE_MAP_READ`):

| Mapping | Contents | Read |
|---|---|---|
| `Local\acpmf_physics` | Pedals, gear, rpm, speed, g-forces, wheel slip, tyre core temps, pressures, wear, brake temps, tc/abs, air and road temp | Every tick while LIVE |
| `Local\acpmf_graphics` | Status (OFF, REPLAY, LIVE, PAUSE), session type, lap times (ms), sector index, `normalizedCarPosition`, `isInPit`, `isInPitLane`, tyre compound, `surfaceGrip`, wind | Every tick |
| `Local\acpmf_static` | AC and shared memory versions, car model, track, layout, max rpm, sector count, track length | On session start |

- Structs live in `src/telemetry/AcSharedMemory.h` with `#pragma pack(push, 4)`, laid out from the published AC shared memory reference. The AC `sdk` folder ships no header for this, so commit 3 checks each field against the in-game HUD.
- A tick copies the page into a local struct and checks `packetId` to skip unchanged frames.
- When the mappings disappear (AC closed), the reader drops to 0.5 Hz and retries.

## Session state (`SessionState`)

Driven by `graphics.status` and the pit flags. States: Waiting for AC, In menu or replay, In pits, Out lap, Flying lap, Paused, Session review. The full diagram is in the design doc. Calls only happen on a flying lap with the race engineer switched on.

## Lap recording (`LapRecorder`)

- Samples are resampled by distance, every 5 m (about 1400 points at Spa, 7004 m). Distance comes from `normalizedCarPosition * trackLength`, with wrap at the line handled.
- Per sample: speed, throttle, brake, steering, gear, rpm, four tyre core temps and pressures, four wheel slips, world position.
- Lap and sector times come from AC (`iLastTime`, `lastSectorTime`), not from our own clock.
- A lap is invalid when `numberOfTyresOut` exceeds 2 at any point (AC's cut rule) or the lap includes the pit lane.

## Storage (`SessionStore`)

SQLite through Qt Sql at `genxrace.db` in the data folder: `%LOCALAPPDATA%\GenXRace\`, or `%LOCALAPPDATA%\GenXRace\profiles\<name>\` with `--profile <name>` (`DataPaths`). WAL mode. Writes happen at session start, at lap end and at session end, never per tick. Tables, migrations, delete, export and the history sent to Claude are in [database.md](database.md).

Settings are in `settings.ini` in the same data folder (QSettings, INI format): AC path, push-to-talk binding (device GUID and button), microphone, voice, volume, rate, verbosity, race engineer on or off.

## Coaching (`CornerMap`, `CoachEngine`)

- **CornerMap** builds the list of corners for the layout: from `sections.ini` when present, otherwise from braking zones on the `fast_lane.ai` line, named "Turn 1", "Turn 2" and so on.
- **Reference**: the driver's best valid lap in this session for this car and layout. Before one exists, the AI line gives braking zones and the racing line only (not speeds, since the AI is not tuned per driver).
- **Per corner metrics**: brake point (m), peak brake, time from peak to release, minimum speed and where it happens, throttle pick-up point, time to full throttle, coasting time (neither pedal), lockups (wheel slip under braking, only for cars without ABS or with ABS intervening), wheelspin on exit, gear and RPM at the apex, and the limiter under power on the way out.
- **Time lost**: delta time over the corner window against the reference, split across causes by a simple model (for example, an early brake point costs roughly distance over average speed).
- **Calls**: a corner with 0.05 s or more lost gets its top cause turned into one call. Each cause has 3 to 6 wordings (`CoachEngine::wordings`), all giving the same one action and number; one is picked at random each time, so the same advice does not sound the same lap after lap. The detail text for Review and Claude does not change with the wording.
- **Gear**: when the apex gear differs from the best lap's, the call is one gear lower or higher (`gear_down`, `gear_up`); a slow apex in another gear is put down to the gear. With no best lap, RPM decides: under 45 percent of the car's max RPM at the apex is lugging (one lower), the limiter for 15 m under power after the apex is one higher. Without a max RPM from AC there are no RPM gear calls.
- **Racing line** (`RacingLine`): from `fast_lane.ai`, each coached corner gets a turn-in, apex and exit on the AI line (the apex is the AI's slowest point; turn-in and exit are where its curvature falls under 30 percent of the corner's; corners wider than 400 m radius get none). Each lap is measured where it crosses those points, in metres towards the inside of the corner, so left and right never depend on AC's axes. Off means more than 12 percent of the track width (at least 1 m, or 1.5 m with no width): inside at turn-in, wide at the apex, short of the track on exit (`line_turn_in`, `line_apex`, `line_exit`). With a best lap, a line call needs time lost and the lap to be further off than the best lap was; with none, only twice the limit is called. A wide apex in a slow corner is put down to the line. No `fast_lane.ai`, no line calls.
- Thresholds are per class: an ABS car is not coached about lockups the way a non-ABS car is, and downforce cars get less trail-braking advice at high speed.
- All metrics are still computed when the race engineer is off, so Review keeps its "where the time went" table.

## Speech scheduling (`SpeechScheduler`)

Checked every 100 ms on the analysis thread:
1. Nothing queued, or the race engineer is off: idle.
2. Braking, or steering above 30 degrees: wait.
3. Less than 3 s to the next braking zone (from the reference lap's speed profile): wait. A call older than one lap is dropped.
4. Otherwise speak one call.

Push-to-talk answers skip rule 3 but still wait out braking.

## Tests

Qt Test targets under `tests/`, run by `ctest`:
- Content: Spa `sections.ini`, the Abarth `ui_car.json` with raw line breaks, Brands Hatch layouts, a `fast_lane.ai` header.
- Laps: resampling and lap split on a recorded fixture.
- Coach: fixture laps with a known early brake point and a known slow release produce exactly the expected call.
