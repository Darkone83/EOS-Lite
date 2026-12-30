# EOS Lite Loader 0.4.0

Loader runs on the Xbox. It manages BIOS banks, LED colors, the startup countdown and bank selection through the console and the web interface. This version adds banks 5–12 to launch, management, auto-boot, backups and the web page.

Use [firmware r0.14.3](../ESP32%20C6/README.md) and [Manager 1.4](../tools/README.md) for this set. The minimum Loader firmware is r0.11.0. Banks 5–12 need r0.14.0 or later and the extended partition layout. Older layouts expose banks 1–4 and the writable recovery BIOS.

## Build and pack

1. Install Visual Studio with RXDK. Set `RXDK_LIBS` to the folder containing `include`, `lib` and `bin`. Include the trailing backslash.
2. Open [EOS-Lite-Loader.slnx](EOS-Lite-Loader.slnx). Build **Release / x86**. The [project](EOS/EOS.vcxproj) uses Win32 and copies the result to `EOS/Release/Build/EOSLite/default.xbe`.
3. For RC1 (r0.14.3), use the **Xenium build of PrometheOS 1.5.0**. Run the commands below from the source tree root, replacing `template.bin` with the path to the complete 2 MiB Xenium image. The Xenium build of PrometheOS 1.6.0 requires the [Windows LZX packer](../tools/README.md#loader-packaging) and C6 firmware r0.14.4 or newer.

```sh
python -m pip install lz4
python tools/eos_pack.py pack template.bin Loader/EOS/Release/Build/EOSLite/default.xbe EOS-Lite-Loader-0.4.0.bin loader 0.4.0
python tools/eos_pack.py verify EOS-Lite-Loader-0.4.0.bin
```

The last two arguments add the Loader product tag and version required by [Updater](../Updater/README.md). The packer and [tag helper](../tools/eos_tag.py) belong together. Check the template version independently of the Xbox motherboard revision.

## Install or replace

**Bundled install.** [Web Manager → Stage board](../tools/README.md#web-manager) installs Loader with firmware and Recovery on an erased board or a matching layout. To replace just the bundled Loader over USB, use **Repair → EOS Lite Loader · Bank 0**.

**First install from a local build.** Disconnect the carrier from the Xbox and connect USB. Install the C6 firmware, then choose **Install** next to EOS Lite Loader in Desktop Manager 1.4 and select the packed 2 MiB image. The upper 1 MiB goes to Bank 0. Install [Recovery](../Recovery/README.md) separately and disconnect USB before returning the board to the console.

**Existing installation.** Loader cannot replace itself. If you can reach a dashboard, [Updater 0.1.0](../Updater/README.md#update-loader) accepts a tagged Loader image and writes just Bank 0. Updater requires C6 r0.13.0 or later and has passed testing on original Xbox hardware. For a Loader that will not start, use [Recovery's in-place install](../Recovery/README.md#repair-the-loader). Replacing an existing Loader with Desktop Manager backs up and erases the whole board. See [backup and restore](../tools/README.md#backups-and-loader-updates).

## Working with banks

- A 256 KiB BIOS uses one slot. A 512 KiB BIOS starts on bank 1, 3, 5, 7, 9 or 11. A 1 MiB BIOS starts on bank 1, 5 or 9. Larger images can be placed in another free group when the selected group is occupied. Loader can relocate a 256 KiB bank within a group to make room for a pair.
- The writable recovery BIOS accepts up to 1 MiB. It is independent of the Recovery application. The Loader countdown can target a numbered bank. The board's power-on bank is a separate setting.
- **Launch Bank** checks the data the board will serve against flash when CRC support is available. **TSOP** requires switchable D0 on supported earlier boards.
- Individual bank backups go to `E:\Eos\Backups\Firmware`. Keep a separate full backup through Manager before modifying banks.

**If populated banks appear empty or the board reports a table read timeout, stop before flashing.** An offline test of 0.4.0 reached the image write call after a table read failure. Reconnect and confirm the table and backups first. See [known issues](../docs/README.md#known-issues).

## Console features

Loader includes a file manager, FTP, web management, drive and EEPROM tools, Cerbios settings, fan and LCD controls, clock support, DLC signing and HDD-based custom themes. The EOS Lite settings page covers brightness, system information and drive setup. SD storage, X-HD, EOS scripts, XbDiag Lite and 3D themes are outside this build.

## License

EOS Lite Loader is distributed as a combined program under the [GNU General Public License, version 3](../3rd-party/GPL-3.0.txt), without warranty. Darkone83’s original contributions remain available under the [MIT license](../LICENSE). See the [component notices](../3rd-party/README.md) and [source and binary distribution terms](../docs/LICENSE-NOTES.md#source-and-binary-distribution).
