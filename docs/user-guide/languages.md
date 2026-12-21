# Languages
The touch screen shows its texts in English, German, French, Italian, Dutch or Spanish.

* **Choosing:** tap the language button in the title line of the DEVICE panel on the [settings screen](settings-screen.md); each tap moves to the next language (ENGLISH, DEUTSCH, FRANÇAIS, ITALIANO, NEDERLANDS, ESPAÑOL, then ENGLISH again) and all screens change at once. `UI_LANGUAGE` in `secrets.h` (`"en"`, `"de"`, `"fr"`, `"it"`, `"nl"` or `"es"`) is the starting value. Once the button has been used, the screen's choice wins and is kept across restarts. Without `UI_LANGUAGE` the screen starts in English. Each display keeps its own setting.

!!! note "Since 2.0.0"
    The screen language can also be chosen on the setup page (Screen: Language), see [First Start and Setup Portal](../getting-started/first-start.md#the-setup-page). The setup page itself is in the same six languages. The fourth page, [NETWORK](network-screen.md), is translated too.
* **Words:** the terms follow Zehnder's own manuals and unit display (ComfoAir Q user manuals, ComfoSense C manual), so the screen uses the same words as the unit. The BOOST button reads BOOST in every language. Where a tile is too narrow for the full term, it is shortened with a dot, as Zehnder does on its own display (e.g. WÄRMERÜCKG., AVOIDED HEAT.).
* **Only the screen:** MQTT topics, command names and Home Assistant entities stay in English and did not change.
* **Known weak spots:** the Dutch words come from Zehnder's Belgian edition, the Spanish words from the 2016 edition. There is no Portuguese, because no Zehnder document in Portuguese was found. Corrections are welcome (open an issue).

<table markdown>
<tr markdown>
<td align="center" markdown="span">![Performance screen in German](../images/screen-performance-de.png){ width="200" }<br>Deutsch</td>
<td align="center" markdown="span">![Settings screen in French](../images/screen-settings-fr.png){ width="200" }<br>Français</td>
<td align="center" markdown="span">![Main screen in Italian](../images/screen-main-it.png){ width="200" }<br>Italiano</td>
</tr>
<tr markdown>
<td align="center" markdown="span">![Performance screen in Dutch](../images/screen-performance-nl.png){ width="200" }<br>Nederlands</td>
<td align="center" markdown="span">![Settings screen in Spanish](../images/screen-settings-es.png){ width="200" }<br>Español</td>
<td></td>
</tr>
</table>
