# Battery Memory

**An electric car's main computer, on QNX 8.0, that keeps its battery's
whole life history, learns what is normal for *that* battery, and warns
early, while a top-priority safety guard never misses its deadline.**

| | |
|---|---|
| Video | [Battery Memory on YouTube (2:50)](https://youtu.be/xUyhw8MKkd4) |
| Category | Automotive & Mobility |
| Runs on | QNX SDP 8.0, QEMU `virt` aarch64le guest (QNX's own QEMU target) |
| Toolchain | `qcc -Vgcc_ntoaarch64le` (GCC 12.2.0), from a linux/amd64 container |
| Data | NASA PCoE Battery Data Set, 34 real lithium-ion cells (not in this repo; fetched from NASA) |
| Companion entry | [DuckDB on QNX 8.0](https://github.com/maxbaker729/duckdb-qnx) — the analytics database ported for this; its storage backend passes the same tests on QNX, while the live pipeline still runs on SQLite |
| Tools | C11, QNX message passing, SQLite (from the QNX SDK), DuckDB (ported), Python for the data converter. Code written test-first with Claude Code (Anthropic's AI coding assistant); every part reviewed and explained by Max Baker. |

## What it does

A car battery wears out slowly and differently in every car. Battery
Memory keeps every charge and discharge the car ever saw, learns this
battery's own normal over its first 20 cycles, and then says, in plain
words, when it starts behaving differently ("running 0.4 °C per amp hotter
than its own normal") and roughly how long until it needs service.

The learning runs in the background, on the same computer as the safety
work. That is only safe on a real-time OS: the guard, which checks every
reading against hard limits, runs at the top priority, so the analysis can
never make it late. This repo shows that with numbers.

![The driver screen after 90 cycles of NASA battery B0005](docs/img/driver-screen.png)

## The QNX parts (where to look)

| What | Where |
|---|---|
| Five processes on SCHED_FIFO priorities (guard 50, feed 40, screen 15, recorder 12, learner 8) | `src/qnx/common.h` |
| feed → guard by `MsgSend` on a **fixed-priority channel** (`_NTO_CHF_FIXED_PRIORITY`, `name_attach`), so a sender never lifts the guard's priority | `src/qnx/guard.c`, `src/qnx/feed.c` |
| guard → recorder through a lock-free ring in `/dev/shmem`; the recorder registers a pulse (`MsgRegisterEvent`) and the guard wakes it with `MsgDeliverEvent`, which never blocks — the guard never sends to a lower-priority process | `src/core/ring.c`, `src/qnx/guard.c`, `src/qnx/recorder.c` |
| Reaction time from `ClockCycles()` and `SYSPAGE_ENTRY(qtime)->cycles_per_sec` | `src/qnx/common.c` |
| Status shared with the screen through a seqlock in `/dev/shmem`, so the guard never waits for a reader | `src/qnx/state.c` |
| Driver screen: a tiny HTTP server on the car computer | `src/qnx/dashd.c`, `web/index.html` |

## Results (QEMU on a Mac: timing is relative, QEMU TCG, not hardware)

- **Pipeline** (`tests/qnx/test_pipeline.sh`): 27,536 readings, every one
  stored, 0 missed deadlines; the guard reacts within 127 µs 99% of the time.
- **Failures** (`tests/qnx/qnx_*.sh`), each injected while the replay runs:
  learner killed, recorder restarted, disk filled. The guard missed no
  deadline in any of them; nothing was stored twice; with a full disk every
  reading was either stored or counted as dropped.
- **Overload proof** (`tools/proof.sh`, [`docs/PROOF.md`](docs/PROOF.md)): one
  emulated CPU, the learner re-analysing the whole history non-stop. With the
  guard at top priority: **0 missed deadlines in 35,207 readings**, worst
  reaction 102 µs. The same build with the guard at the learner's priority
  (a deliberate comparison): **1,401 missed (4.0%)**, worst 2.27 seconds.
- **Does the learner warn earlier?** (`docs/EVALUATION.md`, all 34 cells):
  on batteries tested at 4 °C a fixed "below 80% of rated" rule alarms at
  cycle 1, because a cold battery simply holds less; the learner does not.
  On room-temperature batteries it is mixed, and the page says so.

## Build and run

Setup (QNX SDP 8.0, the build container, the QEMU guest) is in
[`docs/SETUP.md`](docs/SETUP.md). Then:

```bash
make test                                   # host unit tests (C + Python)
python3 -m venv .venv && .venv/bin/pip install scipy && tools/fetch_dataset.sh   # NASA data
tools/qnx.sh up                             # boot QNX 8.0 in QEMU
tests/qnx/test_pipeline.sh                  # build for QNX, replay a battery, check it
tools/proof.sh protected && tools/proof.sh unprotected   # the overload proof
```

The driver screen: `tools/qnx.sh sh 'cd /tmp/bm && ./dashd &'`, then open
<http://localhost:8080>.

## Honest limits

- No real car: the readings are NASA's lab recordings, replayed with rests
  shortened.
- In a real car the battery's own chip makes the first emergency cut-off.
  This guard is the car computer's vehicle-level response.
- Emulator timing is relative. QNX 8.0 has no adaptive partitioning, so the
  protection is thread priority alone, shown on one emulated CPU.
- The live pipeline stores its history in SQLite; the DuckDB backend passes
  the same storage tests on QNX but is not yet wired into the live pipeline.

## Licence

Apache-2.0 (see `LICENSE`). NASA data: see `data/README.md`.
