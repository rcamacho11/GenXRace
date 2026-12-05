# Testing

How GenXRace is tested: the gates, how to add a test, the rule for bugs, fixtures, UI tests, screenshots, and the dev profile with its preloaded data.

## Gates

A step is done only when both gates pass. There are no others. A missing gate is never reported as passing.

| Gate | Command | What it proves |
|---|---|---|
| Build | `.\build.ps1` | The app, the tests and the tools compile with MSVC and `windeployqt` runs |
| Tests | `ctest --test-dir build --output-on-failure` | Every Qt Test and Qt Quick Test target passes |

`.\scripts\test.ps1` runs both gates in order and prints where the screenshots went. `-NoBuild` runs only `ctest`; `-Filter tst_ui` runs one target.

What each test target covers:

| Target | Covers |
|---|---|
| `tst_shell` | Bundled fonts, theme tokens in light and dark, `Main` loads with no QML warnings, the app icon sizes |
| `tst_shell_colorscheme` | The theme follows a colour scheme change; needs the real `windows` platform plugin |
| `tst_datapaths` | The data folder with and without `--profile`, bad profile names refused |
| `tst_store` | The database tests in [database.md](database.md#tests), the lap samples blob, SessionStore and ProfileStore |
| `tst_seed` | `genxrace-seed` gives the same rows every run, covers every screen, refuses the real folder and a profile in use |
| `tst_content` | `AcJson` (the Abarth file), `sections.ini` names and positions, Brands Hatch layouts, classes from tags, Steam libraries, the `fast_lane.ai` header and corners from the AI line |
| `tst_laps` | `LapRecorder`: 5 m resampling, the lap split when AC counts the lap after the line, sector times, the invalid reasons, tyres and fuel per lap, pause and restart |
| `tst_coach` | `CoachEngine`: an early brake point, a slow release and a late throttle each give exactly their call; rewording; lockups only without ABS. `SpeechScheduler`: nothing under braking or steering, the 3 s rule, answers first, one at a time, stale calls dropped, off clears |
| `tst_engineer` | `EngineerStream` framing of Claude Code's stream-json output, the login check, the command line, a missing `claude.exe`. No Claude Code process is started |
| `tst_export` | Delete one and delete all through `SessionStore`, the personal best falling back, export JSON and CSV, export only reads, the history block, notes |
| `tst_voice` | Kokoro says a call and whisper writes it back (skipped without `models\`); warming Kokoro up front; calls split into pieces; the speech budget (first new piece under 1.5 s, cached piece under 20 ms); speech said piece by piece stays open until the last piece; the push-to-talk binding |
| `tst_line` | The racing line on the real Spa AI line: turn-in, apex and exit found in order, track width read, laps driven along the AI line and moved off it measure the right distance and side, line calls with and without a best lap, what Claude gets, no AI line means no line calls |
| `tst_live` | The live path end to end: a simulated AC publishes the three shared memory pages and drives three laps of Spa along the fixture AI line; checks the session, laps, corner results, the call on the lap with an early brake point, and Review opening after the session; the HUD state updating with the main window inactive. Also the HUD on its own: next corner, this lap's trace against the best lap, and the caption timing. The end-to-end run is skipped while AC runs |
| `tst_ui` | Qt Quick Test on the seeded dev data set: clicks and keys through Live, Review, Sessions and Settings, checks each page (switch off state, sessions list, filter, delete, review lap pick and traces, the line close-up, driver and goals, theme, the HUD card; the HUD window: panels per setting, Stacked and Side by side, positions, captions, input and focus flags), checks that at 1180x760 (the smallest window), 1300x820 and the default size no text is cut short, nothing reaches past the page and nothing spills out of its card, saves screenshots |

Not gates, and never reported as passing:
- No CI: there is no remote or pipeline.
- No pixel comparison: screenshots are looked at, not diffed.
- No canary: GenXRace is a local desktop app.

## Adding a Qt Test target

1. Write `tests/tst_<area>.cpp` as a `QObject` with `private slots`, one slot per behaviour. End the file with `QTEST_MAIN(TstArea)` and `#include "tst_<area>.moc"`.
2. Register it in `CMakeLists.txt` with one line: `genxrace_add_test(tst_<area>)`. The function links the UI module and Qt Test, runs the test from `build\tests`, and sets `QT_QPA_PLATFORM=offscreen` and the Qt `PATH`.
3. Build and run it alone: `ctest --test-dir build -R tst_<area> --output-on-failure`.

Rules for every test:
- One behaviour per slot, named for what it proves: `deleteSessionRemovesItsLaps`, not `test3`.
- Use `QCOMPARE` and `QVERIFY2` with a message, so a red run says what was wrong.
- Use data-driven slots (`_data()` with `QTest::addColumn`) for the same check over several inputs, such as the three invalid lap reasons.
- No sleeps. Wait on a condition with `QTRY_VERIFY` or `QSignalSpy::wait`.
- No network, no Claude Code, no microphone, no Assetto Corsa. A test that needs any of these is a hand check, written under "What stays checked by hand".

## Bugs: a failing test comes first

Every bug fix starts with a test that reproduces the bug and fails.

1. **Reproduce** the bug in GenXRace and write down what was done, what happened and what was expected.
2. **Write the test** in the target that owns the code, named for the correct behaviour (`lapWrapAtStartLineKeepsDistance`). Use the smallest input that shows the bug: a fixture file, a recorded lap, or a few rows in a temporary database.
3. **Run it and see it fail.** Report the red `ctest` output before touching the fix. A test that passes on the broken code does not reproduce the bug; rewrite it.
4. **Fix** the code, with nothing else in the change.
5. **Run it and see it pass**, then run the whole suite.
6. The test and the fix go in as two commits: `test(<scope>): reproduce <bug>` and then `fix(<scope>): <bug>`.

A bug that cannot be reproduced gets no fix. A bug only a person can see (a call spoken at the wrong moment on track) gets a hand check written in the issue, and a test as soon as the cause is found in code.

## Fixtures: copies of real files

- Fixtures live in `tests/fixtures/`. Assetto Corsa files go under `tests/fixtures/ac/`, copied from the install with the same relative path, for example `tests/fixtures/ac/tracks/spa/data/sections.ini`.
- Tests and tools read only these copies, never the AC install. GenXRace is read-only on Assetto Corsa.
- Keep the file exactly as AC ships it, oddities included. The Abarth 500 EsseEsse `ui_car.json` has raw line breaks inside strings, and that is the point of having it.
- Corner names in tests are read from the fixture `sections.ini`, never typed into the test.
- Recorded laps (from the lap recorder, plan step 4) go in `tests/fixtures/laps/`.

## Temporary folders, never real data

- Every test that touches files works in a `QTemporaryDir` created in the test and removed after it.
- No test opens `%LOCALAPPDATA%\GenXRace\genxrace.db`, a profile folder, or `settings.ini`.
- `tst_ui` checks that the real `genxrace.db` is unchanged after the run, and fails if it is not.
- Claude never opens a database, not even a dev one. Data fixes are handed over as `.sql` files.

## UI tests with Qt Quick Test

GenXRace is a Qt desktop app, so it uses Qt Quick Test instead of Playwright: the real `Main.qml` runs inside the test process, and the test clicks and types on it the way a driver would.

| Part | Where |
|---|---|
| Runner | `tests/ui/tst_ui.cpp`, `QUICK_TEST_MAIN_WITH_SETUP`. Setup loads the fonts, the Material style and the light scheme, and seeds the dev data set into a temporary `ui-test` profile. QML sees it as `uiProfile` (name, database file, session and lap counts) and the screenshot folder as `shotDir` |
| Tests | `tests/ui/tst_*.qml`, each a `TestCase` with `when: windowShown` |
| Finding items | `findChild(app, "<objectName>")`. The NavRail buttons are `navLive`, `navReview`, `navSessions`, `navSettings`; each page is `LivePage`, `ReviewPage`, `SessionsPage`, `SettingsPage`; the page title is `pageTitle` |
| Input | `mouseClick`, `keyClick`, `keySequence`. Wait with `tryCompare` or `tryVerify`, never `wait()` |
| Checks | `compare` and `verify` on what is shown: text, `visible`, `enabled`, `currentIndex` |

Rules:
- Every control a test touches has an `objectName`. Add one rather than finding items by position or text.
- Test what the driver sees and does, not internal properties that never reach the screen.
- Run light and dark for anything that shows colour.
- `tst_ui` uses the `windows` platform plugin, so a window shows for about 10 seconds during `ctest`. Do not click on it while it runs. A key test calls `app.requestActivate()` and waits for `app.active` first, because Windows sends keys only to the active window.
- `ctest` stops `tst_ui` after 120 seconds, so a stuck window fails the gate instead of hanging it.
- A new screen file needs no registration: every `tests/ui/tst_*.qml` runs. Add `Main { id: app }` and test through `app.contentItem`.

## Screenshots

- `tst_ui` saves every screen, in light and dark, to `build\tests\screenshots\<page>-light.png` and `<page>-dark.png`.
- They are overwritten on every run and never committed (`build/` is git-ignored).
- Look at them after any QML change and compare by eye with the Figma frames. They are not pixel-diffed.

## Dev profile and genxrace-seed

A profile is a separate data folder, so development never touches the real driver's history.

| Command | Data folder |
|---|---|
| `GenXRace.exe` | `%LOCALAPPDATA%\GenXRace\` |
| `GenXRace.exe --profile dev` | `%LOCALAPPDATA%\GenXRace\profiles\dev\`, window title "GenXRace (dev)" |
| `genxrace-seed.exe --profile dev` | Resets `profiles\dev\` to the dev data set |
| `genxrace-seed.exe` with no profile | Refused, exit code 2 |
| `genxrace-seed.exe --profile dev` while GenXRace has it open | Stops, exit code 3, nothing changed |

Profile names use a-z, 0-9 and dash, 1 to 32 characters.

`.\scripts\seed-dev.ps1` seeds the dev profile and starts GenXRace on it. The software engineer runs it; Claude never runs the seeder or the app on a profile.

The seeder:
- Refuses to run with no profile, refuses the real data folder, and stops if GenXRace has the profile's database open.
- Deletes `genxrace.db`, its `-wal`, `-shm` and backups in the profile folder, and keeps `settings.ini`.
- Builds the same rows every run, from `tests/fixtures/ac/`, written through `ProfileStore` and `SessionStore` so the samples blobs, cascades and personal best views are real.

The dev data set:

| Data | What is in it |
|---|---|
| Driver | Profile with a name, experience and notes for the engineer; 5 goals: active, done and dropped, one tied to La Source |
| Cars | Ferrari 488 GT3, Porsche Cayman GT4 Clubsport, Mazda MX5 Cup, Abarth 500 EsseEsse |
| Tracks | Spa; Brands Hatch GP and Indy (one track, two layouts). Every `sections.ini` section is a corner, named exactly as in the file, so "Hawtorns Bend" keeps AC's spelling and the unnamed GP section is "Turn 12" |
| Sessions | 9 over 4 weeks: practice, qualify, race with start and finish positions, hotlap; one with the race engineer off; one with no end time (a crash); one with notes |
| Laps | Sectors, tyres and 5 m samples on every lap; invalid laps for tyres out, pit lane and incomplete; one invalid lap faster than the personal best; two laps tied on time |
| Coaching | Corner results with every cause; calls from the coach, the engineer and the driver, spoken and not |

The laps are generated, not recorded: speed, brake and throttle are shaped by the real corner positions in `sections.ini`, and each lap has one planned mistake so every coaching cause appears. A club GT3 lap of Spa comes out at about 2:16. They are replaced by recorded laps once the lap recorder exists. Car classes come from a small table in `SeedData` until `ContentCatalog` (plan step 2) reads them from the tags.

`tst_ui` and `tst_seed` use the same data set, seeded into a temporary folder.

## What stays checked by hand

These need Assetto Corsa, a wheel, a microphone or Claude Code, so they are checked by a person and written in the issue's verification:
- Live values against the AC HUD (lap time, speed, gear, tyre temperatures).
- Calls spoken on the right straight, and nothing spoken under braking.
- Push-to-talk on a real wheel or button box.
- Claude's debriefs and answers. `build\engineer-check.exe` sends one lap summary to the real Claude Code and prints the debrief and how long it took.
- Frame rate in AC with GenXRace running (see [performance.md](performance.md)).
