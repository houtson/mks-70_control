# Roland PG-800 research

First pass · 7 December 2026

The PG-800 gives each of its 44 Tone parameters a dedicated physical control. On the MKS-70, the synth's own panel selects whether the programmer edits Tone A or Tone B. Moving a control edits the selected Tone, while MANUAL uses the whole programmer panel as the starting sound. The original programmer connects to the synth's powered 6-pin DIN programmer port and communicates over a clocked serial link. [PG-800 owner's manual, PDF pp. 2–4](PG-800_OM.pdf#page=2) · [MKS-70 owner's manual, Tone Editing](https://cdn.roland.com/assets/media/pdf/MKS-70_OM.pdf#page=34) · [MKS-70 service notes, circuit description](https://synthfool.com/docs/Roland/Roland_MKS/Roland%20MKS-70%20Service%20Notes.pdf#page=11)

## Compatibility and physical reference

Roland's May 1985 JX-8P / PG-800 service notes document the original hardware. The PG-800 owner's manual illustrates the JX-8P, JX-10 and GR-77B connections. Roland's MKS-70 manual documents its programmer connection, and Roland support lists all four instruments as compatible. The PG-800 measures **265 × 215 × 27 mm** (W × D × H), weighs **680 g**, and came with a 6-pin DIN cable and carrying case. The synth supplies power and generates the audio. [PG-800 owner's manual, PDF pp. 3–4](PG-800_OM.pdf#page=3) · [JX-8P / PG-800 service notes, cover](Roland%20JX-8P%20%26%20PG-800%20Service%20Manual.pdf#page=1) · [Roland compatibility list](https://support.roland.com/hc/en-us/articles/201939269-Roland-PG-Series-Programmers)

## Control surface

The table groups controls by function. DCO dynamics and envelope mode are shared between the two oscillators. Key follow appears in the filter section and separately on each envelope, so those three controls need distinct mappings.

| Section | PG-800 controls | Count |
| --- | --- | ---: |
| DCO-1 | Range, waveform, coarse tune, LFO depth and envelope depth | 5 |
| DCO-2 | Range, waveform, coarse tune, fine tune, cross modulation, LFO depth and envelope depth | 7 |
| Shared DCO modulation | Dynamics and envelope mode | 2 |
| Mixer | DCO-1 level, DCO-2 level, envelope depth, dynamics and envelope mode | 5 |
| VCF | High-pass filter setting, cutoff, resonance, LFO depth, envelope depth, key follow, dynamics and envelope mode | 8 |
| VCA | Level, mode (ENV 2 or GATE) and dynamics | 3 |
| LFO | Waveform, delay time and rate | 3 |
| ENV 1 and ENV 2 | Attack, decay, sustain, release and key follow for each envelope | 10 |
| Chorus | Mode (OFF, 1 or 2) | 1 |
| Function | MANUAL and WRITE momentary buttons, in addition to the 44 parameter controls | 2 |

The service table identifies **23 continuous sliders, three rotary controls and 18 stepped selectors**. The three rotaries handle oscillator tuning. Roland implemented the selectors with short-travel 100 kΩ slide potentiometers. The stepped settings include four DCO ranges (2′, 4′, 8′ and 16′), three LFO waveforms and two VCA modes. [PG-800 owner's manual, PDF pp. 2 and 4](PG-800_OM.pdf#page=2) · [PG-800 service schematic and control table, PDF pp. 41–42](Roland%20JX-8P%20%26%20PG-800%20Service%20Manual.pdf#page=41)

## MKS-70 editing workflow

1. **Connect.** With the MKS-70 powered off, connect the PG-800 to the dedicated programmer socket using the 6-pin cable. Then power on the MKS-70. [PG-800 owner's manual, PDF p. 3](PG-800_OM.pdf#page=3) · [MKS-70 owner's manual, Tone Editing](https://cdn.roland.com/assets/media/pdf/MKS-70_OM.pdf#page=34)
2. **Edit a recalled sound.** Recall a Patch and select the Tone to edit on the MKS-70. Move the relevant programmer controls to change individual Tone parameters. A recalled parameter can differ from the position of its physical control. The MKS-70's Patch Factors are a separate edit layer, covering settings such as Tone assignment, A/B balance, detune and split points. [MKS-70 owner's manual, Tone and Patch Editing](https://cdn.roland.com/assets/media/pdf/MKS-70_OM.pdf#page=34) · [Patch Factors, printed p. 29](https://www.manualslib.com/manual/4047744/Roland-Super-Jx.html?page=35)
3. **Start from the physical panel.** Press MANUAL to use the panel's current settings for the selected Tone. This is the workflow for building a sound from the control positions. [PG-800 owner's manual, PDF p. 3](PG-800_OM.pdf#page=3) · [MKS-70 owner's manual, Tone Editing](https://cdn.roland.com/assets/media/pdf/MKS-70_OM.pdf#page=34)
4. **Store deliberately.** Roland's original MKS-70 manual warns that the PG-800's WRITE button can overwrite the previously stored Tone during editing and points to the synth's PROTECT setting. Behavior depends on synth firmware. Vecoven's changelog records that its earlier 3.x releases ignored PG-800 WRITE and that 3.08 enabled it. [MKS-70 owner's manual, printed p. 29](https://www.manualslib.com/manual/4047744/Roland-Super-Jx.html?page=35) · [Vecoven release notes](https://www.vecoven.com/superjx/superjx/release.html)

## Hardware and programmer link

The PG-800 control board uses a NEC µPD8048HC-191 microcontroller, a µPD7001C ADC and six 8-channel 4051 multiplexers. The schematic gives the control potentiometers and ADC reference a 2.5 V rail. The 44 control positions occupy 44 of the 48 multiplexer inputs. MANUAL and WRITE go to separate microcontroller inputs. The PG-800 schematic shows transistor stages between the DIN signal lines and the microcontroller. [PG-800 service notes, PDF pp. 37–42](Roland%20JX-8P%20%26%20PG-800%20Service%20Manual.pdf#page=37)

The following pin names come from the **PG-800 end** of Roland's schematic. Use the numbered contacts on the actual connector to resolve plug and socket orientation.

| DIN contact | PG-800 schematic label | Direction in use |
| ---: | --- | --- |
| 1 | READY OUT | Programmer → synth |
| 2 | +15 V | Synth → programmer |
| 3 | +7 V | Synth → programmer where supplied |
| 4 | GND | Common |
| 5 | DATA OUT | Programmer → synth |
| 6 | CLOCK IN | Synth → programmer |

[PG-800 control-board schematic, PDF p. 41](Roland%20JX-8P%20%26%20PG-800%20Service%20Manual.pdf#page=41)

The **MKS-70** service notes show the +15 V feed to the programmer EMI board. The +7 V label on the PG-800 drawing describes the programmer-side connection. Availability of +7 V on the target socket, current budget, logic levels and connector orientation remain bench checks before designing the interface. [MKS-70 service notes, EMI board and programmer connector](https://analogpolyphonic.com/public/files/roland-mks-70-service-notes.pdf#page=10) · [MKS-70 service notes, power distribution](https://analogpolyphonic.com/public/files/roland-mks-70-service-notes.pdf#page=17)

Roland describes the MKS-70 programmer input as synchronous serial to the assigner CPU (IC8). The PG-800C reverse-engineering notes add a working hypothesis for the transaction: the programmer asserts Ready when a byte is pending, the synth provides eight clock pulses, and the programmer sends a bit per clock. The notes describe parameter edits as a command byte with its top bit set followed by a seven-bit value. Those observations are useful starting points for captures on the target MKS-70. The clock edge, bit order, timing, parameter encodings and MANUAL/WRITE sequences still need verification. The PG-800 schematic shows Clock, Ready and Data with the directions above. A controller that needs to read the current Tone or display synth-side changes would need a separately verified feedback path, such as MIDI with compatible firmware. [MKS-70 service notes, circuit description](https://synthfool.com/docs/Roland/Roland_MKS/Roland%20MKS-70%20Service%20Notes.pdf#page=11) · [PG-800C author notes, protocol and connector](https://snw.lonningdal.no/pg800c.html) · [Vecoven Super JX firmware documentation](https://www.vecoven.com/superjx/superjx.html)

## References for the enhanced controller

| Project | What it contributes to the research |
| --- | --- |
| [PG-800C](https://snw.lonningdal.no/pg800c.html) | DIY developer notes on control scanning, the DIN interface and reported command behavior. |
| [JMR-800](https://github.com/calphool/JMR-800) | Published Teensy 4.1 implementation of a hardware programmer using the dedicated link. A source to compare against the Roland schematic and future captures. |
| [Dtronics DT-800](https://www.dtronics.nl/dt-800) | Manufacturer reference for a current-generation programmer using the 6-pin JX connection. |
| [Retroaktiv PG800 Mini, Guy Wilkinson's hands-on notes](https://supersynthprojects.com/projects/retroaktiv-pg800-mini/) | Example of using a second control page for Vecoven PWM parameters and adding scratch and random Tone starting points. |
| [Vecoven PWM parameter map](https://www.vecoven.com/superjx/pwm/index.html) | Documents the extended Tone parameters and identifies why the original PG-800 panel cannot reach some of them. The repository's [JX-10 v3.21 manual](JX_10_MANUAL_V3.21.pdf#page=21) is a companion for the upgraded JX-10 workflow. |

For the enhanced controller, the workflow choices are how to indicate the active Tone, how absolute controls should behave after recall or a Tone change, and how to make saving deliberate. A display of live synth values depends on confirming a feedback source. These are design questions raised by the original workflow.

## Next research notes

1. **MKS-70 editing and memory.** Map Tones A/B, Patch Factors, edit buffers and write destinations. Confirm the installed firmware and document which MIDI edit and readback messages it supports.
2. **PG-800 electrical interface and protocol.** Trace the MKS-70 socket through the EMI board and assigner. Verify pin orientation, supply under load, idle levels, handshake and timing. Capture an ordinary edit, a stepped control, a MANUAL operation and a WRITE operation using a backed-up test Tone.
3. **Parameter cross-reference.** Map each physical control and its detents to the MKS-70 display number, dedicated-port command, value encoding and equivalent MIDI address where available. Record firmware differences and mark entries verified on hardware.

This first pass is based on documentation, schematics and published project reports. No hardware measurements or protocol captures were made.
