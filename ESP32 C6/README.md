# EOS Lite r0.12.1

Original Xbox 1.0–1.6 · Waveshare ESP32-C6-Zero · 8 MiB · ESP-IDF 5.5.5

**Source release by Darkone83** · EOS Lite Manager **1.1** · Xbox Loader **0.3.2**

The ESP32-C6 serves boot images over LPC. Ports `0xEE` and `0xEF` control the LED and bank selection. The Xbox Loader uses `0xEC` and `0xED` to manage banks. This version adds a [polled Super I/O serial port](#serial-port-for-debugging) over USB.

[Build and flash the firmware](#build-and-flash) before setting up a new module. Supply your own BIOS or packed Loader image. The source package contains no firmware binaries, BIOS or packed Loader.

**Validation.** Darkone83 reported boot and web-flashed bank launches with r0.11.2 on Xbox 1.4 and 1.6. The [r0.12.1 replay log](review/results.txt) covers the serial interface and records four failed reads following pauses at 11 ns. Hardware validation of this revision is pending.

## Banks

Four banks share 1 MiB, as on Xenium and EOS. Recovery is separate, holds up to 1 MiB, and
works like any other bank. Nothing protects it from being replaced.

| Xenium ID (`0xEF`) | Serves |
|---|---|
| `1` | Image offset `0x180000`: the loader's boot kernel, or the BIOS that r0.7.2 and earlier served |
| `2` | Image offset `0x100000`, 512 KiB, if a loader is installed |
| `3`–`6` | Banks 1–4 at the size that was flashed |
| `7`, `8` | First and second 512 KiB of the shared space |
| `9` | All 1 MiB of the shared space |
| `A` | Image offset `0x1C0000` if a loader is installed. Otherwise, recovery |
| `D` | Recovery |

- A 512 KiB BIOS starts at bank 1 or 3. A 1 MiB BIOS uses all four.
- The bank that `0xEF` selects survives a warm reset. Turning off the
  console goes back to the power-on bank. The board knows that from a reset of 150 ms or more
  without the LPC clock.
- `0xEF` value `0` starts the onboard BIOS at the next reset. See [D0 and the onboard BIOS](#d0-and-the-onboard-bios).
- The firmware ignores a selection of an empty bank.
- If the power-on bank is empty, the firmware tries recovery, then the other banks, then ID 1.
- A 256 KiB power-on bank runs from SRAM. Other banks run from flash, with a longer WAIT.

- Recovery moved from `A` to `D`, because the loader's boot kernel uses `A` to read the end of
  the loader. The firmware converts an r0.8.0 power-on choice of recovery.

### Install the loader

Use a complete 2 MiB Xenium template and a matching packer for `default.xbe` or `EOSLite.xbe`. The EOS Lite repository's top-level `tools/eos_pack.py` uses raw LZ4 for PrometheOS 1.5.0. Templates using LZX require a matching packer. The Xbox motherboard revision does not determine compression.

To install, select the packed image in Manager or pass it to the `loader` command below. Manager checks the structure and rejects incompatible compression when it recognizes the kernel version.

**First Loader installation** writes the upper 1 MiB of the Xenium image and selects Loader for power-on. The existing BIOS banks and recovery stay in place.

**Replacing an installed Loader erases the entire board.** Manager saves an 8 MiB backup and individual BIOS files, then erases the flash and installs the firmware and new Loader. With this source package it uses the installed firmware from the backup. If the backup fails, the erase does not start. Reflash your BIOS banks and recovery individually and reconfigure their names, colors and Loader settings. A full restore also brings back the previous Loader.

### Manage banks from a PC

EOS Lite Manager runs on Windows, macOS, and Linux with Python 3.9 or later. In the `tools` folder,
start one of the following:

| System | File |
|---|---|
| Windows | `Start on Windows.bat` |
| macOS, Linux | `start-on-mac-or-linux.command` |
| Any | `python eos_lite_manager.py` |

On first use, Manager downloads missing Python packages for the requested operation. They go into
`.eos-lite-manager` in your home folder, so your other Python packages don't change. To remove them,
delete that folder.

- **macOS:** the first time, Control-click the `.command` file and select **Open**.
- **Debian and Ubuntu:** the tool can ask you to install `python3-venv` or `libxcb-cursor0`. It
  shows the command.
- **Linux:** if your user can't open the port, the tool shows the command that fixes it.

Disconnect the board from the console before you connect USB. The window finds the board. Select
**Connect**, then drop a BIOS file on the window or select **Add BIOS**.

**Board** > **Back up** saves the whole flash and each BIOS in `EOS Lite Backups` in your home folder.
**Restore** erases the board and writes `full-flash.bin` from a backup.

Run these examples from the firmware directory. Replace COM9 with your port. The CLI works without PySide6. The [build guide](#build-and-flash) explains how to prepare `firmware-files`.

```sh
python tools/eos_lite_manager.py -p COM9 list
python tools/eos_lite_manager.py -p COM9 flash bios.bin --color blue --boot
python tools/eos_lite_manager.py -p COM9 flash spare.bin --bank recovery
python tools/eos_lite_manager.py -p COM9 firmware firmware-files
python tools/eos_lite_manager.py -p COM9 loader my-packed-loader.bin
python tools/eos_lite_manager.py -p COM9 backup
python tools/eos_lite_manager.py -p COM9 restore full-flash.bin
python tools/eos_lite_manager.py -p COM9 boot loader
```

By default, the tool finds space. It fills half-used pairs first, and moves a bank if
that makes room for 512 KiB. It also removes mirroring, so a 1 MiB file that repeats one
256 KiB BIOS uses 256 KiB. When migrating a legacy BIOS, Manager saves the populated 2 MiB image and copies the legacy BIOS into bank 1 at image offsets `0x000000`–`0x03FFFF`. Keep a full backup as well.

### Choose a bank without a PC

While the console is on, hold **BOOT** on the module for about half a second. The LED shows
the color of the next filled bank for two seconds. The loader is part of the cycle and has no color. That bank starts at the next power-on.
Don't hold **BOOT** while you turn on the console, because the module then waits for a download.

## LED

1. During startup, the LED shows progress. See [LED colors](#led-colors).
2. After the BIOS loads, it shows the color of the bank.
3. The loader sets any color. Other Xbox software uses `0xEE`, where bit 0 is red,
   bit 1 is green, and bit 2 is blue. `0` turns the LED off. Both last until the next reset.

```sh
python tools/eos_lite_manager.py -p COM9 color 1 FF8000
python tools/eos_lite_manager.py -p COM9 brightness 40
```

## Reply timing

| Setting | Simulated input plus output pad delay that works |
|---|---|
| 0 | 0–10 ns |
| 1 | 5–15 ns |
| 2 | 10–25 ns |
| 3 | 20–30 ns |

Automatic mode ranks settings by average replies per attempt in saved traces. If a reset
follows an attempt that didn't load the BIOS, it tries the next one. To use one setting for every attempt, set **Launch replies this many CPU cycles early** in
`idf.py menuconfig` to that number. The default, `4`, chooses from the saved traces.

## How a read works

1. The CPU scans LAD every two cycles for `0`.
2. It samples the command, eight address nibbles, and the turnaround at fixed times.
   Each sample is within half a cycle of the middle of its valid window.
3. It checks for memory read command `4`, the sampled upper address bits and turnaround before driving WAIT.
4. It fetches the byte from SRAM or mapped flash, finds an LCLK rise, and sends READY, low, high, and `F`.

## Command ports

Write a register number to `0xEC`, then read or write its value at `0xED`. `main/commands.h`
lists the registers. Numbers 0–18 match EOS. The board refuses writes to the loader's own area.

The loader writes a bank in three steps:

1. **Stage:** it sends up to 256 KiB to SRAM, one page at a time, in chunks of 16 bytes. The
   board reports its position and a sum after each chunk, so only a bad chunk is sent again.
   The board also checks a CRC-32 of each page.
2. **Commit:** one command for each 64 KiB block. The board checks a CRC-32 of the block, then
   erases, writes, and compares by itself. It answers nothing meanwhile, and the loader stays
   off the bus.
3. **Result:** `0x06` holds the status, and `0x24` holds the reason for a refusal.

Before a launch, the loader compares a CRC-32 of what the board will serve with one of the flash.

Loader 0.3.0 and later need these commands. Older loaders still work with this firmware.

## Serial port for debugging

The C6 emulates the LPC47M152-style configuration ports and COM1 register interface used by ModXo. It forwards debug traffic through USB Serial/JTAG. This implementation uses polling. It leaves SERIRQ disabled and needs no R1.

**Live debugging is a separate setup from USB programming.** Before using a terminal with the Xbox powered, verify that the carrier can safely accept console and USB power together. USB also powers the C6. If you have not verified this, leave USB disconnected during console operation and use the [saved traces](#saved-traces) later. Do not run Manager or flash the board during live debugging.

| Port | Purpose |
|---|---|
| `0x2E`, `0x2F` | Super I/O index and data. `0x55` enters configuration mode and `0xAA` leaves it. |
| `0x3F8`–`0x3FF` | Serial port registers. The baud rate and format have no effect. |

To use it:

1. With a verified dual-power setup, start the console and open the USB serial port in a terminal. The terminal
   must set DTR, which most do. While no program has the port open, line status
   (`0x3FD`) reads `0xFF` and the other serial registers read `0`.
2. On the Xbox, wait until bit 5 of `0x3FD` is set, then write one byte to `0x3F8`:

       static void dbg_putc(char c)
       {
           __asm {
               mov dx, 3FDh
           wait_ready:
               in  al, dx
               test al, 20h
               jz  wait_ready
               mov dx, 3F8h
               mov al, c
               out dx, al
           }
       }

- The port is polled. It never raises an interrupt.
- The board holds 255 bytes. Text that is written without the check in step 2 can be lost when that
  is full.
- If the terminal stays open but stops reading, line status stays "not ready", and a kernel that
  polls it waits. If you unplug USB, the wait ends after about 40 ms.
- A warm reset changes nothing in the serial port. Turning off the console empties the buffers.
- Writing `0xAA` to `0x2E` in configuration mode also empties the buffers.
- As with ModXo, setting the baud rate sends one stray character to the PC.

These parts differ from ModXo, because the C6 needs them:

- The LPC scan fills the USB hardware buffer itself, instead of TinyUSB.
- The board detects an unplugged cable from the USB frame number.
- `0xAA` discards up to eight received bytes, so that the Xbox doesn't wait long.
- Reads that ModXo leaves undefined return `0xFF` at `0x2E` and `0x2F`, and `0` at `0x3F8`.

Also:

- Kernel debug output needs a BIOS that was built with it.
- While the console is on, opening the port can't restart the board. For the same reason,
  `esptool` can't start a download then. Turn off the console before you flash.

## Build and flash

**Disconnect the carrier from the Xbox before programming it over USB.** Open the directory containing this README in an ESP-IDF 5.5.5 terminal. Use a clean directory and the supplied defaults. In VS Code, choose **Build and Flash** or run the following commands with your port.

```sh
idf.py set-target esp32c6
idf.py build
idf.py -p COM9 flash
```

The normal firmware flash writes the bootloader, partition table and application. It preserves the bank partitions under the supplied layout. Avoid a full erase. A blank board also needs a boot image. Use Manager to install your own BIOS or packed Loader, then disconnect USB before fitting the board in the console.

### Install a local build with Manager

After `idf.py build`, create a folder named `firmware-files` outside the build directory. Copy these three files into it, side by side, keeping their filenames.

| Build output | Flash offset |
| --- | --- |
| `build/bootloader/bootloader.bin` | `0x000000` |
| `build/partition_table/partition-table.bin` | `0x008000` |
| `build/eos_lite.bin` | `0x010000` |

Choose **Install firmware…** in Manager and select that folder, or use `python tools/eos_lite_manager.py -p COM9 firmware firmware-files`. Manager checks for all three files. The ESP-IDF build directory stores them in separate subdirectories.

### Flash layout

| Partition | Start | Size | Contents |
| --- | --- | --- | --- |
| `factory` | `0x010000` | 1,536 KiB | C6 application |
| `bank_meta` | `0x190000` | 64 KiB | Bank tables and settings |
| `bank0` | `0x200000` | 2 MiB | 1 MiB for user banks followed by 1 MiB for Loader and kernel |
| `stage` | `0x400000` | 2 MiB | Recovery in the first 1 MiB and saved traces in the final 64 KiB |

## Wiring

| Signal | GPIO | 1.0–1.5 | 1.6 |
|---|---:|---|---|
| LAD0–3 | 0–3 | RN1, four individual 22 Ω series elements | Same |
| LRESET# | 5 | LPC pin 5 | Same |
| LCLK | 14 | LPC pin 1 | Same |
| Onboard LED | 8 | Startup status and bank color | Same |
| BOOT | 9 | Power-on bank selector after startup | Same |
| D0 | 18 | Wire it to the D0 point, or ground the D0 point | Leave it unconnected |
| LFRAME# | 4 | Optional | Required |
| SERIRQ | 20 | Reserved | Reserved |

- GPIO20 reaches LPC pin 16 through the optional 22 Ω resistor R1. **Leave R1 unpopulated for r0.12.1.** Firmware leaves GPIO20 undriven. RN1 on LAD0–3 remains fitted.

- The 1.6 switch isn't used. GPIO 17 can stay unconnected.
- A 1.6 needs an LPC rebuild that includes LFRAME# at pin 3 of the LPC header.
- Don't connect D0 to LFRAME#. OpenXenium installs do that on a 1.6, but this board holds D0
  low all the time, which would block the bus.

### D0 and the onboard BIOS

The board pulls D0 low from the first moments of power-up, or releases it. It never drives D0
high, so a grounded D0 point is safe.

To start the onboard BIOS, select **TSOP** in the loader. The board releases D0, turns its LED
off, and stays off the bus until you turn off the console. Warm resets keep the onboard BIOS.
If the D0 point is grounded, the console can't use its TSOP, so the screen stays blank until
you turn off the console. If no bank holds a BIOS, the board also releases D0.

### Xbox 1.6

The Xyclops chip of a 1.6 also answers BIOS reads. For each read that it answers, the board holds
LFRAME# low from the start of the address until it releases LAD. That aborts the read for the
Xyclops. The board does the same on every console, as ModXo does, so there is nothing to select.

## LED colors

Progress now outranks faults. The saved trace holds the fault details.

| Color | Meaning |
|---|---|
| Blue | Ready, but LAD never went to `0` |
| Yellow | Bus activity, but no memory read recognized |
| Azure | A read was seen, but its address or turnaround samples were wrong |
| Rose | WAIT was driven, but no reply was sent |
| White | At least one reply sent |
| Magenta | First eight configuration reads completed in order |
| Cyan, then teal | Header reads, then startup-table reads |
| Green | At least 100,000 reads served. The bank color follows. |
| Lime | LAD never returned to `F` |
| Red | Startup failed |
| Off | The onboard BIOS runs, or Xbox software turned the LED off |

No color confirms a boot.

## Saved traces

The firmware saves up to four traces per power-on, in blank space at the end of the `stage`
partition (0x5F0000). Nothing is erased. To read traces, disconnect the carrier from the
console, connect USB, and open a serial monitor. Traces print every 5 seconds
while the console is off. Saved trace reports are separate from the live Super I/O data stream.

`LFRAME#=never high` means that the console's LFRAME# signal doesn't reach GPIO 4. Check that
wire first if a 1.6 doesn't boot.

The firmware saves traces only if USB is disconnected. Leave the console on for 15 seconds.

## Known limits

- In the 11 ns post-pause replay, 1,496 of 1,500 reads succeeded. See [results](review/results.txt) for the other cases.
- LFRAME# isn't sampled, so aborts by the console aren't detected.
- The serial port and TSOP start have run only in simulation.
- The first WAIT of a Super I/O read at `0x2E` or `0x2F` arrived up to three LCLKs late in the replay.
  Serial port reads come up to two late. BIOS and bank reads didn't change.
- The Xbox WAIT limit is unmeasured. WAIT is 31 LCLKs at most from SRAM in simulation. A flash
  miss that takes 1.2 µs makes it 70 LCLKs (2.1 µs), and one of 2.1 µs makes it 100 (3 µs).
  512 KiB and 1 MiB banks haven't been tested on an Xbox.
- The firmware updates the LED only when the bus has been quiet for about 2 ms.
