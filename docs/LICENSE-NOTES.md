# Licensing and credits

The [MIT license](../LICENSE) applies to original EOS Lite software and documentation by Darkone83. Keep the upstream notices in the supplied files. The root license does not change the terms attached to third-party code, fonts, artwork or toolchains.

## Loader source review

| Component | Source and release check |
| --- | --- |
| [EEPROM helpers](../Loader/EOS/eos_ee_crypto.h) and [EEPROM data](../Loader/EOS/eos_ee_data.h) | The source headers identify Team-Assembly / Xbox-Linux XKUtils and XKEEPROM via PrometheOS and mark these portions GPLv2. The corresponding implementation files retain those notices. Review distribution terms for the combined Loader and include the applicable license text and corresponding source before publication. |
| [stb_image.h](../Loader/EOS/stb_image.h) | Preserve the embedded license options and attribution. |
| [minimp3.h](../Loader/EOS/minimp3.h) | Preserve the included CC0 dedication and upstream reference. |
| [Embedded font atlas](../Loader/EOS/eos_font_data.h) | The header identifies DejaVu Sans. Verify and include the applicable font notices before redistribution. |
| RXDK, ESP-IDF and the Loader template | Obtain the development tools and compatible template separately. Keep the original notices for any redistributed components, including code linked into the C6 binaries. |

Review the PCB design files and artwork separately before assigning reuse terms. The EOS Lite logo and Darkone83 / Valkitti artwork are in [images](../images/).

## Project references

- [EOS](https://github.com/Darkone83/EOS) and [EOS Loader](https://github.com/Darkone83/EOS_Loader)
- [ModXo](https://github.com/Team-Resurgent/Modxo) and [OpenXenium](https://github.com/Ryzee119/OpenXenium)
- [ESP-IDF 5.5.5](https://github.com/espressif/esp-idf/tree/v5.5.5)

The repository includes C6 device firmware. Keep personal BIOS images, boot templates, packed Xbox images, SDK files, local configuration and console backups out of the source tree.
