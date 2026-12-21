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
