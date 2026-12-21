# Settings screen
The third page, swipe left from PERFORMANCE.

!!! note "Since 2.0.0"
    Swipe left again for the fourth page, [NETWORK](network-screen.md) (Wi-Fi, setup portal, operation). With dimming switched off on the setup page, the BRIGHTNESS panel shows OFF and "Dimming is switched off in the setup portal". `NTM_PERMANENT` is now "Screen always off, a touch wakes it" on the setup page (see [First Start and Setup Portal](../getting-started/first-start.md#the-setup-page)).

* **Brightness slider** (only with dimming enabled, see [Dimming the screen](dimming-night-mode.md#dimming-the-screen)): 5 % to 100 %, applied while dragging, saved when the finger is lifted and kept across restarts. With dimming switched off the panel shows OFF.
* **NIGHT MODE panel** (see [Night Mode](dimming-night-mode.md#night-mode)): an on/off switch and the times the screen is off, SCREEN OFF FROM and UNTIL, each with a minus and a plus button. A tap steps 30 minutes (23:30 wraps to 00:00 and back); a step skips the time that would make both equal. With night mode off, or with `NTM_PERMANENT true` in `secrets.h` (the times do not apply), the times are dimmed and their buttons do nothing. Changes apply at once and are saved 3 seconds after the last tap.
* **DEVICE panel**: firmware version and mode (bridge or remote client), IP address, Wi-Fi signal strength in dBm, and whether MQTT is connected. Updated every 5 seconds. The button in its title line shows the screen language (e.g. ENGLISH); a tap moves to the next one, see [Languages](languages.md).
