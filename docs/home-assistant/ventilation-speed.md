# Setting ventilation speed from Home Assistant GUI
The "mqtt.yaml" file defines a `select` entity for the ventilation speed :
```yaml
select:
-   name: "MVHR Ventilation Speed"
    command_topic: "comfoair/commands/ventilation_level"
    state_topic: "comfoair/fan_speed"
    options: ["0", "1", "2", "3"]
    icon: mdi:fan
```

This creates "select.mvhr_ventilation_speed". Add it as any other entity to a Lovelace card in the GUI, and use the `select.select_option` action on it from your own automations (night mode, CO2, etc).

The entity always shows the speed reported by the unit, and only publishes a command when an option is picked. No helper, no template sensor and no automation is needed. If a command does not reach the unit, the entity simply stays on the unit's real speed.

!!! warning "Important"
    Do not build the speed control from an "input_select" helper kept in sync with the fan speed sensor by automations (this is what this project documented before v1.5.3). Such automations push a speed to the unit on their own: they echo every change made at the unit back as a command, and they fire when Home Assistant restarts or when the sensor becomes unavailable. The unit must always win over Home Assistant, see [Fan speed: the unit always wins](../how-it-works/fan-speed.md).

#### Migrating from the "input_select" setup
1. Update "mqtt.yaml" with the `select` block above and reload the MQTT entities (or restart Home Assistant).
2. Delete the two automations "MVHR Speed Select Publish" and "MVHR Speed Select Update".
3. Delete the "mvhr_speed_select_state" template sensor from "configuration.yaml".
4. Delete the "MVHR Ventilation Speed" Dropdown helper ("input_select.mvhr_ventilation_speed").
5. In your dashboard and in your own automations, replace "input_select.mvhr_ventilation_speed" with "select.mvhr_ventilation_speed", and the action "input_select.select_option" with "select.select_option". The options are the numbers `0` to `3`.


A switch for the bypass: see [Bypass switch](bypass.md).
