# SIT : ComfoAir emulation (One way)
Testing is crucial for the CAN integration and since I didn't feel like debugging in the attic, nor hooking up and playing directly with the MVHR, I'm using a USB to CAN analyzer together with the CAN Utils suite on a VM.
I've recorded a serie of steps (Fan speed 0->3; Temp Heat->Cool->Normal) and playing it back. Additionnally, the recording also capture sensor data from the ComfoAir which I can feed back into the ESP32.

Here's how to set that up:

1. Install CAN utils on the VM:
```shell
sudo apt update
sudo apt install can-utils
```


Plug your USB to CAN device into your laptop and make sure it is passed to the VM

Identify the CAN Interface: In the Linux terminal, list the network interfaces to see if your CAN device is recognized. It will likely appear as can0.
```shell
ip link show
```

Configure and Bring Up the CAN Interface: You'll need to set the bitrate for your CAN bus. For example, for a 50kbps bus:
```shell
sudo ip link set can0 type can bitrate 50000
sudo ip link set can0 up
ip -details link show can0
```
Interface should be up

Send one CAN Signal (in that case the temperature extracted - e.g inside temperature)
```shell
cansend can0 00448041#E100
```

Capture CAN Signals from the MVHR: Use the candump command to capture CAN traffic and save it to a log file.
```shell
candump can0 -l 
```

Replay CAN Signals: Use the canplayer command to replay the captured signals from the log file.
```shell
canplayer -v -I candump-2025-10-14_163157.log can0=can0
```
