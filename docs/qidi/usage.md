# QIDI tags in the private firmware

The firmware includes the supplied Plus 4 catalog. Open **Tags** in the
browser to see the catalog, import the `officiall_filas_list.cfg` from your
printer, or restore the embedded file. A rejected import leaves the existing
catalog in use. The dialog or page requires confirmation of the selected
material and color. Review an approximate suggestion before writing.

Use a blank compatible MIFARE Classic tag with a four byte UID. On the
scale, open the tag details and tap **Write QIDI**. If the tag has no
matching spool yet, the scale asks for a spool ID and shows the spool
before you proceed. In the browser, choose the spool on **Tags**, open
**Write QIDI**, and leave **Link** checked if the tag should also identify
the spool in the inventory. Create or copy the actual spool with the
scale's existing flows before choosing it.

The QIDI profile carries QIDI as the profile vendor. The inventory spool
keeps its real vendor, material and color. The writer verifies the target
UID and checks the written block before attempting the inventory link.

For the U1, configure Spoolman/SpoolLink and the external reader as described
in [the private U1 instructions](../../README-U1.md). Select the **card_uids**
tag field on the scale and enable appending so SpoolLink sees both physical
tag UIDs on the same spool. To add the other tag later, put the first
written and linked tag on the scale and choose **Second tag** in the tag
details or on the browser's **Tags** page. Place a distinct blank tag when
prompted. The scale uses the first tag's profile and links the second UID
to the same spool after it verifies the write.

If physical verification succeeded but the inventory link failed, use the
existing tag link action on the written tag. If a link is held by another
spool, resolve the ownership through the inventory before retrying. QIDI
does not link when the active backend only supports replacing one UID.

See the [source comparison](source-comparison.md) and
[hardware checklist](hardware-validation.md) for the limits of compatibility
testing.
