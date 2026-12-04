-- GenXRace schema, version 2: each corner's time on each lap, for the Review track map.
-- Never edit this file once released: a change is always a new numbered migration.
-- Laps saved before this keep NULL.

ALTER TABLE corner_results ADD COLUMN time_ms INTEGER; -- time through the corner window, ms
