# run3 – stress test, urgent-first (20 s)

Purpose: stress workload for Part 2; TrendTask computation raised to 150 ms to show the siren still meets its deadline while the low-priority TrendTask's response time grows
Date : 9 Dec 2026
Source: sketch.ino, Wokwi copy of the team project [https://wokwi.com/projects/482932542830075905]; only TREND_EXEC_US changed
Simulator: Wokwi, ESP32-C3 Arduino template, default settings
Run duration: 20 s simulated; log cut after JOB,SENSOR,400 (20 000 000 us)
Log: logs/run3-stress-urgentfirst-20s.txt
Changed parameter: TREND_EXEC_US 40000 → 150000 (TrendTask computation 40 ms → 150 ms)

| Setting | Value |
|---|---|
| POLICY_URGENT_FIRST | 1 |
| USE_SCRIPTED_INPUT | 1 |
| Input profile | level 1000 for samples 0-3, then 1300 for samples 4-19 of each 20-sample cycle (50 ms per sample). +300 > RISE_THRESHOLD 200 once per second (t = 0.2 s, 1.2 s, ...) |
| Periods (sensor/display/trend) | 50 / 500 / 200 ms |
| TX_DELAY_MS | 10 |
| EXEC_US (sensor/display/trend/link/siren) | 3000 / 5000 / 150000 / 500 / 1000 |
| URGENT_DEADLINE_US | 20000 |
| Priorities (siren/link/sensor/display/trend/logger) | 5 / 4 / 3 / 2 / 1 / 0 |
| Tick rate | 1000 Hz |
| itersPerMs | 3092 |

## analyze_log.py output:

Log: logs/run3-stress-urgentfirst-20s.txt
Tick rate: 1000 Hz
Lines skipped because they were cut or damaged: 0

Per task (times in ms)
task     observed  max resp  late  never logged  max start delay
DISPLAY        40     8.758     0             0            3.118
LINK           60    13.295     -             -            0.066
SENSOR        401     3.650     0             0            0.020
SIREN          60    13.184     -             -           11.028
TREND         100   169.906     0             0            8.828
(LINK and SIREN jobs are triggered by messages, so they have no fixed deadline here.)

Messages (end to end = siren done minus event time)
urgent : 20 observed, max 13.184 ms (U1), misses of the 20 ms deadline: 0
routine: 40 observed, max 12.353 ms (R3)

Checks
 All consistent: no gaps, no unfinished jobs past their deadline, numbers add up.
 Last time seen in the log: 20003.045 ms

## Results summary

| Task | Jobs observed | Max response (ms) | Deadline (ms) | Misses |
|---|---|---|---|---|
| Urgent alerts (U) | 20 | 13.18 | 20 | 0 |
| SensorTask | 401 | 3.65 | 50 | 0 |
| DisplayTask | 40 | 8.76 | 500 | 0 |
| TrendTask | 100 | 169.91 | 200 | 0 |
| Routine messages (R) | 40 | 12.35 | – | – |
