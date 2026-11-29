# Video scripts (each under 2:50)

Max records these himself, in his own words; the lines below are a guide.
Rules: QNX on screen by 0:10, YouTube, no third-party music or trademarks.

## Video 1: Battery Memory (Automotive & Mobility)

| time | on screen | say (roughly) |
|---|---|---|
| 0:00 | Terminal: `uname -a` on the QNX guest, then `pidin` showing guard, feed, recorder, learner | "This is QNX 8.0 running as a car's main computer." |
| 0:10 | The driver screen, learning (k/20 cycles) | "Every battery wears out differently. A fixed warning threshold is wrong for most of them." |
| 0:30 | `docs/EVALUATION.md`: the 4 °C rows | "Here's NASA data: on cold batteries a fixed rule raises an alarm on day one. This learns each battery's own normal instead." |
| 0:55 | The screen through a simulated year: capacity sliding, the heat warning appearing at cycle ~59 | "Fifty cycles before the battery hits the service line, it notices it's running hotter than its own normal." |
| 1:30 | `docs/PROOF.md`: protected vs unprotected, side by side | "That analysis runs next to the safety guard. Here's why QNX matters: same load, same code. With the guard on top priority, zero missed deadlines. Give it the learner's priority, a deliberate comparison, and it misses." |
| 2:10 | The guard firing on B0038's real over-temperature reading | "And when a real limit is broken, the guard reacts in microseconds." |
| 2:30 | README front table | "Code, data source and build steps are in the repo. Timing is from an emulator, so it's relative." |

## Video 2: DuckDB on QNX (Open-Source Contribution & Ports)

| time | on screen | say (roughly) |
|---|---|---|
| 0:00 | QNX guest: `./duckdb -c "select 42"` | "This is DuckDB running on QNX 8.0. As far as I can find, the first time." |
| 0:10 | The million-row sum, `pragma platform` → `qnx_arm64` | "Full analytical SQL on a car computer." |
| 0:40 | README "What broke" table | "Eleven things broke. Here's each one and its fix, mostly one line each." |
| 1:40 | `unittest` results | "DuckDB's own test suite on QNX: (numbers)." |
| 2:10 | Battery Memory using it | "And it's the storage engine behind my Battery Memory entry." |
