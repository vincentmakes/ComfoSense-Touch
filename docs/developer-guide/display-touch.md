# Display & Touch
Getting something displayed on those Waveshare devices was extremly challenging : 

1. There's no examples using PlatformIO configuration, only Arduino ones 
2. The documentation exists, but one has to dig through it thoroughly at hardware level in order to get the accurate information and in some cases below it's simply incorrect.

## Rev 3 — TCA9554 I/O Expander
The LCD screen is driven via I/O extender using a TCA9554 chip from TI. Looking at the schematic we can see that the Pin A0, A1 and A2 are at ground. From TI documentation of the chip we can deduct that the address is 0x20 (0x2Y where Y is the Hex conversion of A2/A1/A0 which in our case is 0b000)

<img width="527" height="275" alt="Screenshot 2025-10-09 095513" src="https://github.com/user-attachments/assets/e492b7da-d0ac-4080-be31-0fbfc6d7e133" />

## Rev 4 — CH32V003 RISC-V MCU
Rev 4 replaces the TCA9554 with a CH32V003F4U6 RISC-V microcontroller at I2C address 0x24. This chip manages GPIO, hardware PWM for backlight, battery ADC and interrupt handling. The register map is different from the TCA9554 (output register at 0x02, direction at 0x03 with inverted sense). The firmware automatically handles these differences.

The GT911 touch controller on Rev 4 has no OTP (One-Time Programmable) configuration — the firmware writes the 480×480 resolution and touch parameters to the GT911 at every boot. Rev 3 boards have OTP-programmed GT911 chips that work out of the box. The display uses LVGL-based 180° rotation on Rev 4 (hardware rotation causes rendering artifacts with partial updates).

## Pin Configuration (both revisions)



The schematics also displays a table with all the PINs which is different from the generic one on the Wiki page: <https://files.waveshare.com/wiki/ESP32-S3-Touch-LCD-4/ESP32-S3-Touch-LCD-4_V3.0.pdf>
I have used the working Arduino examples as a reference as some PINs are not referenced correctly in the schematics nor in the Wiki Page (GX Pins seems correct but RX and BX are not) and this has caused me a lot of headaches.

The RGB panel pin assignments are identical between Rev 3 and Rev 4. The key differences are in I2C, CAN and touch pin routing — the firmware's `board_config.h` handles this automatically via runtime detection.


```cpp
Arduino_DataBus *bus = new Arduino_SWSPI(
    GFX_NOT_DEFINED /* DC */, 42 /* CS */,
    2 /* SCK */, 1 /* MOSI */, GFX_NOT_DEFINED /* MISO */);

Arduino_ESP32RGBPanel *rgbpanel = new Arduino_ESP32RGBPanel(
    40 /* DE */, 39 /* VSYNC */, 38 /* HSYNC */, 41 /* PCLK */,
    46 /* R0 */, 3 /* R1 */, 8 /* R2 */, 18 /* R3 */, 17 /* R4 */,
    14 /* G0 */, 13 /* G1 */, 12 /* G2 */, 11 /* G3 */, 10 /* G4 */, 9 /* G5 */,
    5 /* B0 */, 45 /* B1 */, 48 /* B2 */, 47 /* B3 */, 21 /* B4 */,
    1 /* hsync_polarity */, 10 /* hsync_front_porch */, 8 /* hsync_pulse_width */, 50 /* hsync_back_porch */,
    1 /* vsync_polarity */, 10 /* vsync_front_porch */, 8 /* vsync_pulse_width */, 20 /* vsync_back_porch */);
```

If you have a different version, you would need to double check those items and adjust main.cpp if necessary. Note that the firmware's `board_config.h` handles pin differences between Rev 3 (TCA9554 @ 0x20, I2C SDA=15/SCL=7) and Rev 4 (CH32V003 @ 0x24, I2C SDA=15/SCL=7, CAN TX=6/RX=0) automatically.

From a refreshing of sensor data and dropdown menu, only this exact pattern works and make the display refresh the screen properly (What I've called "Strategy 5" in the code - after trying 4 other different ways)

```cpp
// 1. Set the text
lv_label_set_text(GUI_Label__screen__time, new_text);

// 2. Request display refresh (calls lv_refr_now())
GUI_request_display_refresh();

// 3. Invalidate the objects
lv_obj_invalidate(GUI_Label__screen__time);
```
Same principle applies for the dropdown menu with associated events (VALUE_CHANGED, READY)
