# Vecoven firmware for the Roland MKS-70

Research note · 7 December 2026

**Controller target: Vecoven 3.x on an MKS-70 with standard voice hardware.** The firmware adds MIDI SysEx editing of the Patch and of Tones A and B, Tone editing through NRPN, and outbound SysEx for local edits including PG-800 moves. That gives the controller a MIDI route for the original PG-800 Tone controls, plus a route to Patch settings and synth-side feedback. The installed firmware version and feedback behavior still need to be confirmed on the target unit. [Vecoven Super JX overview](https://www.vecoven.com/superjx/superjx.html) · [Companion PG-800 research](01-pg-800-research.md)

## Firmware and hardware versions

| Setup | What Vecoven documents |
| --- | --- |
| Standard MKS-70 with replacement EPROM | The 3.x upgrade replaces ROM A on the assigner board. **3.22** is the highest release marked EPROM and Flash in the 3.x changelog. The EPROM replacement guide explains where ROM A is fitted. |
| Standard MKS-70 with Super JX Flash module | The module occupies the assigner ROM socket, adds bank storage and has a MIDI firmware bootloader. The downloads list MKS-70-specific 3.22, 3.23 and **3.24** SysEx firmware files. The last two are marked Flash in the changelog. |
| MKS-70 with Vecoven PWM upgrade | The 4.x line uses modified sound boards and a different Tone format. The downloads list through **4.18** for Flash. The digital PWM kit supports an EPROM configuration as well. |

[Vecoven downloads](https://www.vecoven.com/superjx/downloads/index.html) · [Release notes](https://www.vecoven.com/superjx/superjx/release.html) · [MKS-70 EPROM A guide](https://www.vecoven.com/superjx/downloads/files/EPROM_A_REPLACEMENT_MKS70.pdf) · [Flash module manual](https://www.vecoven.com/superjx/downloads/files/SuperJX-flash.pdf) · [PWM kit](https://www.vecoven.com/superjx/styled/pwm.html)

The local PDF is a contributed **JX-10 manual, revision 3.21**, with an MKS-70 addendum. Its MIDI byte tables are useful for the rack unit and can be cross-checked against Roland's own MKS-70 MIDI implementation. Use the menu names on the rack itself, since the contributed manual mixes JX-10 panel instructions, firmware-era menu numbers and a rack addendum. [Local manual, pp. 43–45, 53–55, 63 and 67](JX_10_MANUAL_V3.21.pdf#page=43) · [Roland MKS-70 service notes, MIDI implementation](https://analogpolyphonic.com/public/files/roland-mks-70-service-notes.pdf#page=21)

## MIDI settings for a first controller test

| Setting | Starting point and effect |
| --- | --- |
| **Control Channel** | Choose a known channel, such as 1. Put the channel minus one in the SysEx frame. The A/B group byte selects a Tone independently of the note channels. |
| **System Exclusive** | Enable receive for outgoing controller edits. Enable both directions when capturing feedback. |
| **SysEx IPR** | Enable receive for single-parameter edits. Enable send when capturing synth-side parameter changes. Vecoven introduced this separate setting in 3.02. |
| **SysEx APR** | Start with APR off for an isolated IPR test. Enable APR send separately when testing Patch recall as a source of full Patch and Tone snapshots. |
| **Compatibility** | Start at OFF for full-speed SysEx and explicit A/B addressing. The manual describes mode 1 as slower transmission, and mode 2 as slower transmission with incoming Tone A IPR redirected to the currently selected Tone and cartridge dump mapping changed. |
| **Edit Display** | Include SysEx if you want to see the changed parameter temporarily on the MKS-70 display. Include PG-800 when comparing edits from the dedicated port. |
| **Tone CC** | Relevant when testing NRPN. Leave off for the initial SysEx-only test. |

[Local manual, pp. 43–45, 56 and 67](JX_10_MANUAL_V3.21.pdf#page=43) · [Vecoven FAQ, SysEx channel](https://www.vecoven.com/superjx/superjx/faq.html) · [Vecoven release notes, 3.02](https://www.vecoven.com/superjx/superjx/release.html)

## Tone SysEx IPR from pages 54–55

IPR is Roland's Individual Parameter message. Send one 10-byte frame per changed control for the initial implementation. All literal bytes below are hexadecimal.

```text
F0 41 36 cc 24 20 gg pp vv F7
```

| Field | Meaning |
| --- | --- |
| `F0 41 36` | SysEx start, Roland manufacturer ID, IPR operation |
| `cc` | MIDI Control Channel minus one, `00`–`0F` |
| `24 20` | Super JX format identifier and Tone level |
| `gg` | `01` for Tone A (Upper), `02` for Tone B (Lower) |
| `pp` | Tone parameter address from the map below |
| `vv` | Seven-bit value or an enumerated setting from the map below |
| `F7` | End of SysEx. This frame has no checksum field. |

**Corrections to the local PDF.** The data range is `00`–`7F` (0–127). The manual prints `F7` as the upper bound in several places. Its header also gives `32` as the highest Tone address, while its table extends through `3A` and Roland's service notes confirm decimal 58 for VCA mode. The Tone name occupies `00`–`09` as ten ASCII bytes. Roland marks `0A`, `17`–`19` and `39` undefined in this Tone map. For DCO-2 envelope depth the table below follows Vecoven p. 54 and the oscillator sequence, since Roland's IPR list labels decimal 22 as DCO-1 a second time. [Local manual, pp. 54–55](JX_10_MANUAL_V3.21.pdf#page=54) · [Roland MKS-70 service notes, IPR addresses and ranges](https://analogpolyphonic.com/public/files/roland-mks-70-service-notes.pdf#page=21) · [Contributed v3.23 manual, corrected value range](https://www.vecoven.com/superjx/downloads/files/JX_10_MANUAL_V3.23.pdf#page=55)

### Map for the 44 PG-800 Tone controls

Stepped controls use the representative send values shown below. Continuous controls use the raw seven-bit MIDI scale, which can differ from the front-panel display scale. The NRPN LSB is the separate parameter identifier from Vecoven's 3.x CC table. Shared dynamics settings use `00` Off, `20` DYN 1, `40` DYN 2, `60` DYN 3. Shared envelope-source settings use `00` ENV 2 inverted, `20` ENV 2 normal, `40` ENV 1 inverted, `60` ENV 1 normal. [Local manual, pp. 54–55](JX_10_MANUAL_V3.21.pdf#page=54) · [Vecoven Super JX NRPN table](https://www.vecoven.com/superjx/downloads/files/SuperJX_NRPN.pdf)

| IPR address | NRPN LSB (hex) | Tone parameter | Value (hex) |
| --- | --- | --- | --- |
| `0B` | `00` | DCO 1 range | `00` 16′, `20` 8′, `40` 4′, `60` 2′ |
| `0C` | `01` | DCO 1 waveform | `00` noise, `20` saw, `40` pulse, `60` square |
| `0D` | `02` | DCO 1 coarse tune | `00`–`7F` |
| `0E` | `03` | DCO 1 LFO depth | `00`–`7F` |
| `0F` | `04` | DCO 1 envelope depth | `00`–`7F` |
| `10` | `05` | DCO 2 range | `00` 16′, `20` 8′, `40` 4′, `60` 2′ |
| `11` | `06` | DCO 2 waveform | `00` noise, `20` saw, `40` pulse, `60` square |
| `12` | `07` | DCO 2 cross modulation | `00` Off, `20` Sync 1, `40` Sync 2, `60` X-Mod |
| `13` | `08` | DCO 2 coarse tune | `00`–`7F` |
| `14` | `09` | DCO 2 fine tune | `00`–`7F` |
| `15` | `0A` | DCO 2 LFO depth | `00`–`7F` |
| `16` | `0B` | DCO 2 envelope depth | `00`–`7F` |
| `1A` | `0F` | DCO dynamics | Dynamics settings above |
| `1B` | `10` | DCO envelope mode | Envelope-source settings above |
| `1C` | `11` | Mixer DCO 1 level | `00`–`7F` |
| `1D` | `12` | Mixer DCO 2 level | `00`–`7F` |
| `1E` | `13` | Mixer envelope depth | `00`–`7F` |
| `1F` | `14` | Mixer dynamics | Dynamics settings above |
| `20` | `15` | Mixer envelope mode | Envelope-source settings above |
| `21` | `16` | HPF step | `00` step 0, `20` step 1, `40` step 2, `60` step 3 |
| `22` | `17` | VCF low-pass cutoff | `00`–`7F` |
| `23` | `18` | VCF resonance | `00`–`7F` |
| `24` | `19` | VCF LFO depth | `00`–`7F` |
| `25` | `1A` | VCF envelope depth | `00`–`7F` |
| `26` | `1B` | VCF key follow | `00`–`7F` |
| `27` | `1C` | VCF dynamics | Dynamics settings above |
| `28` | `1D` | VCF envelope mode | Envelope-source settings above |
| `29` | `1E` | VCA level | `00`–`7F` |
| `2A` | `1F` | VCA dynamics | Dynamics settings above |
| `2B` | `20` | Chorus | `00` Off, `20` 1, `40` 2 |
| `2C` | `21` | LFO waveform | `00` random, `20` square, `40` triangle |
| `2D` | `22` | LFO delay | `00`–`7F` |
| `2E` | `23` | LFO rate | `00`–`7F` |
| `2F` | `24` | ENV 1 attack | `00`–`7F` |
| `30` | `25` | ENV 1 decay | `00`–`7F` |
| `31` | `26` | ENV 1 sustain | `00`–`7F` |
| `32` | `27` | ENV 1 release | `00`–`7F` |
| `33` | `28` | ENV 1 key follow | `00` Off, `20` 1, `40` 2, `60` 3 |
| `34` | `29` | ENV 2 attack | `00`–`7F` |
| `35` | `2A` | ENV 2 decay | `00`–`7F` |
| `36` | `2B` | ENV 2 sustain | `00`–`7F` |
| `37` | `2C` | ENV 2 release | `00`–`7F` |
| `38` | `2D` | ENV 2 key follow | `00` Off, `20` 1, `40` 2, `60` 3 |
| `3A` | `2F` | VCA mode | `00` Gate, `40` ENV 2 normal |

Vecoven's NRPN table gives parameter MSB `00` for Tone A, `01` for Tone B and `02` for both. For a both-Tones SysEx edit, send a separate IPR frame to each documented group. [Vecoven Super JX NRPN table](https://www.vecoven.com/superjx/downloads/files/SuperJX_NRPN.pdf) · [Local manual, p. 54](JX_10_MANUAL_V3.21.pdf#page=54)

### Example frames for MIDI Control Channel 1

```text
F0 41 36 00 24 20 01 22 40 F7   Tone A low-pass cutoff = 64
F0 41 36 00 24 20 02 22 20 F7   Tone B low-pass cutoff = 32
F0 41 36 00 24 20 01 3A 40 F7   Tone A VCA mode = ENV 2 normal
```

These are derived examples for the 3.x map. Check both the displayed parameter and the audible result. Vecoven's 3.02 release notes describe a case where an edit reached the correct assigner Tone but was forwarded to the last accessed sound board in Split or Dual. The published 3.x notes reviewed here give no explicit fix for that case. Test the installed build in Whole A, Whole B, Split and Dual before relying on independent live edits in performance. [Vecoven release notes](https://www.vecoven.com/superjx/superjx/release.html)

## Patch editing, feedback and storage

- **Patch IPR** uses level `30` and group `01`: `F0 41 36 cc 24 30 01 pp vv F7`. For example, Patch A/B balance is address `12`, which is also the address of DCO 2 cross modulation at Tone level `20`. Page 54 starts with the **Patch** key-mode table continued from page 53. It uses the pair of Patch fields `18` and `33`. Verify supported modes on the rack before implementing the pair. [Local manual, pp. 53–54](JX_10_MANUAL_V3.21.pdf#page=53)
- **Feedback** can use outbound IPR for edits and APR (All Parameters, operation `35`) for larger snapshots. The manual describes a Patch recall producing one Patch APR and two Tone APRs when APR transmission is enabled. Capture actual output on recall, on a front-panel edit and on a PG-800 edit. Check whether incoming edits produce any return traffic before adding controller-side echo suppression. An IPR update contains one changed value. A controller that joins mid-session needs a separately established way to obtain the rest of the state. [Local manual, pp. 44 and 51–54](JX_10_MANUAL_V3.21.pdf#page=44) · [Vecoven Super JX overview](https://www.vecoven.com/superjx/superjx.html)
- **Storage** uses separate operations. Test IPR using a backed-up Patch and its editable Tones, and use the synth's WRITE procedure when you intend to save. For backups, page 56 describes BLD (Bulk Dump, operation `37`), where the group identifies the memory bank type. Vecoven's FAQ covers loading a saved `.syx` file with SysEx enabled, matching Control Channel and internal memory protection released. A Flash bootloader firmware upload is a separate use of SysEx. [Local manual, pp. 33–34 and 56](JX_10_MANUAL_V3.21.pdf#page=33) · [Vecoven FAQ](https://www.vecoven.com/superjx/superjx/faq.html) · [Flash module manual](https://www.vecoven.com/superjx/downloads/files/SuperJX-flash.pdf#page=2)

## Future PWM support

Use a separate 4.x parameter profile if the PWM hardware is added. Vecoven's v4.0x Tone reference uses IPR operation `39` and a different map. For example, VCF cutoff moves from `22` in 3.x to `30` in 4.x. The expanded map includes oscillator pulse-width controls, two LFOs, and expanded envelope controls. Back up 3.x Patches and Tones before any conversion so a later downgrade can restore the pre-conversion data. [Vecoven 4.x SysEx and MIDI CC reference](https://www.vecoven.com/superjx/downloads/files/Sysex_IPR_MidiCC_V4.pdf) · [Vecoven PWM parameter map](https://www.vecoven.com/superjx/pwm/index.html) · [Vecoven downloads and migration note](https://www.vecoven.com/superjx/downloads/index.html)

## Bench checks before controller implementation

1. Record the exact MKS-70 assigner firmware, EPROM or Flash installation type, and MIDI menu settings.
2. Run the cutoff and VCA examples. Repeat the A/B test in Whole, Split and Dual, and compare sound with the displayed value. Check one stepped control at every detent.
3. Capture IPR and APR on MIDI OUT and use the bytes to confirm Tone routing, recall feedback and whether remote edits are echoed. Then measure the response to a fast slider sweep while playing notes, to set a practical output rate.

The parameter map and frame examples are documentation-derived. This research did not install firmware or transmit test packets to the synth.
