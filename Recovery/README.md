# EOS Lite Recovery 0.2.0

If Loader won’t start from Bank 0, use Recovery to [reinstall Loader](#repair-the-loader) or [boot a fallback BIOS](#install-a-fallback-bios).

If you used **Stage board** in Web Manager to install [RC1](../docs/EOS-Lite-RC1-Release-Notes.md), you already have Recovery. To replace just the application over USB, use [Web Manager → Repair → Recovery application](../tools/README.md#web-manager).

**Installing your own build?** Choose **Board → Recovery mode** in Desktop Manager 1.5. The two recovery options write to different places.

| Desktop Manager target | Purpose |
| --- | --- |
| **Board → Recovery mode** | Installs the packed Recovery application in the 1 MiB `rescue` partition at `0x700000`. Only USB can replace this image. |
| **Add BIOS → recovery** | Stores a spare BIOS in the writable 1 MiB bank at `0x400000`. This bank does not install the repair application. |

## Build and install

1. With Visual Studio and RXDK, set `RXDK_LIBS` to the SDK root including its trailing backslash. Open [EOS-Lite-Recovery.slnx](EOS-Lite-Recovery.slnx) and build **Release / x86**. The [project](EOS/EOS.vcxproj) copies the XBE to `EOS/Release/Build/EOSLiteRecovery/default.xbe`.
2. The commands below use the **Xenium build of PrometheOS 1.5.0** and work with r0.14.4 or RC1 (r0.14.3). Run them from the source tree root, replacing `template.bin` with the path to your complete 2 MiB Xenium image. For PrometheOS 1.6.0 Xenium, use the [Windows LZX packer](../tools/README.md#loader-packaging) and [C6 firmware r0.14.4](../docs/EOS-Lite-r0.14.4-Release-Notes.md) or newer.
3. Disconnect the board from the Xbox and connect it over USB. Make a [full backup](../tools/README.md#backups-and-loader-updates). Use **Board → Recovery mode** or the last command below, substituting your port.

```sh
python -m pip install lz4
python tools/eos_pack.py pack template.bin Recovery/EOS/Release/Build/EOSLiteRecovery/default.xbe EOS-Lite-Recovery-0.2.0.bin recovery 0.2.0
python tools/eos_pack.py verify EOS-Lite-Recovery-0.2.0.bin
python tools/eos_lite_manager.py -p COM9 recovery-mode EOS-Lite-Recovery-0.2.0.bin
```

Desktop Manager 1.5 reads the product tag. If you drop a tagged Recovery image onto its window, it installs Recovery mode. Manager 1.4 and earlier install it as Loader instead. Disconnect USB before reconnecting the carrier to the Xbox.

## Enter Recovery

- **Recovery bridge (r0.14.3 and later).** Unplug the Xbox and disconnect USB. Bridge the [Recovery pads](../PCB/README.md#recovery-bridge) to connect GPIO22 to ground. On the next cold start, the Xbox will boot Recovery even if you normally boot straight into a BIOS. If the LED briefly turns red and the console boots normally, check that Recovery is installed. If it’s missing, install it over USB before trying again.
- **Automatic.** When Loader is the power-on choice, a missing Loader or an interrupted update with no valid header can start Recovery immediately. Repeated failed starts also trigger it. Three attempts that load the kernel without an application command or twelve early failures reach the threshold. Mixed failures accumulate points. See the [firmware rules](../ESP32%20C6/README.md#recovery-mode).
- **Manual.** With the console already running, hold BOOT for five seconds until the LED shows a rainbow. Release it, then power-cycle the console. A red indication after the hold means the board found no installed Recovery image. Use manual entry if Loader hangs after issuing its first command.

**Leaving bridge mode.** Choose **Restart** to try Loader or your selected BIOS once. As long as the bridge is closed, each cold start requests Recovery. The BOOT button can’t override it. Unplug the Xbox and disconnect USB before removing the bridge. Automatic Recovery can still start if Loader needs repair.

## Repair the Loader

You can install the packed **Loader** image from your web browser or the Xbox hard drive.

- **Web browser.** On a trusted local network, open the address shown on the Xbox and select the image on the Recovery page. The upload stays in RAM, so you can repair Loader without a hard drive.
- **Xbox hard drive.** Choose **Install EOS Lite or a BIOS** and open the image. If needed, copy the file to the Xbox by FTP first. The username and password are both `xbox`.

If the image needs newer firmware than the board has, Recovery warns you. You can still install it. Recovery refuses a damaged image and an image tagged as Recovery.

Confirm the target and leave the Xbox powered on. Recovery writes the header page last, checks the entire Loader region by CRC and sets Loader as the power-on target.

When the repair finishes, choose **Restart**. Check that Loader starts and lists your existing banks. If the update was interrupted, return to Recovery and repeat the installation with a known-good image.

## Install a fallback BIOS

Recovery can write to **banks 1–12**, or banks 1–4 on a board with an older partition layout. For a 256 KiB BIOS, choose any bank. For 512 KiB, start at an odd bank. For 1 MiB, start at bank 1, 5 or 9. Check which banks you’ll overwrite before continuing.

To keep booting this BIOS, enable **Start this BIOS at power-on**, especially if you used the Recovery bridge. Choose **Restart** and let the BIOS start before you power off. This gives the firmware time to save the cleared failure count.

Recovery cannot repair a damaged C6 application or replace its own rescue partition through the Xbox. In that case, use [USB programming](../tools/README.md#usb-programming).

## License

EOS Lite Recovery is distributed as a combined program under the [GNU General Public License, version 3](../3rd-party/GPL-3.0.txt), without warranty. Original EOS Lite contributions remain available under the [MIT license](../LICENSE). See the [component notices](../3rd-party/README.md) and [source and binary distribution terms](../docs/LICENSE-NOTES.md#source-and-binary-distribution).
