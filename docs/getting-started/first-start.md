# First Start and Setup Portal

Since 2.0.0 there is no file to edit before flashing: every setting is made from a phone or a computer, on a web page the device serves itself (the setup portal). `src/secrets.h` is optional (see [Configuration](configuration.md)).

The firmware itself is put on a new board from the browser ([install page](https://comfosense-touch.verdet.me/install/)) or with PlatformIO ([Flashing the firmware](flashing.md)).

## The first start

A device without saved settings opens its own Wi-Fi at the first start: `ComfoSense-XXXX`, where `XXXX` are the last four hex digits of its MAC address. It is protected with a password (WPA2).

### Touch display

1. Power the display. It starts on the NETWORK page and stays there until the device is set up.
2. The SETUP panel shows the Wi-Fi to join, its password (`XXXX-XXXX`, made once for this device and kept) and a QR code. Scan the QR code with the phone's camera, or pick the Wi-Fi in the phone's Wi-Fi list and type the password.
3. The phone opens the setup page by itself. If it does not, type the address the screen shows after "Open", `192.168.4.1`, in the browser (`http://192.168.4.1/setup` works too).
4. Fill in the page (see [The setup page](#the-setup-page)) and press **Save**.

<table markdown>
<tr markdown>
<td align="center" markdown="span">![The NETWORK page with the setup Wi-Fi open](../images/screen-network-portal.png){ width="300" }<br>The SETUP panel: Wi-Fi, password, QR code and address</td>
<td align="center" markdown="span">![The setup page on a phone, as first opened](../images/portal-first-start.png){ width="260" }<br>The setup page on a phone</td>
</tr>
</table>

### Bridge box (no screen)

1. Power the bridge box.
2. On the phone, join the Wi-Fi `ComfoSense-XXXX`. The password of a bridge box is `comfosense`.
3. The phone opens the setup page by itself; otherwise open `http://192.168.4.1` (or `http://192.168.4.1/setup`).
4. Fill in the page and press **Save**. A bridge box is always a bridge: the page has no operating mode and no screen settings for it.

A bridge box also opens its setup Wi-Fi by itself when it has been without Wi-Fi for 3 minutes (from the start, or from the moment the connection was lost), and closes it again 60 seconds after it is back on the home Wi-Fi. So a bridge box whose Wi-Fi password changed can be set up again the same way.

## The setup page

The page is in six languages (English, German, French, Italian, Dutch, Spanish). It starts in the language of the browser; the button at the top right changes it. The line under the title shows the firmware version, the board and the mode, the small labels below it the Wi-Fi, MQTT and where the time comes from.

* **Wi-Fi:** Use Wi-Fi (on / off), the network (from a search of the networks around the device, "Search again" to look again, "Other network…" to type a name) and its password. Without Wi-Fi, time and date come from the ventilation unit, and there is no Home Assistant (MQTT), no web log and no update over Wi-Fi; see [Network screen](../user-guide/network-screen.md#switching-wi-fi-off). A bridge box always has Wi-Fi on.
* **Operating mode:** Bridge (connected to the ventilation unit by cable) or Remote client (no cable to the unit, over MQTT through a bridge, see [Remote Client Mode](../user-guide/remote-client.md)). Changing the mode restarts the device. A remote client always has Wi-Fi and MQTT on.
* **MQTT / Home Assistant:** Use MQTT (on / off), server and port, user and password, and the topic prefix (`comfoair` unless changed; bridge and remote client use the same prefix, see [MQTT commands](../home-assistant/mqtt.md)).
* **Time:** the time zone, from a list. At the first start the list is set to the time zone of the phone or computer; later a button offers it when the device has another one. "Other (POSIX text)" takes a time zone the list does not have.
* **Screen** (touch display only): the language of the screen, dimming on / off (Rev 3 boards need the dimming modification, see [Dimming the screen](../user-guide/dimming-night-mode.md#dimming-the-screen)), the brightness, night mode on / off with the times the screen is off (from, until), "Screen always off, a touch wakes it", and how many seconds it stays on after a touch (see [Night Mode](../user-guide/dimming-night-mode.md#night-mode)).
* **Filter warning:** how many days before the filter change the warning icon appears on the main screen.
* **Top right:** the console icon opens "Web log and firmware update" (the page described in [Web log and OTA](../user-guide/web-log-ota.md); on the setup Wi-Fi this link is the way to it). On a bridge the project's icon next to it opens the [web app](../user-guide/web-app.md).
* **Device:** Restart, and "Erase all settings" (see [Erasing all settings](#erasing-all-settings)).
* **Disable the bridge** (bridge box only, under Device, once the box is set up): the box stays on but leaves the ventilation unit and MQTT alone (see [Disabling the bridge](#disabling-the-bridge)).

Saved passwords are never sent back to the browser: the field stays empty and says "Saved. Leave empty to keep it."

## Saving

After **Save** the device tries the Wi-Fi and the page shows the result:

* "Connected to MyHome. The device is now at 192.168.1.42. Put this phone back on MyHome to reach it." The address is the one to use later.
* "Could not join MyHome. Check the password." Correct the password and save again.

![The setup page after saving: connected to the home Wi-Fi](../images/portal-joined.png){ width="260" }

When a setting needs a restart (the mode, the MQTT settings, dimming), the device restarts by itself; when the Wi-Fi is tried as well, it restarts once the Wi-Fi test has succeeded. The other settings apply at once.

The setup Wi-Fi closes 60 seconds after the device joined the home Wi-Fi.

## Reaching the page later

On the home network the same page is at `http://<IP of the device>/setup` or `http://comfoesp32.local/setup` (since 2.1.0 that name is the bridge only, see below), and the web log / update page (`http://<IP of the device>/`) has a link to it. The IP address is on the SETTINGS page of the touch display (DEVICE panel). The page is also reached under any other name that points to the device: it is sent on to the device's IP address.

Since 2.1.0 every device has its own name on the network, also in the list of the router:

* the bridge: `comfosense-bridge`, so its page is at `http://comfosense-bridge.local/setup`. It still answers to `http://comfoesp32.local/setup` as well;
* a remote client: `comfosense-` and a code of four characters, for example `http://comfosense-a1b2.local/setup`. The code is the same as at the end of the name of its setup Wi-Fi (`ComfoSense-A1B2`).

The tab of the browser shows the device's name (or Bridge / Remote client), and the line under the title starts with it. The name is set under Device: "Name (optional)", for example Living room, at most 24 characters (an accented letter counts as two). It needs no restart.

When several devices use the same MQTT broker and topic prefix (a bridge and its remote clients), the card Devices lists them all, above Firmware: name, mode and board, firmware version, network name, and a link "Open" to that device's own page. "This device" is the one whose page is open. A device with an older firmware shows "Version x is available". The card is shown only while MQTT is connected and at least one other device is known.

![The card Devices: the bridge and two remote clients](../images/portal-devices.png){ width="260" }

On a touch display, START on the NETWORK page opens the setup Wi-Fi again for 10 minutes, see [Network screen](../user-guide/network-screen.md#setup-panel).

![The setup page on the home network, on a computer](../images/portal-home.png){ width="400" }

The device has no login: whoever is on the same network can open the setup page and the web log / update page. Keep it on your home network.

## Disabling the bridge

Since 2.3.0 a bridge box can be disabled without unplugging it: press "Disable the bridge" under Device on its setup page. The page asks once more, then the box restarts, which takes about 10 seconds. A touch display does not have this button.

While the bridge is disabled:

* nothing is sent to the ventilation unit and nothing is read from it, as if the box were unplugged from it;
* there is no MQTT connection: Home Assistant keeps the last values it got and its commands do nothing, and a remote client gets no new values;
* the [web app](../user-guide/web-app.md) is off;
* Wi-Fi, the setup page, the web log and firmware updates stay on. The setup page shows "Bridge disabled".

The box stays disabled, also after a power cut or a firmware update, until you press "Enable the bridge" at the same place; it restarts once more. "Erase all settings" enables it again too, but erases everything else as well.

The power and CAN LEDs of the board cannot be switched off by the firmware: the CAN LED keeps showing the traffic of the unit.

## Erasing all settings

"Erase all settings" (under Device, asked once more before it acts) removes everything saved on the device: Wi-Fi, MQTT and the screen settings (brightness, language, night mode). The device restarts and starts like a new one, with its setup Wi-Fi. A device built with a `secrets.h` starts with the values of that file instead, and without the setup Wi-Fi when that file has a Wi-Fi name (see [Configuration](configuration.md)). The password of the setup Wi-Fi stays the same.
