# MKS-70 Tone A VCF display mapping

**Bench setup** — Pico 2 navigation build, channel 3, I-A1, Tone A 83. The outgoing IPR raw value and incoming r8 display are recorded separately in the [cutoff](cutoff.json), [resonance](resonance.json) and [envelope depth](envelope.json) traces. The first field in each event is its sequence number, followed by Pico milliseconds, direction and hex data. The last transmission in each run restores the raw starting value.

## Results

All 384 measured entries match the BB30 column of the earlier [firmware study](../gu280/scales.csv). The three complete runs had no increase in the receive error counter. Each run recorded 128 edits and 128 corresponding display frames, plus a restore pair. The actual spacing was 249–251 ms.

| Rack control | IPR | Mapped | Display response | Restored raw → displayed |
| --- | --- | --- | --- | --- |
| 52 VCF FREQ | 0x22 | 128/128 | 40–52 ms | 78 → 60 |
| 53 VCF RES | 0x23 | 128/128 | 40–48 ms | 27 → 21 |
| 55 VCF ENV | 0x25 | 128/128 | 40–49 ms | 20 → 15 |

Cutoff was read from the running Pico before flashing. Resonance and envelope depth used the most recent native rack readings from the same Patch and Tone before the earlier reset cleared the caches. All three returned the expected display after restoration.

## Shared display lookup

Read a raw MIDI value by adding the row base to the column offset. For raw 27 use row 24, column +3. The rack displays 21.

| Raw base | +0 | +1 | +2 | +3 | +4 | +5 | +6 | +7 |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| **0** | 00 | 00 | 01 | 01 | 02 | 03 | 04 | 05 |
| **8** | 06 | 07 | 07 | 08 | 09 | 10 | 10 | 11 |
| **16** | 12 | 13 | 14 | 14 | 15 | 16 | 17 | 17 |
| **24** | 18 | 19 | 20 | 21 | 21 | 22 | 23 | 24 |
| **32** | 24 | 25 | 26 | 27 | 28 | 28 | 29 | 30 |
| **40** | 31 | 31 | 32 | 33 | 34 | 35 | 35 | 36 |
| **48** | 37 | 38 | 38 | 39 | 40 | 41 | 42 | 42 |
| **56** | 43 | 44 | 45 | 45 | 46 | 47 | 48 | 49 |
| **64** | 50 | 50 | 51 | 52 | 53 | 53 | 54 | 55 |
| **72** | 56 | 56 | 57 | 58 | 59 | 60 | 60 | 61 |
| **80** | 62 | 63 | 63 | 64 | 65 | 66 | 67 | 67 |
| **88** | 68 | 69 | 70 | 70 | 71 | 72 | 73 | 74 |
| **96** | 74 | 75 | 76 | 77 | 77 | 78 | 79 | 80 |
| **104** | 81 | 81 | 82 | 83 | 84 | 84 | 85 | 86 |
| **112** | 87 | 88 | 89 | 90 | 91 | 92 | 93 | 94 |
| **120** | 95 | 96 | 97 | 98 | 99 | 99 | 99 | 99 |

The approximation `floor(raw × 100 / 128)` disagrees at 25 inputs. There are 74 display numbers with a single source input, 25 with two, and one with four. In particular, raw 124 through 127 all show 99. Keep the exact raw input for MIDI, pickup and editing. The conversion is one-way for display purposes.

## Method

Select the corresponding edit screen on the rack. Send each raw value once at 250 ms intervals in four ascending passes, starting at 0, 1, 2 and 3 with a stride of four. Require a matching Tone A, parameter number and label before the next send. Read the displayed digits directly. Wait 1.2 seconds after the last step and compare the restore echo with the measured entry for the supplied raw value. The echo confirms the displayed number only.

Two preliminary captures explain the test method.

- [Cutoff, stride two](cutoff-first-pass-step2.json) yielded 126 independent readings. The last two missing inputs, 126 and 127, followed 124 and 125 respectively. Their displayed values are identical. All 126 common readings agreed with the four-pass run.
- [First resonance attempt](resonance-first-pass-no-echo.json) recorded 129 transmissions including the restore and no return frames. A separate cutoff probe still worked. With the rack explicitly showing 53 VCF RES the repeated test returned all 128 values. Treat this as a bench observation. It does not prove a universal requirement to select the parameter.

The [replay and live commands](../../firmware/pico2/README.md#tone-a-display-mapping) use the saved JSON to produce the [comparison table](vcf-display.csv). The earlier [firmware study](../gu280/README.md#1-tone-parameters-and-formatting) is an independent reference. Its [parameter records](../gu280/parameters.csv) all point to the same BB30 scale for these three controls.
