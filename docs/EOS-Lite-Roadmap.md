# EOS Lite roadmap

**30 December 2026** · Firmware **r0.14.4** · Desktop Manager **1.4** · Loader **0.4.0** · Recovery **0.1.0** · Updater **0.1.0**

## Current baseline

[r0.14.4](EOS-Lite-r0.14.4-Release-Notes.md) changes how the C6 handles bank switches while Loader or Recovery starts. It keeps listening to the LPC bus while the kernel starts and saves LED updates and trace writes for later. This change targets images built with **PrometheOS 1.6.0 Xenium**.

If you’re running the [RC1 bundle](EOS-Lite-RC1-Release-Notes.md) with r0.14.3 and PrometheOS 1.5.0 Xenium, you can keep that setup. Updating just the firmware preserves your BIOS banks, settings, Loader and Recovery. The board wiring and flash layout are unchanged.

| Component | What you can do |
| --- | --- |
| [Carrier V1.1](../PCB/README.md#v11-production-files) | Use the 8 MiB Waveshare ESP32-C6-Zero with the carrier or follow the [bare-wire guide](../PCB/README.md#bare-wire-installation). Fit the four 22 Ω LAD resistors and leave R1 off. |
| [C6 firmware r0.14.4](../ESP32%20C6/README.md) | Boot Loader or a selected BIOS. Ground GPIO22 at power-on to start an installed copy of Recovery. Leave it open for normal use. |
| [Web Manager](../tools/README.md#web-manager) | Set up an erased board or one with a matching layout, repair a single component or save a full backup. Check the version shown before writing. |
| [Desktop Manager 1.4](../tools/README.md#eos-lite-manager-14) | Install local builds, migrate an older layout, manage BIOS banks and LED colors, or restore a full backup. |
| [Loader 0.4.0](../Loader/README.md) | Choose a BIOS, manage twelve slots and set startup preferences on the console or through its web interface. |
| [Recovery 0.1.0](../Recovery/README.md) | Repair Loader in place after a failed start or install a fallback BIOS in banks 1–4. |
| [Updater 0.1.0](../Updater/README.md) | Update Loader, manage banks and save backups to the Xbox hard drive from the dashboard. |

## Milestones

- **r0.14.4** delays LED updates and trace saves during startup so the C6 can catch the next bank selection.
- **r0.14.3 (RC1)** moved the [Recovery bridge](../PCB/README.md#recovery-bridge) to GPIO22. Skip r0.14.2, which used GPIO17 (serial RX).
- **r0.14.1** fixed a problem saving the fallback BIOS selection after repeated Loader failures.
- **r0.14.0** expanded the original four slots to twelve and kept the first four Xenium IDs.
- **r0.13** added the independent Recovery application. It has its own USB-only partition, separate from the writable recovery BIOS.
- **r0.12.1** added polled Super I/O serial support.
- **r0.11.2** ran on an Xbox 1.4 and a rebuilt 1.6 without a manual revision switch.

## Offline observations

If the bank list times out or a populated bank looks empty, stop before flashing. Restore backups only to the same slot layout. See [known issues](README.md#known-issues) for the two cases that can lead to partial writes.

## Next work

1. Check cold starts and warm resets with Loader and Recovery packed from both Xenium templates. Compare r0.14.4 with the RC1 baseline and note the Xbox revision and LPC rebuild.
2. Run the [Recovery bridge check](README.md#recovery-bridge-check) across console revisions, including a board without a Recovery image installed.
3. Check all twelve slots with 256 KiB, 512 KiB and 1 MiB images. Verify that a fallback BIOS stays selected after power cycling and that repairing Loader preserves the banks.
4. Repeat the ESP-IDF and RXDK builds, verify the product tags and minimum firmware, and retain the [license texts and source notices](../3rd-party/README.md) with each distribution.

## Scope

The C6 handles LPC reads with dedicated GPIO and direct CSR operations. Loader handles hard drive themes, drive utilities, RTC settings and BIOS banks. X-HD, XbDiag Lite, SD storage, EOS scripting and 3D themes remain outside the Lite build.

Web Manager uses USB. Loader and Recovery serve their own pages from the Xbox over the local network. C6 Wi-Fi management and SERIRQ support remain open questions.

## Further reading

See [hardware coverage](README.md#validation), the [packer compatibility table](../tools/README.md#loader-packaging) and [licensing notes](LICENSE-NOTES.md).
