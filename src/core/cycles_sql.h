/* The same per-cycle metrics as cycles_summarize(), in SQL, for the storage
 * backends (SQLite and DuckDB both run it). Table:
 *   readings(t_ms, cycle, phase, volts, amps, temp_c)
 * Parameter 1: the first cycle to return.
 * Columns: cycle, capacity_ah, temp_rise_per_amp, charge_minutes, complete.
 * tests/test_cycles.c checks it gives the same numbers as the C code. */
#ifndef CYCLES_SQL_H
#define CYCLES_SQL_H

#define CYCLES_SQL \
"WITH r AS (" \
"  SELECT cycle, t_ms, phase, amps, temp_c," \
"    LAG(t_ms) OVER (PARTITION BY cycle ORDER BY t_ms) AS prev_t," \
"    LAG(amps) OVER (PARTITION BY cycle ORDER BY t_ms) AS prev_a," \
"    FIRST_VALUE(temp_c) OVER (PARTITION BY cycle, phase ORDER BY t_ms) AS first_temp," \
"    LAG(t_ms) OVER (PARTITION BY cycle, phase ORDER BY t_ms) AS prev_same" \
"  FROM readings WHERE cycle >= ?" \
") " \
"SELECT cycle," \
"  SUM(CASE WHEN prev_t IS NOT NULL AND t_ms - prev_t <= 60000" \
"      THEN 0.5 * ((CASE WHEN amps < 0 THEN -amps ELSE 0 END)" \
"                + (CASE WHEN prev_a < 0 THEN -prev_a ELSE 0 END)) * (t_ms - prev_t)" \
"      ELSE 0 END) / 3600000.0 AS capacity_ah," \
"  COALESCE((MAX(CASE WHEN phase = 2 THEN temp_c END)" \
"           - MAX(CASE WHEN phase = 2 THEN first_temp END))" \
"          / NULLIF(AVG(CASE WHEN phase = 2 THEN ABS(amps) END), 0), 0) AS temp_rise_per_amp," \
"  COALESCE((MAX(CASE WHEN phase = 1 THEN t_ms END)" \
"           - MIN(CASE WHEN phase = 1 THEN t_ms END)) / 60000.0, 0) AS charge_minutes," \
"  CASE WHEN SUM(CASE WHEN phase = 1 THEN 1 ELSE 0 END) > 0" \
"        AND SUM(CASE WHEN phase = 2 THEN 1 ELSE 0 END) > 0" \
"        AND SUM(CASE WHEN phase = 2 AND t_ms - prev_same > 60000 THEN 1 ELSE 0 END) = 0" \
"       THEN 1 ELSE 0 END AS complete " \
"FROM r GROUP BY cycle ORDER BY cycle"

#endif
