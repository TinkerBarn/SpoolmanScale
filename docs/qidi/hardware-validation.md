# QIDI Plus 4 and Snapmaker U1 bench checks

Status: all device checks are pending. Perform them on the target scale,
printer firmware and reader combination after selecting the desired test
firmware. Keep the existing firmware and catalog for recovery.

1. Place an original QIDI tag on the scale. Record the reported material ID,
   profile and color, then compare them with the QIDI Box and its installed
   catalog. Repeat for material IDs where the guide and the Plus 4 catalog
   differ, if you have those tags.
2. Place an unused Classic tag with a four byte UID on the scale. Select
   a test SUNLU PLA Yellow spool in Spoolman, confirm the proposed QIDI
   profile and write it. Read it again on the scale.
3. Use the second tag prompt or the Tags page to add a different blank tag.
   Verify the first tag still resolves the spool after the second is linked.
   Confirm that the two physical UIDs appear as distinct entries in
   `extra.card_uids`. Confirm that SUNLU remains the vendor in Spoolman.
4. Insert the spool in the QIDI Box. Confirm the detected profile and color
   with the Spoolman server unreachable. Repeat from the opposite side.
5. Present each tag to the U1's external reader. Confirm the same Spoolman
   spool ID resolves both times and that the U1 sees the real inventory
   material and remaining weight. Update weight in Spoolman and check
   the next U1 lookup. Return to the QIDI Box with the same tags.
6. Upload the printer's catalog in Tags. Check the displayed counts, at
   least one changed ID, persistence after reboot, and restore of the embedded
   catalog. Try a truncated upload and confirm the last good catalog remains.
7. Swap the target tag after confirming a write, and lift a target during
   writing. Check that the replacement is untouched and errors are reported.
   Disconnect Spoolman after physical verification to exercise the retry
   path. Use the existing UID link action on the verified tag without
   rewriting it.
8. Check that original Bambu, Creality, Snapmaker, and OpenSpool tags still
   read and that a populated tag does not offer a blank QIDI write.
9. Check both screens in German, English and French. Verify the dialog
   remains responsive and the page offers recoverable errors on reader,
   network and catalog failures.
