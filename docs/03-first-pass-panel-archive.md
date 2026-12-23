# Archived MKS-70 front panel · 470 × 260 mm

Use the [C2 controller specification](03-mks-70-controller-spec.md) for current dimensions, controls and panel hardware. These design notes and parts refer to the original layout.

> **Panel update · 20 December 2026** — The [Pico 2 development plan](15-pico-panel-plan.md) supersedes the first-pass physical assignments and candidate switch list below. The current direction is 18 rotary pots, eight ADSR sliders and pushbuttons with labelled LEDs for multi-way choices. The target button count and direct versus menu access are still under evaluation. Retain the earlier tables as a parameter and layout reference.

## First-pass front panel

Proposed landscape panel, viewed from the playing position. The upper row follows the sound path from left to right. The lower row keeps the modulation sources and the two envelope shapes together. The OLED and function controls sit in a dedicated right-hand column.

```text
┌───────────────────────────────────────────────────────────────┬───────────────────┐
│ DCO 1  │ DCO 2  │ MIXER   │ FILTER (HPF / VCF) │ VCA / CHORUS │   WAVESHARE OLED  │
│ Range  │ Range  │ DCO 1   │ Cutoff / resonance │ VCA level    │     128 × 64      │
│ Wave   │ Wave   │ DCO 2   │ HPF and modulation │ Mode / dyn   │                   │
│ Tune   │ Tune   │ levels  │                    │ Chorus mode  │   A / B / BOTH    │
│ Mod    │ Fine   │ and mod │                    │              │                   │
│        │ X-Mod  │         │                    │              │      MANUAL       │
│ SHARED DCO DYNAMICS / ENV MODE                                │                   │
├───────────────────────────────────────────────────────────────┤                   │
│ LFO              │ ENV 1                   │ ENV 2            │                   │
│ Wave / rate      │ A   D   S   R           │ A   D   S   R    │                   │
│ Delay            │ Key follow              │ Key follow       │                   │
└───────────────────────────────────────────────────────────────┴───────────────────┘
```

### Tone control assignments

Addresses below are hexadecimal Tone IPR addresses. A selector is a physically indexed control, typically a rotary switch for three or four positions and a toggle for two positions. Print the setting names around each selector. [Vecoven 3.x parameter and value map](02-mks-70-vecoven-firmware.md#map-for-the-44-pg-800-tone-controls)

| Group | Faders | Pots | Switches or indexed selectors | Total |
| --- | --- | --- | --- | ---: |
| **DCO 1** | | Coarse tune (`0D`), LFO depth (`0E`), envelope depth (`0F`) | Range (`0B`), waveform (`0C`), four positions each | 5 |
| **DCO 2** | | Coarse tune (`13`), fine tune (`14`), LFO depth (`15`), envelope depth (`16`) | Range (`10`), waveform (`11`), cross-modulation (`12`), four positions each | 7 |
| **Shared DCO modulation** | | | Dynamics (`1A`), envelope mode (`1B`), four positions each | 2 |
| **Mixer** | DCO 1 level (`1C`), DCO 2 level (`1D`) | Envelope depth (`1E`) | Dynamics (`1F`), envelope mode (`20`), four positions each | 5 |
| **Filter** | Low-pass cutoff (`22`), resonance (`23`) | LFO depth (`24`), envelope depth (`25`), key follow (`26`) | HPF step (`21`), dynamics (`27`), envelope mode (`28`), four positions each | 8 |
| **VCA** | Level (`29`) | | Dynamics (`2A`, four positions), VCA mode (`3A`, Gate / ENV 2 toggle) | 3 |
| **Chorus** | | | Chorus mode (`2B`, OFF / 1 / 2) | 1 |
| **LFO** | | Delay (`2D`), rate (`2E`) | Waveform (`2C`, three positions) | 3 |
| **ENV 1** | Attack (`2F`), decay (`30`), sustain (`31`), release (`32`) | | Key follow (`33`, four positions) | 5 |
| **ENV 2** | Attack (`34`), decay (`35`), sustain (`36`), release (`37`) | | Key follow (`38`, four positions) | 5 |
| **Total** | **13** | **13** | **18** | **44** |

- **Fader placement.** Give the mixer pair and cutoff/resonance pair longer travel for live sweeps. Use a shorter, matched set for the two ADSR banks and a short VCA level fader. Align both ADSR banks in the same A–D–S–R order so their contours are easy to compare.
- **Oscillator placement.** Repeat the DCO 1 and DCO 2 control pattern where their functions match. Put DCO 2 fine tune beside coarse tune. Put the shared envelope-mode and dynamics selectors below both oscillators to show that they belong to both.
- **OLED and edit target.** Mount the Waveshare OLED at the upper right, above a labelled three-position **A / B / BOTH** selector. Repeat the selected target on the display. Leave clear reach to cutoff and resonance while the display is in view.
- **MANUAL.** Use a momentary pushbutton below the edit target selector, with enough separation to avoid hitting it when changing targets. For Tone A or B it applies the current panel settings, including the physical rotary-switch positions. Its behavior in Both mode remains open.

The **470 × 260 mm paper mockup** is available as a [single A2 sheet](mks-70-front-panel-1to1-a2.pdf). Print at 100% / Actual size and check the 100 mm ruler. The mockup uses 45 mm travel for mixer and filter faders, 30 mm for ADSR and VCA faders, 24–26 mm centres within fader banks, and 22–27 mm centres for paired pots and indexed selectors. Pot caps are drawn at Ø14 mm and indexed selector caps at Ø16 mm. These are trial dimensions for hand clearance. Verify component body clearances, OLED mounting and window offsets before fixing the enclosure size. Check that a hand sweeping cutoff leaves the display visible and that each four-position selector can be read and set with adjacent controls fitted.

### Candidate parts and fit

| Use | Qty | Prototype part | Size and sourcing |
| --- | ---: | --- | --- |
| Mixer and filter faders | 4 | **Bourns PTA4543-2010CPB103**, 10 kΩ linear | 45 mm travel, 60 × 9 × 6.5 mm body. [DigiKey UK](https://www.digikey.co.uk/en/products/detail/bourns-inc/PTA4543-2010CPB103/3781199) |
| ADSR and VCA faders | 9 | **Bourns PTA3043-2010CPB103**, 10 kΩ linear | 30 mm travel, 45 × 9 × 6.5 mm body. Same CP metal lever style as the long fader. [Mouser UK](https://www.mouser.co.uk/en/ProductDetail/Bourns/PTA3043-2010CPB103?qs=Zq5ylnUbLm7OZz%252BTUi1A9A%3D%3D) |
| Tune and modulation pots | 13 | **Alpha 9 mm vertical D-shaft B10K**, standard non-detent, 10 kΩ linear | 6 mm D-shaft, 15 mm shaft length. Use the Ø14 mm Thonk Synth Pointer Mini cap as a sample. [Thonk pots](https://www.thonk.co.uk/shop/alpha-9mm-pots-dshaft/) · [Alpha drawing](https://www.thonk.co.uk/wp-content/uploads/2017/05/Alpha-D-shaft.pdf) · [Thonk caps](https://www.thonk.co.uk/shop/synth-pointer-knobs/) |
| Four-position Tone selectors | 15 | **Alpha SR1712F-0204-20F0A-N9-N-027** | Compact PCB-pin rotary switch with 6 mm D-shaft and M9 bushing. Use one pole. Sample the Ø16 mm Thonk Synth Pointer Small cap and check pointer orientation. [Alpha outline](https://www.mouser.com/datasheet/2/13/R1712F-1522327.pdf#page=2) · [Mouser UK](https://www.mouser.co.uk/en/ProductDetail/Alpha-Taiwan/SR1712F-0204-20F0A-N9-N-027?qs=8%252Br4Hz5Xir8jgfyVwPHVzQ%3D%3D) |
| LFO waveform, Chorus and A/B/BOTH | 3 | **Alpha SR1712F-0203-20F0A-N9-N-027** | Three-position version of the same family. [Mouser UK](https://www.mouser.co.uk/en/ProductDetail/Alpha-Taiwan/SR1712F-0203-20F0A-N9-N-027?qs=8%252Br4Hz5Xir%252B0dlzfd1ezOQ%3D%3D) |
| VCA mode | 1 | **NKK MN12SS1W01**, SPDT maintained ON–ON | Ø6.5 mm panel opening, solder lugs. [DigiKey UK](https://www.digikey.co.uk/en/products/detail/nkk-switches/MN12SS1W01/20839411) |
| MANUAL | 1 | **E-Switch PV6F240SS**, normally open momentary | Ø16 mm opening, Ø18 mm bezel, solder lugs. [DigiKey UK](https://www.digikey.co.uk/en/products/detail/e-switch/PV6F240SS/4028824) · [E-Switch drawing](https://zu.ariat-tech.com/datasheet/d1/PV6F240SS.pdf) |

A 2D check of all 46 control positions plus the OLED used 10 × 60 or 10 × 45 mm fader envelopes, 12 × 16 mm for each pot, 18 × 22 mm for each Alpha rotary, 14 × 14 mm for the toggle and 22 × 22 mm for the MANUAL button and nut. These are allowance boxes for the first fit check, oriented with their long sides vertically on the panel. The boxes clear at the current coordinates. The closest is **3.5 mm** below the DCO 2 mixer fader to the mixer Dynamics selector. The DCO 1 Range and Wave selectors are **22 mm** centre-to-centre, leaving **4 mm** between the assumed rotary boxes and **6 mm** between the Ø16 mm caps. A pair of Ø27.5 mm Lorlin CK bodies would overlap there by **5.5 mm**. [Bourns body and pin drawings](https://bourns.com/docs/product-datasheets/PTA.pdf#page=2) · [Alpha switch drawing](https://www.mouser.com/datasheet/2/13/R1712F-1522327.pdf#page=2) · [Lorlin CK1059 dimensions](https://cpc.farnell.com/lorlin/ck1059/switch-1-pole-12-pos/dp/SW02751)

Use the Bourns M2 mounting points or a supported PCB. The **56 mm and 41 mm** fixing pitches differ from the **45 mm and 30 mm** travel shown on the paper layout. Before cutting metal, fit one of each control with its cap through a test panel of the intended thickness. Check cap engagement on the CP lever, shaft shoulders, the underside depth, terminals, solder joints, PCB mounting and wire exit at the two tight spots. The earlier 2D check used the Newhaven board outline. Check the Waveshare module's window offset, mounting points and cable exit on the physical sample. [Bourns lever and mounting drawings](https://bourns.com/docs/product-datasheets/PTA.pdf) · [Waveshare module drawings](https://www.waveshare.com/wiki/2.42inch_OLED_Module)
