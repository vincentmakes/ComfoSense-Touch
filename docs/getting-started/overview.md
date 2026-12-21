# Overview

## Introduction

This project is inspired by the work of many others who successfully managed to replace the hardware bridge from Zehnder called "Comfoconnect LAN C" by an ESP32 + CAN transceiver, namely those ones in particular : <https://github.com/vekexasia/comfoair-esp32> & <https://github.com/dardhal/comfoair-esp32> and leveraging the excellent work from Michael Arnauts on mapping the CAN frames : <https://github.com/michaelarnauts/aiocomfoconnect>

This new device is meant to not only replace the ComfoConnect LAN but also the ComfoSense controller display which is the default display typically installed in the house to interact with the ComfoAir. On top of having a much better UI, it's been optimized to be very snappy and responsive.

This device can function in two modes: Directly connected to the ComfoAir, in place of the ComfoSense or as a Remote Client.

Remote Client requires a simpler MQTT bridge, using the same firmware with slightly different settings

For the Zehnder ComfoAir Q series (Q350, Q450, Q600). Tested on a Q350.

<img width="869" height="443" alt="image" src="https://github.com/user-attachments/assets/0ac9e52d-0ce7-4bae-bc95-ab738f8bc27c" />


<img width="869"  alt="image" src="https://github.com/user-attachments/assets/ad29c069-3cab-4e7a-9899-cef812fbbe6c" />




Demo of the device

[![Watch the video](https://img.youtube.com/vi/69VF5-dpnYU/maxresdefault.jpg)](https://youtu.be/69VF5-dpnYU)

[Demo ComfoSense Touch](https://youtu.be/69VF5-dpnYU) (2min - Youtube)

ComfoSense C67 in comparison

<img width="300" alt="image" src="https://github.com/user-attachments/assets/9b135c1b-a45b-4518-a536-6289baf93e6a" />


This version has the following features and tackle the issues below:

1. Wifi connection close to the Comfoair can be limited due to its location (typically the attic or the cellar), hence bringing the IoT device closer to a central area in the house (where the ComfoSense display controller normally sits) mitigate this.
2. Better user interface than the one ComfoSense, with all basic functions exposed in one screen
3. Provides exact number of days before filter change is needed (instead of the generic message Expect change of filter soon ... for 3 weeks)
4. Provides additional sensor data coming from the MVHR (temperature, humidity)
5. Provide same integration with HomeAssistant via MQTT, similarly to the original ESP32 + CAN Transceiver program

This means this display can be used also by people who are not interested in the HA integration but simply want a better UI/UX than the one provided by Zehnder

## Stable release - 25.03.2026
The latest update has several improvements, ensuring clean processing of the CAN frames/commands and making sure that all necessary data is pulled at startup. Automation yaml in Home Assistant is also updated accordingly for the fan speed control. Tested on [Waveshare ESP32-S3-RS485 CAN](https://www.waveshare.com/esp32-s3-rs485-can.htm?&aff_id=142371) as MQTT Bridge (server) and [Waveshare ESP32-S3-Touch Rev4](https://www.waveshare.com/esp32-s3-touch-lcd-4.htm?&aff_id=142371) as client display (Works on both Rev3 and Rev4)
