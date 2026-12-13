# Queue

## Work

1. **Native macOS LED command** — Done · Codex · 2026-12-13
   - The project moved with history intact. The Universal CLI uses direct USB and stays in the project. No installation or publication.
   - Verified an empty enclosure on the Mac. The original LED setting was restored and the LED came on. The CLI then disabled it and verified all 512 KiB. The LED stayed off across a power cycle. TRIM is unchanged.
   - Added `led on` to restore the tested LED value. Both directions passed simulation against the verified image pair. The README follows the lowercase style with one line per file.
2. **Installed disks** — Done · Codex · 2026-12-13
   - Accept any single SATA disk in a supported case. The command authorizes a normal unmount. Refuse active backups, ambiguous disks and busy volumes. Never force. The Mac unmounted the installed BarraCuda and completed the already-off path. The HDD remounted with UNMAP enabled and zero reported I/O errors. Live programming used an empty case.
3. **Terminal flow** — In progress · Codex · 2026-12-13
   - Center очкаscii and the current action. Wait for a physical disconnect then ask for reconnection and visual confirmation. No fixed unplug delay. The live reconnect check passed. Shortened the unplug text after a narrow terminal wrapped it. Recheck both layouts and keys.

## Ideas

None.
