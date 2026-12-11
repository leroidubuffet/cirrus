# EBU loudness test set: official files

Measured locally with `tools/ebu-official.sh` on 2026-12-11 at commit
`c540b13` (cirrus-cli 0.1.0).
The test files are © EBU and are not part of this repository; see docs/conformance.md.

### EBU Tech 3341 and 3342, official EBU files at 48000 Hz: 29 of 29 cases pass

| Case | Result | Worst check | Measured | Expected |
|---|---|---|---|---|
| 3341-1 | pass | I | -22.954 | -23.000 +/-0.1 |
| 3341-2 | pass | S | -32.960 | -33.000 +/-0.1 |
| 3341-3 | pass | I | -23.014 | -23.000 +/-0.1 |
| 3341-4 | pass | I | -23.014 | -23.000 +/-0.1 |
| 3341-5 | pass | I | -22.979 | -23.000 +/-0.1 |
| 3341-6 | pass | I | -23.017 | -23.000 +/-0.1 |
| 3341-7 | pass | I | -22.986 | -23.000 +/-0.1 |
| 3341-8 | pass | I | -22.998 | -23.000 +/-0.1 |
| 3341-9 | pass | max S after 3 s | -22.986 | -23.000 +/-0.1 |
| 3341-10 | pass | max S, file 2 | -22.993 | -23.000 +/-0.1 |
| 3341-11 | pass | max S, tone 2 | -36.993 | -37.000 +/-0.1 |
| 3341-12 | pass | min M after 1 s | -22.960 | -23.000 +/-0.1 |
| 3341-13 | pass | max M, file 12 | -22.994 | -23.000 +/-0.1 |
| 3341-14 | pass | max M, tone 2 | -36.994 | -37.000 +/-0.1 |
| 3341-15 | pass | max true peak | -6.000 | -6.000 +0.2/-0.4 |
| 3341-16 | pass | max true peak | -6.000 | -6.000 +0.2/-0.4 |
| 3341-17 | pass | max true peak | -6.000 | -6.000 +0.2/-0.4 |
| 3341-18 | pass | max true peak | -6.000 | -6.000 +0.2/-0.4 |
| 3341-19 | pass | max true peak | 3.010 | 3.000 +0.2/-0.4 |
| 3341-20 | pass | max true peak | -0.130 | 0.000 +0.2/-0.4 |
| 3341-21 | pass | max true peak | -0.126 | 0.000 +0.2/-0.4 |
| 3341-22 | pass | max true peak | -0.131 | 0.000 +0.2/-0.4 |
| 3341-23 | pass | max true peak | -0.126 | 0.000 +0.2/-0.4 |
| 3342-1 | pass | LRA | 10.000 | 10.000 +/-1.0 |
| 3342-2 | pass | LRA | 5.000 | 5.000 +/-1.0 |
| 3342-3 | pass | LRA | 19.990 | 20.000 +/-1.0 |
| 3342-4 | pass | LRA | 15.000 | 15.000 +/-1.0 |
| 3342-5 | pass | LRA | 4.980 | 5.000 +/-1.0 |
| 3342-6 | pass | LRA | 15.010 | 15.000 +/-1.0 |

