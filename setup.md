# MKS-70 controller setup

## Import the internal bank

The Pico learns the names of all 64 Patches and 50 user Tones in the current bank. The rack’s sounds stay unchanged. Allow about one minute.

### Before you start

- Connect **MKS-70 MIDI OUT → controller MIDI IN**. On the rack, set **11 CONTROL CHANNEL** to **3** and **13 SYSTEM EXCLUSIVE** to **ON**. Leave memory protection on.
- If you’ve switched banks, use **NAME CACHE → CLEAR** first. This clears all learned names on the Pico, including cartridge names.

### On the MKS-70

1. Press **MIDI → 4 → 1**. Note the current **41 COMPATIBILITY** setting, usually **OFF**. Turn the dial to **1** for reliable transfer. Press **MIDI** to exit.
2. Press **WRITE** once. **Do not confirm WRITE VOICE.** Turn the dial to **MIDI BULK DUMP INTERNAL ?**
3. Press **ENTER**. Check that the display reads **MIDI BULK DUMP INTERN CONFIRM ?** before pressing **ENTER** again.
4. Leave both units idle until the Patch display returns (about 50 seconds). Wait another three seconds for the Pico to save the names.
5. Press **MIDI → 4 → 1**, restore the original setting and press **MIDI** to exit.

### Check the controller

Press the encoder and select **NAME CACHE**. Look for **P 64/64  T 50/50** and **SAVED LOCALLY**. If either count is low, repeat the import without clearing the cache.

The counts include previously learned names. For a full sound backup, follow the [bank capture and verification steps](docs/18-patch-tone-names.md#checking-one-internal-dump).
