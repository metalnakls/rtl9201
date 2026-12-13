# Queue

## Work

1. **Native macOS LED command** — Done · Codex · 2026-12-13
   - The project moved with history intact. The Universal CLI uses direct USB and stays in the project. No installation.
   - Verified an empty enclosure on the Mac. The original LED setting was restored and the LED came on. The CLI then disabled it and verified all 512 KiB. The LED stayed off across a power cycle. TRIM is unchanged.
   - Added `led on` to restore the tested LED value. Both directions passed simulation against the verified image pair. The README follows the lowercase style with one line per file.
2. **Installed disks** — Done · Codex · 2026-12-13
   - Accept any single SATA disk in a supported case. The command authorizes a normal unmount. Refuse active backups, ambiguous disks and busy volumes. Never force. The Mac unmounted the installed BarraCuda and completed the already-off path. The disk remounted with UNMAP enabled and zero reported I/O errors. Live programming used an empty case.
3. **Terminal flow** — Done · Codex · 2026-12-13
   - The live reconnect check and both terminal layouts passed. The test now accepts wrapped messages. The pup’s name is hidden. Redrew the round glasses and bandana alongside the animated enclosure. Verified wide, compact and narrow layouts plus both answers.
4. **Messages** — Done · Codex · 2026-12-13
   - All prompts and diagnostics now live in src/messages.h. Removed the editing sheet and generator after comparing all 107 strings.
5. **Wizard layout and clicks** — Done · Codex · 2026-12-13
   - Centered the narrower pup with the case on the left. Verified 400 ms LED transitions across messages and two visual choices with simulated mouse and keyboard input. Offline tests and Universal build passed. Live mouse input unverified.
   - Looped the cable across the screen to the right edge with a loose plug during reconnect. Verified both illustrated layouts on resize and rebuilt the Universal CLI.

6. **Publication** — Done · Codex · 2026-12-13
   - Published cleaned main and v1.0 at 4848b9c with only the Universal binary attached. Verified the tag, download digest, help and successful temporary cleanup. No hardware run.

7. **Portable launcher** — Local · Codex · 2026-12-13
   - Tested the piped shell launcher with the v1.0 download and a help-only substitute for sudo. TTY access and cleanup passed. Public asset pending approval.

## Ideas

None.
