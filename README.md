# rtl9201

Turn off the activity LED on a supported Realtek RTL9201 USB to SATA enclosure using a Mac.

## How it works

- `src/main.m` selects a single empty enclosure through IOKit and owns USB capture and release. It never ejects storage.
- `src/transport.c` finds the bulk-only endpoints and checks command status and transfer sizes.
- `src/firmware.c` checks the controller and reads its entire flash twice. The LED setting is the only byte it can change.
- `src/recovery.c` saves the original locally and verifies it before programming. The command verifies all 512 KiB after programming.

Run `make test` to check the protocol and firmware transaction without USB hardware. Run `make` to produce the Universal binary.
