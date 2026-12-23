# MKS-70 controller design guide

**Make it easy to see which Tone you’re editing, what you’re changing and when the control will take over.** Give one value prominence for a single Tone and equal prominence to two values for Both. Add a graphic when it explains how controls interact. Leave unused space clear.

The regular value and stacked Both layouts now run in the Pico navigation firmware. The display tests cover rendering and the I-A1 bench task verifies MIDI feedback. Judge the new lettering and graph clarity on the OLED at playing distance.

## Panel and controls

- Follow [Candidate 1](03-mks-70-controller-spec.md#front-panel). Use 26 Tone pots including both ADSR rows, three Patch pots, 20 round selectors, four rectangular buttons, two 1.25U MX keys, one DATA push encoder and 80 LEDs.
- Keep WAVE, RATE and DELAY below their LFO controls. Place the blue CONTROL heading and rule directly above the OLED. Keep BACK to the left of DATA. Keep EDIT TARGET and SHIFT in the lower corners. Place VCA / CHORUS between ENVELOPES and PATCH.
- For a stepped choice, use a push button and labelled LEDs. A press advances one step. Hold SHIFT to step backwards. Wrap in both directions. Show the selected option even when the change came from the rack. Give OFF a visible indication so darkness can mean unknown.
- The breadboard target button cycles **A → B → Both**. Two steady target LEDs show the local destination, independently of the screen mirrored from the rack. Changing target sends nothing and re-arms pickup, even on a return to A.
- In **Both**, one steady option LED means agreement. For different choices, show A steady and B flashing slowly (half a second on, half a second off). Step from A in the chosen direction and apply the new choice to both. Continuous controls instead move the two known values by the same amount. Show both values when they differ.
- Keep browsing silent. Show the full highlighted Patch name above the list. A single press on a Patch sends Program Change and returns to the main screen. BACK leaves the list without loading. Individual Tone loads still start on **CANCEL** and require a turn to **LOAD** and a press. For internal Tone WRITE show source, destination and a shared-use warning. Highlight CANCEL first and require a separate turn and press to OVERWRITE. [See the screen sequence](../output/images/oled-128x64/menu-review/firmware-write.png).

The [single-encoder workflow](22-single-encoder-workflow.md) defines MANUAL and navigation for Candidate 1. WRITE TONE is third on the first menu screen. Keep the [breadboard plan](15-pico-panel-plan.md) for prototype history.

## Encoder menus

**Option B selected on 23 December 2026.** Apply this layout to existing and future menus. Use the [shared renderer](../firmware/pico2/menu_display.hpp) and [navigation screens](../firmware/pico2/navigation.cpp). The [design comparison](21-encoder-menu-design.md) records the alternatives and scroll calculations. Keep the main display, performance overlays and parameter editors on their own layouts.

![Option B rendered by the navigation firmware with example names](../output/images/oled-128x64/menu-review/firmware.png)

| Element | Rule for the 128 × 64 yellow OLED |
| --- | --- |
| Fixed heading | Use 5 × 14 capitals at (2, 0) with an eight-pixel advance and a rule at y = 16. Allow 16 characters when the full width is free. Keep the target badge at (0, 0) on Menu and Extra Params and start their titles at x = 45. Reserve the upper right for a small count or rack slot. |
| List | Use 5 × 7 letters on a six-pixel advance at x = 4. Start four rows at y = 18, 29, 41 and 52. Invert the focused band with a one-pixel gap. Keep slot digits and names aligned. Give short lists more space. Separate a fixed reminder from selectable rows with a rule. |
| Scroll indicator | Only show it for overflow. Reserve x = 121–127 for an outline the full height of the list. Inset a three-pixel-wide solid thumb with a five-pixel minimum height. Size it for the visible fraction and move it with the window. Keep two blank columns beside the highlight. Turn one item at a time and stop at either end. |
| Saved setting | Keep a tick on the current value while the band moves. Press to apply. BACK leaves the existing choice intact. Put storage feedback on Setup. |
| Patch and Tone names | Give the selected Patch a full 18-character line at y = 19 and three rows below it from y = 28. In a row longer than 12 name characters, keep the first eight and last two with two dots between them. Always retain the full address. A Tone row fits all ten name characters. |
| Decisions | Align buttons at y = 51–63 with a four-pixel gap. Outline inactive actions and fill the focused one. Start on CANCEL at the left for a load, clear or overwrite. Always show both verbs in full. |
| Progress and recovery | Keep part and destination visible. Use plain text for automatic states. On UNVERIFIED start with both buttons outlined. A turn arms DISCARD or RESTORE and BACK disarms it. Use EDITS SENT for replay and reserve VERIFIED for an exact readback. |

![WRITE, confirmation, verification and recovery rendered by the firmware](../output/images/oled-128x64/menu-review/firmware-write.png)

Check legibility at playing distance, especially the smallest thumb, the current setting tick and both choices on a confirmation screen. To inspect a WRITE review without saving, keep memory protection on and use BACK.

## Main display

The navigation build offers **SETUP → MAIN DISPLAY**. Use [Name first](../output/images/oled-128x64/encoder-edit/main-name.png) by default, [Slot first](../output/images/oled-128x64/encoder-edit/main-slot.png) for location-led browsing or [Display echo](../output/images/oled-128x64/encoder-edit/main-echo.png) for the optional R8 rack mirror. The two local views keep the target badge fixed and show A above B with equal weight. The rack mirror retains its own selection indicators.

Keep the full title in light 5 × 14 lettering. Start characters eight pixels apart through 16 characters, then seven apart for 17 or 18. An 18-character name occupies 124 pixels. Keep internal spaces. Display three digits for 001–100. Show unknown identities with dashes and leave a confirmed empty name blank.

On the two local main pages, alternate an edited Tone’s 9 × 11 badge between inverse and plain every 500 ms. Keep its letter readable throughout. Both parts share a phase. The target, names and numbers remain steady. Follow [the rack’s edit history](gu280/README.md#5-edit-buffers-focus-and-modified-indicators) using sent Tone edits and received native IPRs. Reset the affected part on its native recall report. A save on the rack may be invisible to the Pico. Edit overlays retain steady badges.

**Mixed use.** Make edits from one place at a time. Keep accepting explicit native reports, but assume the controller can be out of sync after front-panel edits or writes until a deliberate Patch recall returns complete Patch and A/B data. The badges show observed edit history. Never infer a save from silence, a timer or R8 display text. Never recall automatically to clear a badge. Recall replaces live edits on both parts. See the [WRITE investigation](19-controller-write.md).

The [firmware renders](../output/images/oled-128x64/encoder-edit/main-display.png) reproduce the two selected layouts from the [design review](../output/pdf/MKS-70-Vecoven-and-Patch-page.pdf). The old echo dependency on page 7 describes the earlier build. Test the selected layouts at playing distance on the OLED.

### Candidate 1 recall and save messages

Use the named Patch view for product images. Keep the A/B edit target legible throughout a Tone replacement. The [load sequence](22-single-encoder-workflow.md#load-b-while-editing-a) shows how the destination and current target can differ. Fit the replacement warning, destination name and slot, current target and CANCEL-first actions on the review screen. Test ten-character Tone names and an 18-character Patch. When both slot and data are confirmed, acknowledge the load briefly on the live home screen. Never advertise a disabled key. Warn about replacing live edits in the Patch browser before the single recall press.

On a verified Tone write, identify the part and internal slot. If its assignment changed, explicitly show **SAVE PATCH ON RACK**. Do not mark the Patch saved from a Tone verification.

## Edit screens

Design at **128 × 64 pixels**, one bit per pixel, yellow on black. Check at actual size before judging an enlarged preview. The local edit screen takes priority during a gesture. The current overlay expires after 1.8 seconds of inactivity. For Candidate 1 compare five seconds and a visible DATA cue while fine adjustment is active, including on the two-value graphs. BACK, recall, target change and menu entry end fine adjustment immediately. MIDI feedback alone never extends it. Keep confirmation timeouts independent.

Leave **RACK**, **SENT**, **LIVE** and **RELATIVE** off ordinary edit screens. Keep provenance and pickup state internally. A confirmed load, an error or a diagnostic screen can still state what happened.

The following positions describe the single-Tone graphical screens. The target badge stays in the same place for every layout.

| Element | Placement and treatment |
| --- | --- |
| Target | Pin the inverse 39 × 11 badge to (0, 0). Use TONE A, TONE B or BOTH. Keep it there across every local edit view. |
| Group and control | Use 5 × 7 capitals at (45, 1) and (45, 13). For example, put VCF above CUTOFF. |
| Value | Use native 10 × 14 digits at (105, 4) or a three-letter choice at (93, 4). Show only the control being edited. |
| Lower area | Use a one-pixel trace. Keep its size and position fixed when moving between controls in the same group. |

Keep related values in the picture. On CUTOFF, show resonance through the peak. Omit secondary numbers, the word POT, the pot reading and any line-style legend. Redraw a complete frame without an intervening blank frame. The current panel limits overlay updates to one every 33 ms.

### Values and pickup

Keep the physical position, last sent value and rack feedback distinct. A value sent by the Pico is still unconfirmed until the rack reports it. Use the latest known value for the main readout. Show the MKS scale where established, including two digits **00–99** on the current continuous graphs. Keep the raw **0–127** values for MIDI and pickup. Matching rounded digits alone cannot establish pickup.

| What you see | What it means |
| --- | --- |
| Hollow square | The control has yet to pick up this value. |
| Open triangle directly on the dotted scale | Physical position. Move it towards the square. Keep the square legible as the markers overlap. |
| Filled square, triangle gone | Live. Crossing the target is silent. Further movement edits the sound. |
| Solid curve | Shape from known parameter values. |
| Dotted curve, where useful | Preview with only the physical control substituted. Remove it at pickup. |
| Missing value or incomplete group | Use dashes for an unknown reading and **RECALL PATCH** for missing graph data. Never draw an invented zero. |

The horizontal scale runs from x = 4 to 123 at y = 56. Clockwise moves right. Use a vertical scale when the graph represents the control primarily by height. In Both, use the relative two-value view for continuous edits and wait for both starting values.

## Reference screens

### VCF · Cutoff and Resonance

![VCF cutoff and resonance with matching graph heights and different pickup axes](../output/images/MKS-70-Pico-2-VCF-vertical.png)

Both controls share one illustrative low-pass response. Keep the dotted pot preview on **both** views and drop a dotted line from the current cutoff. Cutoff uses the horizontal scale. Resonance increases upwards on the right, moving the scale to the left if it would obscure the bend. Extend the scale to the bottom edge while leaving the trace in rows 24–50. The scale shows travel and need not align exactly with the peak.

### ENV 1 and ENV 2 · Attack, Decay, Sustain and Release

![Curved envelope displays with the selected phase inverted](../output/images/MKS-70-Pico-2-ADSR-highlight.png)

Use the [voice envelope curves](envelopes/README.md) with fixed note-off for comparison. Sustain is a level. The drawing illustrates shape and does not predict note length. Drop dotted phase boundaries to a one-pixel strip of adjoining boxes that follow the stage widths. Invert the selected box, black letter on yellow, even before pickup. Hide a letter when its value is zero or fewer than seven interior pixels remain. Keep the divider. Use the contour marker and dotted preview without adding another scale.

### LFO · Rate, Delay and Wave

![LFO Rate and Delay with open triangles before pickup and filled squares when live](../output/images/MKS-70-Pico-2-LFO-open.png)

Keep one waveform in the same place for all three controls. The flat lead-in shows delay, cycle spacing shows rate and the shape shows TRI, SQR or RND. Draw a repeatable random pattern. **Rate and Delay** use the horizontal pickup scale. A second waveform makes pickup harder to read. **Wave** leaves that space empty. Redraw on edits without free-running animation.

## Regular values and Both

[Compare original and higher-resolution block numerals](../output/images/oled-128x64/edit-options/block/index.html) locally in a browser. Try **Play turn**, drag the control, or use the arrow keys. **1× pixels** shows the native pixel count. For the physical size, print the [A4 comparison](../output/pdf/MKS-70-OLED-block-numerals.pdf) at 100% and check the 50 mm line. The examples use synthetic sounds and never send MIDI. The [original layout study](../output/images/oled-128x64/edit-options/index.html) remains available for comparison.

![Firmware renders of regular values, stacked depth and cutoff, envelope sustain and LFO rate](../output/images/oled-128x64/edit-options/block/firmware.png)

### One Tone

Try **VCF envelope depth** first. Keep the same badge, group, label and prominent value. Use only the familiar horizontal pickup scale below. For a stepped value show the choice in words and omit the scale. Use a sign, centre mark or unit only when its meaning has been verified on the rack. Add a group graphic only if it helps the player predict what a move will do.

Use [Option B](../output/images/oled-128x64/edit-options/single.png). Put the group and parameter on one line starting at (45, 2). Centre the 28-pixel-high value in rows 18–45. Keep the badge and pickup scale anchored. Check long names and signed values separately.

**Block numerals.** Keep flat ends, vertical stems on 6 and 9, and the original crossbar on 4. Draw the corners and diagonals at single-pixel resolution. Use [20 × 28 numerals](../output/images/oled-128x64/edit-options/block/digits.png) for regular single-Tone values and 10 × 14 in graphs and Both. Keep the advance fixed. [All ten digits](../output/images/oled-128x64/edit-options/block/all.png) use the same weight as the enlarged 5 × 7 originals. Coarse and fine tuning use their own signed scales from the [rack tables](gu280/scales.csv).

### Both · Regular controls

Stack A above B. Align the scales on the same axis. For selectors, put the choices in the same positions and omit the scales. The Chorus example starts at A OFF and B 2. One press selects 1 on both.

**Tone badges.** [Compare plain and reversed labels](../output/images/oled-128x64/edit-options/type/labels.png). Use a 9 × 11 yellow rectangle at x = 0 and y = 21 or 46. Knock out a black 5 × 7 letter with two pixels of padding, matching the BOTH badge. Both badges stay lit. The same treatment applies to regular values, choices and graphs. [Compare the compact digits](../output/images/oled-128x64/edit-options/block/compact.png) with both badges in place.

- Both uses relative movement for continuous controls. Use filled squares for the two values and omit the physical triangle. There is no single pickup target.
- Keep both rows even when the numbers match. Two raw positions can round to the same display value. A shared value can also hide differences elsewhere in a group.
- [Check limits, equality and missing data](../output/images/oled-128x64/edit-options/limits.png). The pot applies a common raw change and clamps each part independently. Moving past a limit can reduce the separation. In the [reversible sweep trial](03-mks-70-controller-spec.md#pickup-and-joint-editing), mark the clipped Tone and indicate how far to turn back before it moves. Test a brief **USE TONE EDIT** cue at the physical stop. With one unknown value, retain the known number, show dashes for the other and withhold relative edits. RECALL PATCH is a prompt. A recall replaces unsaved edits.

### Both · Graphical controls

Use [stacked graphs](../output/images/oled-128x64/edit-options/block/firmware.png). Keep the A and B badges and numbers in the same positions as the regular rows. Replace each scale with its own solid trace. Reserve a dotted second trace for a single Tone’s pot preview. Two live Tones deserve equally legible lines.

On the envelopes, the stacked version trades the phase boxes for the phase name in the heading and a marker on each contour. The split version retains the boxes, but narrow phases lose their letters earlier. Check whether the marker is clear on a short attack or release. On LFO Rate, try **Equal values** with different waves and delays. Both values should stay visible and each shape should still reflect its own Tone.

[Reversed labels on Chorus, Resonance, envelope phases, LFO Delay, Wave and missing data](../output/images/oled-128x64/edit-options/type/details.png)

## Extra Params

**Selected for the encoder · 22 December 2026.** The navigation build implements these layouts in place of the separate HPF and cutoff trials. Physical OLED acceptance is pending. Keep the dedicated VCF, envelope and LFO graphs on their physical controls. The extra editor needs just two layouts.

| Parameter | Encoder preview | Both |
| --- | --- | --- |
| Continuous · [Option A, left column](../output/images/oled-128x64/encoder-edit/cutoff.png) | Small starting value → large proposed value. Use the verified rack scale, normally 00–99, with signed tuning where appropriate. | Stack two before-and-after rows with inverse A and B labels. Apply one relative change to the starting values and limit each independently. |
| Stepped · [Option B, right column](../output/images/oled-128x64/encoder-edit/hpf.png) | Show the available choices in fixed positions. Invert the proposed choice. Keep native labels such as HPF 0–3. | Show each starting choice on its own row. Turn from A to propose one choice for both. Returning to the starting step restores the original pair. |

The examples demonstrate the editors. [Panel allocation](15-pico-panel-plan.md#extra-params) determines which parameters appear. **Omit pickup markers and scales for menu-only parameters** because they have no physical position. The cutoff mockup includes a scale for the breadboard pot.

Keep the target badge at the top left. Turn to preview silently. Highlight **PUSH APPLY** only for a pending change. Press to commit or use **BACK** to discard. Cancel stale proposals on a new recall or conflicting feedback. Withhold edits when the starting value is unknown. Keep MIDI at its native resolution. For the first trial, retain one raw step per click. [Two adjacent steps can read 50](../output/images/oled-128x64/encoder-edit/fine.png), so determine pending changes from raw values.

**Entry gesture.** Press the encoder to open the menu with **EXTRA PARAMS** highlighted. Press again to browse. Keep unpressed turns for GP28 assignment. The [ten-entry test list](../firmware/pico2/extra_params.hpp) adds VCF key follow to the nine compact selectors.

[Stepped choices and continuous previews](../output/images/oled-128x64/encoder-edit/extra-params.png) retain the original editors. Use the [current menu examples](#encoder-menus) for the two list screens.

## Before accepting a new view

- Try both directions, the endpoints, a near miss, silent crossing and the first live move.
- Switch quickly between related controls. Check for a blank flash, shifting labels or a change in trace size.
- Switch A → B → Both → A with different values. Check the destination, pickup and missing-data behaviour after a restart.
- Compare the readout with the rack. Check that an incoming update does not leave a stale marker. Let the overlay expire and check the return to the selected main display.
- Save a native-resolution example and record the decision here. Keep proposals separate until tried on hardware.

The implementation lives in the [regular and stacked renderer](../firmware/pico2/edit_display.hpp), [block font](../firmware/pico2/block_font.hpp), [shared drawing helpers](../firmware/pico2/graph_display.hpp), [VCF](../firmware/pico2/vcf_display.hpp), [envelopes](../firmware/pico2/envelope_display.hpp) and [LFO](../firmware/pico2/lfo_display.hpp). The [breadboard assignments](../firmware/pico2/README.md#gp28-encoder-assignments) let us compare them on the same pot.
