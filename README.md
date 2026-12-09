# Flood Early Warning System – WIF3008 Real-Time Systems

Group project, Semester 1 2026/27. A simulated river-level sensor on an ESP32-C3 detects a rapid rise and switches on a simulated siren, using FreeRTOS tasks, queues and a mutex.

- **Wokwi project (circuit only):** <https://wokwi.com/projects/482449724622150657>
- **Wokwi project (with freeRTOS):** <https://wokwi.com/projects/482835715443417089>

## Group members

| Name | GitHub | Task |
|---|---|---|
| Melissa Nordin | | |
| Yusrina Maisarah binti Yunus | | |
| Nur Farisya Alyssa binti Muhammad Helmy | | |
| Auni Nafisa binti Osman | | |
| Alysha Hannani binti Azizul Rahman | | |
| | | |

## Repository layout

```
sketch.ino      Arduino/FreeRTOS source (copy of the Wokwi project)
diagram.json    Wokwi circuit (copy of the Wokwi project)
logs/           Raw Serial Monitor logs, one file per run
tests/          Test settings for each run (normal, stress, FIFO, urgent-first)
                and circuit_test.ino (Task A wiring test)
docs/           Architecture diagram and other figures
```

## Circuit

| Part | ESP32-C3 pin | Role |
|---|---|---|
| Potentiometer | GPIO4 | River level (0–4095) |
| Red LED | GPIO5 | Siren light |
| Buzzer | GPIO7 | Siren sound |
| Green LED | GPIO6 | Status / OK light |

## Tasks

| Task | Priority | Period / trigger | Planned CPU time |
|---|---|---|---|
| SirenTask | 5 | Message in ReceiveQueue | 1 ms (+ ~0.64 ms to start the buzzer) |
| LinkTask | 4 | Message in TransmitQueue | 0.5 ms + 10 ms transmission (blocked) |
| SensorTask | 3 | 50 ms | 3 ms |
| DisplayTask | 2 | 500 ms | 5 ms |
| TrendTask | 1 | 200 ms | 40 ms |
| LoggerTask | 0 | Log record waiting | Serial printing only |

## Test runs

| Run | Policy | Input | Changed parameter | Duration | Settings | Raw log |
|---|---|---|---|---|---|---|
| run0 | Urgent-first | Scripted | none (before release-alignment fix) | ~6.9 s | – | `logs/run0-before-fix.txt` |
| run1 | Urgent-first | Scripted | none (normal test) | ~7.2 s | `tests/run1-normal-urgentfirst.md` | `logs/run1-normal-urgentfirst.txt` |
| run2 | Urgent-first | Scripted | none (normal test) | 20 s | `tests/run2-normal-urgentfirst-20s.md` | `logs/run2-normal-urgentfirst-20s.txt` |
| run3 | Urgent-first | Scripted | TREND_EXEC_US 40000 → 150000 (stress test) | 20 s | `tests/run3-stress-urgentfirst-20s.md` | `logs/run3-stress-urgentfirst-20s.txt` |

Each settings file lists every switch and parameter used, so a run can be repeated exactly.

## How to reproduce a run

1. Open the Wokwi link, or create a new Wokwi ESP32-C3 Arduino project and paste in `sketch.ino` and `diagram.json` from this repo.
2. Set the switches and parameters at the top of `sketch.ino` to the values in the run's settings file in `tests/`.
3. Start the simulation and let it run for the listed duration.
4. Copy the Serial Monitor output into `logs/<run-name>.txt` and delete any incomplete last line.

### Scripted input profile (`USE_SCRIPTED_INPUT 1`)

One level value per 50 ms sample, repeating every 1 s: 1000 (Normal) for samples 0–3, then 1300 for samples 4–19. The rise of 300 units at t = 200, 1200, 2200 ms… triggers an urgent alert each second, at a moment when SensorTask and TrendTask are released together and DisplayTask is not (the Part 1 prediction case). The drop back to 1000 at each whole second makes the next routine status message switch the siren off.

## Log format

All times are microseconds since t0, the common release of the periodic tasks, measured with `esp_timer_get_time()`. FreeRTOS tick rate: 1000 Hz (1 tick = 1 ms).

```
JOB,task,jobId,release_us,start_us,finish_us,startDelay_us,response_us
MSG,id,event_us,deliver_us,endToEnd_us,deadlineMet   (1 = met, 0 = missed, -1 = routine)
```

## AI use

See the AI Use Log appendix in the report.
