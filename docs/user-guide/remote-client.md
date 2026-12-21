# Remote Client Mode

!!! note "Since 2.0.0"
    The mode is a setting on the setup page (Operating mode: Bridge or Remote client); changing it restarts the device. One firmware for both: `REMOTE_CLIENT_MODE` in `secrets.h` is only the default. A remote client always keeps Wi-Fi and MQTT on. Bridge and remote client must use the same topic prefix. See [First Start and Setup Portal](../getting-started/first-start.md#the-setup-page).

!!! note "Since 2.1.0: telling the devices apart"
    Each remote client has its own name on the network: `comfosense-` and the four characters at the end of its setup Wi-Fi name, in small letters (setup Wi-Fi `ComfoSense-A1B2` → `http://comfosense-a1b2.local/setup`). The bridge is `comfosense-bridge` (and still `comfoesp32`). A name such as Living room can be set on the setup page (Device: Name (optional)). The card Devices of every setup page lists the bridge and the clients that use the same MQTT broker and topic prefix, with a link to each one's page. See [Reaching the page later](../getting-started/first-start.md#reaching-the-page-later).

This mode can be enabled in secrets.h. When set to true, the device is no longer a MQTT bridge but requires another MQTT bridge and MQTT broker (check the repo mentionned in the [Overview](../getting-started/overview.md)).
The benefit is the device doesn't have to be hooked up to the Comfonet and can be installed anywhere in the house, as a secondary controller.
The diagram below illustrates the architecture of the two modes

<img width="800" alt="image" src="https://github.com/user-attachments/assets/d15e320c-76d2-4e3e-8ec3-89ae38b1aeb1" />

How the client stays in step with the unit: see [Remote client feed](../how-it-works/remote-client-feed.md). A desktop mount for a remote client: see [Mounting](../getting-started/mounting.md#other-option-as-a-remote-client).
