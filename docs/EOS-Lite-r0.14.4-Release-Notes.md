# EOS Lite r0.14.4 — PrometheOS 1.6.0 Xenium boot timing

This firmware update addresses a boot issue with Loader and Recovery images packed using the **Xenium build of PrometheOS 1.6.0**.

During startup, the ESP32-C6 could miss a bank switch while updating the LED or saving a trace. It now puts those tasks on hold so it can keep responding to the Xbox while Loader or Recovery starts.

## Do I need to update?

- **Using PrometheOS 1.6.0 Xenium?** Update the C6 to r0.14.4 before using those images. If you’ve already packed them, you don’t need to repack them.
- **Running the stock RC1 bundle?** RC1 uses PrometheOS 1.5.0 Xenium. If everything boots normally, you can stay on r0.14.3.

## Updating from r0.14.3

1. Disconnect the board from the Xbox before connecting USB.
2. Save a full backup in [Desktop Manager 1.4](../tools/README.md#backups-and-loader-updates).
3. Choose **Install firmware** or **Update** and select the r0.14.4 `eos_lite.bin`. Keep the matching bootloader and partition table alongside it.
4. Wait for the update to finish, then unplug USB before reconnecting the board to the Xbox.

The flash layout hasn’t changed. A firmware-only update keeps your BIOS banks, settings, Loader and Recovery intact.

The LED may stay on the same color a little longer during startup. If you request Recovery without a Recovery image installed, the red warning can remain visible until about ten seconds after power-on.
