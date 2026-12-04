# Bugs, risks and open items

All 12 plan steps were built on 2026-11-29 and both gates pass. Below: what only a person with Assetto Corsa can still check, assumptions made in code, bugs found while building, problems found while planning, and open items.

## Still to check by hand with Assetto Corsa

| Item | Why it matters | Where |
|---|---|---|
| Shared memory offsets against the HUD (lap time, speed, gear, tyre temperatures) | The layout comes from the published reference; `tst_live` only proves GenXRace reads what it writes | `src/telemetry/AcSharedMemory.h` |
| Steering in degrees | `steerAngle` is read as -1 to 1 and turned into wheel degrees with a 900 degree lock; the 30 degree speech rule depends on it | `SharedMemoryReader.cpp` |
| Wheel slip limits for lockups and wheelspin (0.4 for 3 points) | Tuned on generated laps, not real ones | `CoachEngine.cpp` |
| Racing line checks (turn-in and exit at 30 percent of the apex curvature, off at 12 percent of the track width) | Tuned on the Spa AI line with laps moved off it on purpose, not on real laps. Mod tracks with a poor AI line give poor line calls | `RacingLine.cpp` |
| RPM gear limits (lugging under 45 percent of max RPM at the apex, limiter at 97 percent for 15 m) | Chosen without real AC laps; cars with a narrow power band may need other shares | `CoachEngine.h` |
| Tyre wear scale | Read as percent of tread when above 1.5 | `SharedMemoryReader.cpp` |
| Weather preset | Read from `Documents\Assetto Corsa\cfg\race.ini` `[WEATHER_0] NAME`, since the shared memory has none | `AppController.cpp` |
| Speech start time with AC running | Measured on an idle machine: about 0.95 s to the first piece of a new call, under 1 ms from the cache. Kokoro shares the CPU with AC, so check the "Speech started after" log lines during a session | `VoiceWorker.cpp` |
| Words Kokoro's English lexicon does not know | sherpa-onnx 2.x dropped espeak; corner names it does not know may be skipped | `Speaker.cpp` |
| Push-to-talk from a wheel while AC has focus | SDL3 background joystick events are on; needs a real wheel | `InputBinder.cpp` |
| Frame rate, idle CPU and RAM | See the README performance table | |

## Found and fixed while building

| Bug | Fix | Test |
|---|---|---|
| Corners from the AI line found only 2 corners at Spa: the brake and gas fields of `fast_lane.ai` are set on under 2 percent of points | Corners come from speed minima on the AI line (19 at Spa) | `tst_content` cornersFromAiLineWhenNoSections |
| A slow brake release was reported as minimum speed: the release was timed from the first peak point, not from where the brake starts coming off | Release timed from the last point near peak pressure | `tst_coach` slowReleaseGivesReleaseCall |
| The first two 5 m points of a lap that starts on the grid stayed at zero | They copy the first real point | `tst_live` |
| `checked` and `top` QML properties clashed with built-in final properties, so Review did not load | Renamed | `tst_shell` mainWindowLoadsWithoutWarnings |
| The push-to-talk bar read "Hold the f" for a keyboard key | Key name used as it is | by eye |
| GenXRace closed on the first push-to-talk press (access violation in miniaudio's capture thread, crash dumps of 29 Nov 2026): `MicCapture::start` freed the audio context the microphone was opened with | `MicCapture` keeps its context until it is destroyed | `tst_voice` micStartsAndStopsTwice |

## Open items (need the user)

| Item | Status |
|---|---|
| Approval of the design doc and the 12-commit plan | Built on 2026-11-29 when asked to finish the whole app; commits are left to the user |
| Figma file link, for the design doc's "Open in Figma" button | Waiting |
| Icon sign-off: outline helmet, one circle of X in ASCII binary, matcha tile | Signed off 2026-11-29 |
| Create the repo and branch (the user runs git) | Waiting; commands are in [plan.md](plan.md) |
| Paste the issue, the updated Technical Context and the extra Goal line for the race engineer switch | Waiting |

## Known problems in the tooling

| Problem | Effect | Fix or workaround |
|---|---|---|
| Two copies of the Figma plugin exist (`~/.claude/figma-plugin` and `OneDrive\Documents\figma-plugin`) | The old bridge fails every PNG export with "the bridge did not take it" | Always use `OneDrive\Documents\figma-plugin\run.js`. GenXRace scripts live there |
| VS 2022 Build Tools upgrade through winget failed (exit code 1) | None: MSVC 14.44, `vcvars64.bat` and Windows SDK 10.0.26100 were already installed | No action |

## Risks in the build

| Risk | Where | Mitigation |
|---|---|---|
| Shared memory struct offsets are wrong | `AcSharedMemory.h` | The AC `sdk` folder ships no header. Layout comes from the published reference with `#pragma pack(4)`; commit 3 checks every field against the in-game HUD |
| `ui_car.json` is not strict JSON | `ContentCatalog` | Raw line breaks inside strings are real (Abarth 500 EsseEsse). `AcJson` repairs control characters; a unit test uses that file |
| Mod content with missing or odd files | `ContentCatalog` | Every file is optional; fall back to the folder name and to AI-line corners |
| Tracks without `sections.ini` | `CornerMap` | Only 35 track or layout folders have one. Corners come from `fast_lane.ai` braking zones, named "Turn n" |
| `fast_lane.ai` format differences between versions | `FastLaneAi` | Version 7 seen on Spa. Check the version field and skip unknown versions with a log line |
| Lap distance wrap at the start line | `LapRecorder` | `normalizedCarPosition` jumps from 1 to 0; handled explicitly and unit tested |
| Coaching gives wrong advice | `CoachEngine` | Fixture tests per cause; thresholds per class; Claude reviews patterns over laps |
| Speech during braking | `SpeechScheduler` | Hard rule checked on every tick; tested with a fixture that brakes mid-utterance |
| Claude Code needs a login or changes its flags | `EngineerBridge` | Needs-login state with the fix; flags checked against `claude --help` (2.1.332) |
| A project `CLAUDE.md` leaks into the engineer | `EngineerBridge` | The engineer runs from its own working folder with no tools |
| Push-to-talk keyboard keys while AC has focus | `InputBinder` | Raw Input with `RIDEV_INPUTSINK`; SDL3 background joystick events hint |
| Voice models missing or too slow on this CPU | `Transcriber`, `Speaker` | Feature switches off with a clear message; thread caps; measured in commit 12 |
| OneDrive locks or syncs build output | Repo on the Desktop | `build/` git-ignored and excluded from sync |

## Missing gates (each needs its own issue)

- No CI: there is no remote or pipeline.
- No Playwright: GenXRace is a desktop app, so Qt Quick Test (`tst_ui`) drives the real screens instead. Screenshots are compared with Figma by eye; there is no pixel comparison.
- No canary: local desktop app.
