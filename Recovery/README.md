# EOS Lite Recovery 0.1.0

Recovery lets you reinstall Loader or start a replacement BIOS when Bank 0 fails. Darkone83 confirmed that r0.14.3 works as expected on original Xbox hardware. See the [hardware results and bridge procedure](../docs/README.md#validation).

**Web Manager includes Recovery in Stage board.** If you staged [RC1](../docs/EOS-Lite-RC1-Release-Notes.md), the application is already installed. To replace only that image over USB, use [Web Manager → Repair → Recovery application](../tools/README.md#web-manager). For a local build, choose the correct target in Desktop Manager 1.4 below.

| Desktop Manager target | Purpose |
| --- | --- |
| **Board → Recovery mode** | Installs the packed Recovery application in the 1 MiB `rescue` partition at `0x700000`. Only USB can replace this image. |
| **Add BIOS → recovery** | Stores a spare BIOS in the writable 1 MiB bank at `0x400000`. This bank does not install the repair application. |

## Build and install

1. With Visual Studio and RXDK, set `RXDK_LIBS` to the SDK root including its trailing backslash. Open [EOS-Lite-Recovery.slnx](EOS-Lite-Recovery.slnx) and build **Release / x86**. The [project](EOS/EOS.vcxproj) copies the XBE to `EOS/Release/Build/EOSLiteRecovery/default.xbe`.
2. For RC1 (r0.14.3), use the **Xenium build of PrometheOS 1.5.0**. Run the commands below from the source tree root, replacing `template.bin` with the path to the complete 2 MiB Xenium image. The Xenium build of PrometheOS 1.6.0 requires the [Windows LZX packer](../tools/README.md#loader-packaging) and C6 firmware r0.14.4 or newer.
3. Disconnect the board from the Xbox and connect it over USB. Make a [full backup](../tools/README.md#backups-and-loader-updates). Use **Board → Recovery mode** or the last command below, substituting your port.

```sh
python -m pip install lz4
python tools/eos_pack.py pack template.bin Recovery/EOS/Release/Build/EOSLiteRecovery/default.xbe EOS-Lite-Recovery-0.1.0.bin recovery 0.1.0
python tools/eos_pack.py verify EOS-Lite-Recovery-0.1.0.bin
python tools/eos_lite_manager.py -p COM9 recovery-mode EOS-Lite-Recovery-0.1.0.bin
```

**Do not drop this file onto the Desktop Manager window or choose Install Loader.** Desktop Manager 1.4 routes a dropped 2 MiB image to Loader installation. Disconnect USB before reconnecting the carrier to the Xbox.

## Enter Recovery

- **Recovery bridge (r0.14.3).** With the console off and USB disconnected, close the [Recovery pads](../PCB/README.md#recovery-bridge) to connect GPIO22 to ground. The next cold start selects the installed Recovery application even if the configured boot target is a BIOS. If the application is missing, a brief red indication can precede a normal boot. Install the application over USB before trying again.
- **Automatic.** When Loader is the power-on choice, a missing Loader or an interrupted update with no valid header can start Recovery immediately. Repeated failed starts also trigger it. Three attempts that load the kernel without an application command or twelve early failures reach the threshold. Mixed failures accumulate points. See the [firmware rules](../ESP32%20C6/README.md#recovery-mode).
- **Manual.** With the console already running, hold BOOT for five seconds until the LED shows a rainbow. Release it, then power-cycle the console. A red indication after the hold means the board found no installed Recovery image. Use manual entry if Loader hangs after issuing its first command.

**Leaving bridge mode.** Choose **Restart** to try the configured Loader or BIOS once. A closed bridge requests Recovery at every cold start. Power down and disconnect USB before reopening the bridge. The BOOT button cannot override a closed bridge. Automatic Recovery can still start if Loader needs repair.

## Repair the Loader

1. On a trusted LAN, open the address shown on the Xbox. This is the Xbox's own Recovery page. Select the packed **Loader** image there. The upload stays in RAM, so this path works without a hard drive.
2. Alternatively, choose **Install EOS Lite or a BIOS** and open the packed Loader from the Xbox hard drive. FTP can copy a file to the drive first. Both FTP username and password are `xbox`.
3. Confirm the target. Recovery writes the Loader region, writes its header page last, checks the complete region by CRC and selects Loader for power-on. Leave the console powered until the operation finishes.
4. Choose **Restart**. Confirm Loader starts and the existing banks are listed. If an update was interrupted, re-enter Recovery and repeat the installation with a known-good image.

## Install a fallback BIOS

Recovery 0.1.0 programs banks **1–4**. Choose any of those for 256 KiB, bank 1 or 3 for 512 KiB, or bank 1 for 1 MiB. Check which occupied banks will be replaced. Enable **Start this BIOS at power-on** for persistent fallback, especially when you entered with the bridge. Select **Restart** from Recovery and let the BIOS start before testing a cold boot. This gives the firmware time to save the cleared failure count.

Recovery cannot repair a damaged C6 application or replace its own rescue partition through the Xbox. In that case, use [USB programming](../tools/README.md#usb-programming).

## License

EOS Lite Recovery is distributed as a combined program under the [GNU General Public License, version 3](../3rd-party/GPL-3.0.txt), without warranty. Darkone83’s original contributions remain available under the [MIT license](../LICENSE). See the [component notices](../3rd-party/README.md) and [source and binary distribution terms](../docs/LICENSE-NOTES.md#source-and-binary-distribution).
