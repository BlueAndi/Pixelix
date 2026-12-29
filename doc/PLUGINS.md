# PIXELIX <!-- omit in toc -->

![PIXELIX](./images/LogoBlack.png)

[![License](https://img.shields.io/badge/license-MIT-blue.svg)](http://choosealicense.com/licenses/mit/)

## Plugins <!-- omit in toc -->

The content of the display can be configured by installing an individual set of plugins.
Each plugin is identified by its unique UID.

- [Generic plugins](#generic-plugins)
  - [GrabViaMqttPlugin](#grabviamqttplugin)
  - [GrabViaRestPlugin](#grabviarestplugin)
  - [IconTextPlugin](#icontextplugin)
  - [IconTextLampPlugin](#icontextlampplugin)
  - [MultiIconPlugin](#multiiconplugin)
- [Dedicated plugins](#dedicated-plugins)
  - [BatteryPlugin](#batteryplugin)
  - [ChicagoBusTrackerPlugin](#chicagobustrackerplugin)
  - [CountdownPlugin](#countdownplugin)
  - [DateTimePlugin](#datetimeplugin)
  - [DDPPlugin](#ddpplugin)
    - [xlights Configuration](#xlights-configuration)
  - [FirePlugin](#fireplugin)
  - [GameOfLifePlugin](#gameoflifeplugin)
  - [GruenbeckPlugin](#gruenbeckplugin)
  - [MakapixPlugin](#makapixplugin)
  - [MatrixPlugin](#matrixplugin)
  - [OpenMeteoPlugin](#openmeteoplugin)
  - [OpenWeatherPlugin](#openweatherplugin)
  - [RainbowPlugin](#rainbowplugin)
  - [SensorPlugin](#sensorplugin)
  - [SignalDetectorPlugin](#signaldetectorplugin)
  - [SoundReactivePlugin](#soundreactiveplugin)
  - [SunrisePlugin](#sunriseplugin)
  - [SysMsgPlugin](#sysmsgplugin)
  - [TempHumidPlugin](#temphumidplugin)
  - [TestPlugin](#testplugin)
  - [VolumioPlugin](#volumioplugin)
  - [WifiStatusPlugin](#wifistatusplugin)
  - [WormPlugin](#wormplugin)
- [Issues, Ideas And Bugs](#issues-ideas-and-bugs)
- [License](#license)
- [Contribution](#contribution)

## Generic plugins

The generic plugins allow the user to control the different UI elements described in the plugin name via the [REST API](https://app.swaggerhub.com/apis/BlueAndi/Pixelix/1.10.0).

### GrabViaMqttPlugin

The plugin can grab information in JSON format via MQTT and shows it on the display.
[Configuration examples](./grabConfigs/mqtt/) may help to configure.

Whether the icon scrolls together with the text or whether it stands still and only the text scrolls next to it, can be configured per plugin instance (`scrollIcon`), see [IconTextPlugin](#icontextplugin).

### GrabViaRestPlugin

The plugin can grab information in JSON format via REST API and shows it on the display.
Each part can be set separately via the [REST API](https://app.swaggerhub.com/apis/BlueAndi/Pixelix/1.10.0#/GrabViaRestPlugin).
[Configuration examples](./grabConfigs/rest/) may help to configure.
Optionally additional HTTP request headers (e.g. `Authorization`) can be configured with the `headers` object, which is available on the plugin's web page too. The web page can also load a JSON configuration file (like the [configuration examples](./grabConfigs/rest/)) into its form and save the current form as JSON file.

Whether the icon scrolls together with the text or whether it stands still and only the text scrolls next to it, can be configured per plugin instance (`scrollIcon`), see [IconTextPlugin](#icontextplugin).

### IconTextPlugin

The IconTextPlugin shows an icon on left side, text on right side. If no text is set, the plugin will be skipped in the slot.\
Each part can be set separately via the [REST API](https://app.swaggerhub.com/apis/BlueAndi/Pixelix/1.10.0#/IconTextPlugin).

A too long text will scroll. Whether the icon scrolls together with the text or whether it stands still and only the text scrolls next to it, can be configured per plugin instance (`scrollIcon`). By default only the text scrolls.

If MQTT is built in and enabled, it will support Home Assistant MQTT discovery.

### IconTextLampPlugin

The IconTextLampPlugin shows an icon on left side, text on right side and lamps at the bottom.\
Each part can be set separately via the [REST API](https://app.swaggerhub.com/apis/BlueAndi/Pixelix/1.10.0#/IconTextLampPlugin).

A too long text will scroll. Whether the icon scrolls together with the text or whether it stands still and only the text scrolls next to it, can be configured per plugin instance (`scrollIcon`). By default only the text scrolls.

If MQTT is built in and enabled, it will support Home Assistant MQTT discovery.

### MultiIconPlugin

The MultiIconPlugin shows multiple icons on the display.\
Each icon can be set separately via the [REST API](https://app.swaggerhub.com/apis/BlueAndi/Pixelix/1.10.0#/MultiIconPlugin).

## Dedicated plugins

Dedicated plugins are plugins which only serves one single purpose thy are only internally configurable.

### BatteryPlugin

This plugin displays a battery symbol with a state of charge bar and the state of charge in percent. It uses the first sensor which provides the state of charge.

* The bar and the text change their color from red (0 %) over yellow (50 %) to green (100 %).
* The battery symbol is shown horizontal. If the display offers more height than width for the symbol, e.g. 52x16, it is shown vertical.
* A critical state of charge (10 % or less) is signaled by a blinking red border.
* If a sensor reports an external power supply (channel `externalPower`, e.g. the charging dock of the Ulanzi TC002 or the simulated sensor of the native build), the bar grows step by step from the state of charge to full to show that the battery is charging. A critical state of charge doesn't blink then.
* If no battery sensor is available, a gray battery symbol with `--%` is shown.

### ChicagoBusTrackerPlugin

Fetches upcoming bus arrival times from the [CTA Bus Tracker API](https://ctabustracker.com). Each plugin instance handles a single route + stop + direction.

To use it, you need to [create a developer account with the CTA and request a Bus Tracker API key](https://www.ctabustracker.com/account). It is recommended to first set only the API Key in the plugin configuration, then allow up to 2 minutes for the default data to be fetched: upcoming bus times for `55 to Museum of Science & Industry from 55th Street & St. Louis`.

Once you've confirmed the route information is loading correctly, proceed with configuring the route + direction + stop.

Note that CTA's API is not the most reliable service in the world -- brief outages are fairly common, so wait and try again before giving up.

Also note that if a given bus route is not currently operating, or there are no expected arrivals within the next 30 minutes, the display will read `NO DATA` - this does not necessarily indicate an issue with the plugin, nor an API outage.

All configuration can also be set via the REST API, and route information can be queried with these endpoints:

- `/chicagobusroutes`: returns all CTA bus routes, their ID numbers, and their display names
- `/chicagobusdirections?rt=XX`: Returns the valid directions for the given route number, usually `["Eastbound", "Westbound"]` or `["Northbound", "Southbound"]`. `XX` is the bus route ID, such as `4`, `55`, `X49`, `151`, etc.
- `/chicagobusstops?rt=XX&dir=$DIRECTION`: returns a list of all stops for a given route and direction, with their numeric ID and display name. `XX` is the route ID, such as `4`, `55`, `X49`, `151`, etc. `$DIRECTION` is one of the verbatim strings from the `/ctabusdirections` response: usually one of `Eastbound`, `Westbound`, `Northbound`, `Southbound`

### CountdownPlugin

The CountdownPlugin shows the remaining days until a configured target date.\
Target date and the description of the target day (plural/singular form) can be set via the [REST API](https://app.swaggerhub.com/apis/BlueAndi/Pixelix/1.10.0#/CountdownPlugin).

Whether the icon scrolls together with the text or whether it stands still and only the text scrolls next to it, can be configured per plugin instance (`scrollIcon`), see [IconTextPlugin](#icontextplugin).

### DateTimePlugin

The plugin shows the current time and/or date.

If date and time are configured, first the time will be shown for half of the slot duration and after it the date. It can be configured to show only the date or only the time as well.

Below the day of the week is shown, starting from the left with Monday.

Configure the date and time format in the plugin configuration JSON file. The format itself is according to strftime(). For colorization text properties can be added.

By default the local time (see time zone in the settings) is used. It can be overwritten by the plugin configuration.

It can be set what shall be shown via the [REST API](https://app.swaggerhub.com/apis/BlueAndi/Pixelix/1.10.0#/DateTimePlugin).

### DDPPlugin

The plugin setup a server supporting the Distributed Display Protocol (DDP), which is used e.g. by [xlights](https://www.xlights.org) or [LedFx](https://www.ledfx.app).

Supported formats:

- RGB with 24-bit per pixel

#### xlights Configuration

- Add Ethernet controller
  - Name: Pixelix
  - IP Address: &lt;IP-ADDRESS&gt;
  - Protocol: DDP
- Add layout
  - Create new matrix
    - Name: Matrix8x32
  - Matrix
    - Strings: 8
    - Nodes/String: 32
    - Strands/String: 1
    - Starting Location: Top Left
    - Controller: Pixelix
  - Controller Connection
    - Port: 1
    - Protocol: LED Panel Matrix
  - String Properties
    - String Type: RGB Nodes
  - Appearance
    - Pixel Size: 10
    - Pixel Style: Square

### FirePlugin

The FirePlugin shows a animated fire on the display.

### GameOfLifePlugin

The GameOfLifePlugin shows the game of life game on the display.

### GruenbeckPlugin

The GruenbeckPlugin shows the remaining system capacity (parameter = D_Y_10_1 ) of the Gruenbeck softliQ SC18 via the system's RESTful webservice.\
The IP address of the Gruenbeck webserver can be set via the [REST API](https://app.swaggerhub.com/apis/BlueAndi/Pixelix/1.10.0#/GruenbeckPlugin).

Whether the icon scrolls together with the text or whether it stands still and only the text scrolls next to it, can be configured per plugin instance (`scrollIcon`), see [IconTextPlugin](#icontextplugin).

### MakapixPlugin

This plugin is a Makapix player ([https://makapix.club](https://makapix.club)) that plays pixel artwork.

### MatrixPlugin

The plugin shows the effect from the film "Matrix" over the whole display.

### OpenMeteoPlugin

The OpenMeteoPlugin shows the current weather conditions (icon and temperature) and one additional detail (UV index, humidity, or wind speed).\
Weather data is provided by [Open-Meteo](https://open-meteo.com/).\
The service is free for non-commercial use and does not require registration, an API key, or credit card information.
The coordinates (latitude & longitude) of your location and the desired additional information to be displayed can be set via the [REST API](https://app.swaggerhub.com/apis/BlueAndi/Pixelix/1.10.0#/OpenMeteoPlugin).

### OpenWeatherPlugin

The OpenWeatherPlugin shows the current weather conditions (icon and temperature) and one additional detail (UV index, humidity, or wind speed).\
Weather data is provided by [OpenWeather](https://openweathermap.org/).\
An API key is required; see [OpenWeather's documentation](https://openweathermap.org/appid) for details.\
Set your location's coordinates (latitude and longitude), API key, and the additional detail to display through the [REST API](https://app.swaggerhub.com/apis/BlueAndi/Pixelix/1.10.0#/OpenWeatherPlugin).

### RainbowPlugin

The RainbowPlugin shows an animated rainbow on the display.

### SensorPlugin

The plugin shows sensor values of the selected sensor channel.

Optionally an icon is shown in front of the value (`iconFileName`, empty for no icon). The format (`format`) defines the shown text: `%s` is replaced by the value with its unit, e.g. `{hc}Bat. SoC %s` shows "Bat. SoC 72 %". All text widget keywords like colors and alignment can be used, and a line feed starts a new line (entered as `\n` on the web page). An empty format shows the value right aligned, like `{hr}%s`.

### SignalDetectorPlugin

The plugin is able to detect a signal, which can be combined with up to 2 frequencies.\
Each frequency must be detected for a configurable duration.\
If no signal is detected, the plugin disables itself.\
When a signal is detected, it appears on the display for the configured slot duration. After the duration expires or the user changes slots, the plugin remains disabled until another signal is detected.\
A push notification can also be configured. By default, it uses GET; prefix the URL with `GET` or `POST` to choose the method. For example: `POST http://...`.
Each part can be set separately via the [REST API](https://app.swaggerhub.com/apis/BlueAndi/Pixelix/1.10.0#/SignalDetectorPlugin).

### SoundReactivePlugin

The plugin displays octave frequency bands based on ambient sound. It requires an INMP441 digital microphone connected to the I2S port.
Set the number of frequency bands through the [REST API](https://app.swaggerhub.com/apis/BlueAndi/Pixelix/1.10.0#/SoundReactivePlugin).

### SunrisePlugin

The SunrisePlugin shows the current sunrise and sunset times for a configured location.\
Set your location's coordinates (latitude and longitude) through the [SunrisePlugin REST API](https://app.swaggerhub.com/apis/BlueAndi/Pixelix/1.10.0#/SunrisePlugin).\
Powered by sunrise-sunset.org

Configure the time format in the plugin configuration JSON file. The format itself is according to strftime(). For colorization text properties can be added.

Whether the icon scrolls together with the text or whether it stands still and only the text scrolls next to it, can be configured per plugin instance (`scrollIcon`), see [IconTextPlugin](#icontextplugin).

### SysMsgPlugin

The SysMsgPlugin is a system plugin that displays important information to the user. It cannot be uninstalled.

### TempHumidPlugin

The TempHumidPlugin displays the temperature (in °C) and humidity (in %) based on readings from a sensor connected to Pixelix.

### TestPlugin

The TestPlugin can be used to check whether the LED matrix topology (layout) is correct or not.

### VolumioPlugin

The VolumioPlugin shows the current VOLUMIO state as icon and the played artist/title.\
If the VOLUMIO server is offline, the plugin gets automatically disabled, otherwise enabled.\
The host address of the Volumio webserver can be set via the [REST API](https://app.swaggerhub.com/apis/BlueAndi/Pixelix/1.10.0#/VolumioPlugin).

Whether the icon scrolls together with the text or whether it stands still and only the text scrolls next to it, can be configured per plugin instance (`scrollIcon`), see [IconTextPlugin](#icontextplugin).

### WifiStatusPlugin

The WifiStatusPlugin shows the current wireless signal strength.

### WormPlugin

The plugin shows animated worms on the display. If they find some meal, they will grow up. If they eat too much, they will explode.

## Issues, Ideas And Bugs

If you have ideas or found a bug, create an [issue](https://github.com/BlueAndi/Pixelix/issues). If you want to fix it yourself, clone the repository and open a pull request.

## License

The whole source code is published under the [MIT license](http://choosealicense.com/licenses/mit/).
Consider the different licenses of the used third party libraries too!

## Contribution

Unless you explicitly state otherwise, any contribution intentionally submitted for inclusion in the work by you, shall be licensed as above, without any
additional terms or conditions.
