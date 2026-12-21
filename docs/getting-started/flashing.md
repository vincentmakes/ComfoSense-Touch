# How to use : Flashing the firmware in the ESP32 development board

!!! note "Since 2.0.0: install from the browser"
    A ready-made firmware is published with every release. A new board is installed without PlatformIO from [comfosense-touch.verdet.me/install](https://comfosense-touch.verdet.me/install/): in Chrome or Edge on a computer, over the USB cable. The steps below are for building the firmware yourself.

    Since 2.1.0 the same page can also update or repair a device over the USB cable and keep its settings. A device that is already on the home Wi-Fi is updated with one press from its own setup page, see [Web Log and OTA](../user-guide/web-log-ota.md#update-with-one-press-setup-page).

!!! note "Since 2.0.0"
    The copy of `secrets_template.h` is optional. Without it the device opens its own Wi-Fi at the first start and every setting is made from a phone or a computer: see [First Start and Setup Portal](first-start.md). A `secrets.h` still works: its values are used until settings are saved on the device.

First, copy the "src/secrets_template.h" file of this repository to "**src/secrets.h**" and fill in the configuration: 
Wifi, MQTT config, Night Time Mode, Dimming, Timezone, screen language (see [Configuration](configuration.md))

In **platformio.ini**, set the path to your device (by default it is **/dev/cu.usbmodem1101**).


Then compile the code using PlatformIO:

```shell
pio run -t clean
pio run -e esp32s3
pio run -t upload -e esp32s3
pio device monitor -b 115200
```

That's it ! Check [Mounting](mounting.md) for the mounting bracket to install it on the wall and [Dimming the screen](../user-guide/dimming-night-mode.md#dimming-the-screen) for options for dimming the screen (Rev 3 requires hardware changes, Rev 4 works out of the box)
