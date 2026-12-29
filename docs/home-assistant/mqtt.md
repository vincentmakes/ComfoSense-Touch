# MQTT commands to interact with the ventilation unit (copy / paste from repo mentionned in the [Overview](../getting-started/overview.md))
This software publishes lots of values to the MQTT broker (nearly 40 in total), but it is also subscribed to the configured MQTT broker listening for the following topics being published below the `${MQTT_PREFIX}/commands/${KEY}` path, the available commands (${KEY} value) being :

!!! note "Since 2.0.0"
    The prefix is set on the setup page (MQTT / Home Assistant: Topic prefix), `comfoair` unless changed; `MQTT_PREFIX` in `secrets.h` is only the default. The topics on these pages (`comfoair/...`) are those with the default prefix. Bridge and remote client use the same prefix. See [First Start and Setup Portal](../getting-started/first-start.md#the-setup-page).

  * ventilation_level_0
  * ventilation_level_1
  * ventilation_level_2
  * ventilation_level_3
  * boost_10_min
  * boost_20_min
  * boost_30_min
  * boost_60_min
  * boost_end
  * auto
  * manual
  * bypass_activate_1h
  * bypass_deactivate_1h
  * bypass_auto
  * ventilation_supply_only
  * ventilation_supply_only_reset
  * ventilation_extract_only
  * ventilation_extract_only_reset
  * ventilation_balance
  * temp_profile_normal
  * temp_profile_cool
  * temp_profile_warm
  * publish_performance (from v1.9.0: publishes the PERFORMANCE page's 12 values the bridge knows, at once; sent by a remote client when the page is opened; nothing is sent to the unit)

These topics (ie. "comfoair/commands/ventilation_level_3") need no payload to be acted on. There are two additional topics with take a payload as a parameter, namely :

  * ventilation_level : accepts the strings `0` or `1`, `2`, `3` as values, used to set the desired fan speed level (would be equivalent to the "ventilation_level_?" above). This is the topic used by the Home Assistant `select` entity; any other payload is ignored
  * set_mode : which accepts `auto` or `manual` as payload, and would be equivalent to the "auto" and "manual" above

You may use any visual MQTT client of your choice (ie [MQTT Explorer](http://mqtt-explorer.com/)) to see the topics and values being set, and to debug your HA config, if it does not work the first time.

## Malfunction topics (since 2.5.0)

The bridge publishes the active messages of the ventilation unit, see [Malfunctions of the unit](../user-guide/main-screen.md#malfunctions-of-the-unit). `errors` and `error_text` are retained.

| Topic | Values |
| --- | --- |
| `comfoair/errors` | The numbers of all active messages, separated by commas, for example `27,43`; `none` when there is none; `unknown` when the unit does not answer the question |
| `comfoair/error_text` | The malfunction shown on the screen, its name and the code of the ComfoSense C, for example `SENSOR_ODA ERROR 1027`; `none` when there is no malfunction; `unknown` as above |
| `comfoair/alarm_flag` | `1` or `0`, the unit's own alarm flag, sent when the unit reports it (not retained). When it changes, the bridge asks for the messages a few seconds later |

`unknown` is sent when the unit left three requests in a row without an answer. After a start of the bridge this can take ten minutes. Until then the bridge sends nothing on these two topics, and the broker keeps the last value.

The code is 1000 plus the number. `errors` also has the messages that are no malfunction and are not shown on the screen: 77 and 79 (filter change), 80 (service mode), 89 (bypass in manual mode), 96 (cooker hood) and 100 (error analysis). So `errors` can be `77` while `error_text` is `none`. For a notification use `error_text`.

They replace the topics `error_overheating` and `alarm_filter` of earlier versions, which never carried a real value.

## Devices topics (since 2.1.0)

Every device (bridge and remote clients) publishes a retained message about itself on `comfoair/devices/<code>` (with your topic prefix in place of `comfoair`). `<code>` is the end of the device's setup Wi-Fi name in small letters, for example `comfoair/devices/a1b2`. The payload is JSON, for example:

```json
{"name":"Living room","role":"client","rev":"Rev 4","fw":"2.1.0","ip":"192.168.1.41","host":"comfosense-a1b2.local"}
```

`role` is `bridge` or `client`, `rev` is the board (`""` for a bridge box without a screen), `name` is empty when none is set. It is sent again on every connection to the broker and when a value changes. When a device leaves (restart from the setup page, or lost connection: the broker sends its last will), the topic is emptied. The devices read these topics for the card Devices of their setup page. They are not commands, and Home Assistant does not need them.
