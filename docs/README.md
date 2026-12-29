# EOS Lite documentation

**Darkone83** · 29 December 2026 · Firmware **r0.14.3** · Manager **1.4** · Loader **0.4.0** · Recovery **0.1.0** · Updater **0.1.0**

| I want to… | Guide |
| --- | --- |
| Read the RC1 overview and choose an installation method | [RC1 release notes](EOS-Lite-RC1-Release-Notes.md) |
| Stage a new board, repair one component or save a full USB backup | [Open Web Manager](https://darkone83.dev/EOSLite/) · [Web Manager guide](../tools/README.md#web-manager) |
| See what changed and upgrade from r0.12.1 | [r0.14.3 release notes](EOS-Lite-r0.14.3-Release-Notes.md) |
| Check carrier orientation, motherboard revision or the 1.6 rebuild | [Carrier](../PCB/README.md) |
| Build the C6 image or inspect flash offsets | [Build and flash](../ESP32%20C6/README.md#build-and-flash) · [Layout](../ESP32%20C6/README.md#flash-layout) |
| Compare update choices or restore a full flash backup | [Desktop Manager and Xbox update options](../tools/README.md#backups-and-loader-updates) |
| Replace Loader from a dashboard or back up banks to the Xbox hard drive | [Updater](../Updater/README.md) |
| Build and pack Xbox applications | [Loader](../Loader/README.md) · [Recovery](../Recovery/README.md) · [Packers](../tools/README.md#loader-packaging) |
| Force Recovery at power-on | [V1.1 pad location](../PCB/README.md#recovery-bridge) · [Entry and exit](../Recovery/README.md#enter-recovery) |
| Repair Bank 0 or install a fallback BIOS | [Recovery procedure](../Recovery/README.md#repair-the-loader) |
| Understand a rainbow or other LED color | [LED guide](../ESP32%20C6/README.md#led-colors) |
| Read LPC traces or debug a serial-enabled BIOS | [Saved traces](../ESP32%20C6/README.md#saved-traces) · [Serial](../ESP32%20C6/README.md#serial-port-for-debugging) |
| Review current scope, unresolved work and licensing | [Roadmap](EOS-Lite-Roadmap.md) · [Notices](LICENSE-NOTES.md) |

## Validation

### Xbox hardware

**Firmware r0.14.3 passed testing on original Xbox hardware.** Darkone83 confirmed on 29 December 2026 that it works as expected. This is an overall result for the tested setup. Individual console revisions and bridge scenarios were not reported separately.

**Updater 0.1.0 passed testing on original Xbox hardware.** Darkone83 confirmed the result. The bank-table and restore observations below came from separate host tests.

Darkone83 confirmed automatic Recovery on Xbox hardware after Bank 0 failed. The r0.14.1 results also include normal boot and 512 KiB and 1 MiB BIOS launches in the extended bank group. Earlier r0.11.2 testing covered Xbox 1.4 and a rebuilt 1.6, including banks programmed through Loader's web interface. No manual revision switch was needed. The earlier results apply to those builds and installations. Loader 0.4.0 is complete in source. A full console test of that version across all twelve slots has yet to be recorded.

### Recovery bridge check

Use this procedure to record results on another installation. Install [Recovery](../Recovery/README.md#build-and-install) first. Always disconnect console power and USB before changing the [bridge](../PCB/README.md#recovery-bridge).

| Check | Expected result |
| --- | --- |
| Cold start with the pads open and a working BIOS selected | The selected BIOS starts. |
| Cold start with the pads closed | Recovery starts ahead of the selected BIOS. |
| Choose **Restart** inside Recovery | The configured boot target starts once. |
| Cold start again with the pads still closed | Recovery starts again. |
| Reopen the pads and perform a cold start | The normal boot selection resumes. |

Record the console revision, firmware, selected image and result for each run.

### Host checks

| Check | Evidence |
| --- | --- |
| r0.14.3 boot selection | 43 assertions passed with the supplied `banks.c` and `recovery.c` on a host using simulated flash and GPIO. Cases included forced entry, absent Recovery, missing bank metadata, BOOT requests, failure thresholds and a one-time restart into Loader or a selected BIOS. This test supplied the bridge state directly. It did not exercise the physical pin or LED. |
| r0.14.3 firmware package | The application reports 0.14.3 and ESP-IDF 5.5.5. The bootloader and application checksums and embedded SHA-256 digests verified. All nine partition entries match [partitions.csv](../ESP32%20C6/partitions.csv). |
| Manager upgrade | With synthetic data in an 8 MiB file, upgrading r0.12.1 to r0.14.1 preserved the original four banks, Loader, recovery BIOS and power-on choice. |
| Bank layout | Each of twelve unique 256 KiB payloads matched its expected offset and readback. A 1 MiB spare BIOS and separate mock Loader and Recovery images occupied their own regions. |
| Backup and restore | A complete restore matched the original flash byte for byte. In a separate Manager Loader replacement test, all user banks and the spare BIOS were erased. The recognized rescue image was preserved. |
| Automatic entry and exit | A host test of the firmware recovery state machine with emulated flash reached the threshold after three late failures or twelve early failures. The normal restart path persisted a cleared score across two simulated power cycles after a quiet interval. |
| Packaging | Synthetic LZ4 Loader and Recovery payloads round-tripped with the expected product tags. Changed payload bytes invalidated the tag checksum. Manager read both images. Windows LZX packaging requires separate testing. |
| Updater image check | The Updater image checker accepted a synthetic LZ4 Loader tagged 0.4.0 with simulated firmware 0.14.1. |
| Updater restore | With simulated storage and the r0.14.1 table checks, 4 → 4 and 12 → 12 restores passed. A 4 → 12 restore passed preflight, cleared the bank 5 entry, wrote 256 KiB to bank 1 and then failed. A 12 → 4 restore with bank 5 populated stopped before writing. |
| LPC path | The 10,244-byte service routine matched in the supplied r0.12.1 and r0.14.1 firmware images. The [replay log](../ESP32%20C6/review/results.txt) packaged with r0.14.3 is identical to the r0.14.1 log. Its 20,000 consecutive reads and the pause losses below are historical results. A fresh replay requires the new ELF. |

The host checks used simulated hardware or local files. The Xbox results are recorded separately above.

### Repeat the LPC checks

In the firmware directory with the ESP-IDF 5.5.5 environment active, run the following after selecting the ESP32-C6 target.

```sh
python -m pip install pyelftools unicorn==2.1.4
idf.py build
python review/release_path.py build/eos_lite.elf
python review/replay.py build/eos_lite.elf
```

[release_path.py](../ESP32%20C6/review/release_path.py) inspects disassembly for calls from the reset-release path into flash. It does not measure timing. [replay.py](../ESP32%20C6/review/replay.py) exercises linked code with a simulated LPC host.

## Known issues

### Offline observations

- **Loader and Updater table read failures.** In a host test with unavailable metadata reads and a mock writable backend, [Bank_Flash](../Loader/EOS/eos_bank.cpp) invoked the image writer once before [Desc_Save](../Loader/EOS/eos_descriptor.cpp) returned a timeout. In a separate host test of [Updater bank programming](../Updater/EOS/eos_bank.cpp), a 256 KiB bank 1 request also reached one simulated write before returning a timeout. No physical board was written. If populated banks unexpectedly look empty, stop, check the connection and confirm the table before programming.
- **Updater restore across layouts.** Use backups only on the same slot layout. A four-slot backup contains a blank second table page. [Restore](../Updater/EOS/upd_backup.cpp) can write BIOS data before [the firmware](../ESP32%20C6/main/banks.c) rejects that page on a twelve-slot board. The saved Loader file is separate from the bank restore. See [backup contents](../Updater/README.md#back-up-and-restore).
- **Reads after a pause.** The supplied log shows 1,500 successful reads at each steady delay of 2, 5, 8 and 11 ns. After pauses, the 2 and 5 ns cases each passed 1,500 reads. At 11 ns, 1,496 of 1,500 passed, with three missed synchronizations and one wrong byte. The replay marks these sweeps as informational. These counts do not predict the probability of a console boot.

### Operating limits

- **Recovery boundary.** Firmware treats the first processed Loader command as a sign of life. If Loader hangs later, use the five-second BOOT hold or the GPIO22 bridge on the next cold start. Recovery 0.1.0 installs BIOS images in banks 1–4 only.
- **Power and serial.** Use USB programming with the carrier disconnected from the console. Live polled COM1 debugging requires verified dual-power behavior. Keep SERIRQ disabled and R1 unpopulated.
