# EOS Lite Loader 0.4.1

Use Loader on your Xbox or through its web interface to choose a BIOS, set bank colors and adjust the startup countdown. You can boot, manage and back up all twelve banks.

Loader 0.4.1 doesn’t write to flash if it can’t read the bank list. It marks the banks **NOT READ** instead of showing them as empty.

You can keep Loader 0.4.0 or 0.4.1 when updating from [RC1 firmware r0.14.3](../docs/EOS-Lite-r0.14.3-Release-Notes.md) to r0.14.4 with [Desktop Manager 1.5](../tools/README.md). Loader packed with PrometheOS 1.5.0 Xenium requires [C6 firmware](../ESP32%20C6/README.md) r0.11.0 or later. To use banks 5–12, you’ll need r0.14.0 or later and the extended partition layout. Older layouts give you banks 1–4 and the writable recovery BIOS.

## Build and pack

1. Install Visual Studio with RXDK. Set `RXDK_LIBS` to the folder containing `include`, `lib` and `bin`. Include the trailing backslash.
2. Open [EOS-Lite-Loader.slnx](EOS-Lite-Loader.slnx). Build **Release / x86**. The [project](EOS/EOS.vcxproj) uses Win32 and copies the result to `EOS/Release/Build/EOSLite/default.xbe`.
3. The commands below use the **Xenium build of PrometheOS 1.5.0** and work with r0.14.4 or RC1 (r0.14.3). Run them from the source tree root, replacing `template.bin` with the path to your complete 2 MiB Xenium image. For PrometheOS 1.6.0 Xenium, use the [Windows LZX packer](../tools/README.md#loader-packaging) and [C6 firmware r0.14.4](../docs/EOS-Lite-r0.14.4-Release-Notes.md) or newer.

```sh
python -m pip install lz4
python tools/eos_pack.py pack template.bin Loader/EOS/Release/Build/EOSLite/default.xbe EOS-Lite-Loader-0.4.1.bin loader 0.4.1
python tools/eos_pack.py verify EOS-Lite-Loader-0.4.1.bin
```

Keep `loader 0.4.1` at the end of the pack command. These arguments add the product tag and version that [Updater](../Updater/README.md) checks. Keep the [tag helper](../tools/eos_tag.py) in the same folder as the packer. Choose the packer by PrometheOS version, regardless of your Xbox motherboard revision.

## Install or replace

**Install the RC1 bundle.** [Web Manager → Stage board](../tools/README.md#web-manager) installs Loader, firmware and Recovery on an erased board or one with a matching layout. To replace just Loader over USB, choose **Repair → EOS Lite Loader · Bank 0**.

**Install your own build for the first time.** Disconnect the board from the Xbox and connect it to your computer over USB. Install the C6 firmware, then choose **Install** next to EOS Lite Loader in Desktop Manager 1.5 and select the packed 2 MiB image. The upper 1 MiB goes to Bank 0. Install [Recovery](../Recovery/README.md) separately and disconnect USB before reconnecting the board to the console.

**Update an existing installation.** Loader can’t replace itself. If you can reach the dashboard, use [Updater 0.2.0](../Updater/README.md#update-loader) with a tagged Loader image. It requires C6 r0.13.0 or later and writes only Bank 0. If Loader won’t start, [repair it with Recovery](../Recovery/README.md#repair-the-loader).

**Update over USB.** In Desktop Manager 1.5, choose **Update** next to EOS Lite Loader. Manager backs up the board, then replaces only Loader. Your banks and settings stay in place. See [Update Loader over USB](../tools/README.md#update-loader-over-usb). Manager 1.4 and earlier erase the whole board instead.

## Working with banks

| BIOS size | Slots used | Starting bank |
| --- | --- | --- |
| 256 KiB | 1 | Any available bank |
| 512 KiB | 2 | 1, 3, 5, 7, 9 or 11 |
| 1 MiB | 4 | 1, 5 or 9 |

If the selected group is full, Loader can place a larger image in another free group. It can also move a 256 KiB bank within a group to make room for a pair.

- The writable recovery BIOS holds up to 1 MiB and is separate from the Recovery application.
- The Loader countdown can target a numbered bank. Set the board’s power-on bank separately.
- **Launch Bank** checks the data the board will serve against flash when CRC support is available. **TSOP** requires switchable D0 on supported earlier boards.
- Individual bank backups go to `E:\Eos\Backups\Firmware`. Keep a separate full backup through Manager before modifying banks.

**If a bank you’ve used looks empty or the bank table times out, stop before flashing.** Reconnect the board, make sure the bank list is correct and check your backups before continuing. See [known issues](../docs/README.md#known-issues).

## Console features

Loader includes a file manager, FTP, web management, drive and EEPROM tools, Cerbios settings, fan and LCD controls, clock support, DLC signing and custom themes stored on the hard drive. Open **EOS Lite settings** to adjust brightness, view system information or set up drives. This build doesn’t include SD storage, X-HD, EOS scripts, XbDiag Lite or 3D themes.

## License

EOS Lite Loader is distributed as a combined program under the [GNU General Public License, version 3](../3rd-party/GPL-3.0.txt), without warranty. Original EOS Lite contributions remain available under the [MIT license](../LICENSE). See the [component notices](../3rd-party/README.md) and [source and binary distribution terms](../docs/LICENSE-NOTES.md#source-and-binary-distribution).
