# EOS Lite roadmap

**Darkone83** · Current baseline **ESP32-C6 r0.12.1 / Manager 1.1 / Loader 0.3.2**

EOS Lite focuses on booting the original Xbox, managing BIOS banks and making the selected bank visible. The same ESP32-C6 firmware supports earlier installations and a rebuilt 1.6 LPC header without a revision switch.

## Hardware results through r0.11.2

- Boot a BIOS over LPC and start EOS Lite Loader. Switchless 1.6 boot has been confirmed.
- Manage four shared BIOS slots and a separate recovery bank. Select the power-on bank or launch another bank through a warm reset.
- Program, name and delete banks in the Xbox Loader or the PC Manager. Set LED colors and brightness.
- Use the onboard RGB LED for startup progress and bank indication. Use BOOT after startup to choose the next power-on bank.

See [validation](README.md#validation) for the scope of the hardware reports and the host-side checks.

## Added in this release

- Firmware r0.12.1 emulates the Super I/O configuration ports and a polled COM1 interface. The [simulation results](README.md#validation) include serial traffic, backpressure and USB disconnects. Confirm on hardware with a debug-enabled BIOS and verified power isolation.
- Manager 1.1 provides Windows and macOS/Linux launchers, full-flash backup and restore, and individual bank exports. [Replacing an installed Loader erases flash after backup](../tools/README.md#backups-and-loader-updates).
- The [source distribution](../ESP32%20C6/README.md#build-and-flash) uses local ESP-IDF builds. Manager can install the three output files from a separate folder.

## Carrier revision

The [V1.1 schematic and assembly files](../PCB/README.md) retain RN1 and omit RN2 and the revision switch. GPIO20 routes to LPC pin 16 through optional R1. Leave R1 unpopulated for this release. SERIRQ remains a future experiment. The earlier prototype is in `PCB/devel/`.

## Before public release

1. **Hardware package.** Cross-check the fabrication layers against the current schematic and assembly exports. Confirm the revised assembly on earlier hardware and a rebuilt 1.6 before marking the board ready for production.
2. **Repeatability.** Record cold boots, warm bank changes and onboard BIOS selection where supported. Include motherboard revision, LPC rebuild, D0 wiring, BIOS size and outcome. Investigate the post-pause replay losses separately from hardware results.
3. **Bank integrity.** Keep a known backup and verify readback for 256 KiB, 512 KiB and 1 MiB images, relocation, recovery writes and upgrades. Document recovery after an interrupted block commit.
4. **Release packaging.** Confirm a clean RXDK build, a matching template and packer, and installation using the documented Manager workflow. Review [third-party source and asset terms](LICENSE-NOTES.md) before publishing.

## Scope

HDD themes, file management, drive utilities and optional RTC support stay with the Xbox application. X-HD, XbDiag Lite, SD features, EOS scripts and the 3D theme remain outside the Lite build. The current release targets the Waveshare ESP32-C6-Zero. Other processors, wireless management and browser flashing are outside this release.
