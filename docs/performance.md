# Performance

GenXRace runs beside a sim that needs every frame. The rule: no measurable cost to Assetto Corsa.

## Budgets

| Measure | Budget | How it is checked |
|---|---|---|
| AC frame rate | Within 1 fps of running without GenXRace, same car, track and lap | AC's own FPS counter or a frame-time capture, 3 laps each way |
| AC frame rate, HUD on | Within 1 fps of the HUD off, same car, track and lap | Same, 3 laps with the HUD on and 3 with it off |
| GenXRace CPU, on track | Under 2% average of total CPU | Windows Performance Monitor, `% Processor Time` for GenXRace.exe over 5 minutes |
| GenXRace CPU, idle (AC closed) | Under 0.2% | Same counter, 5 minutes |
| RAM, without voice models loaded | Under 120 MB | Task Manager, private working set |
| RAM, with whisper and Kokoro loaded | Under 600 MB | Same |
| Telemetry to screen | Under 1 s from leaving the pits | Stopwatch against the AC HUD |
| Corner call delivery | Spoken on the first straight of 3 s or more after the corner | By ear, checked on Spa |

Numbers are recorded in the README in commit 12. A budget that is missed is reported as missed.

## How it stays light

- **Native and small.** C++ and Qt Quick, no browser engine. Qt Charts, Graphs and Multimedia are not used; charts are custom scene graph items and audio is miniaudio.
- **Priority.** The whole process runs at below-normal priority, so AC wins any contention.
- **Polling.** Shared memory is read at 60 Hz only while AC's status is LIVE; 0.5 Hz otherwise. A tick is a memcpy of a few KB and a `packetId` check.
- **UI.** Live values reach QML at most 10 times a second in one batched change. Nothing is pushed while the window is minimised or hidden. Charts redraw only when their data changes.
- **HUD.** Off by default. When on, one batched `hud` change at 10 Hz, traces cut to 300 points a lap, the best lap rebuilt only when it changes, the next corner found by binary search. Its window takes no input and no focus, so AC is never interrupted.
- **Storage.** SQLite writes once per lap, in WAL mode. Lap samples are packed floats, compressed.
- **Analysis.** Event driven: corner exit and lap end, not every tick. The speech scheduler tick (100 ms) is a few comparisons.
- **Voice models.** whisper.cpp loads on the first push-to-talk press, not at start-up. Kokoro loads, and runs one short warm-up phrase, when the race engineer switch turns on (or at start-up with the switch on), so the first call is not slowed by about 4 s of loading; it is freed when the switch goes off. Both run with a capped thread count (2 threads), and only while transcribing or speaking.
- **Claude Code.** A separate process that idles between messages. With the race engineer switched off it is not running at all.
- **No polling for input.** SDL3 joystick events and Raw Input deliver button presses as events.

## Code rules

### Big O and nested loops

- Anything on the telemetry tick, the speech scheduler tick or a corner exit is O(1) or O(corners), never O(samples).
- No nested loops over samples. A lap at 60 Hz is about 8,000 samples per channel; comparing two laps sample by sample in a double loop is 64 million steps. Walk both laps once by distance with two indexes instead (O(n)).
- Lookups by corner, car or track go through a hash map or an index built once at load, not a linear search inside a loop.
- Track position to corner: build the corner table sorted by distance once per track, then binary search (O(log n)) or advance a cursor as the car moves.
- Chart data is downsampled to the pixel width once when the data changes, not per frame.
- Content scans (cars, tracks, mods) run once on a worker thread and are cached; no rescan per page open.
- Any loop whose size depends on user data (sessions, laps, mods) gets a note in review with its complexity.

### Memory

- RAII everywhere: Qt parent ownership, `std::unique_ptr`, no bare `new` without an owner, no manual `delete`.
- Buffers on the hot path (telemetry ring, sample capture, audio) are allocated once and reused; no allocation per tick.
- Lap sample buffers are released once the lap is written. Review loads one session's samples at a time and frees them on page leave.
- whisper and Kokoro contexts are freed when the race engineer switch goes off.
- `EngineerBridge` keeps a bounded message history; the Engineer feed is capped (for example the last 200 lines).
- QML: no growing JavaScript arrays bound to models; delegates are reused by views; Loaders unload pages that are not shown.
- Leak check: RAM after 1 hour on track and after 20 Review page opens must be within 10% of the 10-minute reading. Debug builds run with the MSVC CRT leak report on exit; any reported leak is a bug in [bugs.md](bugs.md).

### Queries

- Every query is a prepared statement, prepared once and reused, with bound values. No string-built SQL.
- Writes are batched in one transaction per lap (see [database.md](database.md)); never one transaction per row.
- Every `WHERE`, `JOIN` and `ORDER BY` used by a page is covered by an index in [database.md](database.md). New queries are checked with `EXPLAIN QUERY PLAN`; a `SCAN` on `laps`, `lap_samples` or `corner_results` is a bug.
- No N+1: a list page loads its rows in one query with a join, not one query per row.
- Select only the columns a page shows. Lap sample blobs are read only by Review, never by list pages.
- Lists page with `LIMIT` and a keyset (`started_at < ?`), not `OFFSET`.
- No database work on the UI thread.

### Claude: prompt size, thinking and reply length

Claude is off the live path, but a slow or wordy reply still arrives late on track and costs the user's usage.

- **Small input.** GenXRace sends lap summaries, never raw samples. The context message is sent once per session, not with every lap. A lap summary stays under about 1 KB of JSON: the top 3 corners by time lost, not every corner.
- **No heavy thinking.** Debriefs and questions are short lookups over a summary, not reasoning problems. The engineer runs with extended thinking off and the lowest effort the installed Claude Code allows. The exact flag or setting is confirmed against `claude --help` for 2.1.332 in commit 7 and written into [ai.md](ai.md); none is invented here.
- **Short replies.** Every request carries the length limit in `ask` (for example "2 sentences max"), and `coaching-rules.md` repeats it: spoken replies are 1 to 2 sentences, about 30 words, one action. No lists, no preamble, no restating the data.
- **Hard cap in code.** `EngineerBridge` cuts a reply at 2 sentences before it goes to the speech queue, whatever Claude returns, and logs the overrun.
- **Bounded context.** `--no-session-persistence`, and the bridge restarts the engineer at session end so history does not grow across sessions.
- **Measured.** Commit 12 records time from lap end to the first spoken word of the debrief, and reply length in words, over 10 laps. Budget: under 8 s and under 35 words on average. A miss is reported as a miss.

## Things to watch

- whisper.cpp and Kokoro inference spike CPU for well under a second. They happen on straights (calls) or right after the button is released. Capping threads keeps them off AC's main cores in practice, and commit 12 measures fps during a spoken call.
- `windeployqt` output size: keep only the QML modules used.
- OneDrive syncing `build/` slows builds and can lock files. Pause sync for that folder.
