# From the Pico 2 VCF breadboard to a complete programmer

20 December 2026 · Development plan for stock voice hardware, Vecoven 3.x and r8 display echo

**Bench-test one complete selector next.** Keep the three VCF pots, DIN loop and OLED. Try GP16 as the local A → B → Both button and GP17 as Chorus. Add two target LEDs and up to four option LEDs. Chorus is a good first test because the [recorded rack examples](pico-panel-bench.md#first-session) give us both matching and different A/B settings. Then reuse the same button for HPF and VCA mode. Keep the existing two-button build for comparison.

The owner reports that echo and VCF are running on the breadboard. [The existing build and wiring](../firmware/pico2/README.md#vcf-controller-on-the-breadboard) at `c8dd45f` are the baseline. The [configurable panel build](../firmware/pico2/README.md#configurable-breadboard) implements the first selector, LEDs and test assignments. Host tests cover all 44 controls. Physical acceptance of these changes and the remaining expansion work are pending. Use the [bench sheet](pico-panel-bench.md) to record results.

## Earlier panel decisions

> **Superseded by [C2 CONTROL](03-mks-70-controller-spec.md#front-panel).** The final layout direction uses pots for both ADSRs, all 18 Tone selectors, five Patch controls, six function buttons and one push encoder. The staged tests and alternatives below record the breadboard plan. Use the current specification for component counts, placement and menu assignments.

**Decided** — Keep the panel compact. Use rotary pots for continuous controls except the two ADSR banks. Give each dedicated multi-way choice one momentary button that advances through labelled LEDs. Envelope *depth* controls stay rotary. Envelope *key follow* is a stepped choice.

### Agreed editing behaviour

- **A · Stepped controls in Both.** Show both choices. On a press, advance from A, wrap as necessary and send that choice to both Tones. Trial indication for different choices is A steady and B slowly flashing (500 ms on, 500 ms off). A matching pair has one steady lamp. Both target lamps stay steady. The flash phase has no effect on which value is sent.
- **B · MANUAL.** What you see is what you get. Freeze all 26 physical positions, including those awaiting pickup, and the selected Tone's 18 displayed choices at press time. Use the choice currently shown even when queued. Keep the destination fixed throughout the send. The initial implementation requires A or B and a complete panel. An unknown choice or missing analogue reading blocks the whole operation. A menu assignment must expose its current choice for review before applying MANUAL.
- **C · Pickup after changing target.** Changing the local target sends nothing. Cancel old queued edits and re-arm every pot and slider independently. On next movement, show the physical position and the newly selected Tone's last known value, even when returning to a previously live Tone. Silent crossing acquires pickup. If already aligned, the first move can edit. With no known value, wait for feedback. Both retains relative movement from two known values.

**To audition** — One target button versus today's two buttons with a chord for Both. Use two steady LEDs labelled A and B in either version. Both lit means Both. These always show the local destination, even when the OLED is mirroring a different rack selection. The button selects the edit destination only. Loading a Tone is a separate operation.

| Decision before layout | Working proposal | What would change it |
| --- | --- | --- |
| How many dedicated selectors? | Try to fit all 18. First make one full-size group with caps, LED labels and a nearby pot. | If the labels are hard to read or easy to hit, try the compact allocation below. Compare time to set filter envelope polarity and dynamics while playing. |
| Target selection | Start on A. Use one press per change, no hold action. | Compare B → A while moving cutoff with both versions. Keep two buttons if passing through Both causes mistakes or direct A/B access feels much quicker. |
| Two-way VCA mode | Trial the same button with two LEDs for Gate / ENV 2. | A toggle would need a rule for mismatches after recall. Decide after the two-way test. |
| Mixed choice indication | Trial A steady and B flashing on the real panel. | If the panel looks too busy, compare two steady LEDs with the OLED identifying A and B. Keep the same cycling rule. |
| Navigation | Use the fitted push encoder and GP17 as BACK in menus. Extra Params opens first. | Compare with a dedicated shortcut if reaching these parameters takes too long while playing. |

### Extra Params

**Design decision · 22 December 2026.** Give each supported Tone parameter a dedicated panel control or an entry in **Extra Params**. Keep one assignment for A and B, with independent values and provenance. The [interactive allocation sheet](parameter-allocation.html) lets us try the split for all 44 parameters, check the I/O budget and export a CSV. Its opening layout is the compact proposal below. Bookmark a changed layout to keep it. The sheet is a planning snapshot and does not configure the Pico.

**Firmware direction.** Use the [parameter catalogue](../src/panel_controls.def) for identity, choices and MIDI encoding. Keep the physical assignment in one panel map. Build Extra Params from supported parameters without an assigned pot, slider or button. Check that every supported address appears exactly once across both routes. Keep the physical layout independent of older fader labels in the catalogue. Choose the [encoder layout](16-controller-design-style.md#extra-params) from the value type.

Keep the planned panel map independent of the [breadboard wiring](../firmware/pico2/breadboard.hpp). Changing GP28 for a bench trial should leave the proposed menu intact. The navigation build uses [one list of exceptions](../firmware/pico2/extra_params.hpp) for the nine suggestions and VCF key follow as a tenth test entry. The full panel map will follow when the hardware assignments are settled. Test reassignment in both directions, silent browsing, cancellation, and receipt of fresh Tone data mid-edit. Patch selection, Tone selection and WRITE stay separate. Decide how MANUAL reviews any menu-only values before enabling it on a reduced panel.

### Panel and I/O budget

The [catalogue](../src/panel_controls.def) has 26 continuous and 18 stepped parameters. Moving both mixer levels, cutoff, resonance and VCA level to pots gives **18 pots and 8 sliders**. The number of ADC inputs needed stays at 26. Use the existing [420 × 220 mm drawing](../output/images/MKS-70%20Compact%20Charcoal%20420%20x%20220%20Panel%20Mockup.png) as a size reference. Its old switches and dimensions still need a new fit check.

| Allocation | Rotary | ADSR | Dedicated 4 / 3 / 2 way buttons | Option LEDs | With target LEDs | Tone parameters in menu |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Every parameter direct | 18 | 8 | 15 / 2 / 1 | 68 | 70 | 0 |
| Following visible controls in compact drawing | 18 | 8 | 6 / 2 / 1 | 32 | 34 | 9 |

Count one LED per option, including Off. For the compact version keep both DCO ranges and waves, cross-mod, HPF, Chorus, LFO wave and VCA mode. Try shared DCO, mixer and filter dynamics and envelope mode, VCA dynamics and both envelope key follows in **Extra Params**. These nine are candidates. Keep all 44 in the engine in either layout.

Add one or two target buttons and MANUAL to the 18 or 9 selector buttons. With one target that's **20 or 11 button inputs**. Retaining the drawing's six navigation buttons, WRITE rehearsal button and two encoder pushes would add nine inputs, plus four encoder phase signals. Budget any utility indicators separately. Physical LED count determines driver outputs. Simultaneously lit LEDs determine operating current. Test mixed states, lamp test and startup separately.

## Firmware boundaries

Extend the [VCF application](../firmware/pico2/vcf_main.cpp). It already runs the same [PanelController](../src/controller.cpp) and [Vecoven codec](../src/vecoven.cpp) as the shared browser panel. Keep `mks70_vcf` for comparison with the separate `mks70_panel` target. Keep r8 unchanged.

| Layer | Owns | How to test independently |
| --- | --- | --- |
| Board map and scanner | GPIO or expansion channels, LED order, orientation, calibration, per-input filtering and debounce. Emit initial positions separately from gestures. | Feed recorded ADC traces and switch edges through the same scanner. Swap a pot for one actual slider. |
| Panel bindings | Physical control → parameter or action. Use catalogue choices, strides and labels with short, unambiguous OLED names. Keep physical pot/slider choices in the board map so browser widgets can stay as they are. | Run the [test assignments](pico-panel-bench.md#test-assignments) through the same event handlers as the full panel. Reject duplicates and missing final bindings. |
| Shared engine | Target, physical position, A/B values and origins, pending edits, pickup, selector rules, MANUAL, pacing. | Replay gestures and native MIDI on the host. Assert exact messages and silent transitions. Rerun shared browser tests for changes here. |
| Presentation | Derive LEDs and local OLED from one view of the selected Tones, including pending choices. Keep the latest r8 screen separately. | Compare LED masks and OLED frames for the same events, including a recall during an overlay. |
| Pico runtime | UART receive interrupt and FIFO, foreground parser, scan schedule, paced transmit, LED latch and OLED transfer, diagnostic counters. | Measure worst scan gaps, receive errors, queue delay and physical MIDI timing under load. |

Start with the current single foreground loop. Keep MIDI reception running during drawing and drain it before acting on new gestures. Service scans and edits ahead of cosmetic refreshes. The [OLED driver](../firmware/pico2/ssd1309.cpp) currently blocks for at least 8.2 ms per 1,024-byte frame at 1 MHz. A nominal 1 ms loop is no guarantee of a 1 ms sample interval. The [pot filter](../firmware/pico2/responsive_pot.hpp) uses 40 samples for fine moves. At 5 ms per control visit that history spans 200 ms. Measure before changing the filter. If necessary split display transfers or use DMA and retest before adding a second core.

Keep the 12 ms minimum between parameter batches initially. One 10-byte IPR occupies 3.2 ms on DIN, an A/B pair 6.4 ms. Three continuously moving controls get roughly one turn each per 36 ms at best. Check the last position arrives for each. Keep only the latest pending continuous value per control and count every accepted button edge towards the final choice.

### Implementation and verification

- **Start and resync.** Power-up, target changes, incoming data and bench reassignment send no edits. Ignore buttons held at boot until released. Use native recall (PGR) to invalidate affected values, Tone snapshots (APR) and edits (IPR) to restore them. Keep `SENT` distinct from `RACK`. Display text is lossy. Never derive pickup or LED choices from it. A UART error clears pending work and disarms both Tones. Provide deliberate resync because silence cannot identify a pulled cable. Protect unsaved edits before a rack recall.
- **Continuous motion.** Keep silent crossing for A or B. In Both, require both values and apply equal deltas, clamping each independently. Check reversing after a limit. Cancel stale queued moves and rebase all physical inputs on target change. When scanning in banks, wait for a fresh sample of each affected input before using its movement.
- **Stepped choices.** One debounced down edge advances one option, wrapping round. Release rearms. No auto-repeat. A known single or matching pair lights one LED. For different values use the agreed Both rule. For missing data leave option LEDs dark, show which Tone needs data on interaction and inhibit cycling. Use pending values for rapid presses, then sent values until native feedback supersedes them. New rack values update LEDs without transmitting. Preserve the latest mirror behind the 1.8 s overlay.
- **MANUAL implementation.** The shared engine's `startManual(ManualSource::PhysicalPanel)` reads the same choice indices as the LEDs. Host tests exercise a complete virtual panel. There is no MANUAL binding on the partial Pico build. The browser retains its existing widget-based MANUAL and INIT behaviour.

## Development order and exit tests

| Stage | Work | Move on when |
| --- | --- | --- |
| 0 · Baseline | Record the current three-pot response and two-button workflow. Add optional event counts, timestamps, UART errors and maximum scan interval. | Repeated recall, pickup, A/B isolation and simultaneous sweeps have a recorded reference. |
| 1 · One selector | Add target LEDs and one bank of four. Try Chorus, HPF and VCA mode with the same wiring. | The [first session](pico-panel-bench.md#first-session) passes and the mixed indication is legible during playing. |
| 2 · Whole Tone map | Generalise the adapter. Exercise all 44 using test assignments. Feed a virtual full panel on the host, including MANUAL and cancellation. | All addresses, options and LEDs checked. No surprise sends at boot, during reassignment or on recall. No Tone leakage. |
| 3 · Physical feel and menus | Fit a real ADSR slider, adjacent pots and a complete button/LED group in a scrap panel. Run the [encoder trial](pico-panel-bench.md#encoder-trial). | Choose spacing, travel, direct versus menu allocation, target buttons and navigation footprint. |
| 3a · Keyboard and sequencer input | [Decide the MIDI routing and filter policy](#keyboard-and-sequencer-input) with the owner. Prototype the chosen route. | Port count, pin allocation, timing and traffic tests are settled before PCB layout. |
| 4 · Expansion | Prototype each expansion path independently, then run them together at planned scan length and load. | Meet the [electrical and timing checks](#expansion-before-a-custom-pcb) with headroom. Repeat stages 0 and 1 under load. |
| 5 · Standalone operation | Add channel setup, safe defaults, resync and diagnostics. Test fixed-target MANUAL with a complete, deliberate snapshot. | Cold boot is silent. Recovery is predictable. All 44 writes reach one Tone, interruption reports partial completion, no writes to stored sounds. Test during playing. |

Keep Patch browse, Tone loading, Patch editing and the [browser WRITE rehearsal](../webmidi/README.md#practice-a-patch-or-tone-write) separate from live Tone editing. Browse silently, load a Patch with one press and keep confirmation for an individual Tone. Invalidate affected state until refreshed. A name alone cannot establish a bank. The browser retains its rehearsal. The Pico navigation build implements [individual Tone WRITE](19-controller-write.md). Test a channel change without replaying old edits and keep saved settings separate from volatile Tone values.

## Keyboard and sequencer input

**Open design task · Discuss before choosing ports or filters.** The Pico currently occupies the rack's MIDI IN. Its existing receiver carries rack feedback and display echo. The firmware has no performance Thru or merge path. Keep that return path separate to avoid sending rack output back to the rack.

- [ ] **Agree the playing setup.** Record the keyboard, sequencer, channel assignments, simultaneous sources, clock master, transport needs, patch selection and any existing MIDI routing. Establish which traffic actually needs to reach the MKS-70.
- [ ] **Choose a route.** Compare an additional isolated MIDI IN on the programmer with an external merge or existing studio routing. A second input would let the Pico filter before the shared output. Check spare UART pins, encoder and LED assignments, connector space, power and electrical interface together before committing the schematic.
- [ ] **Specify filters.** For each source and channel mark pass, block or remap for notes, sustain, expression and other CCs, pitch bend, pressure, bank/program changes, clock/transport, active sensing and SysEx. Define the startup policy and whether settings are user-editable. Leave the actual choices open for discussion. Specify how an accepted note gets its matching release, including velocity-zero Note On, and how pedal release survives filter changes. Decide how an allowed recall invalidates pickup.
- [ ] **Test the shared DIN output.** Compare direct playing latency with the proposed path under dense notes, clock, CC sweeps, Both edits and MANUAL. Record worst-case note start and release delay, clock jitter, queue depth and dropped events. Preserve message boundaries, MIDI real-time handling and note order. Test filter changes with held notes, sustain, overload and disconnect recovery.
- [ ] **Accept before PCB layout.** Record the chosen wiring diagram, filter table, measured timing and agreed limits. Require no stuck notes, feedback loops, truncated SysEx, accidental recalls or dropped final edits. Verify that OLED echo and native feedback still work while playing.

## Expansion before a custom PCB

Try a small representative circuit for each job. The part numbers below are candidates for bench tests.

| Path | Starting point | Deciding experiment |
| --- | --- | --- |
| Analogue | Two [CD74HC4067](https://www.ti.com/product/CD74HC4067) 16-way muxes sharing four address lines, separate ADC inputs. Start with one mux and keep a direct pot as a reference. | Alternate low, high and midscale sources across adjacent channels. Vary settling, discarded reads and averaging. Compare latency, one-step moves and crosstalk against direct ADC. Check both banks together. |
| Buttons | Chain [SN74HC165](https://www.ti.com/product/SN74HC165) eight-input registers with defined pull-ups and independent debounce. Try direct GPIO for encoder phases. | Latch simultaneous buttons. Check bounce, held keys, rapid presses, fast encoder turns during display refresh and reset while held. |
| LEDs | Try latched constant-current outputs such as [TLC59282](https://www.ti.com/product/TLC59282) on an adapter. Two 16-output drivers cover 32 option LEDs, five cover 68. Keep the two target LEDs direct. | Compare readability and rail noise with LEDs off, steady and changing. Verify blanking on reset. Try a scanned matrix only if space or cost warrants its timing and brightness trade-offs. |

**Before ordering a board**, exercise the full channel count with fixed test inputs where controls are missing. Hardware must reproduce representative load and cable lengths. A simulated LED pattern alone cannot verify supply noise. Run a timed stress session with active OLED, DIN feedback and playing. Start with these acceptance targets and record the actual numbers.

- Ten minutes stationary with changing LED patterns and OLED traffic. Zero false edits, false presses, UART overruns or unexplained pickup changes. Sweep a neighbour through both endpoints and repeat.
- At least 100 deliberate presses with exactly one advance each. No missed releases, stuck notes, wrong destinations or lost final edits during fast three-control sweeps. Compare slow steps and fast sweeps against the direct reference. Record worst scan and edit delays.
- Check measured supply current and rail stability under maximum intended load, LED brightness, driver heating, ADC reference/return paths, decoupling, reset states and MIDI isolation. Review pin allocation, connector orientation, enclosure depth, OLED window, cap clearance and access to SWD, BOOTSEL and test points with actual parts.
- If a full electrical load or mechanical fit remains uncertain, build a small repeatable panel section first. Recheck noise, timing and feel on the first PCB before committing to a full run.
