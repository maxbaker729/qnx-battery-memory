# Polish backlog

Rough edges seen while building, kept for the improvement pass after
everything works. Each line: what, where, why it matters to a judge.

## The learner (Task 6, tune in Task 12)
- "Months to service" jumps around on real data (B0005: 7.2 at cycle 21,
  25.3 at 40, 3.1 at 59). NASA cells recover some capacity after long rests,
  which throws off a 30-cycle straight-line fit. Try a longer window, a
  robust fit, or ignoring recovery bumps. Judges will see this number first.
- Drift watches heat per amp and charge time only. Capacity drift (sudden
  drops, like B0041's) could be a third signal.
- "Cycles per month = 25" is an assumption; label it on screen, or let the
  driver set it.

## Data (Task 2)
- Converted CSVs are 281 MB; fine on the Mac, too big for the QNX guest's
  58 MB data disk. Feed may need a binary or downsampled form on QNX.
- B0007 dips below 2.0 V under load (24 under-voltage alerts): decide whether
  that is a real alarm or the limit should allow load sag.

## DuckDB port (Task 3)
- The C API's `sel_t` clash: programs must include duckdb.h before system
  headers on QNX. A cleaner upstream fix may rename or guard it; discuss in
  the PR.
- `qcc` itself is not usable with DuckDB's CMake (it checks for GNU/Clang in
  23 places); a CMake patch accepting "QCC" would let QNX's own wrapper work.

## Demo
- B0005 runs clean; B0038 has a real over-temperature event (to 70 °C) to
  show the guard firing.

## QNX pipeline (Task 8)
- Logs go to stderr files; QNX's slog2 would look more native to QNX judges.
- The guest's /data disk is 63 MB; rebuild the image with a bigger data
  partition (mkqnximage) for full-life replays with the history on disk.
- feed compresses rests to 60 s: label the replay clock as "compressed time"
  on screen.

## Evaluation (Task 12)
- Add "capacity fading faster than its own recent rate" as a third drift
  signal; heat drift alone warns later than a fixed rule on B0006, B0018.
- End of life relative to the battery's own starting capacity (70%), so
  cold batteries can be scored fairly.
- Say "sensor fault" when readings are impossible (B0050, B0052), instead
  of staying in "learning".
- The months-to-service number is jumpy (see above); try fit_window 50.

## DuckDB in the live pipeline (Task 4)
- The DuckDB backend passes the storage tests on QNX, but the live pipeline
  still runs on SQLite: DuckDB allows one read-write process per file. Let
  the learner send its queries to the recorder by QNX message; with
  priority inheritance the query runs at the learner's priority (8), which
  is itself a nice QNX point for the video.

## Driver screen (Task 11)
- SQLite has no index on `cycle`; the learner's incremental query scans the
  whole table (26 s rounds under load on the emulator). Add
  `CREATE INDEX ON readings(cycle)` for SQLite.
- The page says "Service due within a month" from the jumpy projection;
  fix the projection first (see the learner section).
