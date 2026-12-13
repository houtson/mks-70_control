# Novation Launch Control 3 Custom Mode SysEx reference

This reference covers the compact **Launch Control 3** with 16 encoders and eight assignable buttons. It combines Novation's documentation with a byte-level decode of `Prime Time 97.syx` and a comparison of the MKS-70 Absolute and Relative exports. The original Launch Control MK1 has a different product header and template layout. [Launch Control 3 SysEx reference](https://userguides.novationmusic.com/hc/en-gb/articles/33742589894290-SysEx-message-format-used-by-Launch-Control-3) · [Launch Control MK1 programmer's reference](https://fael-downloads-prod.focusrite.com/customer/prod/s3fs-public/novation/downloads/6958/launch-control-programmers-reference-guide.pdf)

## Using a Custom Mode

In Novation Components, choose **Upload Custom Mode** to open a `.syx` file. Components lets you inspect and edit assignments, send the mode to a controller slot, or use **Save → Download** to export it. The mode can store the name shown when the mode is selected and individual control labels shown when operating the controls. Components exposes encoder CC and NRPN assignments with options for resolution, range and absolute or relative behaviour. Buttons can also use other message types and behaviours, including momentary, toggle and trigger. [Novation Components guide](https://support.novationmusic.com/hc/en-gb/articles/33076613541266-Launch-Control-3-Components-Guide)

The `.syx` file configures the controller. In a loaded Custom Mode, a control assigned to CC emits MIDI CC messages. Match the preset's channel, CC numbers and 7-bit encoder behaviour to the [MKS-70 browser controller](06-panel-controls-and-launch-control.md). The browser sends Vecoven SysEx to the rack.

## Sample file

`Prime Time 97.syx` is 424 bytes. SHA-256 is `67a7b6987311990bffcda9015fd8ea0f59275c39be097fdc9ca4ca7df174503b`. Both messages carry the name `Prime Time 97`. Hex offsets below are zero-based and inclusive.

| Block | File offsets | Total bytes | Assignment records | Label records |
| --- | --- | ---: | ---: | ---: |
| Encoders | `0x000–0x124` | 293 | 16 | 16 |
| Buttons | `0x125–0x1A7` | 131 | 8 | 8 |

The blocks are consecutive raw SysEx messages. Each starts with Novation's documented Launch Control 3 header `F0 00 20 29 02 16` and ends with `F7`. The observed layout of each message is:

```text
F0 00 20 29 02 16 05 00 45 bb 7F 20 nn [mode name] [assignments] [labels] F7
```

`bb` is `00` in the encoder block and `03` in the button block. These are observed values. Their protocol meaning and any relationship to slot selection are unverified. `nn` is the mode-name byte count in this sample. It is `0D` for the 13 ASCII bytes of `Prime Time 97`. Each block repeats the name. The remaining prefix bytes should be preserved when editing a copy of the sample. The final label is followed immediately by `F7` in both blocks.

### CC assignment records

Each assignment in this export is 11 bytes. The same structure occurs in both blocks. The decoded fields apply to these CC records.

| Record offset (decimal) | Meaning or observed value |
| ---: | --- |
| 0 | `49` record tag |
| 1 | Control ID |
| 2 | `02` in all of this sample's CC assignments |
| 3 | Varies between encoder assignments. Button assignments all use `19`. Meaning unverified. |
| 4 | Candidate channel field. Encoders use `00` and buttons use `03`. MIDI channel numbering and global-channel behaviour are unverified. |
| 5 | `01` in every record. Meaning unverified. |
| 6 | `40` for encoders and `50` for buttons. Meaning unverified. |
| 7 | Lower value in the decoded layout, `00` throughout |
| 8 | MIDI CC number |
| 9 | Upper value in the decoded layout, `7F` throughout |
| 10 | `00` in every record. Meaning unverified. |

For example, `49 18 02 09 00 01 40 00 10 7F 00` is the encoder record for `Main`. The control ID is `18` hex and the CC byte `10` hex is CC 16. The channel setting, encoder behaviour and button action cannot be established from this sample alone.

### Control label records

After all assignments in a block comes one label record per control ID. The observed form is `[0x60 + byte count] [control ID] [ASCII label bytes]`. Empty labels still have records. For example, `60 10` is the empty label for ID `10` hex. `64 18 4D 61 69 6E` gives ID `18` hex the label `Main`. The longest labels observed here are ten bytes. The actual length limits and encoding for non-ASCII labels remain unverified.

## Decoded Prime Time 97 assignments

Positions within each row run left to right. The bottom row's CCs match the SuperPrimeTime97 firmware mapping.

| Position | Top encoder ID (hex) | Top CC | Bottom encoder ID (hex) | Bottom CC | Bottom label | Button ID (hex) | Button CC |
| ---: | --- | ---: | --- | ---: | --- | --- | ---: |
| 1 | `10` | 13 | `18` | 16 | Main | `30` | 37 |
| 2 | `11` | 14 | `19` | 17 | A Feedback | `31` | 38 |
| 3 | `12` | 15 | `1A` | 18 | B Feedback | `32` | 39 |
| 4 | `13` | 16 | `1B` | 19 | Filter | `33` | 40 |
| 5 | `14` | 17 | `1C` | 20 | Main Out | `34` | 41 |
| 6 | `15` | 18 | `1D` | 21 | A Out | `35` | 42 |
| 7 | `16` | 19 | `1E` | 22 | B Out | `36` | 43 |
| 8 | `17` | 20 | `1F` | 23 | Master Out | `37` | 44 |

The top row and buttons have empty labels. The two encoder rows share CCs 16–20 and have identical candidate channel bytes. If the controls send on the same MIDI channel, those CCs appear identical to the receiver. Use distinct CCs for independent bindings on a shared channel.

## Generating and checking a customised file

1. Start with a known-good Launch Control 3 Components export. For a CC-only edit, copy the assignment records and replace the CC byte for the relevant IDs with values in `0–127`.
2. Rebuild the label records for any renamed controls. Use ASCII and count the encoded bytes. If the mode name changes, update its bytes and length in both messages.
3. Preserve the unknown bytes, control IDs and record order from the export. Import the resulting binary `.syx` into Components and compare the displayed CCs and names against the intended mapping.
4. Send the mode to a test slot and check both encoder directions and button press/release in a MIDI monitor. Confirm the emitted channel, CC number and values. A Components re-export can also be compared against the edited file.

To decode additional fields, export two otherwise identical modes with one setting changed in Components. Useful comparisons include MIDI channel, 7- or 14-bit resolution, button action, range and LED colour.

## MKS-70 Custom Mode

Open [MKS-70.syx](MKS-70.syx) through **Upload Custom Mode** in Novation Components. Preview the assignments, then use **Send to Launch Control 3** to choose a slot. In the [shared browser panel](http://127.0.0.1:8765/?engine=shared), select the Launch Control 3 input and set **Controller CC channel** to **16**. The rack’s own Control Channel stays separate. [Novation Components guide](https://support.novationmusic.com/hc/en-gb/articles/33076613541266-Launch-Control-3-Components-Guide)

The file is based on a Components export with 16 absolute 7-bit encoders on CCs **16–31** and eight momentary buttons on MIDI notes **36–43**, all explicitly assigned to **channel 16**. The revised layout keeps CC numbers tied to physical positions and updates the on-device labels for knobs 3–8. Top-row knobs 7 and 8 send CC 22 and 23 for **DCO 1 Mix** and **DCO 2 Mix**. The labels and button assignments follow the [browser map](06-panel-controls-and-launch-control.md#candidate-16-knob-map).

The MKS-70 exports use 11-byte encoder CC records and 10-byte Note button records. Both files are 533 bytes and have the same `MKS-70` mode name.

| Behaviour | File | SHA-256 |
| --- | --- | --- |
| Absolute | [MKS-70-Launch-Control-3.syx](MKS-70-Launch-Control-3.syx) | `d3841858b4fceb8722e3f6fb653541a1b5b1420b83a499bffafb65b1426452e3` |
| Relative | [MKS-70.syx](MKS-70.syx) | `2d2d9f773748a688149d63c8ad6d4f4c7f1edd031bb59f7650cbeb3893ba1deb` |

### Absolute to Relative byte comparison

After all 16 encoders were switched to Relative in Components, the export differed at exactly 16 byte positions. In each 11-byte encoder record, **offset 6** (the seventh byte) changed from `00` to `02`. CC numbers, channel bytes, range bytes, labels, message headers and the complete button block match byte for byte. The two files contain no additional checksum change.

| Record | Absolute | Relative |
| --- | --- | --- |
| Encoder 1 (`10`, CC 16) | `49 10 02 05 00 0F 00 00 10 7F 00` | `49 10 02 05 00 0F 02 00 10 7F 00` |
| Encoder 9 (`18`, CC 24) | `49 18 02 09 00 0F 00 00 18 7F 00` | `49 18 02 09 00 0F 02 00 18 7F 00` |
| Button 1 (`30`, note 36) | `48 30 01 19 03 1F 14 00 7F 24` | `48 30 01 19 03 1F 14 00 7F 24` |

The first encoder record starts at file offset `0x013`. The behaviour byte for zero-based encoder index `i` is at `0x019 + 11 × i`, from `0x019` for knob 1 through `0x0BE` for knob 16. These observations apply to the 7-bit MKS-70 CC records. The `40` and `50` values at the same record offset in the earlier `Prime Time 97` sample still need a controlled comparison.

The browser defaults to **Relative (Novation)** for recognized Launch Control 3 ports and keeps any saved choice under **Launch Control input → Encoder behaviour**. Novation documents the emitted CC values as offset binary around 64. A value of 63 means one step anticlockwise and 65 means one step clockwise. This describes the live MIDI messages. The file comparison establishes the preset encoding. [Novation’s relative encoder guide](https://support.novationmusic.com/hc/en-gb/articles/38440840371602-Using-Relative-Encoders)
