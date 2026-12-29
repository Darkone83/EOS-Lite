# EOS Lite documentation

**ESP32-C6 r0.12.1** · **Manager 1.1** · **Loader 0.3.2**

| Task | Guide |
| --- | --- |
| Check the carrier revision and 1.6 rebuild | [Carrier](../PCB/README.md) |
| Install the firmware or add a BIOS | [EOS Lite Manager](../tools/README.md) |
| Build the Xbox application and pack the XBE | [Loader](../Loader/README.md) |
| Check bank IDs, GPIO assignments and the flash layout | [Firmware](../ESP32%20C6/README.md) |
| Interpret the RGB indicator | [LED colors](../ESP32%20C6/README.md#led-colors) |
| Troubleshoot a boot after disconnecting the Xbox | [Saved traces](../ESP32%20C6/README.md#saved-traces) |
| Capture polled Super I/O debug output | [Serial port](../ESP32%20C6/README.md#serial-port-for-debugging) |
| Back up or update Loader | [Backup guide](../tools/README.md#backups-and-loader-updates) |
| Follow remaining work | [Roadmap](EOS-Lite-Roadmap.md) |
| Review source and asset credits | [Licensing notes](LICENSE-NOTES.md) |

## Validation

### Xbox hardware

Darkone83 reported successful boot on Xbox 1.4 and a rebuilt 1.6 with r0.11.2, including banks flashed through the Loader web interface. No manual revision switch was required. These reports cover those installations. Confirm the Xbox actually starts the selected image. LED milestones count events observed by the C6.

**r0.12.1 hardware checks remain open.** Verify boot, polled COM1 traffic and cable removal on a power-verified setup. TSOP selection, larger banks, repeated cold boots and warm resets also need console results. The firmware leaves SERIRQ disabled.

### Reproducible software checks

The [r0.12.1 results](../ESP32%20C6/review/results.txt) came from a simulated host. An independent check assembled the service loop from `main/stream.S`, matched its 10,244 bytes to the supplied development image and reproduced the replay log byte for byte. This check covers the service routine. It does not replace a full ESP-IDF build or a console test.

To repeat the [replay](../ESP32%20C6/review/replay.py) after building from source, use the ESP-IDF 5.5.5 environment in the firmware directory.

```sh
python -m pip install pyelftools unicorn==2.1.4
idf.py build
python review/replay.py build/eos_lite.elf
```

| Check | Result |
| --- | --- |
| Consecutive offsets | 20,000 of 20,000 reads succeeded |
| Steady reads at 2, 5, 8 and 11 ns host output delay | 1,500 of 1,500 at each delay |
| First read after pauses at 2 and 5 ns | 1,500 of 1,500 at each delay |
| First read after pauses at 11 ns | 1,496 of 1,500 succeeded. Three missed synchronization and one returned a wrong byte. |
| Page transfers with 0, 1, 3 and 20 gap clocks | 526 of 526 operations per case |
| Serial interface | Open and closed ports, 3,000 polled bytes, 200 bytes from the PC, a stalled reader, cable removal and buffer clearing passed in simulation. |
| Manager and LZ4 packer | Synthetic payload round trip and file-backed bank operations passed |
| Loader project | All 89 source, header and media references resolved. RXDK build and console testing are separate checks. |

The replay treats the pause sweeps as informational, so its final PASS coexists with the four losses. The simulated rates describe that workload. They do not estimate the probability of an Xbox boot failure.

Manager 1.1 ran in file mode against an 8 MiB image with generated test data. The checks covered an external firmware folder, mirrored BIOS handling, recovery, bank names and colors, first Loader installation, firmware-only update, Loader replacement, backup and byte-for-byte full restore. The packer reproduced its input after unpacking. These tests do not measure USB or LPC electrical behavior.
