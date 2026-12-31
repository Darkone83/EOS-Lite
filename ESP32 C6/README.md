# EOS Lite firmware r0.14.4

**Darkone83** · Waveshare ESP32-C6-Zero · 8 MiB · ESP-IDF 5.5.5

The ESP32-C6 serves boot images to the Xbox over the LPC bus. It supports the Xenium LED and bank ports (`0xEE` and `0xEF`), EOS command ports (`0xEC` and `0xED`) and a polled Super I/O serial port.

**Updating from r0.14.3?** Follow the [r0.14.4 firmware update guide](../docs/EOS-Lite-r0.14.4-Release-Notes.md). Keep your existing Loader, Recovery and BIOS banks. The flash layout hasn’t changed.

**Building from source?** [Build and flash the firmware](#build-and-flash), then install your images with [Desktop Manager 1.4](../tools/README.md#eos-lite-manager-14).

r0.14.4 keeps the LPC bus active while Loader or Recovery starts. It delays LED updates and trace saves so the C6 can catch the kernel’s next bank selection. This change targets a startup issue with the Xenium build of PrometheOS 1.6.0. [Xbox hardware testing is still pending for r0.14.4](../docs/README.md#validation).

The [RC1 bundle](../docs/EOS-Lite-RC1-Release-Notes.md) ships with r0.14.3. Use [Web Manager](../tools/README.md#web-manager) on an erased board or one with a matching layout. If you’re upgrading from r0.12.1, follow the [desktop migration steps](../docs/EOS-Lite-r0.14.3-Release-Notes.md#upgrade-from-r0121).

r0.14.3 and r0.14.4 both use GPIO22 for the [Recovery bridge](../PCB/README.md#recovery-bridge) and keep the r0.14.1 bank layout. Leave the bridge open for normal use. Skip r0.14.2, which used GPIO17 (serial RX) for Recovery.

## Banks

You have twelve 256 KiB BIOS slots (3 MiB total) and a separate 1 MiB recovery bank.

- **Banks 1–4** share 1 MiB, as on Xenium and EOS, and keep their Xenium IDs.
- **Banks 5–12** share 2 MiB. They need r0.14.0 or later.
- **The recovery bank** holds up to 1 MiB and works like any other bank. Xbox software can replace this BIOS.

| Xenium ID (`0xEF`) | Serves |
|---|---|
| `1` | Image offset `0x180000`: the loader's boot kernel, or the BIOS that r0.7.2 and earlier served |
| `2` | Image offset `0x100000`, 512 KiB, if a loader is installed |
| `3`–`6` | Banks 1–4 at the size that was flashed |
| `7`, `8` | First and second 512 KiB of the shared space |
| `9` | All 1 MiB of the shared space |
| `A` | Image offset `0x1C0000` if a loader is installed. Otherwise, recovery |
| `D` | Recovery |
| `E` | One of banks 5–12, see [Command ports](#command-ports) |

- A 512 KiB BIOS starts at bank 1, 3, 5, 7, 9, or 11. A 1 MiB BIOS starts at bank 1, 5, or 9.
- [Loader 0.4.0](../Loader/README.md) and Manager 1.4 support all twelve slots. Loader 0.3.2 and earlier list only banks 1–4 and the spare recovery BIOS.
- A warm reset keeps the bank selected through `0xEF`. After a power cycle, the board returns to your power-on bank. It detects a power cycle when reset lasts at least 150 ms without the LPC clock.
- `0xEF` value `0` starts the onboard BIOS at the next reset. See [D0 and the onboard BIOS](#d0-and-the-onboard-bios).
- Selecting an empty bank has no effect.
- If the selected bank is unavailable, the firmware checks the spare recovery BIOS, banks 1–4, ID 1 and then banks 5–12. Recovery mode has its own selection rules below.
- A 256 KiB power-on bank runs from SRAM. Other banks run from flash, with a longer WAIT.

- Loader uses `A` to read the end of its image. If you selected the recovery BIOS at power-on in r0.8.0, the firmware moves that selection to `D`.

### Recovery mode

The [Recovery application](../Recovery/README.md) boots from the USB-only `rescue` partition at `0x700000`. The board can map this image to the same boot IDs as Loader. The writable recovery BIOS uses ID `D` and occupies a separate partition.

| Condition | Action with a Recovery image installed |
| --- | --- |
| GPIO22 grounded at power-on | Start Recovery before checking the BOOT request, Loader state or failure count. A BIOS selection does not bypass the bridge. |
| BOOT held for five seconds on a running console | Request Recovery on the next power cycle. The LED shows a rainbow. A red indication after the hold means no image was found. |
| Loader selected, but the Loader header is absent after a failed install | Enter Recovery on power-up. |
| Kernel reached 50,000 served reads, then reset or no application command within 30 seconds | Add eight failure points. Three such failures reach the 24-point threshold. |
| Earlier failure after reads began | Add two points. Twelve such failures reach the same threshold. |
| No ordinary image can start | Try Recovery. |

**Bridge behavior.** The [GPIO input](main/transport.c) uses an internal pull-up. Initialization allows 100 µs for the line to settle. All 64 samples must read low to request Recovery. Leave the pads open in normal use. The [power-on logic](main/recovery.c) samples the bridge before selecting the image.

**Restart** in Recovery lets the board try its configured Loader or BIOS once. The next cold start checks the bridge again. A BOOT request can be canceled in software, but a closed bridge keeps priority. Power down and disconnect USB before opening or closing it. Without a usable Recovery image the firmware tries the normal boot targets. If one is available, the firmware requests a red warning until ten seconds after power-on. The LED can stay unchanged while Loader starts.

The [failure counter](main/recovery.c) accepts mixed failures and counts each attempt once. For a normal Loader start, the first processed application command marks Loader alive. A later hang may require manual entry. A boot image that never sends EOS commands can be mistaken for a failed Loader.

After repeated Loader failures, use **Restart** in Recovery to try a normal boot. Firmware r0.14.1 fixed an issue that could prevent a BIOS selected in Recovery from staying selected after a cold start. When installing a fallback BIOS, select **Start this BIOS at power-on**, choose **Restart** and allow the BIOS to settle. The firmware saves the cleared score during a quiet interval. A Loader repair also clears the score. Holding BOOT again for five seconds cancels a pending request or clears the failed-start state. A missing Loader will still require repair.

### Install the loader

Use the [Loader guide](../Loader/README.md) to build and pack the correct 2 MiB image for your template. First installation writes its upper 1 MiB and selects Loader. To replace Loader without clearing the user banks, install it from [Recovery](../Recovery/README.md#repair-the-loader). Desktop Manager's Loader replacement process backs up and erases the entire board.

### Manage banks from a PC

Use the [Desktop Manager commands and backup guide](../tools/README.md#usb-programming). Always disconnect the carrier from the Xbox before USB programming. Select **Board → Recovery mode** to install a locally packed Recovery application. Desktop Manager treats a dropped 2 MiB file as Loader.

A firmware-only update writes the bootloader, partition table and application. Include the new [partition table](partitions.csv) for the `more`, `trace` and `rescue` regions. Back up the previous flash before migrating. Use Manager 1.4 with this layout.

### Choose a bank without a PC

With the console running, press **BOOT** for about half a second and release it. The LED shows the next occupied bank’s color for two seconds. Each press advances the selection. Loader is also in the cycle and has no color. Your selection takes effect the next time you power on.

Holding **BOOT** while you turn on the console puts the module in download mode.

## LED

1. During startup, the LED shows progress. See [LED colors](#led-colors).
2. After the BIOS loads, it shows the color of the bank.
3. The loader sets any color. Other Xbox software uses `0xEE`, where bit 0 is red,
   bit 1 is green, and bit 2 is blue. `0` turns the LED off. Both last until the next reset.

    python tools/eos_lite_manager.py -p COM9 color 1 FF8000
    python tools/eos_lite_manager.py -p COM9 brightness 40

## Reply timing

| Setting | Simulated input plus output pad delay that works |
|---|---|
| 0 | 0–10 ns |
| 1 | 5–15 ns |
| 2 | 10–25 ns |
| 3 | 20–30 ns |

Leave **Launch replies this many CPU cycles early** at `4` in `idf.py menuconfig` for automatic timing. To lock the timing, choose a setting from the table.

Automatic timing starts with the setting that served the most reads in saved traces. After a failed boot and reset, the firmware moves to the next attempt. It tries new settings before those that have always failed. A previously successful setting gets two tries in a row and another try after each alternative.

## How a read works

1. The CPU scans LAD every two cycles for `0`.
2. It samples the command, eight address nibbles, and the turnaround at fixed times.
   Each sample is within half a cycle of the middle of its valid window.
3. It drives WAIT only if the command is `4` and A31–A24 and the turnaround are all `F`.
4. It fetches the byte from the selected SRAM or flash window, finds an LCLK rise, and sends READY, low, high, and `F`.

## Command ports

Write a register number to `0xEC`, then read or write its value at `0xED`. `main/commands.h`
lists the registers. Numbers 0–18 match EOS.

ID `B` is the loader area, image offsets `0x100000`–`0x1FFFFF`, for flash commands only. To update
the loader, erase its first 64 KiB block, write the other blocks, and write the first block last.
If the power fails before that, the board starts recovery mode. The recovery mode area has no ID.

Banks 5–12 share ID `E`. The following sequence selects one.

1. Write its number to register `0x3C`: `0` for bank 5 to `7` for bank 12.
2. Use ID `E` in flash commands. Offsets start at that bank.
3. To start it, send command `3` for ID `E`, write `0x0E` to `0xEF`, then reset.

Their table is page 1 of ID `F`, `bank_more_t` in `main/banks.h`. In page 0, a power-on choice of
`16` to `23` means banks 5–12. Register `0x38` is `5` or higher if the firmware has these banks.

| Register | Purpose |
|---|---|
| `0x3A` | Recovery mode. Bit 0: running. Bit 1: installed. Bit 2: starts at the next power-on. Bits 4–6: reason. Value `5` in that field indicates the GPIO22 bridge. |
| `0x3B` | What the next reset starts. `1`: normal. `2`: recovery mode. |
| `0x3C` | Bank 5–12 that commands use |
| `0x3D` | Bank 5–12 that `0xEF` value `E` serves |

Loader writes each bank in three steps.

1. **Stage the image.** Loader sends up to 256 KiB to SRAM, one page at a time. The board returns a position and checksum for each 16-byte chunk so Loader can retry just that chunk. The board also checks each page’s CRC-32.
2. **Write the blocks.** Loader sends one command per 64 KiB block. The board checks the block’s CRC-32, then erases, writes and compares the data. The board can’t answer requests during this step, so Loader stays off the bus.
3. **Check the result.** Register `0x06` holds the status. If the board refused the command, `0x24` explains why.

Before launching, Loader compares the CRC-32 of the image the board will serve with the CRC-32 of the image in flash.

Loader 0.3.0 and later need these commands. Older loaders still work with this firmware.

## Serial port for debugging

The C6 emulates the LPC47M152-style configuration ports and COM1 register interface used by ModXo. It forwards debug traffic through USB Serial/JTAG. This implementation uses polling. It leaves SERIRQ disabled and needs no R1.

**Live debugging is a separate setup from USB programming.** Before using a terminal with the Xbox powered, verify that the carrier can safely accept console and USB power together. USB also powers the C6. If you have not verified this, leave USB disconnected during console operation and use the [saved traces](#saved-traces) later. Do not run Manager or flash the board during live debugging.

| Port | Purpose |
|---|---|
| `0x2E`, `0x2F` | Super I/O index and data. `0x55` enters configuration mode and `0xAA` leaves it. |
| `0x3F8`–`0x3FF` | Serial port registers. The baud rate and format have no effect. |

Use a debug-enabled BIOS for kernel messages.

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

### C6 implementation details

- The LPC scan fills the USB hardware buffer itself, instead of TinyUSB.
- The board detects an unplugged cable from the USB frame number.
- `0xAA` discards up to eight received bytes, so that the Xbox doesn't wait long.
- Reads that ModXo leaves undefined return `0xFF` at `0x2E` and `0x2F`, and `0` at `0x3F8`.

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

Choose **Install firmware** or **Update** and select `build/eos_lite.bin`. Manager 1.4 also accepts all three outputs together in a separate folder. From this firmware directory the CLI command is `python tools/eos_lite_manager.py -p COM9 firmware build`. Use your actual port.

| Build output | Flash offset |
| --- | --- |
| `build/bootloader/bootloader.bin` | `0x000000` |
| `build/partition_table/partition-table.bin` | `0x008000` |
| `build/eos_lite.bin` | `0x010000` |

### Flash layout

The [partition file](partitions.csv) defines the physical offsets. Bank 0 in the Loader UI refers to the boot image. The physical partition named `bank0` also includes the first four BIOS slots.

| Partition | Start | Size | Contents |
| --- | --- | --- | --- |
| `nvs` | `0x009000` | 24 KiB | Nonvolatile storage |
| `phy_init` | `0x00F000` | 4 KiB | PHY data |
| `factory` | `0x010000` | 1,536 KiB | C6 application |
| `bank_meta` | `0x190000` | 64 KiB | Bank tables, Loader settings and Recovery state |
| `trace` | `0x1A0000` | 64 KiB | Saved traces |
| `bank0` | `0x200000` | 2 MiB | Banks 1–4 in the first MiB, Loader at `0x300000` in the second |
| `stage` | `0x400000` | 1 MiB | Writable recovery BIOS |
| `more` | `0x500000` | 2 MiB | Banks 5–12 |
| `rescue` | `0x700000` | 1 MiB | Recovery application installed through USB |

## Wiring

| Signal | GPIO | 1.0–1.5 | 1.6 |
|---|---:|---|---|
| D0 | 18 | Wire it to the D0 point, or ground the D0 point | Leave it unconnected |
| LFRAME# | 4 | Optional | Required |
| SERIRQ | 20 | Reserved | Reserved |
| Recovery bridge | 22 | Optional, normally open | Optional, normally open |

- Leave SERIRQ (LPC pin 16) disconnected. The firmware leaves GPIO20 unused, so omit the 22 Ω resistor at R1. Xbox 1.0–1.3 boards support SERIRQ directly. Using it on 1.4 or 1.6 would require a hardware modification.
- The carrier needs no 1.6 switch. Leave GPIO17 (RX) unconnected. The [Recovery pads](../PCB/README.md#recovery-bridge) connect GPIO22 to ground when closed.
- A 1.6 needs an LPC rebuild that includes LFRAME# at pin 3 of the LPC header.
- **Never connect D0 to LFRAME#.** Holding LFRAME# low would block the bus.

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

The LED shows how far startup got. For details about a fault, check the [saved traces](#saved-traces).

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
| Red | Startup failure, or a brief warning when Recovery is requested without an installed image |
| Rainbow | Recovery mode runs, or starts at the next power-on |
| Off | The onboard BIOS runs, or Xbox software turned the LED off |

Even a green LED only tells you how many reads the board served. The Xbox can still hang after that point.

## Saved traces

The firmware saves up to four traces per power-on, in blank space of the `trace` partition
(0x1A0000). Nothing is erased. Older traces at `0x5F0000` may be used for timing until new ones are available. They are outside the new trace log and may be overwritten by extended bank data. To read traces, disconnect the carrier from the
console, connect USB, and open a serial monitor. Traces print every 5 seconds
while the console is off. The board never prints while the console is on, because printing takes
longer than a warm reset.

`LFRAME#=never high` means that the console's LFRAME# signal doesn't reach GPIO 4. Check that
wire first if a 1.6 doesn't boot.

The firmware saves traces only if USB is disconnected. Leave the console on for 15 seconds.

## Known limits

- The LPC simulation shows [missed reads after a pause](../docs/README.md#offline-observations) at scan wrap with an 11 ns delay.
- The service loop does not use LFRAME# for command detection or aborts. The startup check records whether the pin went high.
- If Loader hangs after its first command, hold **BOOT** for five seconds or [use the Recovery bridge](../docs/README.md#recovery-bridge-check) on the next cold start.
- The first WAIT of a Super I/O read at `0x2E` or `0x2F` comes up to three LCLKs late, which is the LPC limit.
  Serial port reads come up to two late. BIOS and bank reads didn't change.
- The Xbox WAIT limit is unmeasured. WAIT is 31 LCLKs at most from SRAM in simulation. A flash
  miss that takes 1.2 µs makes it 70 LCLKs (2.1 µs), and one of 2.1 µs makes it 100 (3 µs).
- The firmware updates the LED only when the bus has been quiet for about 2 ms. During Loader or Recovery startup, it defers LED updates until the first command or color request, or about five seconds of bus inactivity.
