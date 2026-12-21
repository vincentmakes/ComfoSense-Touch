# OTA Serial Display

Adding the following includes in a cpp file allows any serial output coming out of it to also be displayed in the web interface, also used for OTA updated. 

``` cpp
#include "../serial_logger.h"
#define Serial LogSerial 
```

There's also an added feature to remotely soft reset the device.

!!! note "Since 2.0.0"
    On the home network the page is at `http://<IP of the device>/` (or `http://comfoesp32.local/`), with a link to the setup page (see [First Start and Setup Portal](../getting-started/first-start.md#reaching-the-page-later)). On the device's setup Wi-Fi that address opens the setup page; the web log and update page is then reached with the setup page's link "Web log and firmware update" under Device. The page no longer loads anything from the internet, so it also works on the setup Wi-Fi, and the log is shown as plain text. The device restarts only after an update that was written completely. With Wi-Fi switched off there is no web log and no update over Wi-Fi. The device has no login: whoever is on the network can open these pages, as before.
<img width="400" src="https://github.com/user-attachments/assets/0d147cff-d914-4e40-a085-106e00a5769a" />
