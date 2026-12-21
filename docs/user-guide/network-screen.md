# Network screen

The fourth page, swipe left from SETTINGS (since 2.0.0; four page dots). It has three panels: WI-FI, SETUP and OPERATION. Every other setting is made on the setup page, see [First Start and Setup Portal](../getting-started/first-start.md).

![The NETWORK page](../images/screen-network.png){ width="300" }

## WI-FI panel

* **Switch:** Wi-Fi on or off. Switching it off asks first ("Turn Wi-Fi off?", CANCEL or TURN OFF) and says what stops; switching it on acts at once.
* **Network:** the name of the home Wi-Fi, "not set" while none is saved.
* **Status:** connected, not connected, or off.

A remote client always keeps Wi-Fi on, as it gets everything over Wi-Fi (MQTT): its switch is dimmed, and a tap only explains this ("Wi-Fi stays on"). The mode is changed on the setup page.

## Switching Wi-Fi off

With Wi-Fi off the touch display still controls the unit over the CAN bus, as before. What stops:

* the internet time: time and date then come from the ventilation unit's own clock;
* Home Assistant (MQTT);
* the web log;
* the update over Wi-Fi.

With Wi-Fi on, the time comes from the internet and sets the unit's clock, as before. The OPERATION panel shows where the time comes from.

To switch Wi-Fi on again, use the switch, or open the setup page with START (the setup Wi-Fi works with Wi-Fi off) and switch on "Use Wi-Fi".

![The question before Wi-Fi is switched off](../images/screen-network-wifi-off.png){ width="300" }

## SETUP panel

"Change all settings from a phone or a computer." **START** opens the device's own Wi-Fi, `ComfoSense-XXXX`, for 10 minutes. While it is open the panel shows:

1. "Join this Wi-Fi": the name, the password (`XXXX-XXXX`, the same every time for this device) and a QR code that a phone camera reads to join it.
2. "Open": the address of the setup page, `192.168.4.1`. The phone opens the page by itself once it has joined; otherwise open this address in its browser.

and how many minutes are left ("Closes in 9 min"). The setup Wi-Fi closes after 10 minutes without a phone on it, with **STOP**, or 60 seconds after the device joined the home Wi-Fi.

At the first start, before anything is saved, the setup Wi-Fi stays open without a time limit and the page shows no STOP: see [First Start and Setup Portal](../getting-started/first-start.md).

![The SETUP panel with the setup Wi-Fi open](../images/screen-network-portal.png){ width="300" }

## OPERATION panel

* **Mode:** bridge or remote client (changed on the setup page; the device then restarts).
* **Time from:** internet or ventilation unit; `--` while the time is not known yet.
