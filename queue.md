# Queue

## Work

1. **Native macOS LED command** — In progress · Codex · 2026-12-13
   - Approved scope is a portable project-local `rtl9201` binary for Apple silicon and Intel. Use direct USB with an empty enclosure and no network dependency.
   - Folder move verified. Implemented the bulk transfer checks, configuration parser, private recovery and one-byte transaction. No TRIM changes.
   - The offline simulator passed sanitizer tests and reproduced the hardware-verified image pair. A live populated case was refused before USB capture.
   - Both architectures and local signatures passed verification. The empty case completed a read-only Mac run and reported the LED already off.
   - Next step is the approved live Mac write test with the empty case. No publication or installation.

## Ideas

None.
