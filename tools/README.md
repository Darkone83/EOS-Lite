# EOS Lite tools

## EOS Lite Manager 1.1

Use Python 3.9 or newer. From the repository root, run `python tools/eos_lite_manager.py`. This launcher uses the [same Manager](../ESP32%20C6/tools/eos_lite_manager.py) that ships with the standalone firmware source. The desktop launchers live beside it.

| Platform | Launcher |
| --- | --- |
| Windows | [Start on Windows.bat](../ESP32%20C6/tools/Start%20on%20Windows.bat) |
| macOS or Linux | [start-on-mac-or-linux.command](../ESP32%20C6/tools/start-on-mac-or-linux.command) |

On macOS, Control-click the launcher and choose **Open** on first use. On Linux you can run it with `sh "ESP32 C6/tools/start-on-mac-or-linux.command"`. Manager downloads missing dependencies into `~/.eos-lite-manager` on first use. The graphical interface uses PySide6. Serial operations use esptool.

## USB programming

**Disconnect the carrier from the Xbox before attaching USB for any Manager operation.** On a new module, [build and flash r0.12.1](../ESP32%20C6/README.md#build-and-flash) with ESP-IDF 5.5.5. If you already have a local build, copy `bootloader.bin`, `partition-table.bin` and `eos_lite.bin` into one folder. Choose **Install firmware…** or **Install again…** and select the folder. This repository distributes source only.

Select **Connect**, then drop your BIOS onto the Manager window or choose **Add BIOS**. Select the power-on bank and disconnect USB before reconnecting the Xbox. [Live debugging](../ESP32%20C6/README.md#serial-port-for-debugging) uses a separate serial terminal and requires a verified power setup.

### Command line

Run from the repository root. Replace `COM9` with the board's port. The firmware folder must contain the [three local build outputs](../ESP32%20C6/README.md#install-a-local-build-with-manager).

| Task | Command |
| --- | --- |
| Install firmware only | `python tools/eos_lite_manager.py -p COM9 firmware firmware-files` |
| Inspect banks | `python tools/eos_lite_manager.py -p COM9 list` |
| Back up the full flash and individual banks | `python tools/eos_lite_manager.py -p COM9 backup` |
| Save recovery separately | `python tools/eos_lite_manager.py -p COM9 save recovery recovery.bin` |
| Save bank 1 | `python tools/eos_lite_manager.py -p COM9 save 1 bank1.bin` |
| Install a BIOS and select it | `python tools/eos_lite_manager.py -p COM9 flash bios.bin --color blue --boot` |
| Install a BIOS into recovery | `python tools/eos_lite_manager.py -p COM9 flash spare.bin --bank recovery` |
| Select the installed Loader | `python tools/eos_lite_manager.py -p COM9 boot loader` |
| Set bank 1 to orange | `python tools/eos_lite_manager.py -p COM9 color 1 FF8000` |
| List commands | `python tools/eos_lite_manager.py --help` |

Manager accepts 256 KiB, 512 KiB and 1 MiB BIOS images. It removes identical mirrored halves by default. Use `--keep-size` to retain the file size. Manager may relocate a 256 KiB bank to free up a pair of slots for a 512 KiB image.

## Backups and Loader updates

Choose **Board → Back up** to save an 8 MiB `full-flash.bin` and separate BIOS images, including populated recovery, under `~/EOS Lite Backups`. Keep this folder private. To choose another parent directory, use `backup my-backups`.

| Operation | Effect on installed images |
| --- | --- |
| Update C6 firmware only | Preserves the existing banks under the supplied partition layout. |
| Install Loader for the first time | Writes the upper 1 MiB of the Xenium image and selects Loader. User banks and recovery stay in place. |
| Replace an installed Loader | **Erases the entire flash after backup and confirmation.** Reinstalls firmware and the new Loader. Reflash individual BIOS images and recovery, then reconfigure settings. |
| Restore a full backup | **Erases the entire flash** and returns the board to the saved state, including its previous firmware and Loader. Use `python tools/eos_lite_manager.py -p COM9 restore full-flash.bin` with the path to the saved file. |

Keep power connected until the operation finishes. If Manager cannot finish its backup before a Loader replacement, it stops before erasing.

## Loader packaging

Use [eos_pack.py](eos_pack.py) to put the Xbox Loader XBE into a **complete 2 MiB Xenium template** built for raw LZ4, such as PrometheOS 1.5.0. See the [Loader build guide](../Loader/README.md) for the RXDK build. Supply your own template and XBE. Keep the original files, packed images and backups outside version control.

**Check the template version.** PrometheOS 1.6 and later use LZX and require the separate Windows packer `eos_pack_v2.py`. The Xbox motherboard revision does not determine compression.

### Pack, verify and unpack

Run from the repository root. These examples assume you have a copy of the template named `template.bin` and the built Loader named `default.xbe` there. Substitute paths as needed. Use distinct output filenames because both `pack` and `unpack` overwrite their destination.

```sh
python -m pip install lz4
python tools/eos_pack.py pack template.bin default.xbe EOS-Lite-Loader-0.3.2.bin
python tools/eos_pack.py verify EOS-Lite-Loader-0.3.2.bin
python tools/eos_pack.py unpack EOS-Lite-Loader-0.3.2.bin extracted.xbe
```

| Command | What to check |
| --- | --- |
| `pack` | Writes the packed image and checks that the payload decompresses to the original XBE. If you see an `XBEH` warning, check your input before installing. |
| `verify` | Decompresses the embedded XBE and prints its size, magic, MD5 prefix and compression details. Expect `XBEH`. This check cannot confirm kernel compatibility or console boot. |
| `unpack` | Extracts a separate XBE. This optional step lets you compare it byte for byte with your original. |

The packer replaces only the 512 KiB window at offsets `0x100000–0x17FFFF`. The eight-byte size descriptor and compressed XBE must fit together. The user banks below that window and the boot kernel beginning at `0x180000` stay unchanged.

If Manager reports **no complete loader** after a successful pack, check the sizes printed by `verify`. Manager 1.1 expects a 2 MiB image, an uncompressed XBE of 64 KiB to 4 MiB and a compressed payload of at least 4 KiB that is smaller than the original. A valid LZ4 round trip alone can pass even when the image falls outside those limits.

### Install the packed image

Disconnect the carrier from the Xbox and connect USB. With the C6 firmware installed, drop the **packed 2 MiB file** onto EOS Lite Manager or use the command below. Replace `COM9` with your port.

```sh
python tools/eos_lite_manager.py -p COM9 loader EOS-Lite-Loader-0.3.2.bin
```

Review the [erase and backup behavior](#backups-and-loader-updates) before replacing an installed Loader. Disconnect USB before reconnecting the Xbox.

## Offline use

Pass `--image` and the path to a working copy of an 8 MiB flash dump in place of `-p COM9`. Operations that write banks modify that copy. Use a copy of `full-flash.bin`. A 2 MiB Xenium image is too small for this mode.
