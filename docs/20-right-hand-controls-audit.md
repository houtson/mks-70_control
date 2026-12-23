# MKS-70 right-hand controls

**Design update.** The [single-encoder workflow](22-single-encoder-workflow.md) supersedes the two-encoder recommendation below. This audit and its drawings describe the earlier options.

[Earlier two-encoder panel](../output/pdf/MKS-70-panel-316x180-key-mode-6-centred-A3.pdf) · [Print both label sets at 100%](../output/pdf/MKS-70-right-hand-controls-A4.pdf)

**Keep recall and editing independent.** A player should be able to load a new backing sound into B while continuing to shape the lead on A. The critical question after a load is “Where will my next knob movement go?”

The drawing audited here has nine buttons and two push encoders. The Pico navigation build has one push encoder and two bench buttons. The browser demonstrates two encoders. The proposed layout and gestures below are a design for the full panel. No controller behaviour has changed.

## What A and B mean

| Question | Control | What changes |
|---|---|---|
| Which saved sound do I start with? | PATCH | Recalls the Patch settings and both working Tones. Even recalling the same Patch can replace unsaved work. |
| Which part gets a different stored Tone? | TONE A or TONE B | Chooses a destination for a load from the same 001–100 Tone library. Loading replaces the selected working part and can change its assignment in the live Patch. |
| Which parts will the keyboard play? | KEY MODE | Controls the playing arrangement. In Whole A, editing B can be inaudible. |
| Which part gets portamento? | PORTAMENTO | Sets that Patch's glide assignment. A+B here applies to glide only. |
| Where will the next Tone edit go? | TARGET | Changes the local edit destination. A → B → Both → A. No load, audition or sound change. |
| Which data will I store? | WRITE | Requires a single working Tone as source and a specific user slot as destination. Both is never a request to write two sounds. |

**Example.** Start in Dual with TARGET A. Load 051 into B. The A lamp stays on. Once back at the panel, cutoff still edits A after pickup. Choose TARGET B to edit the new B. With TARGET Both, wait for both values before a relative edit. Patch Balance, Dual Detune, Key Mode and the two Portamento controls belong to the Patch whatever TARGET says.

## What the controls do today

| Control | Evidence from the prototypes | Main ambiguity |
|---|---|---|
| PATCH | On Pico, turn through I-A1 to I-H8 and C-A1 to C-H8 silently. One clean press on a row recalls it and exits. In the browser, choose the bank and push BROWSE to recall. | The button opens the list. The push can replace both live parts. |
| TONE A | Pico opens the common Tone list for A. Push to review, turn from CANCEL to LOAD, then push. Browser BROWSE push loads directly. | Looks like “edit A”. It means “replace A”. |
| TONE B | Same list and gestures, fixed destination B. Pico review cancels on BACK, ten seconds of inactivity or a conflicting update. | TARGET A or Both can remain lit throughout. A cached name is not proof that the Tone arrived. |
| PATCH EDIT | Browser BROWSE selects Balance or Key Mode. VALUE changes Balance live or previews a mode for push-to-apply. The browser can name six modes and offers four for selection. | Both parameters now have dedicated controls. A complete six-mode editor and the proposed Patch menu are still design work. |
| TONE EDIT | Browser VALUE fine-tunes DCO 2 on A or B live. Both is unavailable on that page. Pico Extra Params previews ten bench entries before applying. | All 44 Tone controls are present on this drawing. None of the ten needs a menu just to be reachable. |
| BACK | Pico goes up one level, cancels a preview or leaves a review. The breadboard shares GP17 with Chorus. Browser BACK exits or steps out of a write review. | BACK cannot reverse a live turn, a completed recall, a panel send or an overwrite. |
| TARGET | GP16 cycles destinations on the main panel. Switching clears queued edits and re-arms pickup. On Pico, turns in a menu do not redirect edits, and TARGET taps there are ignored. | Both means a joint edit. It does not play both parts, select a load destination or save anything. |
| MANUAL | Browser sends a snapshot of the widget values. The shared engine also supports a complete physical snapshot for A or B. The partial Pico panel has no MANUAL binding. | A one-shot operation, neither a mode nor a save. It can replace all 44 live Tone values, including pots waiting for pickup. Stopping can leave a partial edit. |
| WRITE | Browser is a simulation. The current Pico navigation source can overwrite one internal user Tone in 001–050 and reload it to verify. | It cannot save the whole Patch, both parts together or a cartridge. A different slot needs its assignment saved separately on the rack. |
| BROWSE turn / push | Browser turns scroll recall lists, Patch parameters or practice destinations. Push loads or opens write review. The Pico's single encoder also opens menus, changes bench GP28 assignment, previews and confirms. | PUSH TO LOAD is too specific for a general selection control. A Patch row has immediate consequences. |
| VALUE turn / push | Browser turns edit live Balance and Fine Tune, or stage Key Mode. Push applies staged Key Mode or confirms the simulated write. Pico shares its single encoder between selection and editing. | A knob labelled PUSH TO APPLY should distinguish a preview from an already audible edit. |

The current [Pico navigation source](../firmware/pico2/navigation.cpp) and [WRITE implementation record](19-controller-write.md) supersede earlier demo-only language for that build. The [browser](../webmidi/panel.mjs) still uses a [write simulation](../webmidi/write-demo.mjs). The installed Pico firmware was not inspected.

## Earlier two-encoder proposal

![Existing and proposed legends at the same spacing](../output/images/MKS-70-right-hand-controls.png)

Keep the same button locations. Use **LOAD PATCH / LOAD TO A / LOAD TO B** above **PATCH EDIT / TONE EDIT / BACK**. Keep **EDIT TARGET / MANUAL / WRITE TONE** below the LFO. Retain the two destination shortcuts for fast comparisons. A single LOAD TONE key would still require choosing A or B whenever the target is Both.

**BROWSE selects. VALUE changes and applies.** Keep the existing one-press Patch recall deliberately visible. Both encoder pushes need context on the OLED.

| Screen | BROWSE turn / press | VALUE turn / press | BACK |
|---|---|---|---|
| Home | Turn does nothing. Press opens the general menu for Setup and tools. | No change until an edit page is open. | Dismiss a temporary display. |
| LOAD PATCH | Scroll silently. Press the displayed row once to recall, with PUSH LOAD visible. | Inactive. | Leave without recalling. |
| LOAD TO A/B | Scroll silently. Press to review the named destination and slot. | On review turn CANCEL to LOAD, then press. | Return to the list without loading. |
| PATCH EDIT | Browse Patch parameters and press to select. | Preview, then press to apply. | Discard preview or go up a level. |
| TONE EDIT | Start on the last touched Tone control. Browse all 44 by group and press to select. | Preview fine adjustments, then press to apply, re-arming the physical pot. | Discard preview or go up a level. |
| MANUAL | Show the fixed destination and scope. | Turn CANCEL to APPLY and press to start. | Cancel before starting. During a send, label STOP explicitly and warn of partial changes. |
| WRITE TONE | Choose source A or B explicitly, then destination. Press to review. | Turn CANCEL to OVERWRITE and press once. | Cancel before sending. Follow recovery prompts once sent. |

### How the workflows fit together

1. **Play a stored Patch.** LOAD PATCH → BROWSE → push. Browsing is silent. Preserve wanted edits before the push. Show SENT until native feedback confirms the slot. Refresh both parts before pickup. A missing reply must not trigger another recall.
2. **Replace just the backing sound.** LOAD TO B → BROWSE to 051 → push → turn VALUE to LOAD → push. Show the destination and target together, for example `LOAD B 051` and `EDIT A`. Start on CANCEL. On return show `B 051 · EDIT A` only after confirmation. Keep TARGET unchanged, even if it is Both.
3. **Shape the sound.** EDIT TARGET chooses A, B or Both. On one part, crossing the stored value silently engages a pot. On Both, a continuous move adds the same change to each known value, limited at each end. A stepped selector advances from A and sets both to that choice. For different choices show A steady and B flashing. Keep the two target lamps steady and distinct from edit reminders.
4. **Make a precise edit.** Move cutoff on the front panel, open TONE EDIT on cutoff and use VALUE for a small correction. With Both, show the two results. A preview sends nothing until applied. Use PATCH EDIT for Volume, Chase Play/Mode/Time/Level, split points and other Patch settings. Start with Volume and Chase. Keep direct Patch controls independent of EDIT TARGET.
5. **Build from the physical panel.** Select one part. MANUAL should show `APPLY 44 TO A?` before sending. The snapshot consists of 26 Tone pot positions and 18 Tone selector choices. It excludes the three Patch pots, Key Mode, Portamento, names and stored assignments. Block Both and incomplete snapshots. Freeze the source values and destination for the send. No memory is written.
6. **Keep an edit.** WRITE TONE needs an identified, complete source and an explicit user slot. A preset may be the source. Show the source part and destination, warn about other Patches sharing the slot and default to CANCEL. A verified reload confirms Tone data only. Save a changed Patch assignment or Patch settings separately on the rack. An uncertain result is not success. Never automatically retry an overwrite. See [recovery instructions](../firmware/pico2/README.md#tone-write).

### Decisions to settle before printing

- **Keep or repurpose TONE EDIT.** Keep it if it opens a precise editor for the last touched parameter and supports browsing without nudging a pot. If that editor is omitted, use the key for MENU and give BROWSE push no home action.
- **One-press Patch recall.** Preserve the current fast path initially. Test an additional review when there are known edits. A missing edit badge cannot guarantee a clean sound. Show which parts a recall will replace even when a long Patch name fills the title.
- **Preview or live.** This proposal makes physical controls live after pickup and encoder pages preview first. The browser mixes live and staged changes. If live encoder audition wins, label it LIVE and never promise BACK will undo it.
- **Prevent accidental redirection.** Keep the active target visible and fixed in lists and previews. Track pot motion silently while browsing, cancel stale previews on recall, and require a fresh press after changing pages. A direct Tone load changes one part regardless of the target.
- **Avoid confusing MANUAL and WRITE.** Keep MANUAL only with the explicit scope prompt. If the finished controller gains Patch storage, reconsider WRITE TONE at that point.

### Verification and source trail

The controller, Pico panel and Pico navigation host suites passed. A separate temporary host check using the navigation test rig exercised all nine combinations of A, B or Both against Patch, Tone A or Tone B recall. Browsing sent no command, each confirmed load addressed its requested destination, TARGET stayed fixed and only the affected cached Tone values were invalidated. No rack, MIDI output or storage operation was used in this audit. The two-encoder proposal has not been bench-tested.

- [Navigation, recall and storage](../firmware/pico2/README.md#encoder-navigation) · [Navigation tests](../test/pico_navigation_test.cpp) · [Tone write transaction](../firmware/pico2/tone_write.hpp)
- [Target and selector handling](../firmware/pico2/vcf_panel.cpp) · [Pickup and MANUAL](../src/controller.cpp) · [Physical snapshot tests](../test/controller_test.cpp) · [Extra Params](../firmware/pico2/extra_params.hpp)
- [Two-encoder prototype](../webmidi/README.md#two-encoder-edit-prototype) · [Recovery and recall evidence](17-pico-resync.md) · [Display conventions](16-controller-design-style.md)
