# Snapmaker U1 with SpoolmanScale

Use the scale or its web interface to assign a Spoolman spool to one of the U1's four toolheads. Each head shows the printer's active filament, including its material, subtype, manufacturer and color when available. Linked spools show the remaining net filament weight from Spoolman in whole grams. An unlinked toolhead can still show its filament settings.

## Requirements

- A Snapmaker U1 running [paxx12 Extended Firmware](https://github.com/paxx12-snapmaker-u1/SnapmakerU1-Extended-Firmware) with Spoolman/SpoolLink configured and **Filament Detection** set to **External**.
- A SpoolmanScale build that includes this integration and uses **local Spoolman**. The U1 integration is unavailable with FilaMan, BamBuddy (including BamBuddy backed by Spoolman), or an online inventory profile.
- Network access from the scale to the U1's Moonraker service. Both devices must be able to reach the same Spoolman server. Set the **same Spoolman URL** in both configurations, including the scheme, host, port and any path. The scale compares these URLs before it sends an assignment and ignores trailing slashes. Use the same host spelling even if an IP address and a DNS name resolve to the same server.

## Set it up

1. On the U1, open **Firmware Config** and enable **Spoolman Integration**. Enter the same Spoolman URL configured on the scale. Set **Filament Detection** to **External** and apply the printer settings. See the [paxx12 Spoolman setup guide](https://github.com/paxx12-snapmaker-u1/SnapmakerU1-Extended-Firmware/blob/develop/docs/spoolman.md#enabling).
2. Open the **SpoolmanScale web interface** and select **Snapmaker U1 → Settings**.
3. Turn on **Enable U1 support**. Enter the **printer's** IP address or hostname, without a scheme, port or path. Enter the Moonraker port separately (default **7125**). A `.local` hostname works if the scale can resolve it over mDNS. Use the printer's IP address if name resolution fails.
4. Save the settings and check that the four toolheads and printer status appear. Compare a toolhead with the paxx12 Filament Manager if you want to confirm that its active spool and color agree.

## What the switch controls

| Setting saved in the web interface | Effect on the scale and web interface |
| --- | --- |
| **Enabled**, with a host configured | The integration is active in local Spoolman mode. The **Snapmaker U1** page reads the printer status and offers assignment. On the touchscreen, the printer view shows the U1 in place of the other Spoolman printer source, and eligible spools get an **An U1 / To U1** action. Assignment requires a reachable printer with a readable status that is not `printing`. Standby and paused states are allowed. |
| **Disabled** (default) | The scale stops requesting U1 status and accepting new U1 assignments. The U1 actions disappear from the touchscreen, and the normal printer view follows the configured backend again. The **Snapmaker U1** web tab remains available in local Spoolman mode so you can change the settings or enable it later. |

The switch controls SpoolmanScale only. Turning it off leaves printer settings, existing toolhead assignments and Spoolman inventory intact. The saved host and port are retained if you leave them in the form when disabling support.

## Assign a spool

- **Web:** Select a toolhead, find a spool by name, manufacturer or material, and select **Assign**. The remaining grams in the picker come from Spoolman.
- **Touchscreen:** When the scale identifies a spool on the pad, select **To U1**. You can also select a spool **by ID** and send it without placing it on the pad. Tap **Assign** on the desired toolhead. The preview shows the selected spool's color and available details.

Before sending, the scale reads the current printer status and checks the target filament sensor. A head with no filament can be assigned immediately. If it already has the same spool, the settings are sent again. If it has different or unidentified filament loaded, the scale asks before replacing the assignment and checks the printer again after confirmation.

Under the hood, the scale uses Moonraker to send paxx12's documented [`SET_SPOOL_ID` command](https://github.com/paxx12-snapmaker-u1/SnapmakerU1-Extended-Firmware/blob/develop/docs/spoolman.md#set_spool_id). SpoolLink applies the spool's metadata and can associate a tag already detected at the printer with the selected spool. The scale confirms success by reading back the active spool ID and material. A status message saying the assignment could not be confirmed means you should check the Filament Manager before retrying.

## Troubleshooting

| Symptom | Check |
| --- | --- |
| The **Snapmaker U1** web tab is missing | Select local Spoolman and make sure the web interface permits configuration pages. |
| The printer is offline or the status is unknown | Check the U1 IP or hostname and the Moonraker port. Try the IP if a `.local` hostname fails. |
| Assignment is blocked | Check that the printer is not printing and that its status can be read. Standby and paused states are allowed. If the scale reports different Spoolman servers, check the exact URL on both devices. |
| A toolhead shows no remaining weight | Check that the Filament Manager shows an active Spoolman spool for that toolhead and that Spoolman provides its remaining weight. A known empty spool shows **0 g**. |

The U1 interface design and workflow took inspiration from [Filament HUB Station](https://github.com/wlodeka/Filament_HUB_Station).
