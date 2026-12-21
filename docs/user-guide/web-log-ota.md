# OTA Serial Display

Adding the following includes in a cpp file allows any serial output coming out of it to also be displayed in the web interface, also used for OTA updated. 

``` cpp
#include "../serial_logger.h"
#define Serial LogSerial 
```

There's also an added feature to remotely soft reset the device.

!!! note "Since 2.0.0"
    On the home network the page is at `http://<IP of the device>/` (or `http://comfoesp32.local/`), with a link to the setup page (see [First Start and Setup Portal](../getting-started/first-start.md#reaching-the-page-later)). On the device's setup Wi-Fi that address opens the setup page; the web log and update page is then reached with the setup page's link "Web log and firmware update" under Device. The page no longer loads anything from the internet, so it also works on the setup Wi-Fi, and the log is shown as plain text. The device restarts only after an update that was written completely. With Wi-Fi switched off there is no web log and no update over Wi-Fi. The device has no login: whoever is on the network can open these pages, as before.

!!! note "The update file"
    Every [release on GitHub](https://github.com/vincentmakes/ComfoSense-Touch/releases) has a file `comfosense-touch-<version>-update.bin` for this page. The settings saved on the device are kept. A device that got its settings (Wi-Fi, MQTT, bridge or remote client, time zone) from a `secrets.h` file asks for them once after an update with this file (it opens its setup Wi-Fi): they were part of its old firmware. The file ending in `-factory.bin` is not for this page and is refused by it: it is the whole flash image for a new board ([install page](https://comfosense-touch.verdet.me/install/)).

<img width="400" src="https://github.com/user-attachments/assets/0d147cff-d914-4e40-a085-106e00a5769a" />
