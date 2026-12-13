# killing the LED on rtl9201

on a Mac with one supported empty case connected over USB

```sh
sudo ./rtl9201 led off
```

to bring it back

```sh
sudo ./rtl9201 led on
```

## patch map

| Setting | Off | On |
| --- | --- | --- |
| `LED` (tag `09`) | `00` | `03` |

tested on a Realtek RTL9201 with USB ID `0bda:9201` and firmware `1.34.29`. the LED byte was at `0x4846` on this board. the tool locates it in the settings on each case. TRIM is unchanged.

## how it works

- `src/main.m` selects the case and owns USB capture.
- `src/transport.c` checks the bulk transfers.
- `src/firmware.c` checks the firmware and LED layout.
- `src/recovery.c` saves the original before programming.

the tool reads the entire 512 KiB twice before writing and verifies every byte afterward.

run `make test` for offline tests. `make verify` builds and checks the Universal binary in `build/`.
