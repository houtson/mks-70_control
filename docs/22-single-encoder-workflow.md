# MKS-70 controller · Single-encoder workflow

**Agreed direction** — Keep sound shaping on the panel. Use one push encoder for fine adjustment and menus, with a dedicated BACK button. Move Patch Edit and Tone Edit into the menu. Let the player hear musical edits as they turn the encoder. Hold SHIFT and press a cycle button to step backwards.

**Selected panel** — [Candidate 1](03-mks-70-controller-spec.md#front-panel) places the LFO at the top, followed by the blue CONTROL heading, the OLED and the row of LOAD PATCH, LOAD TONE and MANUAL buttons. BACK sits to the left of the DATA encoder. EDIT TARGET and SHIFT use two 1.25U MX keys in the lower corners. See the [full drawing](../output/candidate-1/MKS-70-Candidate-1-Print-A3.pdf) and the [earlier prototype audit](20-right-hand-controls-audit.md).

## Menu order

Open the menu on PATCH EDIT. The first screen shows **PATCH EDIT → TONE EDIT → WRITE TONE → SETUP**. Scroll once beyond SETUP for TOOLS. WRITE TONE is a menu entry only, two detents from the initial selection.

Choose one source, A or B, and an internal slot from 001 to 050. Review the source, destination and shared-use warning. Start on CANCEL and require a turn to OVERWRITE followed by a press. BACK or ten seconds of inactivity on review cancels before transmission. Verify by reloading the chosen slot into the selected part. Follow the [existing write safeguards](19-controller-write.md).

A verified internal Tone write covers only that slot. Show the part and slot. When a write changes the assignment, show **SAVE PATCH ON RACK**. See [complete sound recall](03-mks-70-controller-spec.md#recovering-the-complete-sound) for the rack demonstration. Combined writes remain deferred.

## One encoder

| Context | Turn | Press | BACK |
|---|---|---|---|
| Main Patch display | Leave the sound alone. | Open Menu. | Stay home. |
| A continuous panel parameter is visible | Fine-adjust the known working value by one step per detent. | Open Menu. | Clear focus and return home. |
| Menu or parameter list | Browse silently. | Open the selected item. | Go up a level. |
| Live musical value | Change the sound immediately. | Return to the list with the change intact. | Leave the editor with the change intact. |
| Pending assignment or setting | Preview a choice silently. | Apply the choice. | Discard the preview. |

**Candidate 1 trial.** Show a DATA cue when the displayed continuous parameter can be adjusted. Allow five seconds of inactivity after the last deliberate edit, compared with 1.8 seconds today. BACK dismisses the overlay immediately. Neither timeout nor BACK undoes the edit. A turn after dismissal is silent. Keep review timeouts separate.

**Example** — Move cutoff to raw MIDI 72 and turn the encoder back two clicks to reach raw 70. The 00–99 display may advance by fewer steps. Re-arm pickup so the next tiny movement of the pot cannot jump back to 72. Once the display returns to the Patch, turning alone cannot change a hidden parameter. Clear fine adjustment on a target change, recall or menu entry. A value awaiting pickup can be adjusted from its known sounding value. Never infer it from the pot position.

- **Patch Edit** gives access to Patch settings such as Volume and Chase, independently of EDIT TARGET. Use live adjustment for levels and times. Require confirmation for changes such as reassignment of a Tone. Direct panel selectors retain their ordinary behaviour.
- **Tone Edit** lets the player select any of the 44 standard Tone parameters by group without moving a pot. Initially highlight the last relevant parameter. For example, enter Tone Edit to trim cutoff on a recalled sound without first disturbing it. Additional parameters belong in their corresponding group.
- **Both** applies the same continuous increment to each known value, clamped individually. Show both results. If either is unknown, wait for a refresh. For the [reversible pot trial](03-mks-70-controller-spec.md#pickup-and-joint-editing), count total travel from the original knob position and show when one Tone waits at a limit. Use Tone Edit and DATA if the knob cannot move farther. Stepped Tone selectors advance from A and set both parts to the chosen option.

## Six dedicated buttons alongside the encoder push

| Button | Full-panel behaviour |
|---|---|
| LOAD PATCH | Browse silently. One encoder press recalls the highlighted Patch and returns home. Warn before recall that it replaces both working Tones and Patch edits. Reset the edit target to A on Patch recall, including the same Patch. |
| LOAD TONE | Choose A or B with the encoder, press, browse, then review the destination and Tone with Cancel selected. A single edit target can be suggested. Both requires an explicit choice of one part. Show the continuing edit target in review. After the rack confirms the slot and fresh data arrives, return directly to the active home screen. |
| EDIT TARGET | Cycle A, B and Both for Tone edits. Loading a Tone into B while editing A leaves the next Tone edit on A. |
| BACK | Leave one level or cancel a pending choice. Live changes remain audible. |
| MANUAL | Review before applying the physical panel to one working Tone. On the standard profile this means 26 Tone pot positions and 18 selector choices, including pots awaiting pickup. Exclude Patch controls. |
| SHIFT | Hold and press a round selector to move one step backwards. |

### Load B while editing A

![Tone load review followed by the active named Patch view and a deliberate target change](../output/candidate-1-review/revision.png)

The [full-panel sequence](03-mks-70-controller-spec.md#after-a-tone-load) replaces a separate success page. Briefly show **B LOADED** alongside the **TONE A** badge. The next edit remains on A unless the player presses the now-active EDIT TARGET key. A request alone does not confirm a load. Keep pending or incomplete feedback visible and do not enable edits that require missing values.

## Momentary SHIFT

Hold to modify a gesture and release to return immediately. Pressing or releasing SHIFT alone sends nothing. A tap cannot latch a second panel. Every essential function remains accessible without SHIFT. Never bypass a load, MANUAL or WRITE review with a shortcut.

**Agreed behaviour** — SHIFT plus a cycle button steps backwards. If you overshoot KEY MODE, one shifted press takes you back. Going forwards would take five presses on the six-choice selector. Use the usual wrap, target and confirmation rules. Read SHIFT when the selector goes down so releasing the buttons in either order gives exactly one step.

**Proposed pot and MANUAL safeguards** — Keep scanning while SHIFT is held, freeze primary pot output and leave shifted pots unassigned on the standard profile. If a pot moves, re-arm pickup or rebase relative movement on release as described below. Preserve pickup for untouched pots. Inhibit MANUAL while SHIFT is down. After release, warn about displaced pots before sending the physical snapshot and default to Cancel. See the [implementation card and acceptance checks](https://trello.com/c/bGoQwjDl).

**Possible PWM expansion** — Only expose these assignments in a separately selected and tested [Vecoven 4.x profile](02-mks-70-vecoven-firmware.md#future-pwm-support). The [V4 parameter reference, pages 4–5](https://www.vecoven.com/superjx/downloads/files/Sysex_IPR_MidiCC_V4.pdf) lists the two sets of PWM parameters. The gestures are proposals for each oscillator, with the same controls also available through Tone Edit.

| Pot on DCO 1 or DCO 2 | Ordinary function | While holding SHIFT |
|---|---|---|
| Coarse tune | Oscillator tuning | Pulse width |
| LFO depth | Pitch modulation from LFO | Pulse-width modulation from LFO |
| Envelope depth | Pitch modulation from envelope | Pulse-width modulation from envelope |

**Sharing a pot safely**

1. Show the alternate parameter, target and current value on deliberate movement. Suppress movement noise. Use independent pickup for each assignment on A or B. For Both, start relative movement from the new physical position. Block edits with missing values.
2. Release SHIFT without transmitting. Discard pending motion from the previous assignment. Re-arm any displaced primary control so tuning stays unchanged until the pot crosses its current setting. For Both, rebase relative movement instead.
3. MANUAL reads physical positions. If a shifted width edit moved a tuning pot, MANUAL could retune the oscillator. Identify displaced pots before applying the snapshot. Resolve how an expanded Tone is handled before enabling MANUAL for a PWM profile.

**Prototype checks** — Listen for any pitch change while adjusting width, releasing SHIFT and moving the pot back towards pickup. Test both button-release orders, a target change, unknown values and the MANUAL review. If returning a tuning pot to pickup feels awkward, try a shortcut to the PWM editor using the encoder instead. No PWM hardware is needed to test the reverse-cycle gesture.
