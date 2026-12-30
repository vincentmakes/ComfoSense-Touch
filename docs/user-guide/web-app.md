# Web App

Since 2.2.0 the bridge also shows the MAIN and PERFORMANCE pages of the touch screen as a web page, for a phone, a tablet or a computer on the home network. It works with the bridge alone: neither MQTT nor Home Assistant is needed.

Open `http://comfosense-bridge.local/app`, or the IP address of the bridge followed by `/app` (for example `http://192.168.1.42/app`). The setup page and the [web log page](web-log-ota.md) have a link "Web app": the project's icon at the top right.

Only the bridge has this page, with or without a display, so a bridge box without a screen can be seen and operated too. A [remote client](remote-client.md) does not have it.

<table markdown>
<tr markdown>
<td align="center" markdown="span">![The web app on a phone: MAIN](../images/web-app-main.png){ width="260" }<br>MAIN</td>
<td align="center" markdown="span">![The web app on a phone: PERFORMANCE](../images/web-app-performance.png){ width="260" }<br>PERFORMANCE</td>
</tr>
</table>

* **Same pages, same buttons:** what the pages show and what the buttons do is described in [Main screen](main-screen.md) and [Performance screen](performance-screen.md). A press does the same as a touch on the screen. The values are updated once a second.
* **Malfunctions:** since 2.5.0 a malfunction of the unit is shown as on the screen, with the same name in the place of the filter line and the same warning icon, see [Malfunctions of the unit](main-screen.md#malfunctions-of-the-unit).
* **Changing the page:** the switch next to the pages (under them on an upright phone), house for MAIN and gauge for PERFORMANCE. A swipe or the left and right arrow keys work too.
* **Setup and web log:** two buttons, at the bottom of the page on an upright phone and left of the pages in a wide window: the gear opens the setup page, the console the [web log page](web-log-ota.md).
* **On the home screen:** the page can be added to the home screen of a phone or tablet, with the project's icon.
* **Language:** the language of the bridge's touch screen; for a bridge box, which has no screen, the language of the browser.
* **`--` instead of a value:** the unit has not reported it yet, nothing was heard from the unit for 15 minutes, or the bridge does not answer.
* **No login:** whoever is on the home network can open the page and use its buttons, as for the web log page.
