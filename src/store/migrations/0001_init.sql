-- GenXRace schema, version 1. Copied from docs/database.md; the two must stay the same.
-- Never edit this file once released: a change is always a new numbered migration.
-- Database runs it in one transaction and then sets user_version itself.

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
  cause            TEXT,                       -- brake_point, release, min_speed, throttle, coast, lockup, wheelspin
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
