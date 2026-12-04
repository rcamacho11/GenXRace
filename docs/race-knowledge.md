# Race knowledge

What GenXRace knows about driving fast and what a driver needs before, during and after a session. It is the reference for `CoachEngine` thresholds, the speech rules and the Review page. It is also the source for `engineer/coaching-rules.md` (plan step 7): the short version Claude is given is distilled from this file, and is not this file pasted in.

How to read it:
- **Data** marks something GenXRace can measure from Assetto Corsa telemetry and the database. The channel or table is named.
- **General** marks advice that is true in general but is not measured. Claude must say when advice is general and not from the driver's own data.
- Numbers given as windows are starting points. The driver's own laps beat any number here.

## 1. A corner, phase by phase

Every corner has the same four phases. Time is mostly lost in the first two and won in the last.

### Braking

- **Brake point** from a fixed marker (a board, a kerb, a shadow), not from feel. A brake point that moves from lap to lap is the first thing to fix, before braking later. **Data:** `corner_results.brake_point_m`, its spread across laps.
- **Peak pressure early.** The tyre has the most grip in a straight line at the start of the stop, before weight has moved and while speed is highest. Hit the peak in the first part of the zone, then bleed off. **Data:** `peak_brake` and where it happens in the brake trace.
- **Trail braking.** Release the brake progressively as steering goes in, so the front tyres stay loaded at turn-in. It helps the car rotate. More in cars that need rotation (street cars, GT4, rear-engined cars), less in high-downforce cars at high speed, where downforce gives the front grip and a trailing brake can unsettle the rear. **Data:** time from peak to release, brake still on at turn-in.
- **ABS cars** (GT3, most modern road cars): brake at the edge of ABS, not deep in it. Long ABS intervention is lost time and heat. **Data:** wheel slip under braking.
- **Non-ABS cars** (F1, vintage, many race cars): a locked wheel loses steering and flat-spots the tyre. The cure is less peak pressure or an earlier release, not braking earlier. **Data:** `lockup`, wheel slip.
- **Overslowing** is the most common loss for club drivers: a perfect brake point, then too much speed taken off. It shows as a low minimum speed followed by early throttle. **Data:** `min_speed_kmh` against the reference, throttle point.

### Turn-in and mid-corner

- **Minimum speed and where it happens.** The slowest point should be near the apex. A minimum far before the apex means the driver slowed too early; after it means the car was still scrubbing speed. **Data:** `min_speed_at_m` against the corner window.
- **Coasting** (neither pedal) is wasted time and an unsettled car: the weight is in no man's land. **Data:** `coast_s`.
- **Line.** A late apex for slow corners onto straights (exit speed is carried down the straight); a geometric line for fast sweepers; in a sequence, sacrifice the first corner for the one that leads onto the longest straight. **General**, because the line is only partly visible in `position x, z`.
- **Vision.** Look at the apex before turn-in and at the exit before the apex. **General.**

### Exit

- **Time to full throttle matters more than top speed.** Exit speed is carried along the whole straight. **Data:** `throttle_point_m`, `full_throttle_s`.
- **Roll on as the steering unwinds.** Throttle and steering trade off: more of one, less of the other.
- **Wheelspin or traction control working** means too much too soon. **Data:** `wheelspin`, rear wheel slip.

### Gear selection

The gear at the apex sets how the car leaves the corner. Gears are counted the way the driver counts them: 1 is first, 0 is neutral, -1 is reverse (AC's own count starts at 0 for reverse and is shifted by one when read).

- **The apex gear is the one that matters.** It is the gear at the slowest point of the corner, and the one the driver accelerates out in. Compare it with the reference lap corner by corner; the fastest lap usually shows the right gear. **Data:** `LapSamples::Gear` at the minimum speed point, against the best lap's apex gear.
- **Too high a gear** (one downshift too few): the engine is below its power band at the apex, throttle response is lazy and the exit is slow even with full throttle early. It shows as low RPM at the apex and a slow climb in speed after it. Fix: one more downshift before turn-in. **Data:** rpm at the apex against the car's max rpm (`maxRpm` from AC's static info).
- **Too low a gear** (one downshift too many): high RPM, a snappy torque delivery, wheelspin or TC working on exit, and an upshift soon after the apex, often near or on the limiter. Fix: one less downshift, which also calms the rear. **Data:** rpm on the limiter under power after the apex, `wheelspin`.
- **A slow apex in a different gear is the gear's fault first.** If the minimum speed is down and the apex gear differs from the reference, fix the gear before chasing the speed.
- **Downshift during the straight-line part of braking.** Each downshift moves weight and, without auto-blip or with a big rpm jump, can lock or step out the rear. Finish downshifting before turn-in; avoid changing gear on a kerb or at a big steering angle. **General.**
- **Do not downshift too early.** Dropping a gear at too high a speed over-revs the engine and pushes engine braking onto the rear axle, which is entry oversteer (see the balance table). **General.**
- **Short-shifting** (upshifting before the limiter) gives up some acceleration for traction. It is a tool for a rear-drive car spinning its wheels on exit, a wet or cold track, or saving fuel; it is not the default. **General.**
- **Stay off the limiter.** Holding the limiter on a straight is lost acceleration; upshift just before it. **Data:** rpm against `maxRpm`.
- **H-pattern and vintage cars** have slower shifts and no auto-blip: fewer, earlier and smoother downshifts, with heel-and-toe if the driver can. **General.**
- **Thresholds are starting points.** GenXRace calls lugging under 45 percent of max rpm at the apex and the limiter at 97 percent for 15 m after it, only when there is no best lap to compare. Cars with a narrow power band may need other shares (see [bugs.md](bugs.md)). Without a max rpm from AC there are no rpm gear calls.

### Balance by phase

Weight transfer drives balance: where the weight is, the grip is. Braking moves it forward, throttle moves it back.

| Phase | Understeer (front slides) | Oversteer (rear slides) |
|---|---|---|
| Entry | Released the brake too early, or too fast in. More trail braking, slightly earlier brake | Too much brake while turning, or a big downshift. Less brake pressure as steering goes in |
| Mid | Too much speed, or throttle too soon. Wait a moment longer, small throttle to settle | Lifted suddenly. Keep a steady maintenance throttle |
| Exit | Throttle too early or too hard unloads the front. Be patient, then progressive | Too much throttle in a rear-drive car. Squeeze, do not stab; short-shift if needed |

Persistent balance problems that the driver cannot fix with inputs are setup. GenXRace does not change setups (out of scope); Claude may suggest the direction (for example, less rear wing for straight-line speed) and must label it as a setup suggestion.

## 2. Tyres

- **Temperature window.** A tyre gives most grip inside a window. Cold tyres slide and wear grain; hot tyres slide and lose grip lap after lap. **Data:** `lap_tyres.core_avg_c`, `core_max_c`.
- **Starting windows (General, refine per car):** racing slicks roughly 80 to 100 C core; semi-slicks and road tyres lower. Assetto Corsa stores each car's real window in its `data.acd`, which is packed: all 178 car folders on this machine have one and none has a readable `data/tyres.ini` (checked 2026-11-29). So GenXRace cannot read the true window and treats these as guides, not rules.
- **Hot pressure.** Pressure rises as the tyre heats. What matters is the hot pressure after a few laps, not the cold one set in the pits. GT3 hot pressures around 27 to 28 psi are a common starting window (General, refined per car). **Data:** `lap_tyres.psi_avg`.
- **Inner, middle, outer temperatures** (surface, when the shared memory provides them; checked in plan step 3):
  - Middle hotter than both edges: pressure too high.
  - Both edges hotter than the middle: pressure too low.
  - Inner a little hotter than outer is normal with negative camber. Much hotter means too much camber; outer hotter means too little or the tyre is being overworked.
- **Warm-up.** The out lap and the first flying lap are slower. GenXRace does not call corners on the out lap. Weaving does little for core temperature; hard braking and acceleration do more.
- **Overheating fixes (driver):** less entry speed, a smoother brake release, less sliding, less wheelspin. A front-left that runs hot at a clockwise track is normal.
- **Wear** costs grip slowly. **Data:** `lap_tyres.wear_end`, lap time trend across a stint.
- **Track limits:** Assetto Corsa invalidates a lap when more than two wheels leave the track. **Data:** `laps.invalid_reason = 'tyres_out'`. A fast invalid lap is never a personal best.

## 3. Fuel

- **Fuel per lap** is fuel used over valid laps; laps left is fuel in the tank over that. Code works this out, not Claude. **Data:** `laps.fuel_used_l`, `sessions.fuel_start_l`.
- **Lift and coast:** lift off the throttle a little before the normal brake point on the longest straights, coast, then brake a little less. It saves fuel and brakes for the least lap time. Only call it when fuel or tyres actually matter in the session.
- Heavier fuel loads mean longer braking and less grip; a full-tank lap is not compared like for like with a light one.

## 4. Consistency and getting faster

- **Consistency first.** Lap spread and repeatable reference points come before chasing tenths. A driver who is 0.3 s off but within 0.2 s every lap is closer to a fast lap than one who is sometimes quick. **Data:** spread of valid lap times in a session, spread of `brake_point_m` per corner.
- **One change at a time.** Change one thing in one corner, keep the rest the same, and look at the result. GenXRace sends at most one call per corner per lap for this reason.
- **Biggest gain first.** Coach the corner with the most time lost, and the cause that explains most of it. **Data:** `corner_results.time_lost_ms`, `cause`.
- **Theoretical best** (best sectors joined) shows what is already in the driver's hands. **Data:** `v_theoretical_best`.
- **Recurring losses** across sessions are the best goals. **Data:** the history block in [database.md](database.md#what-the-engineer-gets-from-history).
- **Practice structure (General):** a few laps to learn, then short runs with one focus each, then a longer run to check it holds under tyre wear and fatigue.

## 5. Racecraft

All **General**: GenXRace sees the driver's position (`position`) but not where other cars are.

- **Overtaking:** follow for a lap or two to learn where the car ahead is weak. Build the pass from a better exit onto a straight, not a late dive. A dive bomb is a low-percentage move.
- **In a sim the other driver has no peripheral vision.** A half-alongside car may not be seen; leave room and do not assume.
- **Defending:** take the inside line under braking into slow corners, move once and early, and keep the braking line predictable. Over-defending costs time and lets the cars behind catch up.
- **Starts and the first lap:** expect the field to brake early into turn one; survive the first lap.
- **Traffic and blue flags:** a blue flag means a faster car is lapping you: hold your line and lift where it is safe. Predictable beats polite.
- **After an incident:** reset. The next lap is about getting back into rhythm, not winning it back at once.

## 6. Car classes

The class comes from `ui_car.json` tags (see backend.md). It changes thresholds and the advice style.

| Class | Aids | What matters |
|---|---|---|
| GT3 | ABS and TC on | Brake at the edge of ABS. Less trail braking at high speed. Tyre pressure discipline. Downforce rewards commitment in fast corners |
| GT4 | ABS and TC usually on | Less downforce and power than GT3: more mechanical grip, more trail braking, momentum |
| GT2 | Varies | Heavy, powerful, rear-biased. Throttle discipline on exit |
| LMP / prototype | Varies | High downforce: very late, very hard braking at high speed, then a quick release. Traffic in endurance |
| F1 and open wheel | Usually none | No ABS: lockups are the main braking error. Huge braking from high downforce at speed, much less at low speed |
| Vintage | None | Low grip, H-pattern gearbox, long braking. Smoothness over aggression. Lockups and wheelspin are both easy |
| Street | Depends on the car | Road tyres, more body roll, more weight transfer. Trail braking and patience on throttle. Front-drive cars understeer on power |
| Drift | Off | Not coached for lap time. Calls are switched off for drift sessions |

## 7. What a driver needs, and when

### Before the session

- The car, track, layout, weather, temperatures and grip. **Data:** the context message to Claude, the Live session strip.
- What happened last time on this combo: personal best, theoretical best, the corners that keep costing time, the active goals. **Data:** history block.
- One focus for the session, not five.
- **General:** water within reach, a comfortable seat position with back support, a minute of slow breathing before a race. Long sessions need breaks.

### On track

What real race engineers agree on:
- **One voice.** Everything comes through the race engineer. In GenXRace that is the single speech queue.
- **Less is more.** Drivers under load need the essentials only, filtered from everything that could be said.
- **Timing.** Nothing in a braking zone or a high-load corner. Many drivers want nothing on a flying qualifying lap until the last sector; information comes on straights.
- **Drivers differ.** Some want constant updates, some want silence. GenXRace has a verbosity setting for this, and the race engineer switch for full silence.
- **Refocus after a mistake.** One calm line, then move on.

What is worth saying, in order of priority:

| Item | Source | Said when |
|---|---|---|
| Safety: a flag (yellow, blue, black, penalty) | `acpmf_graphics` flag field (checked in step 3) | At once, still waiting out braking |
| The one corner call for this lap | `CoachEngine` | Next straight |
| Tyres out of window, or a pressure trend | `TyreMonitor` | A straight, at most once every few laps |
| Fuel: laps left when it is getting close | Fuel per lap | A straight |
| Lap and delta to personal best | `laps`, `v_personal_best` | After the line, short |
| Position changes and laps or time left in a race | `acpmf_graphics` | After the line |
| The driver's own question | Push-to-talk | Next straight, skipping the braking-zone distance rule |

Gaps to other cars and their tyre choice are what real drivers most often ask for. Assetto Corsa's shared memory does not give other cars' positions in GenXRace's current plan, so Claude must say it cannot see them rather than guess.

How to say it: corner name first, then one action, then the number. "Bus Stop, brake 8 metres later." Metres, km/h, degrees C, psi. The same words for the same thing every time.

### After the session

- **Headline:** best lap, theoretical best, consistency, against the personal best. **Data:** Review tiles.
- **Where the time went:** the top corners by time lost, each with its cause. **Data:** `corner_results`.
- **Traces:** speed, brake and throttle of the best lap against the reference, to see the cause rather than just the number. **Data:** `lap_samples`.
- **Tyres and fuel over the stint.**
- **One thing that went well, one priority for next time.** A debrief that only lists faults is not used.
- **Goals:** did the session move the active goal? Mark it done when it is. **Data:** `goals`.
- **Notes:** what the driver felt that the data cannot show ("the rear felt loose after lap 10"). **Data:** `sessions.notes`.
- **General:** rest and drink water; fatigue shows up as inconsistency late in a session.

## 8. What GenXRace can and cannot see

| Can see (telemetry and database) | Cannot see |
|---|---|
| Pedals, steering, gear, rpm, speed, g-forces | Where other cars are, gaps to them, their tyres |
| Tyre core temperature, pressure, wear, wheel slip | Each car's true tyre window (packed in `data.acd`) |
| Lap, sector and position-on-track times, validity | The car setup in detail |
| Fuel, ABS and TC settings, surface grip, air and road temperature | Rain (none in this install's weather) |
| The driver's whole history in `genxrace.db` | What the driver sees and feels, unless they say it or write it in notes |

## 9. Distilled into `engineer/coaching-rules.md`

Plan step 7 takes these from this file, short enough to sit in the system prompt:
- Priorities and one-change-at-a-time (sections 1 and 4).
- Braking, corner, exit and gear rules, and the balance table (section 1).
- Tyre and fuel rules, with the windows marked as starting points (sections 2 and 3).
- Class notes (section 6).
- The on-track priority list, timing and wording (section 7).
- The "cannot see" list, so Claude never invents gaps or setups (section 8).
- How to read the history block and goals (database.md).

Racecraft and the health notes stay here and are given only when the driver asks.

## Sources

Read for this file:
- [Trail braking, Wikipedia](https://www.wikipedia.org/wiki/Trail_braking)
- [Virtual Racing School, braking technique](https://virtualracingschool.com/academy/iracing-career-guide/second-season/braking-technique/)
- [Mazda Motorsports, trail braking tip](https://www.mazdamotorsports.com/2020/03/17/driving-tip-3-trail-braking/)
- [Track Titan, Ferrari 296 GT3 hot lap analysis](https://www.tracktitan.io/post/ferrari-296-gt3-zolder-hot-lap-analysis)
- [F1 performance ratings, throttle](https://www.formula1.com/en/latest/article/race-performance-ratings-explained-throttle.4otgmX2Bp3zcqlFyXpNEHW)
- [RACER, IndyCar data](https://racer.com/2023/03/02/indycar-tech-download-decoding-the-data/)
- [Coach Dave Academy, lift and coast](https://coachdaveacademy.com/tutorials/mastering-lift-and-coast-how-to-save-fuel-without-sacrificing-speed/)
- [Porsche, WEC tyre management](https://newsroom.porsche.com/en/2025/motorsports/porsche-fia-wec-race-1-qatar-tyre-management-38720.html)
- [McLaren, F1 questions, the race engineer as the only voice](https://www.mclaren.com/racing/formula-1/2026/f1-questions-youve-been-afraid-to-ask-in-2026/)
- [Porsche, Off Camera, one person on the radio](https://newsroom.porsche.com/EN/Christophorus/Off-Camera.html)
- [Renault, what drivers want on the radio](https://group.renault.com/en/news-on-air/news/azerbaijan-grand-prix-radio-ga-ga/)
- [Aston Martin F1, trust and focus](https://astonmartinf1.com/en-GB/news/feature/trust-focus-and-managing-the-mind-of-an-f1-driver)
- [Mercedes AMG F1, how teams talk to drivers](https://mercedesamgf1.com/news/how-f1-teams-talk-to-drivers-on-track)
- [Red Bull Racing, guide to team radio](https://www.redbullracing.com/int-en/bulls-guide-to-team-radio)
- [Formula 1, what a race engineer does](https://www.formula1.com/en/latest/article/inside-the-f1-drivers-bubble-what-does-a-race-engineer-actually-do.QyLxjYSE3cy4ZEoZVSd7W)
- [Fanatec, using telemetry](https://www.fanatec.com/us/en/explorer/games/gaming-tips/how-game-telemetry-improves-your-sim-racing-skills/)
- [Driver61, understeer](https://driver61.com/uni/understeer/) and [oversteer](https://driver61.com/uni/oversteer/)
- [RACER, oversteer and understeer](https://racer.com/racerpedia/racing-101/what-are-oversteer-and-understeer)
- [Fanatec, gear and RPM telemetry](https://www.fanatec.com/us/en/explorer/games/gaming-tips/gear-and-rpm-graph-telemetry-can-boost-sim-racing-performance/)
- [Track Titan, accelerating: find the gear](https://www.tracktitan.io/study-plans/f9c97452-3747-4fe0-ad7f-9be2a161ae17-accelerating-find-the-gear)
- [Blayze, how to determine what gear to use](https://blayze.io/blog/car-racing/how-to-determine-what-gear-to-use)
- [Coach Dave Academy, racecraft](https://coachdaveacademy.com/tutorials/racecraft-how-to-get-better-in-sim-racing/)
- [Fanatec, defending a position](https://www.fanatec.com/us/en/explorer/games/gaming-tips/how-to-defend-position-in-sim-racing/)
- [SimRacingCockpit, how to overtake](https://simracingcockpit.gg/how-to-overtake-and-how-not-to/)
- [iRacing, the art of racecraft](https://www.iracing.com/the-art-of-racecraft/)
- [Fanatec, focus in endurance races](https://www.fanatec.com/us/en/explorer/games/gaming-tips/maintaining-focus-and-performance-during-an-endurance/)
- [UPMC, how racing affects the body](https://www.upmc.com/healthbeat/sports-medicine/race-car-driving-affects-body)

Not found: a verified tyre temperature or pressure window for Assetto Corsa (original) cars. Published numbers are for Assetto Corsa Competizione, which uses a different tyre model, so they are not used here.
