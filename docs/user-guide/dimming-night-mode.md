# Dimming and Night Mode

## Dimming the screen

Dimming allows you to reduce the screen brightness to a comfortable level. It can be enabled in `secrets.h` by switching the DIMMING_ENABLED flag to true: `#define DIMMING_ENABLED true`

!!! note "Since 2.0.0"
    Dimming is switched on and off on the setup page (Screen: Dimming; the device then restarts), and the brightness can be set there too (Brightness). The values in `secrets.h` are only the defaults. See [First Start and Setup Portal](../getting-started/first-start.md#the-setup-page).

The brightness at boot is `DIMMING_DEFAULT_BRIGHTNESS` in `secrets.h` until the slider on the [settings screen](settings-screen.md) has been used: from then on the value saved by the slider takes precedence. The slider goes from 5 % to 100 %, so the screen cannot be made too dark to find it again by mistake; a lower value saved by an earlier version is raised to 5 % at boot. `DIMMING_DEFAULT_BRIGHTNESS` is used as written, also below 5 % (the template has 0, the darkest setting, still lit): the slider then shows that value with the knob at the left end until it is touched.

### Rev 4 — No hardware modification needed
!!! note
    Rev 4 boards include a CH32V003 RISC-V microcontroller that provides native hardware PWM for backlight control. Simply enable the dimming flag in `secrets.h` and the firmware handles everything automatically. The brightness range is smooth and flicker-free across the whole range.

### Rev 3 — Hardware modification required
!!! warning "Important"
    On Rev 3 boards, dimming requires hardware modifications by adding a size 0402 100k resistor in the R36 location and putting a 0R resistor in R40 location.
    Those are really tiny resistors which might be challenging without a microscope. More details on the location in the two pictures below.

    The firmware uses software PWM at 60Hz through the TCA9554 I/O expander (EXIO5) to drive the AP3032 backlight controller's FB pin.

!!! note
    The schematics from Waveshare shows few things which I think are not correct. 

    1. It shows this can be controlled via a PWM from GPIO42. Tracing it physically, I can confirm that my board which is a v3.0 uses EXIO5 instead just like v1 and v2.
    2.  The datasheet from the AP3032 even suggest a 10k/100nF RC low pass filter but they are using a much higher frequency (25kHz) which might not work with the I2C expander - or would impact the performance of the whole system. We are running the PWM at 60Hz in our case and 0R actually works. I've tried higher values, up to 220k but this was not very successful.

    Confirmed by Waveshare in the following issue: <https://github.com/waveshareteam/ESP32-display-support/issues/30>

    1. Rev 4 of this board now includes a dedicated chip (CH32V003) to handle the dimming — no more resistor to solder
    2. On Rev 3, reducing R36 to 68k might help with the range of brightness (not tested yet)



**High level view (Rev 3 only)**  

![ESP32-S3-LCD-4-details-intro](https://github.com/user-attachments/assets/a9e630cc-98de-408f-b94d-9fdce430dc17)




**Detailed location for installing new resistors (Rev 3 only)**  

<img width="806" height="605" alt="R40_R36_location" src="https://github.com/user-attachments/assets/a0437215-9b4b-4e60-8c90-fb25a2a443de" />


## Night Mode

There's a feature to shutdown the screen during the night (or any given window).
During that window, the screen can come back to life with a simple tap and will remain on for 30s (`NTM_WAKE_DURATION_SEC`).
This mode is not linked to the dimming feature and can be used without hardware modification on both Rev 3 and Rev 4.

* **On the screen:** the NIGHT MODE panel on the [settings screen](settings-screen.md) switches it on and off and sets the start and end time, in steps of 30 minutes. The window runs from the start time to the end time (22:00 until 06:00 = off from 22:00 to 05:59; 22:30 until 06:30 = off from 22:30 to 06:29). Changes apply at once; switching it on, or moving the times, while the current time is inside the window does not blank the screen under your finger: it stays on for the wake time and then goes off.
* **In `secrets.h`:** `NTM_ENABLED`, `NTM_START_HOUR` and `NTM_END_HOUR` (whole hours) are the values used until the panel has been used. From then on the values set on the screen (kept across restarts) take precedence. `NTM_PERMANENT` (screen always off, a tap wakes it) and `NTM_WAKE_DURATION_SEC` are set in `secrets.h` only.
* Each display keeps its own setting (a screen wired to the unit and a remote client alike).

!!! note "Since 2.0.0"
    Night mode on / off and its times can also be set on the setup page (Screen: Night mode, Screen off from, until), as can `NTM_PERMANENT` ("Screen always off, a touch wakes it") and `NTM_WAKE_DURATION_SEC` ("Stays on after a touch", in seconds). They are no longer set in `secrets.h` only: its values are the defaults. See [First Start and Setup Portal](../getting-started/first-start.md#the-setup-page).

### A malfunction during night mode

Since 2.5.0 a new [malfunction of the unit](main-screen.md#malfunctions-of-the-unit) turns the screen on during night mode, also with "Screen always off, a touch wakes it". The main screen is shown and stays on until you touch it, or until the malfunction is gone; then it goes off after the usual time. A malfunction you have already seen does not turn the screen on again, except after a restart of the device. A dirty external filter (`EXTERNAL FILTER ALARM`) is shown but does not turn the screen on.
