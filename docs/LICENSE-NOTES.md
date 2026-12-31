# Licensing and credits

The license depends on what you distribute. The root [MIT license](../LICENSE) covers Darkone83’s original contributions. Individual libraries, fonts and adapted code retain their own notices.

| Work | Terms |
| --- | --- |
| [EOS Lite Loader 0.4.1](../Loader/README.md) as a combined program | [GNU General Public License, version 3](../3rd-party/GPL-3.0.txt) |
| [EOS Lite Recovery 0.2.0](../Recovery/README.md) as a combined program | [GNU General Public License, version 3](../3rd-party/GPL-3.0.txt) |
| Darkone83’s own code and documentation, including the original portions of the firmware, Manager, tools and Updater | [MIT](../LICENSE) |
| XKUtils portions in Loader | [GPL version 2](../3rd-party/GPL-2.0.txt) or any later version. Loader uses the version 3 option for the combination. |
| Bundled fonts and media libraries | See the [component index](../3rd-party/README.md#included-license-texts) for individual terms. |

## Source and binary distribution

**Loader and Recovery source.** Each combined application is distributed under GPLv3 without warranty. Retain the copyright, license, warranty and attribution notices. Include the [GPLv3 text](../3rd-party/GPL-3.0.txt), [MIT notice](../LICENSE) and [applicable component notices](../3rd-party/README.md). Mark modifications prominently and give the relevant date. The dated comments in the adapted files identify the EOS Lite release and describe the changes.

**Loader and Recovery binaries.** If distributing a build, follow GPLv3 section 6 for the distribution method you use. For a download, one option is to offer the complete Corresponding Source for that exact build alongside the binary at no further charge. Include the scripts needed to build and install it. Check whether Installation Information is required when supplying a device. See GPLv3 sections 1, 4, 5 and 6 for the full terms.

**Dependencies and assets.** Darkone83 confirmed permission to use the Kodi editor option tables and the Cerbios calculator in EOS Lite Loader. See the [source credits](../3rd-party/README.md#additional-source-credits) for attribution. Confirm redistribution rights for any linked libraries, boot templates and artwork you include.

## Tools, images and hardware

Obtain RXDK, ESP-IDF and a compatible boot template separately. Check the applicable terms for libraries linked into any binaries you distribute. Keep personal BIOS images, boot templates, SDK files, local configuration and console backups outside the public source tree.

Review reuse terms for the [PCB design](../PCB/README.md) and artwork separately. The EOS Lite logo and Darkone83 / Valkitti artwork are in [images](../images/). The Updater build embeds its own [title image](../Updater/EOS/titleimage.png).

## Project references

- [EOS](https://github.com/Darkone83/EOS) and [EOS Loader](https://github.com/Darkone83/EOS_Loader)
- [ModXo](https://github.com/Team-Resurgent/Modxo) and [OpenXenium](https://github.com/Ryzee119/OpenXenium)
- [ESP-IDF 5.5.5](https://github.com/espressif/esp-idf/tree/v5.5.5)
