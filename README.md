# killing the LED on rtl9201

on a Mac with one supported case connected over USB

```sh
sudo ./rtl9201 led off
```

to bring it back

```sh
sudo ./rtl9201 led on
```

the disk can stay inside. finish transfers first. the command unmounts the disk automatically and stops if Time Machine is running or the disk is busy.

wait for очкаscii to tell you to unplug. plug back in when he asks. click an answer in terminals with mouse reporting or press `y` or `n` to confirm what the LED did.

## patch map

| Setting | Off | On |
| --- | --- | --- |
| `LED` (tag `09`) | `00` | `03` |

tested on a Realtek RTL9201 with USB ID `0bda:9201` and firmware `1.34.29`. the LED byte was at `0x4846` on this board. the command checks the firmware hashes and flash chip and requires the tested `08` LED profile. TRIM stays unchanged.

## how it works

- `src/main.m` selects the case and owns USB capture.
- `src/transport.c` checks the bulk transfers.
- `src/firmware.c` checks the firmware and LED layout.
- `src/recovery.c` saves the original before programming.
- `src/wizard.c` draws очкаscii and the case.

the tool reads the entire 512 KiB twice before writing and verifies every byte afterward.

the original image goes in `/var/root/Library/Application Support/rtl9201/`. its filename includes both SHA-256 hashes. keep it private. interrupting a flash can disable the case.

## build

edit [steps.md](steps.md) to change the wizard prompts. other messages live in `src/messages.h`. keep the headings and placeholders including `[y]` and `[n]`. rebuild with `make` to embed the changes.

run `make test` for offline tests. `make verify` builds and checks the Universal binary for Apple silicon and Intel Macs running macOS 12 or later. run the commands above from `build/`.

the local build is ad hoc signed. for a compatibility check append `--dry-run`. it still unmounts the disk but skips the flash write and reconnect wizard.
