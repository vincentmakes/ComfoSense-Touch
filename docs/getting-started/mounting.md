# Mounting

The 3D files (Fusion `.f3d` and ready to print `.3mf`) are in [`docs/3d models`](https://github.com/vincentmakes/ComfoSense-Touch/tree/main/docs/3d%20models) on GitHub.

## Physical Mounting on the wall

!!! warning "Important"
    When printing the decorating frame, consider scaling it up to 100.2% along the X and Y axis. This is already modified in the 3mf file. Otherwise it's a little bit tight to
    install and you could damage the screen when putting it on or off (the edges crack easily)

The mounting consists of 3 main part : two oversized (150%) Garmin style mount (male and female) and a decorative frame fixed by friction fit (to be improved)
There are also 4 spacers which I couldn't print in one block with the rest.

### Exploded View
<img width="630" height="427" alt="Screenshot 2025-10-13 at 21 13 38" src="https://github.com/user-attachments/assets/bc6cec2d-78e7-4756-b521-b968adbb318a" />
<img width="616" height="444" alt="Screenshot 2025-10-13 at 21 13 54" src="https://github.com/user-attachments/assets/d7627883-ff95-4f8a-a9a3-e4513db0246c" />



### Partially installed View
<img width="401" height="505" alt="Screenshot 2025-10-13 at 21 03 39" src="https://github.com/user-attachments/assets/d05f1e82-8608-4693-9c84-68b03b4bfe2a" />
<img width="452" height="532" alt="Screenshot 2025-10-13 at 21 04 36" src="https://github.com/user-attachments/assets/c397266f-36fe-41c8-ada1-e499f48246b9" />
<img width="406" height="470" alt="Screenshot 2025-10-13 at 21 04 50" src="https://github.com/user-attachments/assets/19eaab50-7157-47e3-8a91-93aab00d5241" />
<img width="462" height="487" alt="Screenshot 2025-10-13 at 21 05 23" src="https://github.com/user-attachments/assets/361ac999-a9c5-406a-a605-eae045d39541" />

It will fit into the existing standard junction box (Swiss size, 81mm diam / 57mm in between mounting screws, 4 sides).
Fusion files are included as well as ready to print 3mf files with a Bambulab profile ([`docs/3d models/WallMount`](https://github.com/vincentmakes/ComfoSense-Touch/tree/main/docs/3d%20models/WallMount))

### Other wall boxes (Germany, Netherlands, France, UK)
A second wall plate, `Wall plate universal 60mm.3mf` (also as `.stl`), has two more slots on its side tabs, with room behind them for the screw points of the box. They are for boxes with two screws on a horizontal line: 60 mm apart (Germany, Netherlands, France) or 60.3 mm (UK, M3.5 screws). The Swiss slots are still there, so it fits the Swiss box too.

Use screws whose head stands at most 2.5 mm above the plate: the display turns just above them.

This plate has not been tried on a real box yet.

### Mounting steps

1. **The parts.** Printed: the wall plate, the display half of the mount, four spacers and the frame. And the Waveshare board with its screen.
2. **Display half onto the board.** Put the four spacers on the corner holes on the back of the board and screw the display half of the mount on top.
3. **Wall plate onto the wall box.** Screw the wall plate onto the wall box, cup towards the wall. It fits the Swiss box (81 mm diameter, 57 mm between the screws); a second plate fits boxes with screws 60 mm apart.
4. **Connect the cable.** Connect the ComfoNet wires that went to the ComfoSense C (12 V, GND, CAN H, CAN L) to the green terminal block of the board.
5. **Turn the display in.** Put the round boss of the display half into the cup of the wall plate and give it a quarter turn.
6. **Push the frame on.** Push the frame over the display from the front until the two side tabs of the wall plate sit in its notches. Go gently: the edges of the screen crack easily.
7. **First start.** The display is powered by the ComfoNet and starts on the NETWORK page. Set it up from a phone; then it shows the main page.

The same steps as an animation: <https://comfosense-touch.verdet.me/#mounting>

## Other option : as a remote client
Remote Client mode doesn't require direct connection to the ComfoAir CAN bus and can be set anywhere as long as there's a MQTT bridge. The display can be powered directly via a USB-C to USB-A cable. I have created a Desktop mount for that purpose.

If you are using a straight cable, you can use the alternative decorative frame - if you want to hide the cable in the back, you will need to use a 180° USB-C to USB-A cable.


<img width="674" height="464" alt="Screenshot 2025-10-26 at 16 32 19" src="https://github.com/user-attachments/assets/dc0fef3b-23fa-43eb-ba84-8d1efe282fe5" />

## Version 2 of the packaging
For the [pure MQTT bridge](hardware.md#other-option-as-a-pure-mqtt-bridge) board.

To install it: Pop out the board from the DIN case, remove the LED in the middle, and lower the two other LED untill they are 20mm above the PCB.  
Get a RJ45 Terminal Block 8P Connector Ethernet Rj45 Male Female To 8 Pin from Aliexpress: <https://a.aliexpress.com/_EIlz7ko>  
Install an external antenna in the mounting hole and plug into the board  
Connect wires from the RJ45 to the board, starting from the right side (pin 1 to 4) : CANL, CANH, GND, VCC:  

<img width="400"  src="https://github.com/user-attachments/assets/519f91d7-6628-4846-a235-c883f4311f65"  />  

<img width="300"  src="https://github.com/user-attachments/assets/ba1bb092-00bc-405b-8ed2-6522ef8efe5b"  />  


It is then ready to be plugged into the ComfoAir using a RJ45 cable and the ComfoNet port (the RJ45 is not for ethernet). I would advise to double check the connection to not short anything.
