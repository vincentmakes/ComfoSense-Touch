# How to use : Flashing the firmware in the ESP32 development board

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

The firmware is also built by CI for every pull request, see [Build and CI](../developer-guide/build-and-ci.md).
