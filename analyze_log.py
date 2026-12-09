#!/usr/bin/env python3
"""
analyze_log.py  (Task 2C helper)

Reads a raw Serial Monitor log from the team sketch and checks it.
It uses only the JOB and MSG lines, so the ESP boot text can stay in the file.

Usage:
  python3 analyze_log.py logs/run1-normal-urgentfirst.txt
  python3 analyze_log.py logs/run1-normal-urgentfirst.txt --trace 195 220

What it does:
  1. Checks the log is consistent (start delay and response time add up,
     job numbers have no gaps).
  2. Counts jobs observed, max response and deadline misses for each task.
  3. Counts a periodic job as a MISS if its deadline has passed and it never
     appears in the log (the brief says: unfinished at the deadline = miss).
  4. Checks every urgent message against the urgent deadline.
  5. With --trace A B, prints release, start and finish events in time order
     between A and B milliseconds (useful for the report trace).

If the team changes a period or a deadline, change the PERIODIC table below.
"""
import argparse
import re
import sys

# Periodic tasks: name -> (period in ms, deadline in ms). Same as the team's Part 1 table.
PERIODIC = {
    "SENSOR": (50, 50),
    "DISPLAY": (500, 500),
    "TREND": (200, 200),
}
URGENT_DEADLINE_MS = 20.0


def read_log(path):
    header = ""
    jobs = []  # (task, id, release, start, finish, start_delay, response) in microseconds
    msgs = []  # (name, event, deliver, end_to_end, flag)
    bad = 0
    with open(path, errors="replace") as f:
        for line in f:
            line = line.strip()
            if line.startswith("# Flood warning start"):
                header = line
            elif line.startswith("JOB,"):
                p = line.split(",")
                try:
                    jobs.append((p[1], int(p[2]), int(p[3]), int(p[4]), int(p[5]), int(p[6]), int(p[7])))
                except (IndexError, ValueError):
                    bad += 1
            elif line.startswith("MSG,"):
                p = line.split(",")
                try:
                    msgs.append((p[1], int(p[2]), int(p[3]), int(p[4]), int(p[5])))
                except (IndexError, ValueError):
                    bad += 1
    return header, jobs, msgs, bad


def ms(us):
    return us / 1000.0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("log")
    ap.add_argument("--trace", nargs=2, type=float, metavar=("FROM_MS", "TO_MS"))
    args = ap.parse_args()

    header, jobs, msgs, bad = read_log(args.log)
    if not jobs:
        sys.exit("No JOB lines found. Is this the right file?")

    m = re.search(r"tick=(\d+) Hz", header)
    print("Log:", args.log)
    print("Tick rate:", (m.group(1) + " Hz") if m else "not found in header")
    print("Lines skipped because they were cut or damaged:", bad)

    # 1. Consistency checks
    problems = []
    for t, i, rel, st, fin, sd, rs in jobs:
        if st - rel != sd:
            problems.append(f"{t} {i}: start delay does not equal start minus release")
        if fin - rel != rs:
            problems.append(f"{t} {i}: response does not equal finish minus release")
        if st < rel:
            problems.append(f"{t} {i}: starts before its release")
        if fin < st:
            problems.append(f"{t} {i}: finishes before it starts")
    by_task = {}
    for j in jobs:
        by_task.setdefault(j[0], []).append(j)
    for t, lst in by_task.items():
        ids = sorted(j[1] for j in lst)
        if len(ids) != len(set(ids)):
            problems.append(f"{t}: a job number appears twice")
    end_us = max(j[4] for j in jobs)  # last time seen in the log

    # 2 and 3. Per task results
    print("\nPer task (times in ms)")
    print(f"{'task':8} {'observed':>8} {'max resp':>9} {'late':>5} {'never logged':>13} {'max start delay':>16}")
    for t in sorted(by_task):
        lst = by_task[t]
        max_resp = max(ms(j[6]) for j in lst)
        max_sd = max(ms(j[5]) for j in lst)
        if t in PERIODIC:
            period, deadline = PERIODIC[t]
            late = sum(1 for j in lst if ms(j[6]) > deadline)
            # Jobs whose deadline is already over at the end of the log must be present.
            due = [k for k in range(0, int(ms(end_us) // period) + 2)
                   if k * period + deadline <= ms(end_us)]
            have = {j[1] for j in lst}
            missing = [k for k in due if k not in have]
            miss_txt = str(len(missing))
            if missing:
                problems.append(f"{t}: job numbers missing from the log although their deadline passed: {missing[:10]} (never finished, or the record was dropped)")
            print(f"{t:8} {len(lst):8d} {max_resp:9.3f} {late:5d} {miss_txt:>13} {max_sd:16.3f}")
        else:
            print(f"{t:8} {len(lst):8d} {max_resp:9.3f} {'-':>5} {'-':>13} {max_sd:16.3f}")
    print("(LINK and SIREN jobs are triggered by messages, so they have no fixed deadline here.)")

    # 4. Messages
    urgent = [x for x in msgs if x[0].startswith("U")]
    routine = [x for x in msgs if x[0].startswith("R")]
    print("\nMessages (end to end = siren done minus event time)")
    if urgent:
        worst = max(urgent, key=lambda x: x[3])
        missed = [x for x in urgent if ms(x[3]) > URGENT_DEADLINE_MS]
        flag_miss = [x for x in urgent if x[4] == 0]
        print(f"urgent : {len(urgent)} observed, max {ms(worst[3]):.3f} ms ({worst[0]}), "
              f"misses of the {URGENT_DEADLINE_MS:g} ms deadline: {len(missed)}")
        if len(missed) != len(flag_miss):
            problems.append("urgent misses counted here differ from the flag printed by the sketch")
    if routine:
        worst = max(routine, key=lambda x: x[3])
        print(f"routine: {len(routine)} observed, max {ms(worst[3]):.3f} ms ({worst[0]})")

    print("\nChecks")
    if problems:
        for p in problems:
            print(" PROBLEM:", p)
    else:
        print(" All consistent: no gaps, no unfinished jobs past their deadline, numbers add up.")
    print(f" Last time seen in the log: {ms(end_us):.3f} ms")

    # 5. Trace
    if args.trace:
        a, b = args.trace
        ev = []
        for t, i, rel, st, fin, sd, rs in jobs:
            for when, what in ((rel, "RELEASE"), (st, "START  "), (fin, "FINISH ")):
                if a <= ms(when) <= b:
                    ev.append((when, {"RELEASE": 0, "START  ": 1, "FINISH ": 2}[what], what, f"{t} #{i}"))
        for name, event, deliver, e2e, flag in msgs:
            if a <= ms(event) <= b:
                ev.append((event, -1, "EVENT  ", f"message {name} created"))
        ev.sort()
        print(f"\nTrace {a:g} to {b:g} ms")
        for when, _, what, who in ev:
            print(f"{ms(when):10.3f} ms  {what}  {who}")


if __name__ == "__main__":
    main()
