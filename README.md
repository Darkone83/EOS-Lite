<p align="center">
  <img src="images/EOS-Lite.png" width="260" alt="EOS Lite">
</p>

# EOS Lite

**A compact original Xbox modchip by Darkone83**  
Firmware **r0.14.3** · Manager **1.4** · Loader **0.4.0** · Recovery **0.1.0** · Updater **0.1.0**

EOS Lite boots an original Xbox from a BIOS stored on a Waveshare ESP32-C6-Zero. Use the Xbox Loader to switch between images, program banks and set their LED colors. You can also boot a selected BIOS directly. Use [Updater](Updater/README.md) from a dashboard to replace Loader or save a bank backup to the Xbox hard drive. The desktop Manager handles USB programming and full flash backups.

**New in r0.14.3.** The [Recovery pads on the back of the carrier](PCB/README.md#recovery-bridge) let you start an installed Recovery image at power-on, even if a BIOS is selected. Leave the pads open for normal use. Darkone83 confirmed that r0.14.3 works as expected on original Xbox hardware.

**If Bank 0 fails to start**, a separately installed Recovery application can boot in its place. Open its web page from another device on your network and upload a packed Loader to repair the console without erasing the BIOS banks. The web upload stays in RAM and works without a hard drive. Darkone83 confirmed automatic recovery on hardware with the earlier firmware. See [what has been tested](docs/README.md#validation).

<p align="center">
  <img src="PCB/PCB_Front.png" width="36%" alt="EOS Lite carrier, front">
  <img src="PCB/PCB_Back.png" width="36%" alt="EOS Lite carrier, back">
</p>

**Upgrading from r0.12.1?** Read the [r0.14.3 release notes](docs/EOS-Lite-r0.14.3-Release-Notes.md) before flashing. Back up the board and use the matching partition table.

## Getting started

1. Check the [carrier and wiring](PCB/README.md). Xbox 1.6 requires a rebuilt LPC connection including LFRAME# at pin 3. Leave D0 disconnected on that revision.
2. Disconnect the carrier from the Xbox before attaching USB. For an existing board, [back up the full flash](tools/README.md#backups-and-loader-updates) first. [Build and flash the firmware](ESP32%20C6/README.md#build-and-flash) with ESP-IDF 5.5.5. Include the new partition table when upgrading.
3. Install your own BIOS or [build and install Loader](Loader/README.md). For automatic repair, install the [Recovery application](Recovery/README.md) separately in Manager under **Board → Recovery mode**. Do not drag the Recovery file onto Manager. Manager 1.4 treats a dropped 2 MiB file as a Loader.
4. Disconnect USB before fitting or powering the carrier. With the bridge open, a normal cold start uses the configured power-on bank. A warm reset usually keeps the selected bank.

This source tree requires your own compatible boot template or BIOS. It contains no compiled firmware, packed Xbox application or SDK.

## What fits on the board

| Storage | Capacity | Use |
| --- | --- | --- |
| BIOS banks 1–4 | 1 MiB | Four 256 KiB slots with the original Xenium IDs |
| BIOS banks 5–12 | 2 MiB | Eight more slots with firmware r0.14.0 or later and the matching partition table |
| Loader (Bank 0) | 1 MiB | Xbox boot kernel and Loader XBE |
| Recovery BIOS | 1 MiB | A spare BIOS that you can replace |
| Recovery application | 1 MiB | A separate USB-installed repair environment that Xbox software cannot overwrite |

A 512 KiB image uses two adjacent slots and a 1 MiB image uses four. A full set of twelve 256 KiB BIOS images fits alongside both recovery areas.

## Controls and repair

- **Select a bank without a PC.** While the Xbox is running normally, press the module's BOOT button for about half a second and release. The LED previews the next populated selection for the next power-on.
- **Request Recovery.** With a Recovery image installed, hold BOOT for five seconds while the console is running. Wait for the rainbow LED and power-cycle the console. Holding BOOT during power-up enters the C6 download mode.
- **Force Recovery at power-on.** With power and USB disconnected, close the [Recovery bridge](PCB/README.md#recovery-bridge). **Restart** in Recovery tries the selected Loader or BIOS once. Power off and reopen the bridge to resume normal cold starts.
- **Replace an installed Loader.** If the dashboard runs, [Updater 0.1.0](Updater/README.md#update-loader) can install a tagged Loader in place. Darkone83 confirmed that Updater passed testing on original Xbox hardware. Use [Recovery](Recovery/README.md#repair-the-loader) if Loader fails to start. **Manager's Loader replacement backs up and erases the board.** A firmware-only update has a different effect. See the [operation table](tools/README.md#backups-and-loader-updates).
- **Start the onboard BIOS.** Earlier compatible consoles need a switchable D0 connection to the carrier. Grounding D0 permanently prevents TSOP selection.

## Project files

| Directory | Contents |
| --- | --- |
| [ESP32 C6](ESP32%20C6/README.md) | Firmware, GPIO assignments, LED guide, command ports and LPC replay |
| [Loader](Loader/README.md) | Xbox bank management, auto-boot and console utilities |
| [Recovery](Recovery/README.md) | Standalone Xbox repair application |
| [Updater](Updater/README.md) | Dashboard app for Loader updates, bank management and hard drive backups |
| [tools](tools/README.md) | Manager launcher, local LZ4 and LZX packers, and product tags |
| [PCB](PCB/README.md) | V1.1 manufacturing files, GPIO22 Recovery pads and the archived V1.0 prototype |
| [3rd-party](3rd-party/README.md) | License texts and credits for third-party code and fonts |
| [docs](docs/README.md) | Validation, known issues, roadmap and licensing notes |
| [images](images/) | EOS Lite and Darkone83 / Valkitti artwork |

## Credits and licensing

EOS Lite builds on [EOS](https://github.com/Darkone83/EOS) and [EOS Loader](https://github.com/Darkone83/EOS_Loader). [ModXo](https://github.com/Team-Resurgent/Modxo) and [OpenXenium](https://github.com/Ryzee119/OpenXenium) informed the LPC and bank design.

**Loader 0.4.0 and Recovery 0.1.0** are each distributed as a combined program under the [GNU General Public License, version 3](3rd-party/GPL-3.0.txt). Both include adaptations from PrometheOS.

Darkone83’s original contributions remain available under the [MIT license](LICENSE). Third-party components retain their own terms, including the GPLv2-or-later grant for XKUtils. See the [component credits](3rd-party/README.md) and [redistribution guide](docs/LICENSE-NOTES.md) for details.

<p align="center">
  <img src="images/DV-Logo.png" width="155" alt="Darkone83 and Valkitti">
</p>
