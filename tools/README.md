# EOS Lite tools

## Web Manager

**Updating to [r0.14.4](../docs/EOS-Lite-r0.14.4-Release-Notes.md)?** Check the firmware version before writing. For a local r0.14.4 package, use [Desktop Manager](#usb-programming) to update just the firmware. You can keep Loader, Recovery and your BIOS banks.

Open [EOS Lite Web Manager](https://darkone83.dev/EOSLite/) in desktop Chrome or Edge to program an 8 MiB Waveshare ESP32-C6-Zero over USB. For r0.12.1 or a different partition layout, use [Desktop Manager 1.5 for migration](../docs/EOS-Lite-r0.14.3-Release-Notes.md#upgrade-from-r0121).

**Disconnect the carrier from the Xbox first.** Close other serial tools, connect a USB data cable, choose **Connect USB** and select the board. If it is missing, hold BOOT, tap RESET, release BOOT and try again.

| Action | When to use it |
| --- | --- |
| **Backup** | Before changing an existing board, save the complete 8 MiB flash to your computer. Keep it private. [Desktop Manager restores the full dump](#backups-and-loader-updates), including its saved layout. |
| **Stage board** | Install the bundled C6 firmware, Loader and Recovery on an erased board or a matching layout. New boards start in Loader. Existing boards with that layout keep their BIOS banks and startup settings. |
| **Repair** | Replace only the selected component. Choose **EOS Lite Loader · Bank 0**, **Recovery application** or **ESP32-C6 firmware and boot files**. The Recovery application is separate from the spare BIOS. |

Before writing, check the versions in the review screen. **Stage board** and **Repair** can replace newer versions. Keep the tab open and USB connected through **Write & verify**. Unplug USB before reconnecting the Xbox.

**Flashing your own BIOS?** Use [Loader](../Loader/README.md#working-with-banks) or Desktop Manager. Web Manager handles the board over USB and doesn’t accept BIOS uploads. [Loader](../Loader/README.md) and [Recovery](../Recovery/README.md#repair-the-loader) each have their own web page that you can open over your local network while the app is running on the Xbox.

## EOS Lite Manager 1.5

Use Desktop Manager to install a local build, migrate an older board, update or remove Loader, import or export a BIOS, or restore a backup.

Use Python 3.9 or newer. From the repository root, run `python tools/eos_lite_manager.py`. This launcher uses the [same Manager](../ESP32%20C6/tools/eos_lite_manager.py) that ships with the standalone firmware source. The desktop launchers live beside it.

| Platform | Launcher |
| --- | --- |
| Windows | [Start on Windows.bat](../ESP32%20C6/tools/Start%20on%20Windows.bat) |
| macOS or Linux | [start-on-mac-or-linux.command](../ESP32%20C6/tools/start-on-mac-or-linux.command) |

On macOS, Control-click the launcher and choose **Open** on first use. On Linux you can run it with `sh "ESP32 C6/tools/start-on-mac-or-linux.command"`. Manager downloads missing dependencies into `~/.eos-lite-manager` on first use. The graphical interface uses PySide6. Serial operations use esptool.

## USB programming

**Disconnect the carrier from the Xbox before attaching USB.** Back up an existing board first. Use **Install firmware** or **Update** and select `eos_lite.bin` from a [local ESP-IDF build](../ESP32%20C6/README.md#install-a-local-build-with-manager). Manager looks for the matching bootloader and partition files in the build tree or alongside that file. Disconnect USB before returning the carrier to the console.

**To install the Recovery app, choose Board → Recovery mode.** If you drag a packed 2 MiB file onto the window, Manager uses its product tag to choose Loader or Recovery. It treats an untagged file as Loader. **Add BIOS → recovery** writes the [spare recovery BIOS](../Recovery/README.md) to a separate bank.

### Command line

Run from the source tree root. Replace COM9 and example paths as needed. The command-line interface works without PySide6.

| Task | Command |
| --- | --- |
| Inspect banks | `python tools/eos_lite_manager.py -p COM9 list` |
| Save the entire board and individual BIOS files | `python tools/eos_lite_manager.py -p COM9 backup` |
| Update C6 firmware only | `python tools/eos_lite_manager.py -p COM9 firmware "ESP32 C6/build"` |
| Install the Recovery application | `python tools/eos_lite_manager.py -p COM9 recovery-mode EOS-Lite-Recovery-0.2.0.bin` |
| Install or update Loader | `python tools/eos_lite_manager.py -p COM9 loader EOS-Lite-Loader-0.4.1.bin` |
| Add a BIOS and select it for power-on | `python tools/eos_lite_manager.py -p COM9 flash bios.bin --color blue --boot` |
| Add a BIOS to bank 5 | `python tools/eos_lite_manager.py -p COM9 flash other.bin --bank 5` |
| Write the spare recovery BIOS | `python tools/eos_lite_manager.py -p COM9 flash spare.bin --bank recovery` |
| Save the spare BIOS to a new file | `python tools/eos_lite_manager.py -p COM9 save recovery spare-copy.bin` |
| Export bank 12 | `python tools/eos_lite_manager.py -p COM9 save 12 bank12.bin` |
| Erase everything, install Loader and put the banks back | `python tools/eos_lite_manager.py -p COM9 loader EOS-Lite-Loader-0.4.1.bin --clean` |
| Restore bank 2 from a backup | `python tools/eos_lite_manager.py -p COM9 restore-banks "Backup 01" --bank 2 --no-settings` |
| Remove Loader and start bank 2 at power-on | `python tools/eos_lite_manager.py -p COM9 remove-loader --start 2` |
| Select the installed Loader | `python tools/eos_lite_manager.py -p COM9 boot loader` |
| Set bank 1 to orange | `python tools/eos_lite_manager.py -p COM9 color 1 FF8000` |
| Show available commands | `python tools/eos_lite_manager.py --help` |

Manager accepts 256 KiB, 512 KiB and 1 MiB BIOS images. It removes mirrored halves unless you specify `--keep-size`. Automatic placement checks banks 1–4 before 5–12. It can move a 256 KiB image to make room for a 512 KiB pair in the original group. Larger images take aligned groups of two or four slots.

## Backups and Loader updates

Choose **Board → Back up** to save an 8 MiB `full-flash.bin`, each BIOS, Loader, the Loader settings and a readable summary under `~/EOS Lite Backups`. [Updater](../Updater/README.md#back-up-and-restore) reads the same folders. Keep backups private. To choose a different parent folder use `backup my-backups`.

| Operation | What changes |
| --- | --- |
| Firmware only | Updates the C6 bootloader, application and partition table. Preserves the existing bank and Loader data under the supported layouts. |
| First Loader install | Writes the upper 1 MiB of the packed image to Bank 0 and selects Loader at power-on. |
| Install Recovery mode | Writes the separate rescue region. Leaves the Loader, settings and BIOS banks intact. |
| [Repair Loader from Recovery](../Recovery/README.md#repair-the-loader) | Rewrites Loader in place, retains user BIOS banks and selects Loader at power-on. |
| [Replace Loader from the dashboard](../Updater/README.md#update-loader) | Updater 0.2.0 offers a backup, then writes the upper 1 MiB of a tagged Loader package to Bank 0. Your BIOS banks and Loader settings stay intact. |
| Update Loader with Desktop Manager | Backs up the board, then writes and checks only Loader. Your banks, settings and startup choice stay in place. |
| Clean install with Desktop Manager | **Backs up and erases the board.** Installs the firmware and Loader, keeps the Recovery image, then puts back the banks and settings that you choose. |
| Restore banks | Writes only the banks and settings that you choose, from a Manager or Updater backup. |
| Remove Loader | Backs up the board, saves your startup choice, then erases Loader. Your banks, settings and Recovery stay in place. |
| Restore a complete backup | **Erases the board** and writes the saved flash, including the previous partition layout, firmware, Loader and banks. |

If the backup fails, Manager stops before it changes the board. To restore a complete backup, use `python tools/eos_lite_manager.py -p COM9 restore full-flash.bin` with the correct path. Keep power connected until completion.

### Update Loader over USB

1. Choose **Board → EOS Lite Loader → Update** and select a packed image.
2. Choose **Update** to replace only Loader. To erase the board first, choose **Clean install** and select what to put back: the banks on the board now, another backup, or nothing.
3. Read the notes and warnings. Older versions are allowed. If a combination might not start or could lose data, Manager asks again before it writes. On the command line, `--yes` doesn’t accept these warnings. Use `--allow-incompatible`.

If a clean install stops partway, connect the board again. Then choose **Restore banks** and select the backup that Manager made.

### Remove Loader for standalone use

Start your BIOS from Loader once to check that it works. Then choose **Board → EOS Lite Loader → Remove** and select what starts at power-on.

Without Loader, there’s no menu on the Xbox. Recovery doesn’t start by itself if the BIOS fails, but the [Recovery bridge](../PCB/README.md#recovery-bridge) still works. The 1 MiB that Loader used doesn’t become a bank.

## Loader packaging

Use the **Xenium build of PrometheOS** as the base for both [Loader](../Loader/README.md) and [Recovery](../Recovery/README.md). Supply the complete 2 MiB Xenium image and the RXDK output for the application you are packing. [Updater](../Updater/README.md) runs separately as an XBE from the dashboard.

Confirm that the PrometheOS build targets Xenium before packing. The scripts do not verify the target. Select the packer by PrometheOS version, independently of the Xbox motherboard revision. Keep [eos_tag.py](eos_tag.py) beside both packers.

**r0.14.4 is the minimum firmware for PrometheOS 1.6.0 Xenium.** RC1 (r0.14.3) uses the 1.5.0 Xenium build. You can keep those images when updating the firmware.

| PrometheOS Xenium build | Packer | XBE bank | Minimum C6 firmware |
| --- | --- | --- | --- |
| 1.5.0 (RC1) | [eos_pack.py](eos_pack.py) · raw LZ4 | 512 KiB | Loader r0.11.0 · Recovery r0.14.1 |
| 1.6.0 | [eos_pack_v2.py](eos_pack_v2.py) · LZX | 608 KiB | r0.14.4 for both |

The bank sizes include the 8-byte descriptor. For the Xenium build of PrometheOS 1.6.0, run the pack and verify commands with `tools/eos_pack_v2.py` on Windows with `makecab.exe` and `expand.exe` available.

For the 1.5.0 Xenium template used by RC1, run these commands from the tree root. Replace `template.bin` with the path to your 1.5.0 Xenium image. Use separate input and output files. Keep the product and version arguments to tag each image.

```sh
python -m pip install lz4
python tools/eos_pack.py pack template.bin Loader/EOS/Release/Build/EOSLite/default.xbe EOS-Lite-Loader-0.4.1.bin loader 0.4.1
python tools/eos_pack.py pack template.bin Recovery/EOS/Release/Build/EOSLiteRecovery/default.xbe EOS-Lite-Recovery-0.2.0.bin recovery 0.2.0
python tools/eos_pack.py verify EOS-Lite-Loader-0.4.1.bin
python tools/eos_pack.py verify EOS-Lite-Recovery-0.2.0.bin
```

`verify` inspects the compressed XBE. Check for the `XBEH` signature and compare an unpacked copy with the input if needed. This does not establish that the kernel boots or that the selected installation target is correct. Manager expects a full image, an uncompressed XBE of 64 KiB to 4 MiB, and compressed data of at least 4 KiB that is smaller than the original.

### Product tags

The optional product and version arguments add a 16-byte `EOSP` tag at image offset `0x1DF000`. The tag records product, version, minimum firmware and a CRC-32 of the upper 1 MiB with the tag bytes treated as `FF`. A raw CRC over the installed bytes includes the tag, so the checksums differ. The tag does not authenticate a package. Updater requires a valid Loader tag.

When [eos_tag.py](eos_tag.py) detects a PrometheOS 1.6.0 or later kernel signature, it sets the minimum C6 firmware to r0.14.4 for either product. This applies to newly tagged images. Repack older images to refresh their tags.

Updater refuses a Loader that needs newer firmware, because it can’t update the firmware. Desktop Manager 1.5 and Recovery 0.2.0 warn you and let you continue. Desktop Manager 1.4 and Recovery 0.1.0 skip this check. Packing an image leaves the board firmware unchanged.

## Offline use

To work with an 8 MiB backup without connecting a board, make a copy named `working-copy.bin`. Replace `-p COM9` with `--image working-copy.bin` in the commands above. Write operations change that file, so keep the original backup separate.
