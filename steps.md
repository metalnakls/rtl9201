# steps

edit the text below each heading. keep the headings and anything in braces.

## wizard

### find

im   looking for  *woof*  drive

### unmount

woof .. unmounting {disk}

### read

....

### change

woof smart

### verify

i never byte

### unplug

unplug it

### already_set

we set it already
un plug the drive

### reconnect

NOW plug back in

### confirm_off

LED off now ?

### confirm_on

LED works now ?

### answers

[y] woof    [n] no

### success

LED {state} and full flash verified

### unchanged

LED already {state} and i didnt touch it

### mismatch

LED is going crazy so im scared

### preview

i know RTL9201 n LED can be {state}

### enabled

enabled

### disabled

disabled

### resize

resize

## help

### help_1

sudo ./rtl9201 led off|on [--dry-run]

### help_2

connect an RTL9201 case and the disk will be unmounted without force

### help_3

checks firmware 1.34.29 and saves a recovery image before writing

### help_4

dry run also just unmounts the disk and does not write flash

## disk and USB

### disk_and_USB_1

woof .. USB error  ) :

### disk_and_USB_2

scary unstable RTL9201

### disk_and_USB_3

i cant inspect attached volume

### disk_and_USB_4

i cant identify it

### disk_and_USB_5

i cant check volumes

### disk_and_USB_6

i dont know if its mounted

### disk_and_USB_7

its a startup disk ? dumbass

### disk_and_USB_8

Time Machine is scary so I didnt touch it .. yet

### disk_and_USB_9

Time Machine is working .  try again after its done ?

### disk_and_USB_10

that disk changed . run me again

### disk_and_USB_11

disk says busy . finish your copying and close open files

### disk_and_USB_12

no its still mounted .  close files and try again

### disk_and_USB_13

cant  not enumerate uh .. USB devices

### disk_and_USB_14

USB changed during discovery

### disk_and_USB_15

its noooot an RTL9201 case

### disk_and_USB_16

too many  cases at   once ..

### disk_and_USB_17

cant open the USB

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
