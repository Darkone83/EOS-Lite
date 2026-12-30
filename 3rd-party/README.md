# Third-party notices

EOS Lite Loader and Recovery are each distributed as a combined program under the [GNU General Public License, version 3](GPL-3.0.txt). Original EOS Lite contributions remain available under the [MIT license](../LICENSE). Each third-party component retains its own license and credits.

## Included license texts

| Component | Used by | License or dedication |
| --- | --- | --- |
| PrometheOS by Team Resurgent and contributors | Loader drive utilities, DLC metadata handling and FTP, plus Recovery FTP | [GNU GPL version 3](GPL-3.0.txt) |
| Team Assembly XKUtils, including XKEEPROM and XKHDD | Loader EEPROM and drive handling | [GNU GPL version 2](GPL-2.0.txt) or later (`GPL-2.0-or-later`) |
| DejaVu Sans | Loader, Recovery and Updater font atlases | [DejaVu, Bitstream Vera and Arev notices](DejaVu-LICENSE.txt) |
| stb_image 2.30 by Sean Barrett and contributors | [Loader image decoding](../Loader/EOS/stb_image.h) | [MIT and public domain alternatives](stb_image-LICENSE.txt) |
| [minimp3](https://github.com/lieff/minimp3) | [Loader audio decoding](../Loader/EOS/minimp3.h) | [CC0 1.0 Universal](CC0-1.0.txt) |

## Source notices for Loader and Recovery

**EOS Lite modifications by Darkone83 · 29 December 2026**

The tables below pair each adapted file with its upstream source. The files retain their original credits.

### XKUtils

Team Assembly (UNDEAD), Yoshihiro, the Xbox-Linux team, SpeedBump and MRUEL are credited in the [XKUtils source](https://github.com/Team-Resurgent/PrometheOS-Firmware/tree/6c46f93a3ac2146b481b1414372be77328a1b257/PrometheOSXbe/PrometheOSXbe/XKUtils) distributed with PrometheOS. The upstream notices permit redistribution and modification under GPL version 2 or any later version. These portions come without warranty, including any implied warranty of merchantability or fitness for a particular purpose. The combined Loader uses [version 3](GPL-3.0.txt). The original grant remains available for the XKUtils portions.

| Upstream work | EOS Lite adaptation |
| --- | --- |
| XKCRC, XKRC4 and XKSHA1 | [EEPROM helpers](../Loader/EOS/eos_ee_crypto.cpp), their [C interface](../Loader/EOS/eos_ee_crypto.h) and checksum verification in [EEPROM image handling](../Loader/EOS/eos_eeprom_io.cpp) |
| XKEEPROM | [EEPROM data access](../Loader/EOS/eos_ee_data.cpp) and [settings interface](../Loader/EOS/eos_ee_data.h) |
| XKHDD | [Drive operations](../Loader/EOS/eos_hdd.cpp) and [drive interface](../Loader/EOS/eos_hdd.h) |

### PrometheOS

[Team Resurgent and contributors](https://github.com/Team-Resurgent/PrometheOS-Firmware/tree/6c46f93a3ac2146b481b1414372be77328a1b257) provide the main PrometheOS firmware under [GPLv3](https://github.com/Team-Resurgent/PrometheOS-Firmware/blob/6c46f93a3ac2146b481b1414372be77328a1b257/LICENSE.md). See the separate XKUtils terms above.

| PrometheOS source | EOS Lite adaptation |
| --- | --- |
| [harddrive.cpp](https://github.com/Team-Resurgent/PrometheOS-Firmware/blob/6c46f93a3ac2146b481b1414372be77328a1b257/PrometheOSXbe/PrometheOSXbe/harddrive.cpp) | [Drive formatting and partition handling](../Loader/EOS/eos_format.cpp) |
| [hddVscUnlocker.cpp](https://github.com/Team-Resurgent/PrometheOS-Firmware/blob/6c46f93a3ac2146b481b1414372be77328a1b257/PrometheOSXbe/PrometheOSXbe/hddVscUnlocker.cpp) | [Drive recovery](../Loader/EOS/eos_vsc.cpp) and [interface](../Loader/EOS/eos_vsc.h) |
| [dlcSignerScene.cpp](https://github.com/Team-Resurgent/PrometheOS-Firmware/blob/6c46f93a3ac2146b481b1414372be77328a1b257/PrometheOSXbe/PrometheOSXbe/Scenes/dlcSignerScene.cpp) | [DLC and update metadata handling](../Loader/EOS/eos_dlc.cpp) |
| [ftpServer.cpp](https://github.com/Team-Resurgent/PrometheOS-Firmware/blob/6c46f93a3ac2146b481b1414372be77328a1b257/PrometheOSXbe/PrometheOSXbe/ftpServer.cpp) | FTP directory navigation and path mapping in [Loader](../Loader/EOS/dd_ftp.cpp) and [Recovery](../Recovery/EOS/dd_ftp.cpp) |

### Font credits

The [Loader](../Loader/EOS/eos_font_data.h), [Recovery](../Recovery/EOS/eos_font_data.h) and [Updater](../Updater/EOS/eos_font_data.h) headers contain a rasterized DejaVu Sans glyph atlas. The [font notice](DejaVu-LICENSE.txt) preserves the Bitstream Vera and Arev credits and the public domain statement for DejaVu changes.

## Additional source credits

- **Cerbios settings and calculator.** The [configuration editor](../Loader/EOS/eos_cerbios.cpp) uses the PrometheOS Kodi editor’s option maps and the calculator from `Cerbios_Overclock_Calc.py` with permission. Legacy settings come from the PrometheOS `cerbiosIniHelper`.
- **DarkDash and XbDiag** — The source credits those projects for [audio](../Loader/EOS/eos_audio.cpp), [on-screen keyboard controls](../Updater/EOS/eos_osk.h), [drive mounting](../Loader/EOS/dd_mount.cpp) and [network initialization](../Recovery/EOS/dd_net.cpp).
- **Xbox development references** — The Xbox headers cite [XBMC4Xbox](../Loader/EOS/xboxinternals.h). The [formatter](../Loader/EOS/eos_format.cpp) references nxdk’s volume layout. The C6 [serial implementation](../ESP32%20C6/main/serial.c) describes ModXo behavior.

See [licensing and distribution notes](../docs/LICENSE-NOTES.md) for the scope of these notices, external tools and project references.
