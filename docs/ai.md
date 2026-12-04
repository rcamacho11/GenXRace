# AI: Claude Code, speech in, speech out

## Who does what

| Job | Done by | Why |
|---|---|---|
| Corner calls during the lap | `CoachEngine` (C++) | Must be instant and deterministic |
| When to speak | `SpeechScheduler` (C++) | Safety: never during braking |
| Lap deltas, sectors, tyre windows | C++ | Pure arithmetic |
| Lap debrief after each valid lap | Claude Code | Needs judgement across corners and laps |
| Answers to push-to-talk questions | Claude Code | Open-ended |
| Car, track and condition knowledge | Claude Code | General knowledge, labelled as such |
| Speech to text | whisper.cpp, local | Private, no network |
| Text to speech | Kokoro via sherpa-onnx, local | Natural voice, private |

Claude is never on the path of a live call. If Claude is slow, down, or switched off, coaching still works.

## Claude Code (`EngineerBridge`)

Started by GenXRace at launch (when the race engineer switch is on) as a hidden child process:

```
claude -p
  --input-format stream-json
  --output-format stream-json
  --include-partial-messages
  --append-system-prompt-file engineer/coaching-rules.md
  --tools ""
  --strict-mcp-config
  --no-session-persistence
```

- Working directory `%LOCALAPPDATA%\GenXRace\engineer`, so no project `CLAUDE.md` is loaded into the engineer.
- No tools: the engineer only reads what GenXRace sends and replies in text.
- Uses the user's own Claude login. If the login is missing, the bridge shows "Needs login" with the fix.
- `CREATE_NO_WINDOW`, so no terminal appears. The process is a child of GenXRace and ends with it.
- Line-framed JSON on stdin and stdout. Streamed text deltas are collected per message; the final `result` event ends a turn.
- States: Starting, Ready, Busy, Restarting (backoff 2, 4, 8 s), Needs login, Off. The switch moves any state to Off (process stopped) and Off back to Starting.

### What GenXRace sends

At start: a context message.
```json
{"type":"context","car":{"id":"ks_ferrari_488_gt3","name":"Ferrari 488 GT3","class":"GT3","abs":true,"tc":true},
 "track":{"id":"spa","layout":"","name":"Spa","length_m":7004,"corners":["La Source","Eau Rouge","Raidillon","Kemmel Straight"]},
 "conditions":{"weather":"3_clear","air_c":24,"road_c":33,"grip":0.98},
 "session":{"type":"practice","time_left_min":32}}
```

After each valid lap: a lap summary.
```json
{"type":"lap","lap":7,"time_ms":139877,"best_ms":139412,"sectors_ms":[42310,63020,34547],
 "corners":[{"name":"Bus Stop","lost_s":0.21,"cause":"brake_point","detail":"braked 8 m before best lap"}],
 "tyres":{"FL":{"core_c":94,"psi":28.1,"wear":0.96},"FR":{"core_c":87,"psi":27.6,"wear":0.97}},
 "off_line":[{"name":"Bus Stop","turn_in_m":0.4,"apex_m":-2.8,"exit_m":0.6}],
 "calls_spoken":["Bus Stop: brake 8 metres later."],
 "ask":"Short spoken debrief, 2 sentences max, one priority for next lap."}
```

`off_line` (only when there is one) lists corners where the car was off the AI racing line: metres from it at turn-in, apex and exit, positive towards the inside of the corner. Claude uses it in the debrief and for questions about the line; the live line calls come from `CoachEngine`, never from Claude.

Push-to-talk: the transcribed question plus a live snapshot (lap, position on track, last call, tyres).

### What Claude sends back

Plain text, written to be spoken: short sentences, corner name first, one action, numbers in metres, km/h and degrees. Replies go into the speech queue, so they are spoken on the next straight, and are also shown in the Engineer feed.

## Coaching rules (`engineer/coaching-rules.md`)

Written in commit 7 and reviewed before Claude is wired in. Outline:

- **Priorities**: one change at a time, biggest gain first, no more than one call per corner per lap, never during a braking zone.
- **Braking**: brake point from a repeatable marker; peak pressure early; progressive release into the apex (trail braking), more in cars that need rotation, less in high-downforce cars at speed; with ABS, brake at the edge of ABS, not deep in it.
- **Corner**: minimum speed and where it happens; late apex for slow corners onto straights; over-slowing then early throttle means entry was too cautious, so build entry speed gradually.
- **Exit**: time to full throttle matters more than top speed; roll on as the steering unwinds; wheelspin or TC intervention means too much too soon.
- **Consistency**: lap spread and repeatable reference points come before chasing tenths.
- **Tyres**: temperature and pressure windows per class and how to bring a hot tyre back. GT3 hot pressures around 27 to 28 psi are a starting window for Claude to refine per car.
- **Endurance**: lift and coast when fuel or tyres matter; traffic.
- **Knowledge**: Claude may use what it knows about the car, track and conditions, but says when advice is general rather than from this driver's data.

Sources read while planning: [Trail braking, Wikipedia](https://www.wikipedia.org/wiki/Trail_braking), [Virtual Racing School braking technique](https://virtualracingschool.com/academy/iracing-career-guide/second-season/braking-technique/), [Mazda Motorsports trail braking](https://www.mazdamotorsports.com/2020/03/17/driving-tip-3-trail-braking/), [Track Titan Ferrari 296 GT3](https://www.tracktitan.io/post/ferrari-296-gt3-zolder-hot-lap-analysis), [Porsche GT3 R onboarding](https://discourse.weareopen.coop/news/porsche-gt3-r-onboarding-guide), [F1 performance ratings, throttle](https://www.formula1.com/en/latest/article/race-performance-ratings-explained-throttle.4otgmX2Bp3zcqlFyXpNEHW), [RACER IndyCar data](https://racer.com/2023/03/02/indycar-tech-download-decoding-the-data/), [Coach Dave lift and coast](https://coachdaveacademy.com/tutorials/mastering-lift-and-coast-how-to-save-fuel-without-sacrificing-speed/), [Porsche WEC tyre management](https://newsroom.porsche.com/en/2025/motorsports/porsche-fia-wec-race-1-qatar-tyre-management-38720.html). Commit 7 reads them in full before writing the file.

## Speech in (whisper.cpp)

- Model `ggml-base.en.bin` (about 150 MB) in `models\` beside the exe, fetched by `scripts\fetch-deps.ps1`.
- `MicCapture` records 16 kHz mono with miniaudio only while the push-to-talk button is held. Nothing is recorded otherwise.
- The model loads on the first press and stays loaded. Thread count is capped (see [performance.md](performance.md)).
- Missing model: push-to-talk is off and Settings names the missing file.

## Speech out (Kokoro)

- Kokoro multi-lang v1.0 through the sherpa-onnx C API, model in `models\`.
- Voice picked in Settings with a Preview button; default "Michael (American, male)". Volume and speaking rate adjustable.
- Anthropic offers no public text-to-speech engine, so Kokoro was chosen as the most natural local option.
- Playback through miniaudio. One utterance at a time; a new push-to-talk answer can follow straight after the current one.
- Loaded and warmed when the race engineer switch turns on, freed when it goes off (`VoiceWorker::setEngineerOn`).
- Said piece by piece: a call is split where a speaker pauses (after `: , ; . ! ?`), the first piece plays as soon as it is built and the rest are built while it plays (`Speaker::pieces`, `AudioOut::beginSpeech`).
- Pieces are cached per voice and speed (16 MB, least recently used out first). Corner names (`Bus Stop:`) are built when the track loads, and each call is built while it waits in the queue for a gap between braking zones, so most calls start from the cache.
- Measured on an idle machine with Kokoro warm: a whole call about 1.9 s, its first piece about 0.95 s, a cached piece under 1 ms. Loading and warming Kokoro takes about 3.8 s. `tst_voice` holds the budget: first new piece under 1.5 s, cached piece under 20 ms. The voice thread logs "Speech started after N ms" for every call.
- Missing model: calls appear as text only and Settings names the missing file.

## Race engineer switch

Off: `EngineerBridge` stops `claude.exe`, `SpeechScheduler` clears and blocks its queue, `InputBinder` ignores the push-to-talk button, and the Live feed shows the off state. `CoachEngine` keeps measuring so Review still works. The setting is saved; when the app starts with it off, Claude Code is not launched.
