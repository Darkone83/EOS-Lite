# EOS Lite Updater 0.1.0

Updater runs from an Xbox dashboard. Use it to replace an installed Loader, manage BIOS banks or save a backup to the Xbox hard drive. **Updater 0.1.0 passed testing on original Xbox hardware.** See the [hardware results and offline checks](../docs/README.md#validation).

| Task | Application |
| --- | --- |
| Update a working Loader from the dashboard | Updater with a tagged 2 MiB Loader image |
| Repair a Loader that will not start | [Recovery](../Recovery/README.md#repair-the-loader), installed separately |
| Stage the bundled components, repair one component or save a full backup over USB | [Web Manager](../tools/README.md#web-manager) |
| Change the partition layout, install local builds or restore a full flash backup | [Desktop Manager 1.4](../tools/README.md#backups-and-loader-updates) over USB |

## Build and launch

1. Use [C6 firmware](../ESP32%20C6/README.md) r0.13.0 or later. Banks 5–12 require r0.14.0 or later and the extended partition layout. This release pairs r0.14.3 with Loader 0.4.0.
2. In Visual Studio with RXDK installed, open [EOS-Lite-Updater.slnx](EOS-Lite-Updater.slnx). Set `RXDK_LIBS` to the RXDK root with a trailing backslash. Build **Release / x86**.
3. Copy the `EOS/Release/Build/EOS Lite Updater/` folder to your Xbox applications directory. Start `default.xbe` from the dashboard. The XBE runs directly from disk. Only Loader and Recovery use the image packers.

## Update Loader

**For RC1 (r0.14.3), use a Loader packed with the Xenium build of PrometheOS 1.5.0.** Updater reads the [minimum firmware in the Loader tag](../tools/README.md#product-tags). Loader images packed with the Xenium build of PrometheOS 1.6.0 require r0.14.4 or newer. Updater rejects those images on RC1 when the tag records that minimum. For older packages, confirm the template target and version manually.

Before updating, save a full flash backup over USB and confirm Recovery is installed. Web Manager includes Recovery when you use **Stage board**. For a desktop installation, use **Board → Recovery mode**. If Recovery is absent, a power failure during an update may require USB repair.

1. Open **Update EOS Lite**. Select **Choose a file** for a trusted local [packed Loader](../Loader/README.md#build-and-pack) or **Download from the server** to fetch the available Loader.
2. Check the source, new version and installed version. Updater accepts a reinstall or downgrade. Press **B** to cancel or **START** to install. Leave the console powered on until the operation finishes.
3. Check **Status** and confirm the power-on selection. An existing BIOS selection can still start directly on the next boot.

The update takes the upper 1 MiB of the 2 MiB package and writes Bank 0. BIOS banks, their names and Loader settings stay in place. The package must carry a valid Loader tag and meet the board firmware requirement. A Recovery image or an untagged Loader will be refused. Use a trusted local copy if you cannot verify the download source.

## Back up and restore

Choose **Backups → Back up the board now**. Each backup gets a new folder such as `E:\EOS Lite Backups\Backup 01`. Keep a copy off the console.

| Saved item | Restore behavior |
| --- | --- |
| `Board.eos` | Contains the bank list, file checksums and Loader settings if the board returned them. Restore replaces the current bank list and writes settings when available. |
| BIOS files | Restore checks the listed files before writing. It replaces the bank set, including a saved writable recovery BIOS. |
| `Loader.bin` | Stays separate from the bank restore and its file checks. To reinstall a tagged backup, use **Update EOS Lite → Choose a file**. |

**Restore only to the same slot layout.** In a simulated test, a four-slot backup passed the initial checks on a twelve-slot board and failed after writes began. If this happens, do not retry that backup on the twelve-slot layout, even if the error screen suggests a retry. Keep a separate Manager backup for the complete 8 MiB flash, including C6 firmware and the independent Recovery application.

## Manage banks

**Bank Management** handles programming, deletion, naming, automatic boot and LED colors. **Utilities** can save one BIOS, reset Loader settings or reset bank names.

**If occupied banks appear empty or the table read times out, stop before flashing.** An offline test reached a simulated write after a failed read. Confirm the connection, bank list and backups before continuing. See [known issues](../docs/README.md#known-issues).
