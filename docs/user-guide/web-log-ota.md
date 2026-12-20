# OTA Serial Display

Adding the following includes in a cpp file allows any serial output coming out of it to also be displayed in the web interface, also used for OTA updated. 

``` cpp
#include "../serial_logger.h"
#define Serial LogSerial 
```

There's also an added feature to remotely soft reset the device.
<img width="400" src="https://github.com/user-attachments/assets/0d147cff-d914-4e40-a085-106e00a5769a" />
