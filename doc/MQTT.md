# PIXELIX <!-- omit in toc -->

![PIXELIX](./images/LogoBlack.png)

[![License](https://img.shields.io/badge/license-MIT-blue.svg)](http://choosealicense.com/licenses/mit/)

## MQTT <!-- omit in toc -->

- [MQTT](#mqtt)
- [Topic Model](#topic-model)
- [MQTT Topics](#mqtt-topics)
  - [Birth and last will](#birth-and-last-will)
  - [Plugin topic path](#plugin-topic-path)
  - [Readable/Writable Topic](#readablewritable-topic)
  - [Topic name](#topic-name)
  - [Sending a bitmap](#sending-a-bitmap)
  - [Sensors](#sensors)
- [Issues, Ideas And Bugs](#issues-ideas-and-bugs)
- [License](#license)
- [Contribution](#contribution)

## MQTT

Pixelix is an MQTT client that can connect to an MQTT broker. Configure the broker in the service settings through the web interface.

Examples:

- no TLS and without authentication:
  - enable: checked
  - use TLS: unchecked
  - broker: mosquitto.at.home
  - port: 1883
  - username: empty
  - password: empty
- no TLS and with authentication:
  - enable: checked
  - use TLS: unchecked
  - broker: mosquitto.at.home
  - port: 1883
  - username: myuser
  - password: mypassword
- TLS with authentication:
  - enable: checked
  - use TLS: checked
  - broker: mosquitto.at.home
  - port: 1883
  - username: myuser
  - password: mypassword
  - root CA certificate: ...
  - client certificate: ...
  - client key: ...

MQTT is available in the native environment too, which runs Pixelix on the host. TLS brokers can be used there as well, the host provides the same TLS client (`WiFiClientSecure`) as the other targets. The same rule for the root CA certificate applies: it must be provided, an empty field lets the connection fail.

## Topic Model

![topic-model](../doc/architecture/svg/topic_model.svg)

## MQTT Topics

![mqtt-topics](../doc/architecture/svg/mqtt_topics.svg)

### Birth and last will

Pixelix supports birth and last will messages (retained).

After successfully connecting to the MQTT broker, Pixelix publishes `online` to the `<HOSTNAME>/status` topic. On disconnect, it publishes `offline` to the same topic.

### Plugin topic path

The MQTT base topic path to access plugin related topics is built from the plugin alias:

- &lt;HOSTNAME&gt;/display/plugin/&lt;PLUGIN-ALIAS&gt;/&lt;TOPIC&gt;

Every plugin instance has an alias, which is unique per device. It is 3 to 20 characters long and may contain ```A-Z```, ```a-z```, ```0-9```, ```_``` and ```-```. If none is given at installation time, a default is generated from the plugin type name, e.g. ```DateTime1```.

### Readable/Writable Topic

Use these suffixes for the MQTT base path, depending on whether a topic is readable or writable:

- For readable topics, append `/state` to the base path.
- For writable topics, append `/set` to the base path.
- For topics that are both readable and writable, use both paths.

This ensures clear communication and control over the topics.

### Topic name

The complete topic name can be derived from the REST API documentation.

Example: IconTextPlugin

The REST API URL looks like the following: http://&lt;HOSTNAME&gt;/rest/api/v1/display/plugin/&lt;PLUGIN-ALIAS&gt;/&lt;TOPIC&gt;?text=&lt;TEXT&gt;

1. Replace the http://&lt;HOSTNAME&gt;/rest/api/v1/ part with &lt;HOSTNAME&gt; and remove the parameters which will look like &lt;HOSTNAME&gt;/display/plugin/&lt;PLUGIN-ALIAS&gt;/&lt;TOPIC&gt;
2. To read from the topic, add ```/state```: &lt;HOSTNAME&gt;/display/plugin/&lt;PLUGIN-ALIAS&gt;/&lt;TOPIC&gt;/state
    - Every URL parameter, which is in this case text=&lt;TEXT&gt; will be received in JSON format.

        ```json
        {
            "text": "<TEXT>"
        }
        ```

3. To write to the topic, add  ```/set```: &lt;HOSTNAME&gt;/display/plugin/&lt;PLUGIN-ALIAS&gt;/&lt;TOPIC&gt;/set
    - Every URL parameter, which is in this case text=&lt;TEXT&gt; must be sent in JSON format.

        ```json
        {
            "text": "<TEXT>"
        }
        ```

### Sending a bitmap

The JSON data must have two keys:

- fileName: The name of the file which to upload.
- file: The file itself in BASE64 encoded.

Example: IconTextPlugin

```json
{
    "fileName": "hacker.bmp",
    "file": "Qk32AAAAAAAAADYAAAAoAAAACAAAAAgAAAABABgAAAAAAMAAAAAAAAAAAAAAAAAAAAAAAAAAzEg/AAAAAAAAAAAAzEg/zEg/AAAAAAAAAAAAzEg/zEg/zEg/zEg/AAAAAAAAAAAAAAAAzEg/AAAAAAAAAAAAAAAAJBztJBztAAAAzEg/AAAAzEg/zEg/zEg/AAAAJBztAAAAAAAAzEg/AAAAAAAAAAAAAAAAJBztAAAAAAAAAAAAzEg/zEg/AAAAAAAAJBztAAAAAAAAAAAAzEg/zEg/AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
}
```

### Sensors

The sensor topic path is valid if the sensor is available!

- Temperature in °C: &lt;HOSTNAME&gt;/sensors/0/temperature/state
- Humidity in %: &lt;HOSTNAME&gt;/sensors/1/humidity/state
- Illuminance in lx: &lt;HOSTNAME&gt;/sensors/2/illuminance/state
- Battery SOC in %: &lt;HOSTNAME&gt;/sensors/3/soc/state
- External power supply present (`true`/`false`): &lt;HOSTNAME&gt;/sensors/9/externalPower/state

## Issues, Ideas And Bugs

If you have ideas or found a bug, create an [issue](https://github.com/BlueAndi/Pixelix/issues). If you want to fix it yourself, clone the repository and open a pull request.

## License

The whole source code is published under the [MIT license](http://choosealicense.com/licenses/mit/).
Consider the different licenses of the used third party libraries too!

## Contribution

Unless you explicitly state otherwise, any contribution intentionally submitted for inclusion in the work by you, shall be licensed as above, without any
additional terms or conditions.
