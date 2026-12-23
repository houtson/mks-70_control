# Encoder menus on the 128 × 64 OLED

**Option B selected and implemented · 23 December 2026** · [Current style guide](16-controller-design-style.md#encoder-menus)  
[Turn the encoder in the offline comparison](../output/images/oled-128x64/menu-review/index.html) · [Print the A4 sheet at 100%](../output/pdf/MKS-70-OLED-menu-study.pdf) · [Earlier WRITE screens](../output/images/oled-128x64/encoder-edit/tone-write.png)

**Option B uses four rows.** A tall fixed heading tells the player where they are. Smaller labels form a list below a fine rule. A solid band follows the encoder. On a decision screen, two outlined button positions replace the list and only the focused button fills. The player can see what a press will do before reading every word.

The [current renderer](../firmware/pico2/navigation.cpp) puts a small heading above large rows in Menu and Extra Params. On WRITE INTERNAL the heading, choices and reminder all use the same tall lettering. On the WRITE review screen the two actions share one line. The current highlight shows the chosen word, but the second action has no visible boundary. Consistent placement can do more of this work.

## Compare three ways to show focus

![Same part, slot and decision in three styles](../output/images/oled-128x64/menu-review/options.png)

| Design | Strength | Cost |
| --- | --- | --- |
| A · Three rows and a pointer | Generous line spacing. A small triangle moves while the text stays in place. | The small pointer is easy to miss from a playing position, particularly on CANCEL. |
| **B · Four rows and a solid band** | One more neighbouring sound is visible. The type stays still as focus moves. An inverted label already has meaning on the controller. | Less space between rows. Check the seven-pixel letters at arm’s length. |
| C · Three rows with a taller selection | The focused name is prominent. Worth trying if B is difficult to read at playing distance. | Changing the row height moves nearby text. The selected label competes with the heading. |

All three use the same display area and [Pico lettering](../firmware/pico2/font.hpp). Internal sound names are illustrative. Preset names come from the [factory table](../firmware/pico2/factory_names.hpp). The preview sends no MIDI, pauses timeouts and lets a press step through automatic results. It returns to Menu in place of the main display and leaves the parameter editors outside the study.

## Recommended rules for existing and future menus

| Element | Treatment at 128 × 64 |
| --- | --- |
| Heading | Keep the page title at the top as the list moves. Use 5 × 14 letters on an 8-pixel pitch, starting at (2, 0). Draw a one-pixel rule at y = 16. Allow up to 16 characters with no other header fields. |
| Context | Keep the existing 39 × 11 target badge at (0, 0) on Menu and Extra Params, with the title starting at x = 45. Use small right-aligned text for an index or current rack slot. When the user chooses a specific part, name that part in the title. BOTH must never imply a two-Tone write. |
| List | Use 5 × 7 letters on a 6-pixel pitch from x = 4. Four rows start at y = 18, 29, 41 and 52. Invert the focused row with a one-pixel gap between bands. Keep the slot and name columns fixed. |
| Short list | Give two or three choices more breathing room. Use a separate ruled footer for a fixed instruction such as CHECK BANK FIRST. Omit the scroll indicator when all choices fit. |
| Setting | A tick at the right marks the current value. Moving the band only previews another choice. Keep SAVE PENDING, SAVED LOCALLY and SAVE FAILED as status text on Setup. |
| Decision | Put the facts above two buttons at y = 51–63 with a four-pixel gap. Keep CANCEL on the left. Size the right button for its complete verb. Fill the focused button and outline the other. |
| Progress and result | Show a plain status in the body. Reserve button shapes for actions the player can take. Keep the part and destination visible throughout verification. |

![Menu and Extra Params, selected setting, Patch and Tone lists, name cache, recall and write confirmation](../output/images/oled-128x64/menu-review/menus.png)

**Where this applies.** Use these rules for navigation, settings, confirmations and results. Keep the [accepted main Patch, pickup, graph and parameter layouts](16-controller-design-style.md) intact. A new menu should reuse the same title, list, status and button positions. If a new label exceeds the available width, shorten the wording before reducing type or hiding part of an action.

## Position in a long list

![First, middle and last positions in the 50-slot destination list](../output/images/oled-128x64/menu-review/position.png)

Use an outline the full height of the list, below the heading and clear of any footer. Give it seven pixels at x = 121–127. End the selection band at x = 118, leaving two dark columns. A three-pixel-wide solid rectangle moves inside the outline with a one-pixel dark inset.

One click moves one item. The highlight starts at the top, normally stays in the second row as the window moves and reaches the bottom on the final item. Clamp at both ends. The rectangle represents the **visible window**, so it stays still while the cursor moves within the first or last window. The index or slot number gives the exact selection.

For implementation, let `N` be the number of entries, `V` the visible rows, `i` the zero-based selection and `H` the height of the list. Draw the indicator only for `N > V`.

- First visible entry = `clamp(i − 1, 0, N − V)`.
- Usable track = `H − 4`. Thumb height = `max(5, round(track × V / N))` pixels.
- Offset from the top inside the inset = `round((track − thumb) × first / (N − V))`.

This gives a 21-pixel thumb for four of eight Menu entries and five pixels for four of 50 destinations. On long lists several clicks can share a pixel. Keeping the number visible avoids implying a precision the indicator cannot provide.

## Names and actions that must stay clear

- **Patch** gets three rows under a separate full-name line. All 18 characters fit in 107 pixels. The row keeps the complete four-character address and a 12-character preview. Long previews show the first eight and last two characters separated by two dots. Try I-A1 and I-A2 in the study. The distinguishing final digit survives in both places. A press still loads immediately and returns to the main display.
- **Tone** keeps all three digits and all ten name characters in one row. The recall screen starts on CANCEL and warns which part will lose edits. WRITE lists only internal 001–050. Keep UNKNOWN visible for an unlearned overwrite destination.
- **WRITE** puts the reload consequence in the heading. WRITE + RELOAD A uses 125 pixels. The FROM and TO lines align slot digits and names, and I-025 identifies internal memory. A ten-character name still fits each line. The shared-use warning stays visible when focus moves to OVERWRITE. Both actions remain visible. BACK or the existing ten-second review timeout cancels before sending.
- **Recovery** needs its own rule. When the write is unverified, outline both choices with neither selected. Turning left arms DISCARD and turning right arms RESTORE. BACK disarms the choice and retains the RAM copy. A confirmed mismatch triggers the existing automatic replay path. EDITS SENT describes a transmission and leaves the unsaved reminder active. Only a matching readback earns VERIFIED. [WRITE behaviour and limitations](19-controller-write.md)

![Confirmation, progress and recovery examples grouped by purpose](../output/images/oled-128x64/menu-review/write.png)

## Validation and OLED trial

The offline study passed boundary and one-bit rendering checks across 5,484 sample frames, including both parts, every list position, every write slot, confirmation states and both ends of the scroll track. The browser check exercised the controls and all screen examples. The one-page print sheet embeds 21 native 128 × 64 images without interpolation. Print at 100% and measure the 50 mm line. The target active area is [55.01 × 27.49 mm](03-mks-70-controller-spec.md).

The navigation firmware matched Option B pixel for pixel in 1,075 host-rendered frames across 20 screen types. [Menu frames](../output/images/oled-128x64/menu-review/firmware.png) and [WRITE frames](../output/images/oled-128x64/menu-review/firmware-write.png) use illustrative data.

The release and SWD navigation builds passed, along with seven C++ host suites and 14 Python tests. The Pico 2 passed SWD programming and verification. All eight cache sectors were byte-identical before and after flashing. The running directory matched the latest valid saved copy with 64 internal Patch names, 50 user Tone names and Name First selected. The startup buffer showed NO PATCH DATA and WAIT FOR RECALL. No rack recall or write was requested during the flash.

On the OLED, try B from the playing position. Check the seven-pixel labels, the smallest thumb, and the distinction between the saved tick and the cursor. In WRITE, identify the source, destination and focused button at a glance, then use BACK without sending. Physical readability is still to be assessed.
