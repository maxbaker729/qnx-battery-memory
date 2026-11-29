# The overload proof

Timing is **relative, QEMU TCG, not hardware**: QEMU emulates the CPU in software on a Mac, so the
numbers show how the two runs compare under the same load, not what a real
car computer would measure.

## What was run

The same build twice, on one emulated CPU (`-smp 1`), replaying battery
data at 1000x for 120 s while the learner ran its
heavy analysis (the whole battery history re-analysed every
round). The guard must react to every reading within 5,000 us.

- **Protected:** the guard at priority 50, above the learner
  (priority 8). QNX runs the guard the moment a reading arrives.
- **Unprotected:** the guard started at priority 8, the same
  as the learner. This is a **deliberate comparison**, made by changing one
  number; it is not a failure that happened by itself. It shows what the
  priority buys.

## Results

| run | guard priority | readings | missed deadlines | miss rate | 99% react within (us)* | worst (us) |
|---|---|---|---|---|---|---|
| Protected | 50 | 35,207 | 0 | 0.00% | 31 | 102 |
| Unprotected | 8 | 34,938 | 1,401 | 4.01% | 65,535 | 2,268,586 |

## Reaction times

Protected:

```
      8-15      us | ######################################## 25,553
     16-31      us | ############### 9,618
     32-63      us | # 30
     64-127     us | # 6
```

Unprotected:

```
      8-15      us | ######################################## 24,882
     16-31      us | ######## 4,765
     32-63      us | # 255
     64-127     us | # 771
    128-255     us | # 911
    256-511     us | # 812
    512-1,023   us | # 809
  1,024-2,047   us | # 196
  2,048-4,095   us | # 87
  4,096-8,191   us | # 148
  8,192-16,383  us | # 51  <- late
 16,384-32,767  us | # 624  <- late
 32,768-65,535  us | # 543  <- late
 65,536-131,071 us | # 19  <- late
131,072-262,143 us | # 28  <- late
262,144-524,287 us | # 19  <- late
524,288-1,048,575 us |  0  <- late
1,048,576-2,097,151 us | # 12  <- late
2,097,152-4,194,303 us | # 6  <- late
```

Buckets double in width; "late" marks buckets past the 5,000 us deadline.
\* The top of the histogram bucket that holds the 99th percentile.
## How to reproduce

```bash
tools/proof.sh protected 120 1000
tools/proof.sh unprotected 120 1000
python3 tools/proof_report.py output/proof-protected.json output/proof-unprotected.json > docs/PROOF.md
```

Run on 2026-11-29 on an Apple M5 Mac (QEMU 11.1.3, TCG, `-smp 1`,
3 GB guest), with nothing else running on the Mac. The replay is NASA
battery B0005, cycles 61-100, at 1000x, after 60 cycles of history were
stored at normal load. During that history phase, at 50,000x, the
second run's recorder fell behind and 3,872 of 146,698 history readings
were dropped (counted); this affects only how much history the learner
scans, not the measurement.
