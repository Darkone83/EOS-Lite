# EOS Lite RC1 — Browser setup, twelve BIOS slots and independent recovery

I’m excited to share the first release candidate of **EOS Lite**, an open-source modchip for the original Xbox built around the 8 MiB Waveshare ESP32-C6-Zero.

You can now set up an erased board in desktop Chrome or Edge with the [EOS Lite Web Manager](https://darkone83.dev/EOSLite/). One USB install gives you [firmware r0.14.3](../ESP32%20C6/README.md), [Loader 0.4.0](../Loader/README.md) and [Recovery 0.1.0](../Recovery/README.md). New boards boot into Loader.

## Choose your install path

**Disconnect the carrier from the Xbox before connecting USB.** Close other serial tools, use a USB data cable and select **Connect USB** in Web Manager.

| What you want to do | Which tool to use |
| --- | --- |
| Save an existing board before making changes | **Web Manager → Backup** saves the full 8 MiB flash locally. Keep it private. Use [Desktop Manager 1.4](../tools/README.md) to restore it. |
| Install the bundled release | **Web Manager → Stage board** supports erased boards and matching EOS Lite layouts. On matching boards it preserves BIOS banks and startup settings, but can replace newer versions. |
| Repair one component | **Web Manager → Repair** lets you select Loader (Bank 0), the Recovery app, or C6 firmware and boot files. |
| Upgrade from r0.12.1 or change layouts | Use **Desktop Manager 1.4**. See the [upgrade instructions](EOS-Lite-r0.14.3-Release-Notes.md#upgrade-from-r0121). |

Review the versions before selecting **Write & verify**. Keep the tab open and USB connected until verification finishes. **Unplug USB before reconnecting the carrier to the Xbox.** Xbox 1.6 requires an [LPC rebuild](../PCB/README.md) with LFRAME# on pin 3 and D0 disconnected.

**Bring your own BIOS.** Use Loader or Desktop Manager to program BIOS banks. Web Manager doesn’t accept BIOS uploads. [Updater 0.1.0](../Updater/README.md) runs separately from the Xbox dashboard and can update Loader in place or save bank backups to the hard drive.

## Upgrading from r0.12.1

In Desktop Manager, choose **Board → Back up** and keep the full dump and individual BIOS exports. Run the firmware-only update with the matching bootloader and new partition table. Verify the bank list, then install the Recovery app through **Board → Recovery mode**.

> [!WARNING]
> **Do not drag the Recovery image into Desktop Manager 1.4.** It treats a dropped 2 MiB file as Loader. Replacing an installed Loader through Desktop Manager backs up and erases the whole board. To keep your banks, use Updater from a working dashboard or Recovery if Loader won’t start.

## On the Xbox

**Twelve BIOS slots.** Boot straight into your preferred BIOS or manage images from Loader on the console or over your network. You can fit twelve 256 KiB images, six 512 KiB images, three 1 MiB images or a mix of sizes. The spare BIOS and Recovery app each have their own space.

**Repair without a hard drive.** If Loader fails to start, the installed Recovery app can take over. Open the address shown on the Xbox from another device on your network and upload a packed Loader image. Recovery holds it in RAM and repairs Bank 0 without erasing user BIOS banks.

**Force Recovery.** Leave the [GPIO22 pads on the updated V1.1 carrier](../PCB/README.md#recovery-bridge) open for normal use. Close them with power and USB disconnected to request Recovery at the next cold boot. On older carriers, hold BOOT for five seconds while the Xbox is running and power-cycle after the rainbow LED appears.

## Testing and known limits

Firmware r0.14.3 and Updater 0.1.0 passed testing on original Xbox hardware. Earlier hardware tests confirmed automatic Recovery after a failed Loader start. Coverage across all twelve slots and Xbox revisions is still in progress.

Two issues surfaced in [simulated tests](README.md#known-issues).

- **Stop before programming** if the bank table times out or occupied banks look empty. Check the connection and confirm the bank list.
- **Restore Updater backups only to the same slot layout.** A four-slot backup can fail after writes begin on a twelve-slot board.

## Help test RC1

I’d especially like feedback on Web Manager installs, banks 5–12 and Recovery. Include your browser, Xbox and carrier revisions, starting layout and what happened. For boot reports, include the bank, BIOS size and whether it was a cold boot or warm reset. Please keep BIOS files, EEPROM dumps and flash backups private.

Thanks for helping test EOS Lite.

— Darkone83

[Source at d4f844b](https://github.com/Darkone83/EOS-Lite/tree/d4f844b963df3fa8e796e38de7fdf7864c4e9219) · [Licensing and third-party credits](LICENSE-NOTES.md)
