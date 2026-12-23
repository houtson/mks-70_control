# MKS-70 envelope generation

**The Roland V1.06 module software generates ENV 1 and ENV 2 digitally.** The control voltages that reach the voice circuitry are analogue. Both envelopes use the same shape rules. Attack starts at a constant rate, then bends towards the peak. Decay and release fall quickly at first and progressively more slowly near their targets. Sustain sets a level.

The [Pico panel](../../firmware/pico2/README.md#envelope-graphs) uses these curves with key follow off, a fixed note-off position and the rack’s 00–99 scale. The renderer fits the changing part of each stage into the same width as the earlier straight-line sketch. That drawing is a control guide. It does not predict elapsed seconds, perceived volume, filter frequency or the effect of releasing a key partway through attack.

![Simulated Roland module level against a straight-line envelope](shape.png)

The solid trace follows repeated updates of ENV 1 with key follow off, each of the four raw controls at 64, and release after sustain has settled. The time axis rescales each stage separately to compare shapes. The width of the sustain section is arbitrary.

## Where the shape comes from

Roland's [February 1987 MKS-70 Service Notes](https://synthfool.com/docs/Roland/Roland_MKS/Roland%20MKS-70%20Service%20Notes.pdf), printed pages 5–6, show two six-voice modules with an 8031 each. The module diagram traces the control path through the analogue demultiplexers and sample-and-hold circuits. Page 6 also distinguishes the IR3R05 amplifier's linear control input from its exponential level and companding input. Neither input label specifies the time course of the signal driving it.

The evidence below comes from two archived Roland module ROM images labelled V1.06. Their envelope code and rate tables agree. These images are separate from the assigner firmware used for MIDI and the display. [Vecoven's Super JX description](https://www.vecoven.com/superjx/superjx.html) distinguishes the assigner upgrade and the optional sound-board changes. The installed module ROMs have not been read out of this rack. A modified sound board could behave differently.

## What one update does

Each envelope stores a 16-bit level. The top byte gives a coarse level from 0 to 255. At a fixed rate setting the software multiplies a table coefficient by a factor derived from that level.

| Stage | How the level changes |
| --- | --- |
| Attack | At zero attack the software sets full scale immediately. Otherwise the factor is 255 for high bytes 0–64, then 319 minus the high byte. This gives a straight start from silence followed by a slowing rise. The accumulator saturates at the peak. |
| Decay | The factor is the high byte minus the internal sustain target, with a minimum of one. Subtract the step and clamp to sustain. |
| Sustain | The held level is the internally scaled target. A full sustain setting leaves very little decay to show. |
| Release | The factor is the current high byte, with a minimum of one. Subtract the step and clamp at zero. The release starts from the current level. |

The integer step is the product divided by 256 with the fractional part discarded. The falling stages approximate exponential curves over much of their travel. Rounding, the minimum factor and the clamps matter near the end. At a sufficiently small coefficient a step can even round to zero. A constant increment would have produced a straight ramp.

Here is one example from the [offline check](check.py) with raw rate 64, key following disabled, sustain set to zero and a zero low byte. Values are changes in the 16-bit accumulator per routine call.

| Starting high byte | Attack | Decay | Release |
| ---: | ---: | ---: | ---: |
| 32 | +1354 | −170 | −170 |
| 64 | +1354 | −340 | −340 |
| 128 | +1014 | −680 | −680 |
| 192 | +674 | −1020 | −1020 |
| 224 | +504 | −1190 | −1190 |

The rate knob's mapping to time is a separate question from the shape of a single ramp. The firmware indexes a nonuniform coefficient table and also accepts a key-dependent adjustment. The [display format table](../gu280/parameters.csv) identifies BB30 for parameters 81–84 and 91–94. It only converts a raw value to displayed digits.

A [Super JX developer discussion, post 34](https://gearspace.com/threads/roland-mks-70-upgrade-modification-beta-testers-wanted.817800/page-2) reports a 10 ms envelope calculation interval with an interpolated voltage update midway through. Interpolation can be linear even when the overall envelope is curved. The offline check does not establish hardware timing.

## Reproduce the check

Run from the project root with your own module dumps. The repository contains no ROM data for this check.

```sh
python3 -B docs/envelopes/check.py /path/to/MKS70_V106_Module_Board_ROM-{B,C}.BIN
```

The [checker](check.py) identifies the two images by SHA-256 and runs the relevant 8031 instructions to return from one envelope update. It compares the resulting accumulator with a separate arithmetic model. Both images passed 62,256 comparisons each, covering both envelopes, the three moving stages, six rates, four sustain settings, the high-byte range applicable to each stage and both extrema of the low byte. This is an offline check of the routine, with no scheduler, analogue output or listening test.

| ROM location | Evidence |
| --- | --- |
| `0x03FC`, `0x0429` | First voice calls the two envelope entries with separate state pointers. The other five voices repeat this pattern. |
| `0x100E`, `0x1010` | Jump entries for ENV 1 and ENV 2. |
| `0x101C`, `0x106B`, `0x10B3` | ENV 1 gate/attack, decay and release. Internal control bytes `0x3E–0x41`. |
| `0x10F9`, `0x1148`, `0x1190` | ENV 2 equivalents. Internal control bytes `0x42–0x45`. |
| `0x1AB4` | Big-endian rate coefficients shared by both envelopes. |
| `0x2075`, `0x1803`, `0x20C1` | Module receive path, parameter translation and one-bit left rotation of seven-bit values. Module indexes differ from external Tone IPR addresses. |
