# OTA Serial Display

Adding the following includes in a cpp file allows any serial output coming out of it to also be displayed in the web interface, also used for OTA updated. 

``` cpp
#include "../serial_logger.h"
#define Serial LogSerial 
```

There's also an added feature to remotely soft reset the device.

!!! note "Since 2.0.0"
    On the home network the page is at `http://<IP of the device>/` (or `http://comfoesp32.local/`; since 2.1.0 that name is the bridge only), with a link to the setup page (see [First Start and Setup Portal](../getting-started/first-start.md#reaching-the-page-later)). On the device's setup Wi-Fi that address opens the setup page; the web log and update page is then reached with the setup page's link "Web log and firmware update" (the console icon at the top right). The page no longer loads anything from the internet, so it also works on the setup Wi-Fi, and the log is shown as plain text. The device restarts only after an update that was written completely. With Wi-Fi switched off there is no web log and no update over Wi-Fi. The device has no login: whoever is on the network can open these pages, as before.

!!! note "Since 2.2.0"
    On the bridge, this page has a link "Web app" (the project's icon at the top right) to the bridge's [web app](web-app.md).

!!! note "The update file"
    Every [release on GitHub](https://github.com/vincentmakes/ComfoSense-Touch/releases) has a file `comfosense-touch-<version>-update.bin` for this page. The settings saved on the device are kept. A device that got its settings (Wi-Fi, MQTT, bridge or remote client, time zone) from a `secrets.h` file asks for them once after an update with this file (it opens its setup Wi-Fi): they were part of its old firmware. The file ending in `-factory.bin` is not for this page and is refused by it: it is the whole flash image for a new board ([install page](https://comfosense-touch.verdet.me/install/)).

<img width="400" src="https://github.com/user-attachments/assets/0d147cff-d914-4e40-a085-106e00a5769a" />

## Update with one press (setup page)

Since 2.1.0 the device's setup page updates it with one press. Open it on the home network: `http://comfosense-bridge.local/setup` for the bridge, or the IP address shown on the SETTINGS page of the touch display (DEVICE panel) followed by `/setup` (for example `http://192.168.1.42/setup`). The web log page has a link "Update with one press (setup page)" under Firmware Update.

With several devices: the bridge is at `http://comfosense-bridge.local/setup`, a remote client at `http://comfosense-<code>.local/setup` (the code is the end of its setup Wi-Fi name, in small letters). The card Devices of any device's setup page lists the others with a link "Open", and shows which ones have an older version. The web log page shows, under its title, the mode, the name and the network name of the device (for example "Remote client · Living room · comfosense-a1b2.local"). See [Reaching the page later](../getting-started/first-start.md#reaching-the-page-later).

![The Firmware card of the setup page: a new version is available](../images/portal-firmware.png){ width="260" }

The Firmware card, above Device, shows:

- the installed version;
- the latest version: "Version x.y.z is available." with a button **Update**, or "This device is up to date.". A new version is also announced at the top of the page.

**Update** asks once more ("The device restarts. Your settings are kept."), then the page downloads the update file, sends it to the device, waits for the restart and says "Updated to version x.y.z.". Keep the page open until then. The settings saved on the device are kept.

The phone or computer needs internet: its browser reads the latest version and the update file from [comfosense-touch.verdet.me](https://comfosense-touch.verdet.me) and hands the file to the device. The device itself contacts nobody. On the device's own setup Wi-Fi the phone has no internet: the card then says to open the page on the home Wi-Fi.

The file way stays: "Use a file instead" on the card takes an update file from the [releases on GitHub](https://github.com/vincentmakes/ComfoSense-Touch/releases) (`comfosense-touch-<version>-update.bin`), and the upload on this web log page works as before.
