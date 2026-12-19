# QIDI tag source comparison

## QIDI guide

The [Chinese QIDI RFID guide](https://wiki.qidi3d.com/zh/QIDIBOX/RFID) identifies
the FM11RF08S chip and places the filament payload in sector 1, data block 0,
which is absolute block 4. It describes a material code, a color code, and
a manufacturer code with default value 1. Its prose labels these positions as
bits. Both implementation references access them as the first three bytes.

## SpoolmanScale recovery archive

The recovery bundle contains `refs/archive/wip/qidi-tag-write` at
`01c2c44bdea82331b3e6f89eb6612b8867d291ff`. Its reference implementation
writes one 16 byte block to block 4 on a four byte UID tag. The first three
bytes are the material, color, and vendor IDs. The other 13 bytes are zero.

The archive stores two flash generations per model. The current firmware
has since reserved the old starting address for climate data, so the QIDI
region starts after the climate checkpoint. Failed imports retain the
previous generation. Reset commits a marker for the embedded Plus 4 catalog.

## BoxRFID

The current Electron path sends the material, color and vendor IDs from
`index.html` through the preload bridge to the `rfid-write` handler in
`main.js`. The latter calls `nfc-service.js`. The service tries the public
NFC Forum data key and the transport key and accesses block 4 only. Its record
order and zero padding agree with the archived firmware. It gives the third
field the name manufacturer and defaults it to 1. The desktop catalog import
loads material and vendor names, while its palette is defined separately.

The Python application in `Phyton/source` is separate from the Electron
path. It writes the same tuples and checks the reader's status. Its read
preview uses only material and color. The two desktop writers report their
write outcome without comparing a second read. SpoolmanScale uses its
existing MIFARE writer, which compares the whole written block after
reauthenticating.

## Catalog differences

The supplied Plus 4 `officiall_filas_list.cfg` has 50 numbered profile sections,
24 colors, and two vendors. Blank profile sections reserve their IDs and are
excluded from selection. The vendor and color tables are independent of the
material profiles in the file. The firmware validates every ID against the
same active catalog; the source supplies no restrictions on combinations
of otherwise valid IDs.

The official guide lists PA-CF at ID 25 and PA12-CF at ID 27. The supplied
Plus 4 file has PA12-CF at ID 25 and leaves ID 27 blank. Use the actual target
printer's catalog to resolve such differences. IDs 42 and 43 are also listed
in the guide but blank in the supplied Plus 4 file.

## Hardware checks pending

Test an original tag and two newly initialized blank four byte UID tags on
the actual scale and QIDI Box. Confirm the printer accepts block 4 on tags
that retain their factory access settings. Check the known filename's
catalog version against the printer firmware, especially where its
material IDs differ from the guide. Check each physical UID independently
through the printer's SpoolLink reader and verify it resolves the original
inventory spool. No firmware or tag has been written to a real device
during software development.
