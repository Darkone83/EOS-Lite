idf_component_register(SRCS "entry.c" "banks.c" "commands.c" "recovery.c" "serial.c" "progress.c" "stream.S" "transport.c" "trace.c" "trace.S"
                       PRIV_REQUIRES esp_driver_usb_serial_jtag esp_hw_support esp_driver_gpio esp_driver_rmt esp_timer esp_partition esp_rom esp_system hal soc freertos)
