# run1 – normal test, urgent-first

- **Purpose:** baseline (normal) workload; checks the Part 1 scheduling prediction
- **Source:** `sketch.ino` at commit <hash>
- **Simulator:** Wokwi, ESP32-C3 Arduino template, default settings
- **Run duration:** ~7.2 s simulated time (incomplete last line removed from log)
- **Log:** `logs/run1-normal-urgentfirst.txt`

| Setting | Value |
|---|---|
| POLICY_URGENT_FIRST | 1 (urgent-first) |
| USE_SCRIPTED_INPUT | 1 (profile in README) |
| SENSOR_PERIOD_MS / DISPLAY_PERIOD_MS / TREND_PERIOD_MS | 50 / 500 / 200 |
| TX_DELAY_MS | 10 |
| SENSOR / DISPLAY / TREND / LINK / SIREN _EXEC_US | 3000 / 5000 / 40000 / 500 / 1000 |
| URGENT_DEADLINE_US | 20000 |
| RISE_THRESHOLD | 200 |
| Tick rate | 1000 Hz (printed in log header) |
| itersPerMs (calibration) | 3092 (printed in log header) |

## Results summary

| Task | Jobs observed | Max response (ms) | Deadline (ms) | Misses |
|---|---|---|---|---|
| Urgent alerts (U) | 8 | 13.18 | 20 | 0 |
| SensorTask | 145 | 3.65 | 50 | 0 |
| DisplayTask | 15 | 8.76 | 500 | 0 |
| TrendTask | 36 | 53.74 | 200 | 0 |
| Routine messages (R) | 15 | 12.35 | – | – |
