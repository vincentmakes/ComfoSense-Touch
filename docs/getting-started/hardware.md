# Hardware

## What to use : Hardware Components

1. Specifically the Waveshare ESP32S3 4 inch Touch display Dev Board (contains an embedded CAN transceiver): <https://www.waveshare.com/esp32-s3-touch-lcd-4.htm?&aff_id=142371>
Watchout that Waveshare also has a 4.3in device which wouldn't work for this project, both from a power and lack of CAN transceiver pov.

    !!! warning "Important"
        Both **Rev 3** and **Rev 4** of the Waveshare board are supported by this firmware. The firmware automatically detects the board version at startup and configures pins, I/O expander, touch controller and backlight accordingly. No code changes are needed — just flash and go.

2. Optionally (Rev 3 only): two SMD resistors, size 0402 (0R or a wire and a 100k value) in order for the dimming feature to work. **Rev 4 does not require any hardware modification** — it has a dedicated CH32V003 chip that handles backlight PWM natively. See the [Dimming section](../user-guide/dimming-night-mode.md#dimming-the-screen) for more details.

3. For the Bridge, this device is ideal: <https://www.waveshare.com/esp32-s3-rs485-can.htm?&aff_id=142371> . This firmware is fully compatible with it and requires few adjustments of the PINs in twai_wrapper and main.cpp to be fully functional.

## Other option : as a pure MQTT bridge

One could use this touch screen device as a pure MQTT bridge, but my recommendation is to use this product instead (from Waveshare as well) :  <https://www.waveshare.com/esp32-s3-rs485-can.htm> (19$).

This has several benefits over the touch screen device :

1. 15$ cheaper
2. no power button which means it boots back up automatically in case of interruption of power
3. more energy efficient since no screen, which means less strain on the ComfoAir unit
4. it has an external antenna port available - for when the wifi coverage is not optimal

The current firmware is fully compatible: simply set the Remote Client mode to false in secrets.h and disable the night time modes and dimming features. The firmware will automatically detect the board type (Touch LCD Rev 3, Touch LCD Rev 4, or RS485-CAN) and adjust pins and features accordingly — a single firmware binary works across all three hardware variants.

!!! note "Since 2.0.0"
    Nothing needs to be set in `secrets.h` for the bridge board: a board without a screen is always a bridge, has no screen settings and always keeps Wi-Fi on. It is set up from a phone on its own Wi-Fi, see [First Start and Setup Portal](first-start.md#bridge-box-no-screen).

The packaging for this board is described in [Version 2 of the packaging](mounting.md#version-2-of-the-packaging).

## Power
I have found in a service manual that the Comfonet can deliver 12V at up to 400mA which is 4.8W
Our device consumes at best 1.2W (5V at 230mA measured at full brightness on Rev 3) which means it can be connected directly in place of the ComfoSense C67.
At minimum brightness I'm operating at, I have measured 5V at 110mA which is 0.55W. Rev 4 has similar power characteristics thanks to the same AP3032 backlight driver.

<img width="902" height="309" alt="Screenshot 2025-10-11 at 14 16 59" src="https://github.com/user-attachments/assets/860e895b-08bd-40b6-a3f8-3b2253ed920b" />
(source: <https://zehnderamerica.com/resources/comfoair-q-installer-manual/>)
Another manual mentions 150mA max which means 1.8W and is a bit close to the limit but would still work,especially with the screen dimmed

<img width="696" height="116" alt="image" src="https://github.com/user-attachments/assets/8721c505-c25d-41b7-895a-ea2db5fcfd09" />
(source: <https://www.phstore.co.uk/PDF/Zehnder/Install_Manual_ComfoAir_Q.pdf>)

Testing live, I was able to power the Waveshare at full brightness and existing ComfoSense at once.
I have not tested the case if more devices than that are connected to it (sensors, other modules).

## Board photos and research notes

The photos of the board and the notes from the research behind this project are on these pages:

- [Rev 3 dimming: board photos and the two resistors](../user-guide/dimming-night-mode.md#rev-3-hardware-modification-required)
- [Power drawn from the ComfoNet](#power)
- [Display & Touch (TCA9554, CH32V003, pins)](../developer-guide/display-touch.md)
- [CAN drivers](../developer-guide/can-driver.md)
- [Rev 4 technical guide](../developer-guide/rev4-technical-guide.md)
- [ComfoAir emulation with a USB to CAN analyzer](../developer-guide/can-emulation.md)
- [Wall mount, desktop mount and bridge box pictures](mounting.md)
