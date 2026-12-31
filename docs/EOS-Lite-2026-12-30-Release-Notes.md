# EOS Lite release notes — December 30, 2026

With **Desktop Manager 1.5**, you can update Loader over USB without reflashing your BIOS banks. Your bank names, LED colors, settings and startup choice stay intact.

**Already on r0.14.4?** You can skip the firmware flash. Loader and Recovery images built with PrometheOS 1.6.0 Xenium require r0.14.4 or newer. If you’re staying on RC1 (r0.14.3), use the PrometheOS 1.5.0 Xenium builds.

## Updating Loader

Before connecting USB, disconnect the board from the Xbox. Save a full **8 MiB backup** in Desktop Manager. Unplug USB before reconnecting the board to the Xbox.

**From your PC**, choose **Board → EOS Lite Loader → Update**. Manager backs up the board, then writes and verifies only Loader. **Clean install** still erases the board.

**From your Xbox**, open **Updater 0.2.0** and select **Update EOS Lite → Choose a file**. Pick a tagged 2 MiB Loader image. The default is **Back up, then install**. If the backup fails, Updater stops before writing.

If you want to remove Loader, boot your chosen BIOS once to make sure it works. Then use **Board → EOS Lite Loader → Remove**. Your banks, settings and Recovery app stay in place.

## Sharing backups between Xbox and PC

Desktop Manager can restore a single BIOS from an Xbox backup. On the Xbox, Updater can restore banks, Loader settings or both from a PC backup.

Copy the PC backup folder to `E:\EOS Lite Backups\` on the Xbox. Use `Backup 01` as the folder name, replacing `01` with an unused two-digit number.

- **Four slots to twelve** — Updater keeps banks 5–12 intact and replaces banks 1–4 and the writable recovery BIOS.
- **Twelve slots to four** — Updater stops before writing if the backup uses any bank above 4.

## Bank protection and Recovery

**Loader 0.4.1** and **Updater 0.2.0** display **NOT READ** and block bank writes if they can’t read the bank list. If the list is missing but the banks still hold data, check your backup first. Repeating the action creates a new list.

**Recovery 0.2.0** can install a fallback BIOS in any of the twelve slots on the extended layout. During Loader repairs, it rejects images tagged as Recovery and files with a bad checksum. It also warns you if Loader needs newer firmware.

To install Recovery, use **Board → Recovery mode**. If you drop a file onto Manager 1.5, it recognizes tagged Recovery images but treats untagged images as Loader. Older versions treat both as Loader.
