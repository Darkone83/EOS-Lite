<p align="center">
  <img src="images/EOS-Lite.png" width="260" alt="EOS Lite">
</p>

# EOS Lite

**A compact original Xbox modchip by Darkone83**  
Firmware **r0.14.3** · Desktop Manager **1.4** · Loader **0.4.0** · Recovery **0.1.0** · Updater **0.1.0**

**[Bare-wire installation](#bare-wire-installation)** · **[Open EOS Lite Web Manager](https://darkone83.dev/EOSLite/)** · [RC1 release notes](docs/EOS-Lite-RC1-Release-Notes.md) · [USB setup guide](tools/README.md#web-manager)

EOS Lite boots an original Xbox from a BIOS stored on a Waveshare ESP32-C6-Zero. Use the Xbox Loader to switch between images, program banks and set their LED colors. You can also boot a selected BIOS directly. Use [Updater](Updater/README.md) from a dashboard to replace Loader or save a bank backup to the Xbox hard drive. The desktop Manager handles USB programming and full flash backups.

**New in r0.14.3.** The [Recovery pads on the back of the carrier](PCB/README.md#recovery-bridge) let you start an installed Recovery image at power-on, even if a BIOS is selected. Leave the pads open for normal use. Darkone83 confirmed that r0.14.3 works as expected on original Xbox hardware.

**If Bank 0 fails to start**, a separately installed Recovery application can boot in its place. Open its web page from another device on your network and upload a packed Loader to repair the console without erasing the BIOS banks. The web upload stays in RAM and works without a hard drive. Darkone83 confirmed automatic recovery on hardware with the earlier firmware. See [what has been tested](docs/README.md#validation).

<p align="center">
  <img src="PCB/PCB_Front.png" width="36%" alt="EOS Lite carrier, front">
  <img src="PCB/PCB_Back.png" width="36%" alt="EOS Lite carrier, back">
</p>

## Getting started

**Upgrading from r0.12.1 or changing the flash layout?** Use Desktop Manager 1.4 and follow the [migration steps](docs/EOS-Lite-r0.14.3-Release-Notes.md#upgrade-from-r0121). Web Manager can stage an erased board or a board with a matching EOS Lite layout.

1. Choose a [bare-wire installation](#bare-wire-installation) or the [V1.1 carrier PCB](PCB/README.md#v11-production-files). Xbox 1.6 requires an LPC rebuild including LFRAME# at pin 3. Leave D0 disconnected on that revision.
2. **Program the ESP32-C6-Zero before wiring it to the Xbox.** For an existing install, disconnect the module from the Xbox before attaching USB. Open [Web Manager](https://darkone83.dev/EOSLite/) in desktop Chrome or Edge and choose **Connect USB**. On an existing board, use **Backup** first and keep the file private.
3. Choose **Stage board** to install firmware, Loader and Recovery together. Review the versions before **Write & verify**. Staging preserves BIOS banks and startup settings on matching layouts, but it can replace newer components.
4. Wait for verification to finish, then unplug USB. With the Xbox unplugged, wire the module or fit the carrier. Leave GPIO22 (Recovery) open for normal startup. A new board boots into Loader. An existing board keeps its configured power-on target.
5. Use [Loader](Loader/README.md#working-with-banks) or [Desktop Manager](tools/README.md#usb-programming) to program your own BIOS. Web Manager does not accept BIOS uploads. [Updater](Updater/README.md) runs separately from the Xbox dashboard.

**Building from source?** [Build and flash the firmware](ESP32%20C6/README.md#build-and-flash) with ESP-IDF 5.5.5. Use Desktop Manager to install your own BIOS or [packed Loader](Loader/README.md#install-or-replace), then install [Recovery](Recovery/README.md#build-and-install) through **Board → Recovery mode**. This repository contains no compiled firmware, packed Xbox application or SDK.

**Packing for RC1 (r0.14.3).** Loader and Recovery both use the **Xenium build of PrometheOS 1.5.0** as their base. Supply your own complete 2 MiB Xenium image as the packing template. The Xenium build of PrometheOS 1.6.0 requires C6 firmware r0.14.4 or newer. See the [packer compatibility table](tools/README.md#loader-packaging).

## Bare-wire installation

You can wire the **Waveshare ESP32-C6-Zero (8 MiB)** directly to the Xbox LPC header without a carrier PCB. You’ll need hookup wire, four 22 Ω resistors and one SS14 diode. [Flash the module first](#getting-started), then disconnect USB and unplug the Xbox before soldering.

**[Parts, pin-by-pin wiring and Xbox revision checks](PCB/README.md#bare-wire-installation)** · [Open the full-size wiring diagram](images/EOS-Lite-Wiring.svg)

[![EOS Lite bare-wire installation showing the ESP32-C6-Zero and Xbox LPC header, resistor and diode placement, and D0 wiring by Xbox revision](images/EOS-Lite-Wiring.svg)](images/EOS-Lite-Wiring.svg)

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
- **Replace an installed Loader.** Use [Updater 0.1.0](Updater/README.md#update-loader) from a working dashboard or [Recovery](Recovery/README.md#repair-the-loader) if Loader fails to start. Over USB, [Web Manager → Repair](tools/README.md#web-manager) can target Bank 0 alone. **Replacing Loader through Desktop Manager 1.4 backs up and erases the board.** See the [operation table](tools/README.md#backups-and-loader-updates).
- **Start the onboard BIOS.** Earlier compatible consoles need a switchable D0 connection to the carrier. Grounding D0 permanently prevents TSOP selection.

## Project files

| Directory | Contents |
| --- | --- |
| [ESP32 C6](ESP32%20C6/README.md) | Firmware, GPIO assignments, LED guide, command ports and LPC replay |
| [Loader](Loader/README.md) | Xbox bank management, auto-boot and console utilities |
| [Recovery](Recovery/README.md) | Standalone Xbox repair application |
| [Updater](Updater/README.md) | Dashboard app for Loader updates, bank management and hard drive backups |
| [tools](tools/README.md) | Manager launcher, local LZ4 and LZX packers, and product tags |
| [PCB](PCB/README.md) | [Bare-wire installation](PCB/README.md#bare-wire-installation), V1.1 carrier files, Recovery pads and the V1.0 prototype |
| [3rd-party](3rd-party/README.md) | License texts and credits for third-party code and fonts |
| [docs](docs/README.md) | Validation, known issues, roadmap and licensing notes |
| [images](images/) | [LPC wiring diagram](images/EOS-Lite-Wiring.svg), EOS Lite logo and Darkone83 / Valkitti artwork |

## Credits and licensing

EOS Lite builds on [EOS](https://github.com/Darkone83/EOS) and [EOS Loader](https://github.com/Darkone83/EOS_Loader). [ModXo](https://github.com/Team-Resurgent/Modxo) and [OpenXenium](https://github.com/Ryzee119/OpenXenium) informed the LPC and bank design.

**Loader 0.4.0 and Recovery 0.1.0** are each distributed as a combined program under the [GNU General Public License, version 3](3rd-party/GPL-3.0.txt). Both include adaptations from PrometheOS.

Darkone83’s original contributions remain available under the [MIT license](LICENSE). Third-party components retain their own terms, including the GPLv2-or-later grant for XKUtils. See the [component credits](3rd-party/README.md) and [redistribution guide](docs/LICENSE-NOTES.md) for details.

<p align="center">
  <img src="images/DV-Logo.png" width="155" alt="Darkone83 and Valkitti">
</p>
