# Devpost text (draft for Max to edit into his own words)

## Battery Memory

**Tagline:** A car computer that learns its own battery's normal and warns
early, while QNX keeps the safety guard on time.

**Inspiration:** Battery health warnings use one threshold for every car,
but every battery ages differently, and a cold one looks "worn" from day
one. The car already sees every charge; it can learn from them.

**What it does:** Replays a real NASA battery's life on QNX 8.0. A guard
checks every reading against hard limits within 5 ms. A recorder keeps the
whole history. A learner finds this battery's normal, warns in plain words
when it drifts, and estimates months to service. A screen shows it all.

**How we built it:** C on QNX 8.0 (QEMU aarch64le): five processes,
message passing on a fixed-priority channel, a lock-free ring in shared
memory, pulses at the receiver's priority. SQLite from the QNX SDK, and a
DuckDB port (the companion entry). Python only to convert NASA's files.
Written test-first with Claude Code; I reviewed every part.

**Challenges:** Porting DuckDB (eleven fixes). Making the emulator
measurement honest: a deliberate comparison, not a staged failure. NASA's
data had charger spikes and a missing charge in battery 5's log.

**Accomplishments:** Under a non-stop analysis load on one CPU, 0 missed
deadlines in 35,207 readings at top priority, against 1,401 missed (worst
2.27 s) when the guard shares the learner's priority. 0 missed deadlines
with the learner killed, the recorder restarted and the disk full. On cold batteries, no false alarm
where a fixed rule alarms at cycle 1.

**What we learned:** Fill in yourself.

**What's next:** A third warning signal (capacity fading faster than its
own recent rate), DuckDB in the live pipeline, real hardware timing, a
fleet view.

**Built with:** qnx, c, duckdb, sqlite, qemu, python

## DuckDB on QNX 8.0

**Tagline:** DuckDB, the in-process analytics database, built and running
on QNX 8.0.

**What it does / how:** Eleven fixes, each a small patch or a build flag,
listed with the error each one solves. CLI and C API checks pass on QNX;
DuckDB's own test suite results in the README.

**Pull request:** Max writes and opens it himself (DuckDB's AI policy).
