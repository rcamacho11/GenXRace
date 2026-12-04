# Database

Everything GenXRace remembers about the driver lives in one SQLite file. Preferences stay in `settings.ini` (see [backend.md](backend.md#storage)).

ERD: the "Database" figure in the design doc, https://claude.ai/artifact/X8rbxTtJneBsPpNxpafQiU (with a "Copy draw.io XML" button to edit it).

## Where and how

| Item | Value |
|---|---|
| File | `%LOCALAPPDATA%\GenXRace\genxrace.db`. Outside OneDrive, so sync never locks it. With `--profile <name>`, `%LOCALAPPDATA%\GenXRace\profiles\<name>\genxrace.db` instead (`DataPaths`, see [testing.md](testing.md)) |
| Engine | SQLite 3.49.1, the copy inside Qt's `qsqlite.dll` (Qt 6.8.3, checked 2026-11-29). No other database library |
| Access | Qt Sql (`QSqlDatabase`, driver `QSQLITE`), one connection, owned by the main thread |
| Tables | `STRICT`, so a wrong type is an error instead of being stored silently |
| Times | `*_at` columns are UTC milliseconds since 1970 (`INTEGER`). Lap and sector times are milliseconds |
| Units | Metres, km/h, degrees C, psi, litres. The same units Claude is told to speak in |

Pragmas, set every time the connection opens:

```sql
PRAGMA foreign_keys = ON;        -- off by default in SQLite, per connection
PRAGMA journal_mode = WAL;       -- the UI can read while a lap is written
PRAGMA synchronous = NORMAL;     -- safe with WAL; a crash loses at most the last lap
PRAGMA busy_timeout = 2000;
```

`PRAGMA auto_vacuum = INCREMENTAL` is set once, before the first table is created, so space from deleted sessions can be given back (see Delete).

## When it writes

- Once at session start (the `sessions` row, plus any new `cars`, `track_layouts` and `corners`).
- Once per completed lap, in one transaction: the lap, its sectors, tyres, samples, corner results and the calls made on it.
- Once at session end (end time, finishing position).
- When the driver edits notes, the profile or goals, or deletes a session.

Never per tick. A lap write is about 60 KB (mostly compressed samples) and takes a few milliseconds, which is why it can stay on the main thread.

## Tables

New against the old storage table in `backend.md`: `cars`, `track_layouts`, `corners`, `lap_sectors`, `lap_tyres`, `driver_profile`, `goals`, the personal best views, and the session columns for notes, compound, fuel, aids and positions. `sessions`, `laps`, `lap_samples`, `corner_results` and `calls` are kept and filled out.

### Catalog: what was driven where

These three are a cache of the Assetto Corsa install, written the first time a car, layout or corner is used. They are never deleted, so history keeps its names even if a mod is removed later.

| Table | Key | Holds |
|---|---|---|
| `cars` | `car_id` (AC folder name, for example `ks_ferrari_488_gt3`) | Name, brand, GenXRace class (from `ui_car.json` tags, see backend.md) |
| `track_layouts` | `id`; unique `(track_id, layout)` | Track folder, layout folder (`''` when the track has one layout), name, length, country |
| `corners` | `id`; unique `(track_layout_id, corner_no)` | Name and normalised start and end position, and whether it came from `sections.ini` or from braking zones on `fast_lane.ai` |

### Sessions and laps

| Table | Key | Holds |
|---|---|---|
| `sessions` | `id` | One drive from leaving the menu to returning to it: car, layout, AC session type, start and end, weather, air and road temperature, grip, tyre compound, fuel at start, ABS and TC settings, start and finish position in a race, whether the race engineer was on, and free notes |
| `laps` | `id`; unique `(session_id, lap_no)` | Lap time from AC, valid or not and why, fuel used, whether it touched the pit lane, when it ended |
| `lap_sectors` | `(lap_id, sector_no)` | Sector times. A table rather than `s1`, `s2`, `s3` columns, because the sector count comes from `acpmf_static` and is not always 3 |
| `lap_tyres` | `(lap_id, wheel)` | Per wheel per lap: average and peak core temperature, inner, middle and outer averages, average pressure, wear at the end |
| `lap_samples` | `lap_id` | The whole lap every 5 m, as one compressed blob (format below) |
| `corner_results` | `(lap_id, corner_id)` | `CoachEngine` metrics per corner: time lost, time through the corner (`time_ms`, migration 2, NULL on older laps), brake point, peak brake, minimum speed and where, throttle point, time to full throttle, coasting, lockup, wheelspin, main cause |
| `calls` | `id` | Everything said in the session: corner calls, Claude's debriefs and answers, and the driver's own questions, with the lap and corner they belong to and whether they were spoken |

### The driver

| Table | Key | Holds |
|---|---|---|
| `driver_profile` | `id`, always 1 | Name to be called by, experience level, free notes for the engineer ("I left-foot brake", "new to GT3") |
| `goals` | `id` | What the driver is working on: a focus area, a short title, optional car, layout or corner it applies to, status (active, done, dropped) |

### Personal bests (views)

Personal bests are views over `laps`, not a table. A table would have to be rebuilt every time a session is deleted, and a stale best is worse than a slow one. With the indexes below each view reads a few hundred rows at most.

| View | Gives |
|---|---|
| `v_personal_best` | Fastest valid lap per car and layout, with its `lap_id` (the Live delta and Review reference load that lap's samples) |
| `v_best_sectors` | Fastest valid time per sector per car and layout, from any lap |
| `v_theoretical_best` | Sum of `v_best_sectors` per car and layout |

## Schema

This is the first migration, `src/store/migrations/0001_init.sql`.

```sql
CREATE TABLE cars (
  car_id        TEXT PRIMARY KEY,
  name          TEXT NOT NULL,
  brand         TEXT NOT NULL DEFAULT '',
  car_class     TEXT NOT NULL,                 -- GT3, GT4, GT2, LMP, F1, Vintage, Street, Drift, Race
  first_seen_at INTEGER NOT NULL
) STRICT;

CREATE TABLE track_layouts (
  id        INTEGER PRIMARY KEY,
  track_id  TEXT NOT NULL,
  layout    TEXT NOT NULL DEFAULT '',
  name      TEXT NOT NULL,
  length_m  REAL NOT NULL,
  country   TEXT NOT NULL DEFAULT '',
  UNIQUE (track_id, layout)
) STRICT;

CREATE TABLE corners (
  id              INTEGER PRIMARY KEY,
  track_layout_id INTEGER NOT NULL REFERENCES track_layouts(id),
  corner_no       INTEGER NOT NULL,
  name            TEXT NOT NULL,               -- exactly as in sections.ini, or "Turn n"
  start_pos       REAL NOT NULL CHECK (start_pos BETWEEN 0 AND 1),
  end_pos         REAL NOT NULL CHECK (end_pos BETWEEN 0 AND 1),
  source          TEXT NOT NULL CHECK (source IN ('sections_ini', 'fast_lane_ai')),
  UNIQUE (track_layout_id, corner_no)
) STRICT;

CREATE TABLE sessions (
  id               INTEGER PRIMARY KEY,
  car_id           TEXT NOT NULL REFERENCES cars(car_id),
  track_layout_id  INTEGER NOT NULL REFERENCES track_layouts(id),
  session_type     TEXT NOT NULL CHECK (session_type IN
                     ('practice', 'qualify', 'race', 'hotlap', 'time_attack', 'drift', 'drag', 'unknown')),
  started_at       INTEGER NOT NULL,
  ended_at         INTEGER,                    -- null while running, or after a crash
  weather          TEXT NOT NULL DEFAULT '',   -- preset folder name
  air_temp_c       REAL,
  road_temp_c      REAL,
  grip             REAL,                       -- surfaceGrip at the start
  tyre_compound    TEXT NOT NULL DEFAULT '',
  fuel_start_l     REAL,
  abs_setting      REAL,
  tc_setting       REAL,
  car_count        INTEGER,                    -- race only
  position_start   INTEGER,                    -- race only
  position_finish  INTEGER,                    -- race only
  engineer_on      INTEGER NOT NULL DEFAULT 1 CHECK (engineer_on IN (0, 1)),
  notes            TEXT NOT NULL DEFAULT ''
) STRICT;

CREATE TABLE laps (
  id             INTEGER PRIMARY KEY,
  session_id     INTEGER NOT NULL REFERENCES sessions(id) ON DELETE CASCADE,
  lap_no         INTEGER NOT NULL,
  time_ms        INTEGER NOT NULL,
  valid          INTEGER NOT NULL CHECK (valid IN (0, 1)),
  invalid_reason TEXT CHECK (invalid_reason IN ('tyres_out', 'pit_lane', 'incomplete')),
  fuel_used_l    REAL,
  completed_at   INTEGER NOT NULL,
  UNIQUE (session_id, lap_no)
) STRICT;

CREATE TABLE lap_sectors (
  lap_id    INTEGER NOT NULL REFERENCES laps(id) ON DELETE CASCADE,
  sector_no INTEGER NOT NULL,
  time_ms   INTEGER NOT NULL,
  PRIMARY KEY (lap_id, sector_no)
) STRICT, WITHOUT ROWID;

CREATE TABLE lap_tyres (
  lap_id      INTEGER NOT NULL REFERENCES laps(id) ON DELETE CASCADE,
  wheel       TEXT NOT NULL CHECK (wheel IN ('FL', 'FR', 'RL', 'RR')),
  core_avg_c  REAL NOT NULL,
  core_max_c  REAL NOT NULL,
  inner_avg_c REAL,
  mid_avg_c   REAL,
  outer_avg_c REAL,
  psi_avg     REAL NOT NULL,
  wear_end    REAL,
  PRIMARY KEY (lap_id, wheel)
) STRICT, WITHOUT ROWID;

CREATE TABLE lap_samples (
  lap_id       INTEGER PRIMARY KEY REFERENCES laps(id) ON DELETE CASCADE,
  format       INTEGER NOT NULL,               -- 1 = the channel list below
  step_m       REAL NOT NULL,                  -- 5
  sample_count INTEGER NOT NULL,
  data         BLOB NOT NULL                   -- qCompress of little-endian float32, channel-major
) STRICT;

CREATE TABLE corner_results (
  lap_id           INTEGER NOT NULL REFERENCES laps(id) ON DELETE CASCADE,
  corner_id        INTEGER NOT NULL REFERENCES corners(id),
  time_lost_ms     INTEGER NOT NULL,           -- against the reference lap, can be negative
  brake_point_m    REAL,
  peak_brake       REAL,
  min_speed_kmh    REAL,
  min_speed_at_m   REAL,
  throttle_point_m REAL,
  full_throttle_s  REAL,
  coast_s          REAL,
  lockup           INTEGER NOT NULL DEFAULT 0 CHECK (lockup IN (0, 1)),
  wheelspin        INTEGER NOT NULL DEFAULT 0 CHECK (wheelspin IN (0, 1)),
  cause            TEXT,                       -- brake_point, release, min_speed, throttle, coast, lockup, wheelspin, gear_down, gear_up, line_turn_in, line_apex, line_exit
  PRIMARY KEY (lap_id, corner_id)
) STRICT, WITHOUT ROWID;

CREATE TABLE calls (
  id         INTEGER PRIMARY KEY,
  session_id INTEGER NOT NULL REFERENCES sessions(id) ON DELETE CASCADE,
  lap_id     INTEGER REFERENCES laps(id) ON DELETE SET NULL,
  corner_id  INTEGER REFERENCES corners(id),
  at         INTEGER NOT NULL,
  source     TEXT NOT NULL CHECK (source IN ('coach', 'engineer', 'driver')),
  kind       TEXT NOT NULL CHECK (kind IN ('call', 'debrief', 'answer', 'question')),
  text       TEXT NOT NULL,
  spoken     INTEGER NOT NULL DEFAULT 0 CHECK (spoken IN (0, 1))
) STRICT;

CREATE TABLE driver_profile (
  id           INTEGER PRIMARY KEY CHECK (id = 1),
  display_name TEXT NOT NULL DEFAULT '',
  experience   TEXT NOT NULL DEFAULT 'club' CHECK (experience IN ('new', 'club', 'experienced', 'pro')),
  notes        TEXT NOT NULL DEFAULT '',
  updated_at   INTEGER NOT NULL
) STRICT;

CREATE TABLE goals (
  id              INTEGER PRIMARY KEY,
  focus           TEXT NOT NULL CHECK (focus IN
                    ('braking', 'corner', 'exit', 'consistency', 'tyres', 'fuel', 'racecraft', 'other')),
  title           TEXT NOT NULL,               -- "Trail braking into slow corners"
  detail          TEXT NOT NULL DEFAULT '',
  car_id          TEXT REFERENCES cars(car_id),
  track_layout_id INTEGER REFERENCES track_layouts(id),
  corner_id       INTEGER REFERENCES corners(id),
  status          TEXT NOT NULL DEFAULT 'active' CHECK (status IN ('active', 'done', 'dropped')),
  created_at      INTEGER NOT NULL,
  closed_at       INTEGER
) STRICT;

CREATE INDEX sessions_by_combo   ON sessions (car_id, track_layout_id, started_at);
CREATE INDEX sessions_by_date    ON sessions (started_at);
CREATE INDEX laps_by_best        ON laps (session_id, valid, time_ms);
CREATE INDEX corner_results_by_c ON corner_results (corner_id);
CREATE INDEX calls_by_session    ON calls (session_id, at);
CREATE INDEX goals_by_status     ON goals (status);

CREATE VIEW v_personal_best AS
SELECT car_id, track_layout_id, lap_id, time_ms, completed_at
FROM (
  SELECT s.car_id, s.track_layout_id, l.id AS lap_id, l.time_ms, l.completed_at,
         ROW_NUMBER() OVER (PARTITION BY s.car_id, s.track_layout_id
                            ORDER BY l.time_ms, l.completed_at) AS rn
  FROM laps l JOIN sessions s ON s.id = l.session_id
  WHERE l.valid = 1
)
WHERE rn = 1;

CREATE VIEW v_best_sectors AS
SELECT s.car_id, s.track_layout_id, ls.sector_no, MIN(ls.time_ms) AS time_ms
FROM lap_sectors ls
JOIN laps l     ON l.id = ls.lap_id AND l.valid = 1
JOIN sessions s ON s.id = l.session_id
GROUP BY s.car_id, s.track_layout_id, ls.sector_no;

CREATE VIEW v_theoretical_best AS
SELECT car_id, track_layout_id, SUM(time_ms) AS time_ms, COUNT(*) AS sectors
FROM v_best_sectors
GROUP BY car_id, track_layout_id;

INSERT INTO driver_profile (id, updated_at) VALUES (1, CAST(unixepoch('subsec') * 1000 AS INTEGER));

PRAGMA user_version = 1;
```

## Lap samples format 1

One sample every 5 m from the start line, so about 1400 samples at Spa (7004 m). The blob holds `sample_count` floats per channel, one channel after another, in this order:

| # | Channel | Unit |
|---|---|---|
| 0 | speed | km/h |
| 1 | throttle | 0 to 1 |
| 2 | brake | 0 to 1 |
| 3 | steering | degrees |
| 4 | gear | 0 = neutral, -1 = reverse |
| 5 | rpm | rpm |
| 6 to 9 | tyre core temperature FL, FR, RL, RR | degrees C |
| 10 to 13 | tyre pressure FL, FR, RL, RR | psi |
| 14 to 17 | wheel slip FL, FR, RL, RR | AC units |
| 18, 19 | world position x, z | metres |
| 20 | lap time at this point | ms, as float |

21 channels x 4 bytes x 1400 samples is about 118 KB raw, roughly 50 to 70 KB after `qCompress`. A new channel means format 2, and the reader keeps reading format 1.

Size guide: 1000 laps is roughly 60 to 80 MB. Sessions shows the file size so the driver can see it grow. Nothing is deleted automatically.

## Migrations

- The schema version is `PRAGMA user_version`. A new database is 0.
- Migrations are numbered SQL files in `src/store/migrations/` (Qt resources). At start, `Database` runs every file above the current version, each in its own transaction, in order.
- Before running any migration on an existing file, it copies the database with `VACUUM INTO 'genxrace.db.bak-v<old version>'`. The last two backups are kept.
- A database with a higher `user_version` than the app knows (an older GenXRace on newer data) is opened read-only, and Sessions says so.
- A migration never edits an old file. Changes are always a new numbered file.
- `0002_corner_time.sql` adds `corner_results.time_ms`, each corner's time on the lap, for the Review track map. The schema above is version 1.

## Delete

- **One session:** Sessions page, the session's menu, Delete, with a confirm dialog naming the car, track and date. `DELETE FROM sessions WHERE id = ?` removes its laps, sectors, tyres, samples, corner results and calls through `ON DELETE CASCADE`.
- **All sessions:** Sessions page, Delete all, with a confirm dialog that states the count. Deletes every row in `sessions`. Keeps the driver profile, goals and the catalog.
- After either, `PRAGMA incremental_vacuum` runs, so the file shrinks.
- Personal bests update by themselves, because they are views.

## Export

Sessions page, the session's menu, Export (or Export all). The driver picks a folder; the default is `Documents\GenXRace exports`.

| File | Contents |
|---|---|
| `<date> <track> <car>.json` | The session with its laps, sectors, tyres, corner results and calls. Top level `{"format": "genxrace-session", "version": 1, ...}` |
| `<date> <track> <car> laps.csv` | One row per lap: lap, time, valid, sectors, fuel, tyre averages |
| `<date> <track> <car> lap <n>.csv` | Optional, ticked in the dialog: the samples of each lap, one row per 5 m |

Export only reads. It never changes the database.

## What the engineer gets from history

At session start, the context message to Claude (see [ai.md](ai.md#what-genxrace-sends)) gains a `history` block, built by queries, not by Claude:

```json
"history": {
  "driver": {"name": "", "experience": "club", "notes": "new to GT3"},
  "goals": [{"focus": "braking", "title": "Trail braking into slow corners", "corner": "Bus Stop"}],
  "this_combo": {"sessions": 6, "laps": 84, "personal_best_ms": 139412, "theoretical_best_ms": 138905,
                 "last_session": {"date": "2026-11-27", "best_ms": 139880, "valid_laps": 12}},
  "recurring": [{"corner": "Bus Stop", "avg_lost_s": 0.24, "main_cause": "brake_point", "laps": 30}]
}
```

- `this_combo` is this car on this layout.
- `recurring` is the 3 corners with the most average time lost over the last 5 sessions on this combo, with their most common cause.
- Lap summaries add `pb_ms` and the delta to it.
- Nothing from history is sent when the race engineer is off, because Claude Code is not running.

## Code

| File | Job |
|---|---|
| `src/store/Database` | Opens the file, sets pragmas, runs migrations, makes the backup |
| `src/store/SessionStore` | Writes sessions and laps; reads the session list, a session for Review, personal bests, and the history block |
| `src/store/ProfileStore` | Driver profile and goals |
| `src/store/SessionExporter` | JSON and CSV export |
| `src/store/migrations/0001_init.sql` | The schema above |

## Privacy

The database never leaves the computer. Only the `history` block and lap summaries go to Claude, under the driver's own login, and only while the race engineer is on. Export writes only where the driver chooses.

## Tests

Qt Test (`tst_store`), each on a fresh database in a `QTemporaryDir`, never on the real `genxrace.db`:
- An empty file migrates to `user_version` 1 with every table and view, and `foreign_keys` reads 1.
- Deleting a session leaves no laps, sectors, tyres, samples, corner results or calls behind.
- `v_personal_best` picks the fastest valid lap and ignores a faster invalid one; ties go to the earlier lap.
- `v_theoretical_best` sums the best sectors across different laps.
- A lap's samples round-trip through the blob bit for bit.
- A second `driver_profile` row is refused.
- Export of a fixture session matches a stored JSON file (with `SessionExporter`, plan step 4).
- A migration that fails leaves the file at its old version; backups keep the last two.
- A lap write is all or nothing: a failure part way leaves no rows behind.

`tst_seed` checks the dev data set: the same rows on every run (a checksum of every table), every screen's data present, and the real folder refused. The data set itself is described in [testing.md](testing.md#dev-profile-and-genxrace-seed).
- A database with `user_version` 99 opens read-only.
