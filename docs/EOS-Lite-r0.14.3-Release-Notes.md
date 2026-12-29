# EOS Lite r0.14.3 release notes

29 December 2026 · Manager 1.4 · Loader 0.4.0 · Recovery 0.1.0 · Updater 0.1.0

**Installing RC1?** See the [RC1 release notes](EOS-Lite-RC1-Release-Notes.md) for the bundled components. [Web Manager](https://darkone83.dev/EOSLite/) stages erased boards and matching EOS Lite layouts. It can also [repair a single component or save a backup](../tools/README.md#web-manager).

**Upgrading from r0.12.1? Back up the board first.** Use Desktop Manager 1.4 for this migration. The firmware-only update installs the matching partition table and keeps your banks. Replacing an existing Loader through Desktop Manager erases the whole flash after taking a backup.

## Changes since r0.12.1

- **Twelve BIOS slots.** [Loader 0.4.0](../Loader/README.md#working-with-banks) and Manager 1.4 can use twelve 256 KiB slots. A 512 KiB image takes an aligned pair and a 1 MiB image takes four slots. The first four keep their existing bank IDs. The writable spare BIOS still has its own 1 MiB.
- **Independent Recovery.** [Recovery 0.1.0](../Recovery/README.md) runs from a separate 1 MiB image installed over USB. It can start automatically after a missing or failed Loader boot. Its web interface can receive a replacement Loader in RAM and repair Bank 0 without a hard drive or erasing user BIOS banks.
- **Forced recovery at cold start.** Firmware r0.14.3 adds a GPIO22 override on the updated V1.1 carrier. It works even when a BIOS is the usual boot target.
- **Dashboard updates.** [Updater 0.1.0](../Updater/README.md) installs a tagged Loader in place, manages BIOS banks and saves backups to the Xbox hard drive. Use Manager over USB for a full flash backup or C6 firmware update.

## Upgrade from r0.12.1

1. Disconnect the carrier from the Xbox before attaching USB. In [Desktop Manager 1.4](../tools/README.md#backups-and-loader-updates), choose **Board → Back up**. Keep the full 8 MiB dump and individual BIOS exports. Save any old LPC traces you need before using banks 5–12.
2. Install the [firmware build](../ESP32%20C6/README.md#install-a-local-build-with-manager) using the firmware-only option. Include the matching bootloader and [partition table](../ESP32%20C6/partitions.csv). Check that the existing banks are visible before writing anything else.
3. Install the packed Recovery application through **Board → Recovery mode**. Dragging a 2 MiB file onto Desktop Manager selects Loader installation. **Add BIOS → recovery** writes the spare BIOS instead.
4. Disconnect USB before reconnecting the carrier to the console. If you already use Loader, start Updater from a working dashboard and [install the tagged Loader 0.4.0 package](../Updater/README.md#update-loader). If Loader cannot start, [repair it from Recovery](../Recovery/README.md#repair-the-loader).
5. Check the bank list and power-on selection, then confirm a cold boot. For a fresh board, follow [Getting started](../README.md#getting-started).

## Recovery bridge on V1.1

Look for the [Recovery pads](../PCB/README.md#recovery-bridge) below D0. Leave them open for normal use. With power and USB disconnected, close the bridge to request the installed Recovery application on the next cold boot. **Restart** tries the usual boot target once. Disconnect power and USB again before reopening the bridge.

On an earlier carrier without the pads, hold BOOT for five seconds while the console is running, then power-cycle after the rainbow indication. Skip r0.14.2 because its bridge used GPIO17, the serial RX pin. If the C6 firmware or the Recovery image itself needs repair, use USB.

## Validation and limits

Darkone83 confirmed that r0.14.3 works as expected on original Xbox hardware and that Updater 0.1.0 passed hardware testing. Earlier Xbox tests confirmed automatic Recovery after a failed Loader start. The [validation record](README.md#validation) distinguishes those results from simulated checks, including 43 boot and Recovery assertions. Hardware results for every slot and motherboard revision have not been recorded.

- Stop before programming if the bank table times out or occupied banks appear empty. Simulated tests reached a write after a failed table read.
- Restore Updater backups only to the same slot layout. A simulated four-slot to twelve-slot restore failed after writes began. A full Manager restore reinstates the saved layout.
- Recovery 0.1.0 can install a fallback BIOS in banks 1–4. Use Loader or Updater to manage the full set of twelve.

See [known issues](README.md#known-issues), [local packaging](../tools/README.md#loader-packaging) and [licensing and credits](LICENSE-NOTES.md). Supply your own compatible boot template or BIOS. The repository contains source and PCB fabrication files, with no firmware binaries, Xbox executables or SDKs.
