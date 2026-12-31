# EOS Lite documentation

Firmware **r0.14.4** · Manager **1.5** · Loader **0.4.1** · Recovery **0.2.0** · Updater **0.2.0**

| I want to… | Guide |
| --- | --- |
| Update Loader without reflashing BIOS banks or share backups between Xbox and PC | [December 30 release notes](EOS-Lite-2026-12-30-Release-Notes.md) |
| Update from r0.14.3 or use PrometheOS 1.6.0 Xenium | [r0.14.4 release notes and upgrade steps](EOS-Lite-r0.14.4-Release-Notes.md) |
| Read the RC1 overview and choose an installation method | [RC1 release notes](EOS-Lite-RC1-Release-Notes.md) |
| Stage a new board, repair one component or save a full USB backup | [Open Web Manager](https://darkone83.dev/EOSLite/) · [Web Manager guide](../tools/README.md#web-manager) |
| See what changed and upgrade from r0.12.1 | [r0.14.3 release notes](EOS-Lite-r0.14.3-Release-Notes.md) |
| Wire the module or check the Xbox 1.6 rebuild | [Bare-wire guide](../PCB/README.md#bare-wire-installation) · [Carrier PCB](../PCB/README.md) |
| Build the C6 image or inspect flash offsets | [Build and flash](../ESP32%20C6/README.md#build-and-flash) · [Layout](../ESP32%20C6/README.md#flash-layout) |
| Compare update choices or restore a full flash backup | [Desktop Manager and Xbox update options](../tools/README.md#backups-and-loader-updates) |
| Replace Loader from a dashboard or back up banks to the Xbox hard drive | [Updater](../Updater/README.md) |
| Build and pack Xbox applications | [Loader](../Loader/README.md) · [Recovery](../Recovery/README.md) · [Packers](../tools/README.md#loader-packaging) |
| Force Recovery at power-on | [V1.1 pad location](../PCB/README.md#recovery-bridge) · [Entry and exit](../Recovery/README.md#enter-recovery) |
| Repair Bank 0 or install a fallback BIOS | [Recovery procedure](../Recovery/README.md#repair-the-loader) |
| Understand a rainbow or other LED color | [LED guide](../ESP32%20C6/README.md#led-colors) |
| Read LPC traces or debug a serial-enabled BIOS | [Saved traces](../ESP32%20C6/README.md#saved-traces) · [Serial](../ESP32%20C6/README.md#serial-port-for-debugging) |
| Check compatibility or troubleshoot a problem | [Xbox hardware](#xbox-hardware) · [Known issues](#known-issues) · [Recovery bridge check](#recovery-bridge-check) |
| See what’s planned and check the license terms | [Roadmap](EOS-Lite-Roadmap.md) · [Notices](LICENSE-NOTES.md) |

## Known issues

### Offline observations

These issues surfaced in simulations.

- **The bank list can’t be read.** Loader 0.4.1 and Updater 0.2.0 stop before writing and mark the banks **NOT READ**. If the board has no bank list but the banks hold data, they stop once and explain. Repeat the action to start a new list, or restore a backup first. Loader 0.4.0 and Updater 0.1.0 can start a write before reporting the failed read, so stop if a bank that you’ve used looks empty.
- **Restoring a backup from a different slot layout.** Updater 0.2.0 restores a four-slot backup on a twelve-slot board and leaves banks 5–12 in place. If a twelve-slot backup uses banks 5–12, it doesn’t restore on a four-slot board. Updater 0.1.0 can fail after writing has started, so use it only with matching layouts.
- **LPC reads after a pause.** At 11 ns, the [simulated bus](../ESP32%20C6/review/results.txt) missed three synchronizations and returned one wrong byte in 1,500 reads. All 1,500 reads succeeded at both 2 ns and 5 ns after a pause, and at steady delays of 2, 5, 8 and 11 ns. These figures describe simulated reads. They don’t tell you how often a console will boot.

### Operating limits

- **Loader hangs after startup.** The first command from Loader tells the firmware that Loader is running. If it hangs later, hold BOOT for five seconds or use the [Recovery bridge](../PCB/README.md#recovery-bridge) at the next cold start. Recovery 0.2.0 can install a fallback BIOS in any of the twelve banks. Recovery 0.1.0 is limited to banks 1–4.
- **USB power.** Disconnect the board from the Xbox before programming over USB. Only use [live COM1 debugging](../ESP32%20C6/README.md#serial-port-for-debugging) if you’ve verified that your setup can handle both power sources. Keep SERIRQ disabled and leave R1 off the board.

## Validation

### Xbox hardware

The [December 30 update](EOS-Lite-2026-12-30-Release-Notes.md) was tested on original Xbox hardware with firmware r0.14.4. Earlier hardware tests covered RC1 firmware r0.14.3 and Updater 0.1.0.

Earlier versions also booted into Recovery automatically after a Bank 0 failure.

| Firmware | What worked on the Xbox |
| --- | --- |
| r0.14.1 | Normal startup and launching 512 KiB and 1 MiB BIOS images from banks 5–12. |
| r0.11.2 | Tested on an Xbox 1.4 and a 1.6 with a rebuilt LPC port. Both worked without a revision switch. Checks included programming banks through Loader’s web interface. |

Coverage is still incomplete for individual Xbox revisions, the GPIO22 bridge, polled serial, TSOP handoff and Loader 0.4.1 across all twelve slots.

### Recovery bridge check

To check the bridge on your board, [install Recovery](../Recovery/README.md#build-and-install) and select a working BIOS. **Unplug the Xbox and disconnect USB before opening or closing the [bridge](../PCB/README.md#recovery-bridge).**

| What to do | What should happen |
| --- | --- |
| Start the Xbox with the pads open. | Your selected BIOS starts. |
| Close the bridge and cold boot. | Recovery starts instead of the selected BIOS. |
| Choose **Restart** in Recovery. | Your configured boot target starts once. |
| Cold boot again with the bridge still closed. | Recovery starts again. |
| Reopen the bridge and cold boot. | Your normal boot selection resumes. |

If you run into trouble, include your Xbox revision, firmware version, selected image and the step that failed when you report it.

### Host checks

<details>
<summary>Firmware, backup and packaging checks using local files and simulated hardware</summary>

| Check | Result |
| --- | --- |
| r0.14.3 boot selection | All 43 checks passed with simulated flash and GPIO. They covered forced entry, missing images or metadata, BOOT requests, failure thresholds and one-time restarts. The simulation supplied the bridge state directly, so it couldn’t check the physical pin or LED. |
| r0.14.3 firmware package | The application reports 0.14.3 and ESP-IDF 5.5.5. Bootloader and application checksums and embedded SHA-256 digests matched. All nine partitions match [partitions.csv](../ESP32%20C6/partitions.csv). |
| Manager upgrade | Moving an 8 MiB file from r0.12.1 to r0.14.1 preserved the four original banks, Loader, recovery BIOS and startup choice. |
| Bank layout | All twelve 256 KiB images read back correctly at their expected offsets. The 1 MiB spare BIOS, Loader and Recovery each occupied a separate region. |
| Backup and restore | A full restore matched the original flash byte for byte. Manager 1.5 replaced Loader in place without changing any other byte. A clean install put back the banks, names, colors, settings and startup choice. Interrupting either operation at every write left a board that Manager could finish restoring. |
| Automatic Recovery | Three late failures or twelve early failures triggered Recovery. After a normal restart and a quiet interval, the cleared score survived two simulated power cycles. |
| Packaging | Manager read both tagged LZ4 images. The extracted Loader and Recovery files matched the inputs. Changing payload bytes broke the tag checksum. Windows LZX compression still needs a separate check. |
| Updater image check | Updater accepted a synthetic LZ4 Loader tagged 0.4.0 with simulated firmware 0.14.1. |
| Updater restore | Updater 0.2.0 restored matching layouts, and a four-slot backup on a twelve-slot board. Power cuts during the restore never lost banks 5–12. A twelve-slot backup stopped before writing on a four-slot board. Updater and Manager restored each other’s backups. |
| LPC timing | The r0.12.1 and r0.14.1 images shared the same 10,244-byte service routine. The r0.14.3 archive reused the r0.14.1 log, including the 20,000 consecutive reads. The [current replay log](../ESP32%20C6/review/results.txt) covers r0.14.4. |

</details>

### Repeat the LPC checks

To check your own build, open the firmware directory in an ESP-IDF 5.5.5 terminal with the ESP32-C6 target selected.

```sh
python -m pip install pyelftools unicorn==2.1.4
idf.py build
python review/release_path.py build/eos_lite.elf
python review/replay.py build/eos_lite.elf
```

[release_path.py](../ESP32%20C6/review/release_path.py) checks the disassembly for calls into flash when the board releases reset. [replay.py](../ESP32%20C6/review/replay.py) runs the linked code against a simulated LPC host.
