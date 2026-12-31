# EOS Lite wiring and carrier PCB

**[Bare-wire installation](#bare-wire-installation)** · [Full-size wiring diagram](../images/EOS-Lite-Wiring.svg) · [V1.1 carrier files](#v11-production-files) · [Recovery bridge](#recovery-bridge)

## Bare-wire installation

To wire the **Waveshare ESP32-C6-Zero (8 MiB)** directly to the Xbox LPC header without a carrier PCB, you’ll need insulated hookup wire, **four 22 Ω resistors** (one per LAD line) and **one SS14 Schottky diode**.

**[Flash the module over USB](../README.md#getting-started) before soldering.** Disconnect USB and unplug the Xbox from AC power before wiring. For later USB programming, disconnect the module from the Xbox first.

[![Bare-wire pinout with the ESP32-C6-Zero component side up and the Xbox LPC header viewed from above, pin 1 at lower right](../images/EOS-Lite-Wiring.svg)](../images/EOS-Lite-Wiring.svg)

### Wire the LPC header

Hold the module component side up with USB-C at the top. View the Xbox motherboard from above and orient the LPC header with **pin 1 at the lower right**. The GP labels in the diagram are GPIO numbers.

| Xbox LPC pin | Signal | ESP32-C6-Zero | Connection |
| --- | --- | --- | --- |
| 1 | LCLK | GPIO14 | Direct |
| 2 and 12 | GND | GND | Connect both grounds |
| 3 | LFRAME# | GPIO4 | Required on Xbox 1.6, optional on earlier boards |
| 5 | LRESET# | GPIO5 | Direct |
| 6 | 5 V | 5V | SS14 in series, **band toward the module’s 5V pad** |
| 7 | LAD3 | GPIO3 | 22 Ω in series |
| 8 | LAD2 | GPIO2 | 22 Ω in series |
| 10 | LAD1 | GPIO1 | 22 Ω in series |
| 11 | LAD0 | GPIO0 | 22 Ω in series |

Leave the module’s **3V3** pad open. Leave LPC pins 4, 9, 13, 14, 15 and 16 unwired to the module. This includes SERIRQ (pin 16). The firmware uses polled serial, so leave GPIO20 open.

### Check your Xbox revision

- **Xbox 1.0–1.5** — Connect GPIO18 to the motherboard D0 point, which is separate from the LPC header. This lets Loader select the onboard BIOS. Permanently grounding D0 prevents that selection.
- **Xbox 1.6** — Rebuild the LPC port, including LFRAME# at pin 3. Connect pin 3 to GPIO4 and leave GPIO18 disconnected. **Never connect D0 to LFRAME#.**

For normal startup, leave **GPIO22** open. To start an installed [Recovery image](../Recovery/README.md#build-and-install), unplug the Xbox and disconnect USB, then temporarily bridge GPIO22 to GND before the next cold boot. Disconnect power again before removing the bridge.

## V1.1 production files

The V1.1 carrier provides the connections shown above for the Waveshare ESP32-C6-Zero. The Xbox supplies 5 V during normal operation. Disconnect the carrier from the Xbox for USB programming.

**Ordering a V1.1 board?** Use the files below together. The [V1.0 prototype](#archived-v10-prototype) uses the same filenames, so check the folder before sending the fabrication ZIP, bill of materials and placement data to your board house.

| File | Use |
| --- | --- |
| [Front](PCB_Front.png) and [back](PCB_Back.png) | Board orientation and component placement |
| [Schematic](Schematic.png) | Wiring and pin assignments |
| [Bill of materials](BOM.xlsx) | Component values, footprints and supplier references |
| [Pick and place](PickAndPlace.xlsx) | Component positions, sides and rotations |
| [EOS Lite PCB archive](EOS%20Lite.zip) | Board fabrication package |

<a id="assembly-for-r0143"></a>

### Assembly for V1.1

Firmware [r0.14.4](../docs/EOS-Lite-r0.14.4-Release-Notes.md) uses the same wiring and components as r0.14.3. If you already have RC1 installed, no hardware changes are needed.

Fit U2 (ESP32-C6-Zero), D1 (SS14), RN1 (Yageo YC164-JR-0722RL), LPC and XSMB. D0 is a solder pad.

**Fit RN1 and leave R1 empty.** RN1 provides the four resistors for LAD0–3. R1 is the separate 22 Ω 0603 resistor for SERIRQ, which the firmware leaves disabled. Both the bill of materials and the placement file list R1, so mark it **do not populate (DNP)** on your assembly order.

**Leave the Recovery pads open.** The bottom paste layer in this fabrication ZIP includes openings over the jumper. For stencil assembly, ask the assembler to omit paste on both halves and check that the gap is clear after reflow. Confirm how the fabricator will handle the via in the U2 pin 10 land.

## Recovery bridge

On the [back of the updated V1.1 board](PCB_Back.png), find the boxed pair marked **Recovery** below D0, beside R1. The [schematic](Schematic.png) connects one half to GPIO22 (U2 pin 10) and the other to ground. The input has an internal pull-up. The bridge needs no extra resistor.

1. Install [Recovery](../Recovery/README.md#build-and-install) through Manager before you need it. Leave the pads open during normal use.
2. Unplug the console, disconnect USB and bridge only the two Recovery pads. At the next cold start, the Xbox boots into Recovery even if you’ve selected a BIOS.
3. After a repair, choose **Restart** for one normal boot. Once the console is off and USB is disconnected, remove the bridge. Check the gap before the next cold start.

Earlier boards may also say V1.1. Check for the labeled pads before using this procedure. On boards without the pads, use the [BOOT button procedure](../Recovery/README.md#enter-recovery). Avoid r0.14.2, which used the serial RX pin (GPIO17).

<a id="electrical-connections-for-r0143"></a>

## Electrical connections for V1.1

| Signal | C6 GPIO | Installation |
| --- | --- | --- |
| LAD0–3 | 0–3 | Four separate 22 Ω series elements in RN1 |
| LFRAME# | 4 | Required on Xbox 1.6, LPC pin 3 |
| LRESET# | 5 | Reset input |
| LCLK | 14 | Clock input |
| D0 | 18 | Earlier boards with selectable onboard BIOS only. Leave disconnected on 1.6. |
| SERIRQ | 20 | Reserved path through R1 to LPC pin 16. Leave R1 out. |
| RECOVERY | 22 | Normally open. The labeled jumper connects U2 pin 10 to GND when closed. |

The 1.6 selector is no longer needed. Leave GPIO17 (RX) unconnected. The current BOM omits RN2. LCLK, LRESET# and LFRAME# must remain continuous.

**Xbox 1.6** needs an LPC rebuild that includes LFRAME#. Keep D0 and LFRAME# separate. On earlier boards, a grounded D0 forces LPC boot and prevents the Loader from selecting the onboard BIOS.

For normal use, disconnect USB before powering the console. For [live serial debugging](../ESP32%20C6/README.md#serial-port-for-debugging), verify that your carrier supports both power sources first. The presence of D1 alone does not establish this.

See the [firmware wiring notes](../ESP32%20C6/README.md#wiring) and [USB programming guide](../tools/README.md).

## Archived V1.0 prototype

The [devel folder](devel/) contains the original V1.0 prototype [schematic](devel/Schematic.png), board views, fabrication ZIP and assembly spreadsheets. For new boards, use the [V1.1 production files](#v11-production-files).

| Revision | How to identify it | Intended use |
| --- | --- | --- |
| V1.1 | RN1 and a separate R1 footprint. The updated layout adds Recovery pads. | Current builds. Leave R1 unpopulated and the bridge open. |
| V1.0 | RN1, RN2 and the 1.6 selector switch. | Prototype reference only. Keep these files together in `devel/`. |
