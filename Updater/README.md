# EOS Lite Updater 0.1.0

Run Updater from your Xbox dashboard to update Loader, manage BIOS banks or save a backup to the Xbox hard drive.

| Task | Application |
| --- | --- |
| Update a working Loader from the dashboard | Updater with a tagged 2 MiB Loader image |
| Repair a Loader that will not start | [Recovery](../Recovery/README.md#repair-the-loader), installed separately |
| Stage the bundled components, repair one component or save a full backup over USB | [Web Manager](../tools/README.md#web-manager) |
| Change the partition layout, install local builds or restore a full flash backup | [Desktop Manager 1.4](../tools/README.md#backups-and-loader-updates) over USB |

## Build and launch

1. Use [C6 firmware](../ESP32%20C6/README.md) r0.13.0 or later. Banks 5–12 require r0.14.0 or later and the extended partition layout. When updating from RC1 (r0.14.3) to r0.14.4, keep Updater 0.1.0 and Loader 0.4.0.
2. In Visual Studio with RXDK installed, open [EOS-Lite-Updater.slnx](EOS-Lite-Updater.slnx). Set `RXDK_LIBS` to the RXDK root with a trailing backslash. Build **Release / x86**.
3. Copy the `EOS/Release/Build/EOS Lite Updater/` folder to your Xbox applications directory. Start `default.xbe` from the dashboard. The XBE runs directly from disk. Only Loader and Recovery use the image packers.

## Update Loader

**Updating the C6 firmware?** Use [Desktop Manager over USB](../docs/EOS-Lite-r0.14.4-Release-Notes.md). Updater replaces Loader on the Xbox. It leaves the C6 firmware alone.

Loader images built with **PrometheOS 1.6.0 Xenium** require r0.14.4 or newer. If you’re staying on RC1 (r0.14.3), use the 1.5.0 Xenium build. Updater checks the [minimum firmware in the Loader tag](../tools/README.md#product-tags). Older tags can omit that requirement, so check the template before installing.

Before updating, save a full flash backup over USB and confirm Recovery is installed. Web Manager includes Recovery when you use **Stage board**. For a desktop installation, use **Board → Recovery mode**. If Recovery is absent, a power failure during an update may require USB repair.

1. Open **Update EOS Lite**. Select **Choose a file** for a trusted local [packed Loader](../Loader/README.md#build-and-pack) or **Download from the server** to fetch the available Loader.
2. Check the source and compare the new version with the installed one. You can reinstall the same version or downgrade. Press **B** to cancel or **START** to install. Leave the console powered on until the update finishes.
3. Open **Status** and check what will start at power-on. If you previously selected a BIOS, the Xbox may still boot straight into it.

Updater writes the upper 1 MiB of the 2 MiB package to Bank 0. Your BIOS banks, their names and Loader settings stay in place. Updater rejects Recovery images and Loader packages without a valid Loader tag. If you can’t verify the download source, use a trusted local copy.

## Back up and restore

Choose **Backups → Back up the board now**. Each backup gets a new folder such as `E:\EOS Lite Backups\Backup 01`. Keep a copy off the console.

| Saved item | Restore behavior |
| --- | --- |
| `Board.eos` | Contains the bank list, file checksums and Loader settings if the board returned them. Restore replaces the current bank list and writes settings when available. |
| BIOS files | Restore checks the listed files before writing. It replaces the bank set, including a saved writable recovery BIOS. |
| `Loader.bin` | Stays separate from the bank restore and its file checks. To reinstall a tagged backup, use **Update EOS Lite → Choose a file**. |

**Restore only to the same slot layout.** A four-slot backup can pass the initial checks on a twelve-slot board and fail after writing has started. If that happens, don’t retry the restore on that layout, even if the error screen offers to try again. See [known issues](../docs/README.md#known-issues).

Keep a separate full backup in Manager. It covers all 8 MiB of flash, including the C6 firmware and Recovery application.

## Manage banks

**Bank Management** handles programming, deletion, naming, automatic boot and LED colors. **Utilities** can save one BIOS, reset Loader settings or reset bank names.

**If a bank you’ve used looks empty or the bank table times out, stop before flashing.** Check the connection, make sure the bank list is correct and verify your backups before continuing. See [known issues](../docs/README.md#known-issues).
