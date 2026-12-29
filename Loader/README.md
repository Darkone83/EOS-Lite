# EOS Lite Loader 0.3.2

EOS Lite Loader is the Xbox application for the ESP32-C6 edition of EOS. Use it with [firmware r0.12.1](../ESP32%20C6/README.md). The transfer protocol requires r0.11.0 or later. If an older board shows empty banks, update the C6 before writing anything.

## Using the Loader

- **Launch Bank** starts a BIOS from a user bank or recovery. Configure auto-boot to launch a user bank by default.
- **Bank management** supports programming, deleting, naming and assigning LED colors. The Xbox and [EOS Lite Manager](../tools/README.md) share one bank table.
- **TSOP** requests the onboard BIOS on supported earlier installations. The firmware release notes list this path as simulation-only. Wire D0 to the carrier for this option. A permanently grounded D0 prevents it.
- **Settings → EOS Lite** includes LED brightness, system information and drive settings. The Loader also provides file management, FTP, a web interface, EEPROM and hard drive utilities, fan settings, RTC support and HDD-based themes.

The Lite build leaves out SD storage, X-HD, EOS scripting, XbDiag Lite and the 3D theme. Xbox 1.6 requires no revision selector.

## Build the Xbox application

1. Set up Visual Studio with RXDK. Set `RXDK_LIBS` to the directory containing `include`, `lib` and `bin`, including its trailing backslash.
2. Open [EOS-Lite-Loader.slnx](EOS-Lite-Loader.slnx) and build **Release / x86**. The [project](EOS/EOS.vcxproj) uses Win32.
3. Use the resulting `Loader/EOS/Release/Build/EOSLite/default.xbe` for packaging. An XBE alone cannot be installed as the boot image.

## Package and install

Use a compatible, complete 2 MiB Xenium image as your template. Neither the template nor the packed Loader is included. The included [LZ4 packer](../tools/eos_pack.py) targets the PrometheOS 1.5.0 format. Run these commands from the repository root with your own `template.bin`.

```sh
python -m pip install lz4
python tools/eos_pack.py pack template.bin Loader/EOS/Release/Build/EOSLite/default.xbe EOS-Lite-Loader-0.3.2.bin
python tools/eos_pack.py verify EOS-Lite-Loader-0.3.2.bin
```

The packer replaces the embedded XBE at image offset `0x100000`, leaving the kernel at `0x180000`. The 512 KiB XBE area must fit both the eight-byte descriptor and compressed data.

PrometheOS **template** versions 1.6 and later use LZX. Those require a separate Windows tool, `eos_pack_v2.py`, which is outside this tree. An Xbox **motherboard** revision of 1.6 does not require an LZX template.

Disconnect the carrier from the Xbox and attach USB. Install the matching C6 firmware, then select the packed file in Manager or use the following command with the correct port.

```sh
python tools/eos_lite_manager.py -p COM9 loader EOS-Lite-Loader-0.3.2.bin
```

**First install** writes the upper 1 MiB and selects Loader for power-on. The user banks and recovery remain available.

**Replacing an existing Loader erases the board after a backup.** Manager saves the 8 MiB flash and exports each BIOS before erasing. Reinstall the individual banks and recovery from those exports. Restoring the whole image also restores the old Loader. Read [backups and Loader updates](../tools/README.md#backups-and-loader-updates) first. Disconnect USB before reconnecting to the Xbox.

## Protecting banks

Keep a separate backup of each image you need, including recovery. Loader stages up to 256 KiB at a time, checks the data, then commits it in 64 KiB blocks. Losing power after the first commit can leave a partially written bank. Let the operation finish and check its result before launching.

See [licensing notes](../docs/LICENSE-NOTES.md) for the third-party sources and assets included in this build.
