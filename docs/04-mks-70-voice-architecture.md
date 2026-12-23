# Roland MKS-70 — Voice Architecture and Circuit Analysis

**Project:** MKS-70 · **Revision:** 1.0 · **Archived:** 11 December 2026

**Status:** Engineering reference adapted from the preceding service-note analysis. This is not a verified circuit netlist or a substitute for the original Roland documentation. The source PDFs were unavailable in the workspace at the time of archiving, so no new source verification has been undertaken. Original page pointers and uncertain component identifications are retained for subsequent checking. Diagrams are functional reconstructions, not production schematics; waveforms and transfer functions are illustrative rather than measured.

## Executive overview

The MKS-70 is a digitally controlled analogue synthesiser, with two substantially independent six-voice synthesis engines under a common digital supervisory system. Although oscillator timing and modulation are largely controlled digitally, the principal audio path is analogue.

Notable aspects of its architecture are:

- Analogue oscillator waveforms generated from digitally programmed timing circuits.
- Pitch-dependent compensation of the oscillator charging current.
- An additional fine-tuning circuit for DCO-2 and hardware oscillator synchronisation.
- A fourth-order resonant low-pass filter implemented using two cascaded state-variable sections.
- An integrated VCF and VCA (IR3R05).
- Analogue companding to improve signal-to-noise ratio.
- Independent stereo analogue chorus circuitry for each six-voice module.

The module boards are also shared with the Roland JX-10 (service notes, circuit descriptions).

## 1. Overall system architecture

```text
 MIDI             Front panel             PG-800
   \                   |                  /
                 Assigner board
             63B01 CPU / patch memory
                      / \
                     /   \
     Module A                          Module B
     8031 CPU                          8031 CPU
         |                                 |
     Voices 1–6                        Voices 1–6
         |                                 |
     Mixer / stereo chorus             Mixer / stereo chorus
         |                                 |
       A-L A-R                           B-L B-R
                      \  /
                Jack / mix board
```

| Processor | Quantity | Function |
|---|---:|---|
| Hitachi 63B01 | 1 | Master CPU, voice assignment and supervisory control |
| Intel 8031 architecture | 2 | Local synthesis control, one per module board |
| NEC µPD7538AC | 1 | Display control |

Each module contains six complete voices: 12 DCOs, six filters, six primary VCAs and a two-channel chorus circuit. The whole unit therefore contains 24 DCOs and 12 main filters and VCAs.

DUAL mode plays two six-voice tone engines simultaneously, normally giving six layered notes. WHOLE mode programs the modules with the same tone for 12-note polyphony. The division is fundamental to the hardware rather than merely a layering feature in software.

**Source:** Service notes system and module block diagrams, printed pp. 5–6 (PDF page mapping in the source appendix); owner's manual, keyboard modes.

## 2. Individual voice architecture

```text
      Programmable counters (82C54/82C53)
          |                         |
   DCO-1 timing              DCO-2 timing
          |---- sync reset -------->|
          v                         v
   Analogue wave shaping     Analogue wave shaping
          |                         |
          +----- mixer / AM --------+
                      |
             Resonant LPF (24 dB/oct) <--- cutoff, resonance
                      |
                 VCA (IR3R05)        <--- envelope, level
                      |
             Shared six-voice mixer
                      |
               Shared analogue processing
```

Shared noise is available through waveform selection. Envelopes, LFO, key tracking and velocity influence appropriate pitch, mixer, filter and amplifier parameters through the control system. Confirm the exact shared high-pass and companding order against the schematic.

| Component | Function |
|---|---|
| M5M82C54P | Programmable oscillator timing counters |
| M74LS161 | Clock prescaler |
| TC4066 | Analogue switching, waveform selection and sync |
| M5218 | Oscillator waveform generation and mixing |
| BU4051 | Control-voltage multiplexing |
| NJM064 | Control-voltage sample-and-hold buffers |
| MM5437 | Digital noise source |
| IR3R05 | Analogue resonant filter and primary amplifier |

The six voices share digital control and timing infrastructure but each has dedicated analogue oscillator-shaping circuits, filter and primary VCA.

**Source:** Module block diagram, circuit descriptions and parts list.

## 3. DCO architecture

### 3.1 Digital frequency generation

An 8 MHz master clock is distributed from the assigner board to the module boards. It passes through a prescaler before reaching the programmable interval timers.

```text
 8 MHz clock -> IC17 LS161 prescaler -> IC19/20 82C54 counters
                 ÷2, ÷4, ÷8, ÷16             |
                                          Timing square wave
                                                |
                                        Analogue wave shaper
```

The approximate DCO-1 relationship is:

```
f_DCO = 8,000,000 / (P × N)
```

where P is the prescaler division ratio and N is the programmed counter division ratio (subject to the programmed mode and count convention).

Each 82C54 contains three independent 16-bit counters; four devices per module provide 12 oscillator timing signals. The prescaler allows the design to manage available count range across oscillator pitches. Pitch is set primarily by digital clock division rather than an analogue exponential voltage-to-frequency converter, helping explain the MKS-70's tuning stability.

### 3.2 DCO-2 fine tuning

| Reference | Component or function |
|---|---|
| IC12 | LS00 NAND logic |
| IC14 | 8155 RAM, I/O and programmable timer |
| IC21/22 | DCO-2 programmable counters |

The DCO-2 clock path includes additional timer and logic circuitry that reduces its effective clock frequency. At the centred fine-tuning setting it still reduces the clock; the module CPU compensates by offsetting its programmed pitch data. At maximum positive fine tuning the additional reduction ceases, allowing tuning both above and below DCO-1 despite a clock reduction mechanism.

The owner's manual specifies a fine-tuning range of ±50 cents. Precise timing quantisation, gating and any cycle-to-cycle effects remain candidates for measurement.

**Source:** Service notes DCO circuit description (PDF pp. 12–13); owner's manual DCO fine-tuning description.

## 4. Analogue waveform generation

### 4.1 Sawtooth generation

The programmable counter's output synchronises a physical analogue ramp rather than passing through an audio DAC.

| Reference | Function |
|---|---|
| T1-A | DCO-1 timing signal, first voice |
| Q9 | Capacitor discharge transistor (English description; verify against schematic/Japanese text) |
| C74 | Ramp-generating capacitor |
| IC43 | Charging circuitry |
| IC26 | Oscillator charging control-voltage path |

The square wave is differentiated to form a short reset pulse. The discharge transistor resets the capacitor, which then charges until the next reset.

```text
Timing signal       ┌──┐  ┌──┐  ┌──┐
               ─────┘  └──┘  └──┘  └──
Reset pulses        │     │     │
               ─────┴─────┴─────┴─────
Analogue ramp       /|    /|    /|
                   / |   / |   / |
               ___/  |__/  |__/  |___
```

For an ideal constant-current ramp:

```
dV/dt = I/C
Vpp ≈ I/(C × f)
```

A fixed charging current would make the waveform amplitude decrease as pitch increased. Roland compensates by increasing the charging rate with pitch, so approximately I ∝ f for a fixed target amplitude.

```text
Low note:     /|          /|          /|
             / |         / |         / |
            /  |        /  |        /  |

High note:  /| /| /| /| /| /| /| /| /|
           / |/ |/ |/ |/ |/ |/ |/ |/ |
            Same nominal height, faster cycles
```

This is central to the DCO architecture: digital period control, but analogue waveform generation by capacitor charging and reset.

### 4.2 PULS waveform

Roland describes increasing the charging rate sufficiently to overcharge the shaping circuit, flattening the top of the waveform. It therefore differs from a conventional variable-duty-cycle comparator-generated pulse.

```text
Normal charging:   /|    /|    /|
                   / |   / |   / |
Overcharging:    /¯¯|  /¯¯|  /¯¯|
                /   | /   | /   |
```

PULS and SQUAR are separate waveform selections; conventional programmable PWM is not provided. Adjustable charging rate or a separate comparator could be investigated as a modification, but first establish the interaction with pitch compensation and waveform selection. The notes do not give a measured pulse duty cycle.

**Source:** Service notes oscillator waveform circuit description (PDF p. 13).

## 5. Oscillator synchronisation and cross-modulation

### 5.1 Hard sync

A pulse from DCO-1 is routed via an analogue switch in IC44 (4066) to the DCO-2 counter gate input and the DCO-2 analogue waveform reset circuit. Digital timing and analogue ramp generation both participate in synchronisation.

```text
Master reset:      |           |           |
DCO-1:             /-----------/-----------/--
DCO-2 free:        /---/---/---/---/---/---/--
DCO-2 synced:      /---/---/-- /---/---/-- /--
                               ^
                       forced reset at master period
```

Conceptually, for a slave-to-master frequency ratio r and time t measured in master periods, the free slave's phase is frac(r × t) and the ideal hard-synchronised phase is frac(r × frac(t)). Illustrative ratios of 1.5, 2.5, 3.7 or 5 produce different spectra; non-integer ratios truncate the last slave ramp within each master cycle. An envelope on slave pitch produces evolving harmonics while the master holds the repetition period.

### 5.2 Cross-modulation

| Circuit | Function |
|---|---|
| IC41a (M5218) | Oscillator mixer |
| IC41b (M5218) | Amplitude modulation |
| IC42 | Cross-modulation switching |

The prior reading identifies amplitude modulation, rather than conventional analogue audio-rate FM acting on VCO pitch.

| Mode | Functional description (verify exact routing) |
|---|---|
| OFF | Independent oscillators |
| SYNC 1 | Oscillator synchronisation |
| SYNC 2 | Synchronisation combined with cross-modulation |
| X MOD | Cross-modulation |

Amplitude modulation creates harmonic and potentially inharmonic sidebands useful for metallic sounds. The precise transfer characteristic and whether the circuit implements true four-quadrant ring modulation have not been established.

**Source:** Module block diagram and circuit description; owner's manual cross-modulation functions.

## 6. Voltage-controlled filter — IR3R05

Each voice has one IR3R05 custom IC incorporating the resonant low-pass filter and primary VCA. The internal functional diagram (Figure 1, printed p. 7) depicts two filter sections, current-to-voltage conversion and a VCA.

```text
                     FREQ CV       RESO CV
                         \           /
                           Filter control
                             |    |
IN -> [2-pole VCF 1] -> [2-pole VCF 2] -> [I/V] -> [VCA] -> OUT
          |   |              |   |           |      | |
         C1  C2             C3  C4         LOAD    LIN EXP
```

The Japanese circuit description identifies cascaded state-variable low-pass sections. This is not a conventional transistor ladder.

| Characteristic | Design |
|---|---|
| Topology | Cascaded two-pole state-variable sections |
| Number of poles | Four |
| Response | Resonant low-pass |
| Ultimate attenuation | 24 dB/octave, approximately 80 dB/decade |
| Frequency and resonance | Analogue control voltages |
| External filter timing capacitors | Four |
| Output | Current-to-voltage converter followed by VCA |

### 6.1 Illustrative frequency response

For a generic cascaded two-section model, with normalised frequency x = f/fc and Q1 and Q2 the two section quality factors:

```
|H(x)| = 1 / sqrt( [(1−x²)² + (x/Q1)²] × [(1−x²)² + (x/Q2)²] )
dB(x)  = 20 log10 |H(x)|
```

For illustration only, with Q1 = Q2 = 1/√2:

| Frequency relative to fc | Response |
|---:|---:|
| 0.25 × | approximately −0.03 dB |
| 0.5 × | approximately −0.53 dB |
| 1 × | −6.02 dB |
| 2 × | −24.61 dB |
| 4 × | −48.20 dB |

Increasing one section's Q produces a resonant peak. This is not a calibrated model of the IR3R05, nor a claim about how its resonance CV is distributed between sections. The combined −3 dB frequency need not equal the individual-section natural frequency.

### 6.2 Filter character and outstanding questions

The subjective warmth and smoothness may be related to upper-harmonic attenuation and cascaded low-pass response; the digital control structure improves repeatability, whereas analogue tolerance and calibration may introduce voice-to-voice variation. These are engineering interpretations, not measured sonic findings.

The service-note analysis does not establish the exact cutoff range, maximum Q, resonance feedback topology, passband loss as resonance increases, input headroom, distortion or self-oscillation behaviour. These are worthwhile experimental characterisation subjects.

### 6.3 High-pass filter

The instrument provides a four-position HPF parameter rather than continuous high-pass control. The module contains 4052 switching and associated op-amp circuitry consistent with switched filtering. Its position appears to be in shared module circuitry rather than inside every IR3R05, but the previous scan was insufficiently clear to establish exact topology or cutoff frequencies.

**Source:** IR3R05 block and circuit description, service notes PDF pp. 13–14; module schematic.

## 7. VCA and companding

The IR3R05 VCA has linear and exponential CV inputs. The earlier analysis associates the linear input with primary voice gain and the exponential input with level and companding control.

Roland describes companding involving the voice VCA and an M5241L VCA to improve the signal-to-noise ratio.

```text
 Per-voice IR3R05 gain / compression  <-- gain control
                  |
      Voice summing and chorus path
                  |
      M5241L expansion-stage VCA    <-- gain control
                  |
              Audio output
```

The principle is to improve the level of quieter useful signals relative to noise introduced in the intervening path, with complementary gain changes later. That is particularly relevant for BBD chorus noise.

The exact gain allocation, compression/expansion ratio, control law and order of associated circuitry require a full schematic trace and measurements. Do not remove or alter the companding before establishing its contribution to overall gain, noise and dynamic response.

**Source:** Service notes module circuit descriptions and diagrams (PDF pp. 11–14).

## 8. Envelopes, LFO and control-voltage generation

Each module contains an 8031 processor, firmware ROM, address decoding, multiplexers and sample-and-hold circuits. The absence of dedicated analogue envelope-generator ICs in the voice circuit, and the digitally distributed control scheme, support the interpretation that the synthesis envelopes and LFO are processor-generated.

```text
 8031 CPU / modulation calculation
               |
          CV conversion
               |
       4051 demultiplexers
       064 sample-and-hold
               |
     DCO 1 / DCO 2 / MIX / RES / VCF / VCA
```

| Reference | Function |
|---|---|
| IC10 | 8031 module CPU |
| IC1 | Module firmware ROM |
| IC23–27 | 4051 analogue demultiplexers |
| IC31–37 | NJM064 sample-and-hold stages |
| IC28–29 | DCO self-adjustment multiplexers |

The sample-and-hold stages refresh distributed analogue CVs while the CPU processes control data.

### Modulation routing overview

| Destination | ENV 1 | ENV 2 | LFO | Velocity |
|---|:---:|:---:|:---:|:---:|
| DCO-1 pitch | Yes | Yes | Yes | Yes |
| DCO-2 pitch | Yes | Yes | Yes | Yes |
| DCO-2 mixer level | Yes | Yes | — | Yes |
| VCF cutoff | Yes | Yes | Yes | Yes |
| VCA level | — | Yes | — | Yes |

This is the prior analysis's functional summary, not a verified original-firmware parameter matrix; confirm the available envelope/velocity combinations and exact VCA source choices in the owner's manual. DCO, mixer and VCF envelope selections can include normal/inverted polarity according to the original analysis; the VCA can also operate in gate mode.

Potential firmware enhancements include alternative envelope shapes, modulation routing, parameter scaling and update rates. Constraints include 8031 workload and the CV distribution hardware. The [V1.06 module ROM study](envelopes/README.md) verifies the digital envelope accumulator and stage calculations. Physical refresh timing and analogue output remain unmeasured.

**Source:** Module block diagram and schematic; owner's manual tone parameter descriptions.

## 9. Analogue chorus

Each module has its own two-channel BBD chorus, four delay channels across the whole instrument.

| Component | Function |
|---|---|
| MN3009 | Analogue bucket-brigade delay |
| MN3101 | BBD clock driver |
| M5218 | LFO, buffering, filtering and mixing |
| M5241L | Companding-related VCA |
| TC4052 | Analogue switching |

```text
                   Six-voice mono mix
                          |
                    +-----+-----+
                    |           |
              MN3009 BBD    MN3009 BBD
              MN3101 clock  MN3101 clock
                    ^           ^
                    +-- sweep --+
                     analogue LFO
                    |           |
               LPF / mix     LPF / mix
                    |           |
                   Left        Right
```

The diagram omits dry paths, gain control and detailed output mixing. Unlike the synthesis LFO, chorus modulation is realised in dedicated analogue op-amp circuitry. Variation in BBD clock frequency changes delay time, creating pitch fluctuations; output low-pass filtering suppresses clock-related artefacts.

Independent chorus processing gives each layered tone its own analogue modulation and stereo structure, rather than a single effect applied only after combining both tones.

**Source:** Module block diagram and chorus schematic.

## 10. Output architecture

Four signals from the modules feed the jack board.

```text
 Module A Left  -------> Parallel output a --+
 Module A Right -------> Parallel output b --+
 Module B Left  -------> Parallel output c --+--> summing / mix output
 Module B Right -------> Parallel output d --+
```

Switched sockets and summing amplifiers support the mono/stereo output configurations. The output-level selector affects the mixed output rather than the four parallel outputs, according to the prior analysis. Verify jack nomenclature and switching against the jack board.

This explains the previously reported apparent channel imbalance when MIX was used as one half of a stereo pair: MIX is not equivalent to a dedicated left/right channel.

**Source:** Service notes jack board schematic (PDF pp. 31–32); owner's manual output connections.

## 11. Comparison with traditional analogue architectures

| Function | Traditional VCO-based analogue synth | MKS-70 |
|---|---|---|
| Oscillator timing | Analogue VCO | Programmable digital counters |
| Sawtooth | Analogue ramp | Digitally reset analogue ramp |
| Pitch tracking | Exponential converter | Digital calculation |
| Envelope generation | Analogue timing circuitry | Processor-based |
| Synthesis LFO | Analogue oscillator | Processor-based |
| Filter | Analogue | Analogue IR3R05 |
| Amplification | Analogue | Analogue with companding |
| Patch memory | Sometimes absent | Digital |
| Chorus | External or analogue | Independent analogue BBDs |
| Voice allocation | Logic or processor | Microprocessor-controlled |

Digital control improves flexibility, repeatability and manufacturing economics without replacing the analogue signal path.

## 12. Modification opportunities

These are investigation proposals rather than validated modifications. Difficulty is a preliminary estimate.

| Modification | Potential | Difficulty |
|---|---|---|
| Enhanced firmware and external controller | Very high | Low–medium |
| Alternative envelope shapes and routings | Very high | High |
| Variable chorus rate and depth | High | Medium |
| Additional pulse shaping or PWM | High | High |
| Adjustable oscillator mixer drive | High | Medium |
| External audio input to filter | High | High |
| Continuous HPF control | Medium | Medium |
| Individual voice outputs | Medium | High |
| Alternative filter responses | Uncertain | Very high |

**Chorus:** Start by establishing clock modulation rate/depth, dry/wet signal taps and gain structure. Only the two shared module circuits would require modification, rather than all 12 voices.

**Expanded modulation:** Alternative LFO waveforms, envelope curves, oscillator-specific modulation and more complex time-dependent routing may be possible with module firmware changes. Confirm original ROM structure, CPU capacity and CV update rates.

**Filter drive:** Establish the original mixer level, IR3R05 input headroom and downstream companding before testing an adjustable increase in oscillator mix level. Check harmonic distortion and resonance behaviour against input level.

**Pulse-width modulation:** Investigate adjustable ramp charging or an additional comparator driven by the ramp. Preserve pitch-dependent amplitude compensation and verify waveform switching.

## 13. Suggested bench characterisation

| Test | Measurement objective |
|---|---|
| DCO sawtooth versus pitch | Amplitude compensation across octaves |
| DCO PULS waveform | Duty cycle and shape versus pitch |
| DCO-2 fine tuning | Pitch resolution and modulation artefacts |
| Oscillator mixer | Gain, headroom and nonlinear behaviour |
| Cross-modulation | Transfer function and sidebands |
| VCF frequency sweep | Cutoff range and parameter mapping |
| VCF resonance sweep | Maximum Q and self-oscillation |
| VCF input amplitude sweep | Distortion versus signal level |
| Envelope capture | Attack, decay, release times and curves |
| CV sample-and-hold | Refresh rate, effective resolution and stepping |
| Chorus | Delay time, rate and depth |
| Companding | Compression/expansion control law |

The previous service-note reading identifies test mode 2 as active-voice identification and test mode 3 as cyclic voice assignment, enabling comparative measurements. Confirm the mode entry sequence before use.

A filter-adjustment starting point transcribed in the previous analysis is:

| Parameter | Setting |
|---|---|
| DCO-1 range | 8′ |
| DCO-1 waveform | Square |
| DCO-1 tune | 00 |
| DCO-1 LFO / ENV | 00 |
| Mixer DCO-1 | 99 |
| Mixer DCO-2 | 00 |
| Mixer ENV | 00 |
| VCF frequency | 54 |
| VCF resonance | 99 |
| VCF LFO / ENV / KEY | 00 |
| VCA level | 70 |
| VCA mode | GATE |
| Chorus | OFF |

Roland's procedure was described as adjusting the individual filter trimmers for a maximum measured signal under the prescribed conditions. **Do not adjust trimmers using this abbreviated table alone.** Consult the full original procedure for test note, instrument settings, measurement points, warm-up and tolerance criteria before performing calibration.

Internal measurements expose mains circuitry; use the original safety/service instructions and appropriate bench precautions.

**Source:** Service notes test modes and adjustment section (see page map below).

## 14. Overall engineering assessment

The MKS-70 is an example of substantial digital precision and analogue signal generation in a single architecture. Its particularly noteworthy features are:

1. Pitch-dependent analogue oscillator charging compensation.
2. Dual state-variable low-pass filter topology.
3. Distributed companding.
4. Independent dual-module architecture and stereo choruses.

A preferred follow-on investigation is to redraw one complete voice as a clean modern schematic, confirm all component values and part references, calculate oscillator charging characteristics, trace amplitude cross-modulation and establish the gain and CV structure through the IR3R05. This would provide a firmer foundation for repairs, modifications and any original designs inspired by the architecture.

## Appendix — Source index and known uncertainties

Primary reference: Roland, *MKS-70 Service Notes*, first edition, February 1987. Project filename: `Roland MKS-70 Service Notes.pdf`.

Secondary reference: Roland, *MKS-70 Owner's Manual*. Project filename: `MKS-70_OM.pdf`.

The following PDF page map is retained from the previous analysis. Printed page numbers, PDF page indices and earlier chat citations were not always identical. Recheck the page numbers against the project originals before citing them externally.

| Service notes section | PDF page(s), prior analysis |
|---|---|
| Parts list | 3–5 |
| System block diagram | 9–10 |
| Circuit descriptions | 11–13 |
| Test modes and adjustments | 16–18 |
| Module PCB layout | 23–24 |
| Module board schematic | 27–28 |
| Jack board schematic | 31–32 |

Known limitations:

- The original scan was relatively poor for individual resistor and capacitor values; none have been invented.
- The parts list and circuit description identify the programmable timers as 82C54, whereas the block diagram reportedly labels them 82C53. Verify against actual ICs or revision documentation.
- The English and Japanese descriptions reportedly disagree on the oscillator reset transistor designation.
- Exact cross-modulation transfer function, oscillator pulse duty cycle, CV resolution and refresh rate, filter transfer function and HPF details remain unverified.
- Companding and chorus gain structures are conceptual and require a component-level trace.
- This archive preserves the preceding analysis; it does not establish that all its assertions are correct. Both original project PDFs were inaccessible for the archive operation and should be restored for future circuit-level verification.
- Functional ASCII diagrams, equations and static response data replace the interactive illustrations from the chat, making this a self-contained, portable Markdown reference.
