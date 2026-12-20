# Performance screen
The pages are MAIN → PERFORMANCE → SETTINGS: swipe left for the next page, swipe right for the previous one (no wrap-around). The three dots under the fan (main screen) and at the top right (the other pages) show which page is open.

* **Two fan cards**, SUPPLY (cyan) and EXTRACT (yellow): a gauge with the fan duty, the air flow in m3/h, the duty in % and the fan speed in rpm.
* **Nine tiles:**

| Tile | What it shows |
| --- | --- |
| CONSUMPTION | Power drawn by the unit (W) |
| SPECIFIC POWER | Power divided by the mean of supply and extract flow (Wh/m3). Needs at least 10 m3/h |
| FLOW BALANCE | How much more air is supplied than extracted (%), negative when more is extracted. Needs at least 10 m3/h on both fans |
| BYPASS | How far the bypass is open (%) |
| HEAT RECOVERY | How far the supply air is warmed from the outdoor towards the extract air temperature (%). Needs at least 3 °C between extract and outdoor air |
| SUPPLY AIR TEMP. | Supply air temperature, after the post heater |
| AVOIDED HEAT. | Heating power the unit saves now by recovering heat (W) |
| USED / YEAR | Electricity used by the unit this year (kWh) |
| AVOIDED / YEAR | Heating energy saved by heat recovery this year (kWh) |

* A value shows `--` until the unit has reported it (or while the figure is not meaningful, see the table). The values are updated at most once a second.
* A swipe, or a slow horizontal drag, that starts on minus, plus, BOOST, the mode button or the temperature profile never presses it. A drag on the brightness panel never changes the page.
* The screen goes back to the main page after 60 seconds without a touch, and when night mode switches it off.
* The page slides in; on Rev 3 boards with dimming it changes at once, because the slide would make the software PWM backlight flicker.
* It works on a screen wired to the unit and in remote client mode. In remote client mode the values come from the bridge's MQTT topics (`supply_fan_duty`, `exhaust_fan_duty`, `supply_fan_flow`, `exhaust_fan_flow`, `supply_fan_speed`, `exhaust_fan_speed`, `power_consumption_current`, `bypass_state`, `post_heater_temp_after`, `extract_air_temp`, `outdoor_air_temp`, `ah_actual`, `power_consumption_ytd`, `ah_ytd`). From bridge v1.7.0 on, `bypass_state`, `power_consumption_ytd` and `ah_ytd` are retained and requested from the unit every 10 minutes, so they show right after boot.
* From v1.9.0 on, a remote client receives these topics only while the PERFORMANCE page is shown (they come several times a second and the main screen does not need them). On opening the page, and after a reconnect while it is shown, the client sends `comfoair/commands/publish_performance` and the bridge publishes the values it knows at once (nothing is sent to the unit); the tiles show `--` until they arrive. With a bridge older than v1.9.0 nothing answers: the tiles fill as the values change at the unit, bypass and the two yearly figures at once (retained). Extract and outdoor temperature come through the main screen's topics all the time.
