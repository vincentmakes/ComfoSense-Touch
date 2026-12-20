# Home Assistant basic configuration

Head over to the "[docs/haconfig](https://github.com/vincentmakes/ComfoSense-Touch/tree/main/docs/haconfig)" directory in this project and have a look into the "mqtt.yaml" file. For the Home Assistant MQTT integration to automatically have entities created for topics, they need to be published under the Home Assistant topic root in MQTT, and the "data" topics to have associated "status" topics, which this project does not provide.

The way around it is to manually define the new sensors for each of the new MQTT topics, which is what the "mqtt.yaml" file is for. Put the file in the HA configuration directory and make sure the file is loaded up from "configuration.yaml" as below :
```yaml
mqtt: !include mqtt.yaml
```

After reloading your YAML files you may use HA "Developer Tools" to search for the new sensors (a MQTT entity named "MVHR Exhaust Fan Speed" for MQTT topic "comfoair/exhaust_fan_speed" will have a sensor named "sensor.mvhr_exhaust_fan_speed" created).

File "templates.yaml" is also provided with this project with a few of the sensors having human-readable versions by using templates, so for example, you can use the sensor that reports fan speeds such as "Speed 2 (Default)" instead of just a "2". You may need to either load the "templates.yaml" file from "configuration.yaml" or add the file's contents to your existing templates config file :
```yaml
sensor:
  - platform: template
    # contents of templates.yaml here (the file starts with "sensors:", already indented for this place)
```

## mqtt.yaml

```yaml
--8<-- "docs/haconfig/mqtt.yaml"
```

## templates.yaml

```yaml
--8<-- "docs/haconfig/templates.yaml"
```
