<p align="center">
  <img src="images/EOS-Lite.png" width="260" alt="EOS Lite">
</p>

# EOS Lite

**A compact original Xbox modchip by Darkone83**  
ESP32-C6 firmware **r0.12.1** · EOS Lite Manager **1.1** · EOS Lite Loader **0.3.2**

EOS Lite serves a BIOS over the Xbox LPC bus using a Waveshare ESP32-C6-Zero and a small four-layer carrier. Boot straight into a selected BIOS, or use EOS Lite Loader to manage banks, change LED colors and launch another BIOS from the console. EOS Lite Manager provides the same bank table over USB when the board is disconnected from the Xbox.

**New in r0.12.1** — [Super I/O serial debugging](ESP32%20C6/README.md#serial-port-for-debugging) sends COM1 traffic through USB. It uses polling and leaves SERIRQ reserved. Leave R1 unpopulated on the [current carrier](PCB/README.md). Manager 1.1 adds desktop launchers, full-flash backup and restore, and separate BIOS exports.

**Hardware status** — Darkone83 confirmed r0.11.2 boots on Xbox 1.4 and a rebuilt 1.6 without a revision switch. The r0.12.1 serial tests ran in simulation. See [validation notes](docs/README.md#validation) for results, limitations and outstanding console checks.

<p align="center">
  <img src="PCB/PCB_Front.png" width="36%" alt="EOS Lite carrier, front">
  <img src="PCB/PCB_Back.png" width="36%" alt="EOS Lite carrier, back">
</p>

## Getting started

1. **Check the installation.** Read the [carrier notes](PCB/README.md) and [wiring guide](ESP32%20C6/README.md#wiring) for your motherboard revision. Xbox 1.6 requires a rebuilt LPC connection including LFRAME# on pin 3. Leave D0 disconnected on 1.6.
2. **Build and flash the C6.** Disconnect the carrier from the Xbox, attach USB and follow the [ESP-IDF 5.5.5 instructions](ESP32%20C6/README.md#build-and-flash). You can also use [Manager](tools/README.md) to install three locally compiled files.
3. **Choose a boot image.** Use Manager to add a compatible BIOS and set its power-on bank, or [build and install EOS Lite Loader](Loader/README.md). The C6 firmware alone has no Xbox boot image.
4. **Disconnect USB** before fitting or powering the board for normal use. The RGB LED shows startup activity and then the selected bank color. Live serial debugging has [separate power requirements](ESP32%20C6/README.md#serial-port-for-debugging).

**Source distribution.** Supply your own BIOS or compatible boot template. This tree contains no compiled firmware, packed Loader, BIOS or Xbox SDK.

## Banks and controls

| Storage | Use |
| --- | --- |
| Banks 1–4 | 1 MiB shared. Use four 256 KiB banks, two 512 KiB banks, a mix, or one 1 MiB bank. |
| Loader | A separate 1 MiB region holds the packed XBE and boot kernel. |
| Recovery | An independent, writable bank of up to 1 MiB. Manager includes recovery in the full backup. |

- **Select a bank** in Loader or Manager. A warm reset keeps the selected bank. A power cycle returns to the configured power-on bank.
- **Change the next power-on bank without a PC.** After startup, hold the module's BOOT button for about half a second. The LED previews the next selection. Holding BOOT during power-up puts the C6 into download mode.
- **Start the onboard BIOS** on a compatible earlier console with D0 wired to the carrier. A permanently grounded D0 prevents TSOP selection.
- **Back up before updating an installed Loader.** Manager saves a full backup, then erases the board during replacement. [Restore individual BIOS banks and recovery](tools/README.md#backups-and-loader-updates) afterward. An ordinary firmware-only update preserves banks.

## Project files

| Directory | Contents |
| --- | --- |
| [ESP32 C6](ESP32%20C6/) | ESP-IDF 5.5.5 project, USB Manager, desktop launchers and LPC replay tests |
| [Loader](Loader/) | Xbox application source, Visual Studio solution and RXDK build instructions |
| [tools](tools/) | Manager launcher and LZ4 loader packer |
| [PCB](PCB/) | Carrier design and manufacturing files |
| [docs](docs/) | Validation notes, roadmap and third-party notices |
| [images](images/) | EOS Lite and Darkone83 / Valkitti artwork |

## Credits and licensing

EOS Lite builds on [EOS](https://github.com/Darkone83/EOS) and [EOS Loader](https://github.com/Darkone83/EOS_Loader). [ModXo](https://github.com/Team-Resurgent/Modxo) and [OpenXenium](https://github.com/Ryzee119/OpenXenium) informed the LPC and bank design.

Darkone83's original EOS Lite code and documentation are available under the [MIT license](LICENSE). The Loader incorporates third-party material, including GPLv2-derived EEPROM code. See [licensing notes](docs/LICENSE-NOTES.md) before redistribution.

<p align="center">
  <img src="images/DV-Logo.png" width="155" alt="Darkone83 and Valkitti">
</p>
