# PIXELIX <!-- omit in toc -->

![PIXELIX](../images/LogoBlack.png)

[![License](https://img.shields.io/badge/license-MIT-blue.svg)](http://choosealicense.com/licenses/mit/)

## SW Architecture <!-- omit in toc -->

- [Purpose](#purpose)
- [Scope](#scope)
- [Context](#context)
- [Layers](#layers)
  - [Application Layer](#application-layer)
  - [Service Layer](#service-layer)
  - [Hardware Abstraction Layer](#hardware-abstraction-layer)
- [Platforms](#platforms)
- [Services](#services)
  - [Service Interface And Facade](#service-interface-and-facade)
  - [Service Lifecycle](#service-lifecycle)
  - [Service Catalogue](#service-catalogue)
  - [Topic Handling](#topic-handling)
- [Plugin Concept](#plugin-concept)
  - [Static View](#static-view)
  - [Install And Uninstall](#install-and-uninstall)
  - [Configuration Handling](#configuration-handling)
  - [Slot Scheduling](#slot-scheduling)
- [Runtime Behaviour](#runtime-behaviour)
  - [System Startup](#system-startup)
  - [System States](#system-states)
- [Component Details](#component-details)
- [Diagram Sources](#diagram-sources)
- [Issues, Ideas And Bugs](#issues-ideas-and-bugs)
- [License](#license)
- [Contribution](#contribution)

## Purpose

The SW architecture provides an overview of the relationships between the different components of PIXELIX. It serves for understanding, maintaining, fixing and extending the software.

Two ideas shape the whole design:

- **Everything long-lived is a service.** A service implements the `IService` lifecycle (`start()`, `process()`, `stop()`) and is orchestrated by a generated facade. See [Services](#services).
- **Everything visible is a plugin.** A plugin is a self-contained display unit which is installed into a slot, scheduled by the display manager and exposed over REST and MQTT through a single topic model. See [Plugin Concept](#plugin-concept).

## Scope

This document is valid for the PIXELIX firmware. It describes the architecture, not the implementation of a single component.

Out of scope and covered elsewhere:

| Topic | Document |
| ----- | -------- |
| Component level design (graphics, widgets, audio, REST, MQTT, timers) | [DETAILS.md](DETAILS.md) |
| How to write a plugin | [../PLUGIN-DEV.md](../PLUGIN-DEV.md) |
| What each plugin does | [../PLUGINS.md](../PLUGINS.md) |
| MQTT and WebSocket API | [../MQTT.md](../MQTT.md), [../WEBSOCKET.md](../WEBSOCKET.md) |
| Home Assistant integration | [../HOMEASSISTANT.md](../HOMEASSISTANT.md) |
| Supported boards | [../boards](../boards) and [platformio.ini](../../platformio.ini) |

## Context

PIXELIX is not a complete system on its own. It interacts with neighbour systems over physical and logical interfaces. The context is the same on every target: an ESP32 board, the Ulanzi TC002 and the native simulator. How PIXELIX is deployed on a target is described per platform family, see [Platforms](#platforms).

![context-diagram](./svg/context.svg)

PIXELIX **provides** the local HMI (display and buttons), the web UI, the REST API and the WebSocket interface. It acts as a **client** towards the WiFi access point, the MQTT broker and any internet service a plugin pulls its data from.

## Layers

A layer may only use the layers below it. There is no upward dependency.

![general-layers](./svg/general_layers.svg)

| Layer | Location | Responsibility |
| ----- | -------- | -------------- |
| Application | `src/` | System state machine, display manager, plugin manager, button handling, web frontend |
| Service | `lib/*Service/`, `lib/BaseGfx`, `lib/YAGfx`, `lib/YAWidgets`, `lib/Views`, `lib/FadeEffects`, `lib/Fonts` | Reusable functionality, controlled by the application |
| HAL | `lib/Hal*/`, `lib/*Native/`, `lib/Tc002*/`, `src/Hal/` | Platform and board specific peripherals, one platform per build |
| General | `lib/Utilities`, `lib/Os`, `lib/Common`, `lib/Logging` | Utilities and OS abstractions, usable by every layer |

### Application Layer

The application layer owns the system lifecycle. `main` starts the state machine, which drives the system through its states and calls `Services::processAll()` while running.

![app-layer](./svg/app_layer.svg)

The three components in the `Generated` package are produced by the build scripts in `scripts/` into `src/Generated/`. They must not be edited manually.

### Service Layer

![service-layer](./svg/service_layer.svg)

### Hardware Abstraction Layer

The application and the services use the hardware only through the interfaces in `lib/HalInterface`. Every platform realizes them with its own libraries: the ESP32 families, the Ulanzi TC002 (Linux) and the native simulator. Exactly one platform is compiled into a build; it is selected by the environment in [platformio.ini](../../platformio.ini) together with [config/board.ini](../../config/board.ini) and [config/display.ini](../../config/display.ini). The drivers of a platform are described in its family document, see [Platforms](#platforms).

![hal-layer](./svg/hal_layer.svg)

## Platforms

The application, the services and the plugins are the same sources on every target. What differs per target is the HAL column, the feature profile (which services and plugins are compiled in, see `config/config*.ini`), the execution environment and the way PIXELIX is started and updated. The targets are grouped into platform families; each family has its own document with deployment, static view, startup and update, characteristics and optimisation notes.

| Family | Document | Environments | Characteristic |
| ------ | -------- | ------------ | -------------- |
| ESP32 4 MB | [esp32-4mb.md](platforms/esp32-4mb.md) | `az-delivery-devkit-v4-LED-32x8`, `esp32doit-devkit-v1-LED-32x8`, `esp32doit-devkit-v1-HUB75-64x64`, `esp32-nodemcu-LED-32x8` | Flash and RAM are the limit, profiles `small` / `tiny` |
| ESP32 8/16 MB | [esp32-large-flash.md](platforms/esp32-large-flash.md) | `adafruit_feather_esp32_v2-LED-32x8`, `lilygo-ttgo-t-display-TFT-32x8`, `m5stack_core-TFT-32x8` | Enough flash, internal RAM is the limit, profile `normal` |
| ESP32-S3 | [esp32-s3.md](platforms/esp32-s3.md) | `adafruit_matrixportal_s3-HUB75-64x64[-makapix]`, `esp32-s3-devkitc-1-n16r8v-LED-32x8`, `esp32-s3-devkitc-1-n16r8v-LED-32x16`, `lilygo-t-display-s3-TFT-32x8`, `lilygo-t-display-s3-TFT-64x16[-makapix]` | PSRAM on every board, Makapix variants with PSRAMFS |
| ESP32-S2 | [esp32-s2.md](platforms/esp32-s2.md) | `wemos_lolin_s2_mini-LED-32x8` | Single core, no I2S audio |
| Ulanzi TC001 | [ulanzi-tc001.md](platforms/ulanzi-tc001.md) | `ulanzi-tc001-LED-32x8` | ESP32 4 MB product with battery and buzzer |
| Ulanzi TC002 | [ulanzi-tc002.md](platforms/ulanzi-tc002.md) | `ulanzi-tc002-LED-52x16` | Linux program with supervisor and web update with rollback |
| Native simulator | [native.md](platforms/native.md) | `native`, `native-LED-32x16`, `native-LED-52x16`, `native-LED-64x64` | Windows / Linux host, SDL3 window |

The ESP32 families and the Ulanzi TC001 share the boot chain, the update path over the PixelixUpdater, the partition table structure and the FreeRTOS task model. They are described once in [esp32-common.md](platforms/esp32-common.md).

## Services

### Service Interface And Facade

Every service realizes `IService` and is a singleton. The generated `Services` facade is the single place which knows the service list and the start/stop order.

![service-interface](./svg/service_interface.svg)

### Service Lifecycle

`Services::startAll()` starts the services in list order. If one of them fails, the already started services are stopped again, so a partially started system is never left running. `Services::stopAll()` stops them in **reverse** order.

![service-lifecycle](./svg/service_lifecycle.svg)

The lifecycle is driven by the system state machine:

| Call | Driven by |
| ---- | --------- |
| `Services::startAll()` | `InitState::entry()`; on failure the state machine goes to `ErrorState` with `ERROR_ID_SERVICE` |
| `Services::processAll()` | `InitState::process()`, `ConnectingState::process()`, `ConnectedState::process()` |
| `Services::stopAll()` | `ErrorState::entry()`, `RestartState::process()` |

### Service Catalogue

The start order below is the order in the generated service list.

| # | Service | Purpose | Settings topic | Configuration file |
| - | ------- | ------- | -------------- | ------------------ |
| 1 | `SettingsService` | Persistent settings in the non-volatile storage (NVS on ESP32, a file on Linux and the host), via `Preferences` | - | - |
| 2 | `MqttService` | MQTT broker connectivity, publish and subscribe | `mqttService/mqtt` | `/configuration/mqttService.json` |
| 3 | `TopicHandlerService` | Integration hub between the topic APIs and the feature modules | - | - |
| 4 | `FileMgrService` | Access to files in the filesystem | - | - |
| 5 | `RestService` | Outgoing REST requests for plugins, one at a time | - | - |
| 6 | `MelodyService` | Plays a single RTTTL melody on the buzzer | - | - |
| 7 | `AlarmService` | Repeats an alarm melody until it is stopped or 5 min elapsed; only with `MelodyService` | `alarmService/alarm`, `alarmService/config` | `/configuration/alarmService.json` |
| 8 | `TimerService` | Scheduled display control and alarms, up to 8 timers, evaluated every 100 ms | `timerService/timer/<n>` | `/configuration/timerService/timer<n>.json` |
| 9 | `HttpService` | Outgoing HTTP and HTTPS requests, executed in a worker task | - | - |
| - | `AudioService` | Audio capture, spectrum analyzer and tone detection | - | - |

`AudioService` realizes `IService` as well, but it is **not** part of the generated service list. The plugins which need audio start and stop it on demand.

### Topic Handling

Both REST and MQTT route through `TopicHandlerService` using one unified topic model. A feature module (a plugin or a service) registers its topics once; the registered topic handlers expose them over their respective transport.

| Element | Form |
| ------- | ---- |
| Entity id of a plugin | `display/plugin/<PLUGIN-ALIAS>` |
| REST URL | `<BASE-URI>/[<ENTITY-ID>/]<TOPIC>` |
| MQTT, readable | `<DEVICE-ID>/[<ENTITY-ID>/]<TOPIC>/state` |
| MQTT, writable | `<DEVICE-ID>/[<ENTITY-ID>/]<TOPIC>/set` |

Every plugin always has a unique alias. The alias is the only plugin address used in a topic path.

A readable topic is published initially after registration, after connection establishment, and on change. `TopicHandlerService` polls the feature modules for changes every 500 ms.

![topic-handler-service-diagram](./svg/topic_handler_service.svg)

## Plugin Concept

A plugin is a self-contained display unit. It is created by a factory, installed into a display slot, scheduled by the display manager and exposed over the topic APIs.

### Static View

![plugin-service-static-diagram](./svg/plugin-service.svg)

`Plugin` implements every method of `IPluginMaintenance` except `update()`, so a concrete plugin only overrides what it really needs. The plugin specific interface must be protected against concurrent access, because a REST request is handled in the web server task while the plugin is processed in the `processTask` (a FreeRTOS task on ESP32, a thread on Linux and the host).

### Install And Uninstall

![plugin-service-dynamic-diagram](./svg/plugin-service-dynamic.svg)

### Configuration Handling

A plugin configuration lives in `/configuration/<PLUGIN-UID>.json`. It is read on `start()` and removed on `stop()`, so unused configurations do not waste flash space.

A write via the topic APIs never touches the flash directly. The topic handler only updates the in-memory configuration and marks it as changed; the plugin writes it during its own processing. This keeps the slow flash access out of the web server task.

![plugin-cfg-handling-dynamic-diagram](./svg/plugin_cfg_handling.svg)

### Slot Scheduling

The display manager cycles through the slots. Each slot holds at most one plugin and has a configurable duration. A duration of 0 ms disables the timer, so the slot stays active until another condition appears.

![slot-handling-diagram](./svg/slot_handling.svg)

## Runtime Behaviour

### System Startup

![startup-diagram](./svg/startup.svg)

### System States

![system-states-diagram](./svg/system_state_machine.svg)

## Component Details

The component level design is documented in [DETAILS.md](DETAILS.md): hardware abstraction layer internals, graphics and widgets, button debouncing, audio service and spectrum analyzer, REST service, MQTT service, timer service, and the topic model reference.

## Diagram Sources

The diagrams are PlantUML. The sources are in [uml/](uml/), the rendered SVGs in [svg/](svg/).

Render them with:

```cmd
plantuml2svg.bat
```

The script downloads `plantuml.jar` on first use and converts every file in `uml/` into `svg/`. The output file name is taken from the name behind `@startuml`, therefore **the diagram name must always match its file name**, otherwise the links in this document break.

## Issues, Ideas And Bugs

If you have ideas or found a bug, create an [issue](https://github.com/BlueAndi/Pixelix/issues). If you want to fix it yourself, clone the repository and open a pull request.

## License

The whole source code is published under the [MIT license](http://choosealicense.com/licenses/mit/).
Consider the different licenses of the used third party libraries too!

## Contribution

Unless you explicitly state otherwise, any contribution intentionally submitted for inclusion in the work by you, shall be licensed as above, without any
additional terms or conditions.
