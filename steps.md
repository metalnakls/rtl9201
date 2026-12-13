# steps

edit the text below each heading. keep the headings and anything in braces.

## wizard

### find

I'm looking for your case

### unmount

I'm unmounting {disk}

### read

I'm checking your case

### change

I'm changing the LED. Stay plugged in

### verify

I'm checking every byte

### unplug

Verified! Unplug the case

### already_set

Already set. Unplug the case

### reconnect

NOW plug back in

### confirm_off

Did the LED stay off?

### confirm_on

Did the LED come on?

### answers

[y] yes    [n] no

### success

LED {state}. Full flash verified.

### unchanged

LED already {state}. No changes made.

### mismatch

LED behavior did not match. No further writes attempted.

### preview

Compatible RTL9201. The LED can be {state}. No changes made.

### enabled

enabled

### disabled

disabled

### resize

resize

## help

### help_1

Usage: sudo ./rtl9201 led off|on [--dry-run]

### help_2

Connect one RTL9201. Its disk will be unmounted without force.

### help_3

Checks firmware 1.34.29 and saves a recovery image before writing.

### help_4

The dry run also unmounts the disk but does not write flash.

## disk and USB

### disk_and_USB_1

USB error

### disk_and_USB_2

Unrecognized or unstable RTL9201.

### disk_and_USB_3

Cannot inspect attached volumes.

### disk_and_USB_4

Cannot identify a single disk or empty enclosure.

### disk_and_USB_5

Cannot check mounted volumes.

### disk_and_USB_6

Unknown mount source.

### disk_and_USB_7

The startup disk cannot be used.

### disk_and_USB_8

Cannot verify Time Machine status. No USB capture.

### disk_and_USB_9

Time Machine is running. Wait for the backup to finish and try again.

### disk_and_USB_10

The attached disk changed. Try again.

### disk_and_USB_11

The disk is busy. Finish transfers and close open files. Then try again.

### disk_and_USB_12

A volume is still mounted. Close open files and try again.

### disk_and_USB_13

Could not enumerate USB devices.

### disk_and_USB_14

USB devices changed during discovery. Try again.

### disk_and_USB_15

No RTL9201 (0bda:9201) found. Connect a supported case.

### disk_and_USB_16

Multiple RTL9201 cases found. Connect just one case.

### disk_and_USB_17

Cannot open the USB interface

### disk_and_USB_18

The bulk interface did not appear.

### disk_and_USB_19

USB read failed

### disk_and_USB_20

USB write failed

### disk_and_USB_21

USB returned too much data.

### disk_and_USB_22

Cannot clear input stall

### disk_and_USB_23

Cannot obtain exclusive access to the case

### disk_and_USB_24

USB identity changed during capture.

### disk_and_USB_25

Cannot read the USB configuration

### disk_and_USB_26

Cannot select the USB configuration

### disk_and_USB_27

Cannot select USB bulk-only transport

### disk_and_USB_28

Unexpected active USB interface.

### disk_and_USB_29

Cannot open USB bulk endpoints

### disk_and_USB_30

Run this command in an interactive terminal for the reconnect check.

### disk_and_USB_31

Run with sudo to access the USB enclosure.

### disk_and_USB_32

Cannot prevent idle sleep during USB access.

### disk_and_USB_33

Stopped. Check the disk mount before unplugging.

### disk_and_USB_34

Full flash verified.

### disk_and_USB_35

Recovery image saved in /var/root/Library/Application Support/rtl9201/

### disk_and_USB_36

LED setting verified. Visual confirmation unavailable.

### disk_and_USB_37

Flash state uncertain. Keep the disk out. Retain the recovery image.

## firmware

### firmware_1

Cancelled before programming.

### firmware_2

Bridge rejected command {1}/{2}.

### firmware_3

Unexpected storage interface. Nothing was written.

### firmware_4

The disk changed or is not ready. No flash write was attempted.

### firmware_5

The disk changed during USB capture. Try again.

### firmware_6

A disk responded. Remove it before using this tool.

### firmware_7

Could not verify an empty SATA bay (sense {1}/{2}/{3}).

### firmware_8

Unsupported firmware {1}.{2}.{3}. Expected the tested 1.34.29 build.

### firmware_9

Bridge is not running its main firmware.

### firmware_10

Unsupported flash chip.

### firmware_11

Invalid flash range.

### firmware_12

Unrecognized firmware header.

### firmware_13

Firmware code hash does not match.

### firmware_14

Duplicate or truncated setting {1}.

### firmware_15

Unverified board setting {1}.

### firmware_16

Invalid setting length.

### firmware_17

USB identity mismatch inside the settings.

### firmware_18

Invalid USB string descriptor.

### firmware_19

Unverified LED output mask.

### firmware_20

Unsupported LED wiring profile.

### firmware_21

Incomplete RTL9201 settings. No changes made.

### firmware_22

Flash reads disagree. No changes made.

### firmware_23

Settings changed during backup.

### firmware_24

Header changed before programming.

### firmware_25

Full flash verification failed.

### firmware_26

Could not allocate memory for verification.

## recovery

### recovery_1

Invalid recovery digest.

### recovery_2

Could not persist the recovery file. Flash untouched.

### recovery_3

Cannot create recovery file ({1}).

### recovery_4

Cannot reopen the recovery file.

### recovery_5

Recovery file is unsafe or incomplete. Flash untouched.

### recovery_6

Expected a root-owned recovery folder.

### recovery_7

Cannot open the local administrator home.

### recovery_8

Cannot secure the recovery directory.

### recovery_9

Recovery image verified at {1}/Library/Application Support/rtl9201/{2}

## transport

### transport_1

Unsupported USB configuration.

### transport_2

Truncated USB descriptor.

### transport_3

Unexpected USB interface.

### transport_4

Ambiguous USB bulk interface.

### transport_5

Invalid bulk endpoint.

### transport_6

Duplicate bulk endpoint.

### transport_7

Missing USB bulk-only endpoints.

### transport_8

Invalid command length.

### transport_9

USB command wrapper was not sent in full.

### transport_10

USB output stalled.

### transport_11

Invalid USB command status.

### transport_12

Incomplete USB data transfer ({1} of {2} bytes).
