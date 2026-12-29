# EOS Lite roadmap

**Darkone83** · 29 December 2026 · Firmware **r0.14.3** · Manager **1.4** · Loader **0.4.0** · Recovery **0.1.0** · Updater **0.1.0**

EOS Lite is a compact ESP32-C6 modchip for the original Xbox. The current design boots a selected BIOS or the Loader, manages twelve BIOS slots, and provides an independent way back into the console after a failed Loader start.

**Darkone83 confirmed that r0.14.3 works as expected on original Xbox hardware.** The new GPIO22 Recovery pads let you request the repair application even when the normal power-on target is a BIOS. Leave them open for everyday use.

## Current baseline

| Component | Status |
| --- | --- |
| Carrier V1.1 | Waveshare ESP32-C6-Zero, 8 MiB. RN1 provides four 22 Ω LAD resistors. The updated V1.1 layout adds two Recovery pads between GPIO22 and ground. GPIO20 stays reserved for SERIRQ. Leave R1 unpopulated. |
| C6 r0.14.3 | A closed bridge selects an installed Recovery image at cold start. Restart can try the configured Loader or BIOS once. The bank layout and LPC service instructions are unchanged from r0.14.1. |
| [Web Manager](../tools/README.md#web-manager) | The [RC1 bundle](EOS-Lite-RC1-Release-Notes.md) installs over USB on erased boards or matching layouts. Repair targets one component. Backup saves the full flash locally. |
| [Desktop Manager 1.4](../tools/README.md#eos-lite-manager-14) | Local firmware and application installs, layout migration, bank selection, LED controls, full backups and restores, and individual BIOS exports. |
| Loader 0.4.0 | Implementation complete. Supports twelve slots in the console and web interfaces. |
| Recovery 0.1.0 | Darkone83 confirmed automatic entry on Xbox hardware after Bank 0 failure. The repair application can replace Loader in place or install a fallback BIOS in banks 1–4. |
| Updater 0.1.0 | **Passed testing on original Xbox hardware.** Runs from a dashboard to update Loader, manage BIOS banks and save backups to the Xbox hard drive. |

## Milestones

- Early revisions used a flying-lead harness and multiple LPC experiments. The current service loop uses CPU dedicated GPIO and direct CSR operations. PARLIO and DMA are outside the live service path.
- By r0.11.2, Darkone83 reported boots on Xbox 1.4 and a rebuilt 1.6, including launches of banks flashed through Loader's web page.
- r0.12.1 added polled Super I/O serial support. r0.13 introduced an independent Recovery image. r0.14 extended the original four slots to twelve while preserving the first four Xenium IDs.
- r0.14.1 fixed persistent fallback BIOS selection after repeated Loader failures. Xbox results included a normal boot, extended banks with 512 KiB and 1 MiB images, and automatic Recovery when Loader was missing.
- r0.14.3 uses GPIO22 for the bridge. Skip r0.14.2 because it used GPIO17, the serial RX pin.
- The recovery BIOS is a writable spare. The Recovery application occupies its own USB-only image area. Automatic repair requires that application to be installed and the C6 firmware to be operational.
- Darkone83 confirmed that Updater 0.1.0 passed testing on an original Xbox.

## Offline observations

All 43 host assertions for boot selection and Recovery passed with simulated GPIO and flash. These checks exercise the selection logic separately from the hardware test.

Separate simulated tests showed that a failed bank-table read could lead to a write and that a four-slot backup could fail partway through a twelve-slot restore. Both observations remain on record for future testing. No code changes are planned for them at this time.

## Next work

1. **Extend hardware coverage.** Use the [Recovery bridge check](README.md#recovery-bridge-check) to compare results across console revisions. Record the missing-image indication separately on a test board.
2. **Record integration results.** Track console revision, LPC rebuild, firmware and application versions, template, image size and cold or warm boot result. Exercise both bank groups, larger BIOS images, fallback persistence and repair. Keep simulated timing results separate from console observations.
3. **Check reproducible builds.** Confirm clean ESP-IDF and RXDK builds. Check the tagged packages and matching boot template, and retain the [license texts and source notices](../3rd-party/README.md) with each distribution.

## Scope

HDD-based themes, drive utilities, RTC settings and bank management remain part of Loader. X-HD, XbDiag Lite, SD storage, EOS scripting and 3D themes stay outside the Lite build. Web Manager connects a desktop browser to the C6 over USB. Loader and Recovery serve their own pages from the Xbox over the local network. C6 Wi-Fi management and SERIRQ experiments are separate future decisions.

## Further reading

See the [Updater guide](../Updater/README.md), [validation record](README.md#validation), [Recovery guide](../Recovery/README.md), [Recovery pads](../PCB/README.md#recovery-bridge) and [licensing notes](LICENSE-NOTES.md).
