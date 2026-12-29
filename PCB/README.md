# EOS Lite carrier

The carrier fits a Waveshare ESP32-C6-Zero with 8 MiB flash to the original Xbox LPC header. The Xbox supplies 5 V during normal operation. Disconnect the carrier from the Xbox for USB programming.

## Current carrier

| File | Use |
| --- | --- |
| [Front](PCB_Front.png) and [back](PCB_Back.png) | Board orientation and component placement |
| [Schematic](Schematic.png) | Wiring and pin assignments |
| [Bill of materials](BOM.xlsx) | Component values, footprints and supplier references |
| [Pick and place](PickAndPlace.xlsx) | Component positions, sides and rotations |
| [EOS Lite PCB archive](EOS%20Lite.zip) | Board fabrication package |

Use the top-level files together. [devel](devel/) contains the earlier prototype with RN2 and the 1.6 switch. The current schematic is V1.1.

### Assembly for r0.12.1

Fit U2 (ESP32-C6-Zero), D1 (SS14), RN1 (Yageo YC164-JR-0722RL), LPC and XSMB. D0 is a solder pad.

**Leave R1 unpopulated.** This 22 Ω 0603 position appears in the BOM and assembly data for a future SERIRQ connection. Mark it DNP in the assembly order. The serial interface in this revision is polled. Keep RN1 fitted for LAD0–3.

## Electrical connections for r0.12.1

| Signal | C6 GPIO | Installation |
| --- | --- | --- |
| LAD0–3 | 0–3 | Four separate 22 Ω series elements in RN1 |
| LFRAME# | 4 | Required on Xbox 1.6, LPC pin 3 |
| LRESET# | 5 | Reset input |
| LCLK | 14 | Clock input |
| D0 | 18 | Earlier boards with selectable onboard BIOS only. Leave disconnected on 1.6. |
| SERIRQ | 20 | Reserved path through R1 to LPC pin 16. Leave R1 out. |

The 1.6 selector is no longer needed. GPIO17 is unused. The current BOM omits RN2. LCLK, LRESET# and LFRAME# must remain continuous.

**Xbox 1.6** needs an LPC rebuild that includes LFRAME#. Keep D0 and LFRAME# separate. On earlier boards, a grounded D0 forces LPC boot and prevents the Loader from selecting the onboard BIOS.

For normal use, disconnect USB before powering the console. For [live serial debugging](../ESP32%20C6/README.md#serial-port-for-debugging), verify that your carrier supports both power sources first. The presence of D1 alone does not establish this.

See the [firmware wiring notes](../ESP32%20C6/README.md#wiring) and [USB programming guide](../tools/README.md).
