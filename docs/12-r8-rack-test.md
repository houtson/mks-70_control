# R8 application upload and first rack test

**Experimental, for this MKS-70 with Vecoven Flash 3.24 only.** Preserve the installed loader. Use the same working bank as the previous captures. Do not use this procedure on a JX-10 or PWM system. The [first hardware captures](08-mks-70-display-output-research.md#18-r8-physical-display-captures--19-december-2026) passed stage 1 with SYSEX enabled. Both [stage 2 captures](08-mks-70-display-output-research.md#19-r8-note-priority-capture) passed all five overlap checks. Paul reported no hanging notes or noticeable delays and selected r8 as a [potential candidate for future ports](13-r8-firmware-handover.md). Verify EDIT DISPLAY after updating. The owner found it OFF on the first run. The [emulator report](11-r8-display-preemption.md) includes the saturated-traffic limitations.

## Application only

1. Secure verified backups of the banks, Patches and Tones. Save any edits you need before starting. Keep the [original application](../original_firmware/mks70_midi_324.syx) available locally for recovery. Use stable power, prevent Mac sleep and turn monitoring down. Close the browser controller, DAW and all other MIDI senders. Disable MIDI Thru and clock. Connect UM-ONE MIDI OUT to rack MIDI IN and rack MIDI OUT to UM-ONE MIDI IN.
2. In SysEx Librarian choose **UM-ONE**. Add the [r8 application](../firmware_patch/mks70_324_display_echo_r8_EXPERIMENTAL_UNVALIDATED.syx) as a new item. Select just this item. It has 39,736 bytes and 834 messages. Leave the transmit speed at the known working setting. Set **Pause between played messages** to **100 ms**. Never select a boot file or a whole playlist.
3. Hold **B** while powering on. After the self-test wait for **BOOTLOADER READY**. **B** in the loader displays the application and loader versions. The previous rack record says MKS 1.04. The repository's 1.02 file is an offline reference only. No loader change is required.
4. From the ready screen press **Play** once in SysEx Librarian. Allow roughly 100 seconds or longer. Wait for both the Mac transfer and rack activity to finish. Do not interrupt power, MIDI or the application. Only after completion press **A** to start the application. **3.24 is expected** for stock, r4D and r8. The version cannot identify the patch. Verify normal panel operation, the bank, A1 and A2. Quit SysEx Librarian.
5. On failure stop testing. If the loader rejects the image and stays ready, correct the transfer setup and send the original application alone using the same method. If the application starts but behaves abnormally, return to the loader with B at power-up once all writing has stopped. If the loader is unavailable or reports an unfamiliar fault, record the display and seek support before proceeding.

The [Vecoven Flash module manual, page 2](https://www.vecoven.com/superjx/downloads/files/SuperJX-flash.pdf#page=2) documents the loader buttons and transfer delay. The modified application is a local experiment.

Optional local identity check from the repository root, with no MIDI access.

```sh
shasum -a 256 firmware_patch/mks70_324_display_echo_r8_EXPERIMENTAL_UNVALIDATED.syx original_firmware/mks70_midi_324.syx
```

| File | SHA-256 |
| --- | --- |
| r8 | `d90e372c9637c7db76c5edc3ec7ed2272d8ca1708f1e9f8766947f1b708fd925` |
| Stock recovery | `e40af35250dfe54fcbde2a0a1ac7008bec36a77b8e499c8b41da34ca76ab31ff` |

## Stage 1 — display and native replies, about 92 seconds

Use the [recorded menu profile](08-mks-70-display-output-research.md) with CONTROL, A and B on channel 3, PATCH PROG CHANGE, SYSTEM EXCLUSIVE, APR and IPR ON, EDIT DISPLAY set to SYSEX and GU280 OFF. Use A1 ELECTRIC PIANO 1 and A2 BACK/FORTH CHASE from the same bank. Start in PLAY on A1, no held notes. Keep sustain and arpeggiator off. Leave all other senders closed. Film the VFD if convenient.

```sh
cd /Users/paulfeely/GitHub/mks-70_control
./start-native-midi-test.command --r8
```

Check both UM-ONE endpoints and type **RUN**. This recalls Patches and discards unsaved edits. There are no notes, store, bank load or firmware commands. Do not operate the panel during capture.

Watch three rounds of A2 → Tone A 41 → Tone B 49 → Tone A cutoff → A1. Expect cutoff readings 10, 12 and 14 in successive rounds. Check the brief edit screens, dots, flashing and returns. With the reference bank expect **54/54 native messages**, **24/24 displays excluding the prime**, zero diagnostics and zero partial messages. The 24 include nine returns. A different screen sequence warrants review against the VFD. COMPLETE alone only means the commands finished. Stop on REVIEW, missing indications, abnormal sound or panel behaviour.

## Stage 2 — notes, about 40 seconds

Only after a clean first stage, at low volume, check one ordinary note and its release manually and disconnect the other sender. Confirm no held notes or pedals. Record audio if possible.

```sh
./start-native-midi-test.command --priority
```

Check endpoints again and type **NOTES**. The routine recalls A1, primes the modified-Tone indicator and takes two quiet cutoff references. It uses the first eight bytes of an incoming display to trigger a start, a release of a previously started note, a four-note chord, eight paced repeats and a very brief note followed by A2 recall. The last note is only about 5 ms long and may be hard to hear. It finishes on A1. No bank, sound store or firmware command is sent.

**Press Control-C immediately** on an unexpected sound, held note or panel anomaly. The helper attempts to release its own held keys. Mute monitoring if necessary, verify silence and recall A1 manually after an interrupted test. Do not continue to stress testing on any unexplained failure.

Expect **18/18 native messages**, **17/17 displays excluding the prime**, **5/5 host overlaps**, clean notes and releases and a normal A1 screen. The first cutoff frame of each trial must match the corresponding quiet reference byte for byte, including attributes. The receiver can legitimately see a long gap inside one message. The capture helper stops if the header arrives already closed, is missing, or the frame fails its checks. These host observation limits do not change firmware deferral. A buffered interface can make the timing test inconclusive. A Mac send between observed F0 and F7 cannot establish precise DIN timing, board latency or audible note integrity. Synchronous DIN and audio measurement is required for that.

## Evidence

Retain both timestamped raw logs and their summaries in `mame/local/` with VFD/audio observations, actual bank, loader version and any stop message. The first prefix is `native-feedback-` and the second is `native-priority-`. For offline scoring, append `--analyse PATH` to the corresponding command. The bare launcher retains the original unscored no-note sequence. The checks use the preserved r4D capture for exact native comparisons.

After both stages pass, reopen the web controller and select UM-ONE for MIDI input. Compare Tone selection, cutoff, flashing and return screens side by side. Check SEND off/on resynchronisation with the panel idle. Defer extended playing, sustained traffic and external timing comparisons to the [full validation plan](11-r8-display-preemption.md#hardware-decision). Avoid destructive bank loads.
