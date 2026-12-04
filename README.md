# incubator-node

ESP-IDF/FreeRTOS firmware for an ESP32-based smart incubator: reads temperature/humidity, drives a heater relay, cooler MOSFET, alarm buzzer, and a 28BYJ-48 stepper motor for egg-turning, and talks to a Raspberry Pi over MQTT for telemetry and remote control.

Part of a larger system - see [`rpi-platform`](https://github.com/stefancosin/rpi-platform) for the RPi-side MQTT broker bridge and web dashboard this firmware talks to.

## Architecture

Three FreeRTOS tasks, each owning a disjoint set of hardware, communicating through queues instead of shared globals:

```
SensorTask ──┐
             ├──controlQueue──► ControlTask ──motorQueue──► MotorTask
MqttLink ────┘                  (LCD, heater,                (stepper)
                                  cooler, alarm)
```

- **SensorTask** - reads the DHT11 every 2s, publishes `incubator/sensors/temperature|humidity` over MQTT, and forwards a `SensorReading` event to `ControlTask`. Pinned to CPU core 1, away from the WiFi driver on core 0, after a standalone test showed the DHT11 read failing intermittently with WiFi active but succeeding 29/29 times in isolation.
- **ControlTask** - the single consumer of `controlQueue`, so LCD/relay writes from a sensor reading, an MQTT command, or a mode switch are never interleaved. Owns the LCD, heater relay, cooler MOSFET, and alarm buzzer directly. Runs the AUTO/MANUAL state machine and a software timer that triggers the periodic AUTO egg-turn.
- **MotorTask** - exclusively owns the stepper motor, consuming its own `motorQueue` so a 2048-step 180° turn (~4 seconds, one step every 2 ms) never blocks sensor reads or MQTT handling. A MANUAL `off` command interrupts an in-progress AUTO turn immediately rather than waiting it out. In AUTO mode the eggs are turned once per hour and the direction alternates on every turn, so they rock back and forth (about +/-45° of egg rotation) instead of rolling in circles.
- **IncubatorState** - mutex-protected shared state (mode, last sensor reading, each actuator's on/off state, AUTO thresholds) that every task reads/writes through instead of plain globals. `ControlTask` and `MotorTask` are the only writers, each owning a disjoint set of peripherals.
- **MqttLink** - subscribes to `incubator/peripherals/+/set` and translates every recognized message into a `ControlEvent` pushed onto `ControlTask`'s queue. This is the only thing the MQTT event handler does - `ControlTask` remains the sole place actuator/mode decisions are actually made.

## Hardware

| Peripheral | Pin(s) | Notes |
|---|---|---|
| DHT11 (temp/humidity) | GPIO4 | Bit-banged, critical-section-protected read |
| LCD (I2C, PCF8574) | SDA=GPIO21, SCL=GPIO22 | 16x2, HD44780 |
| Alarm/buzzer | GPIO18 | |
| Heater relay | GPIO19 | |
| Cooler | GPIO23 | Driven by an IRFZ44N MOSFET, not a relay |
| Stepper (28BYJ-48) | IN1-4 = GPIO25/26/27/14 | Via a ULN2003 driver board, powered separately from the ESP32 to avoid brownout |

Adjust `main/incubator_config.h` if your board doesn't expose the same pins (several of the above were moved from more "obvious" choices because this specific board - likely a WROVER variant - doesn't expose GPIO16/17).

## MQTT

Connects to the broker configured via `idf.py menuconfig` and talks the topic scheme the RPi platform expects - see [`rpi-platform`'s README](https://github.com/stefancosin/rpi-platform#mqtt-topic-scheme) for the full table. In short:

- Publishes sensor readings to `incubator/sensors/<name>`
- Publishes each actuator's (and `mode`'s, and the AUTO thresholds') state to `incubator/peripherals/<name>/state` on every real transition, and re-publishes all of them on every (re)connect to the broker. State messages are published with the retain flag, so a platform that starts later still receives the last known state; sensor readings and `/set` commands are not retained
- Subscribes to `incubator/peripherals/+/set` for incoming commands

Actuator `/set` commands are only honored in MANUAL mode; a `mode`/threshold `/set` is always honored.

### WiFi and finding the broker

The node joins the SSID set under `idf.py menuconfig`; a second network must be configured as a fallback (for example a second access point for when the usual router isn't around), and the node refuses to start if either network has no SSID or password. `WifiConnection` never gives up: after 3 failed attempts on one network it moves on to the other, and keeps alternating - also after the first connection, so a network that disappears is followed automatically instead of leaving the node offline until reboot. `MqttLink` additionally watches the broker: if it stays unreachable for 60 s while WiFi still looks fine (say the broker's host moved to a different network), it asks WiFi to switch networks.

The broker is addressed by name (`rpi-platform.local` by default) instead of a fixed IP: lwIP resolves `.local` names with a one-shot mDNS query, so the address can change with the network without reflashing.

## Building and flashing

Requires [ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/get-started/index.html) (built against v5.3).

```bash
. $IDF_PATH/export.sh
idf.py set-target esp32
idf.py menuconfig   # set WiFi SSID/password and the MQTT broker URI under
                     # "Incubator Node Configuration"
idf.py -p /dev/ttyUSB0 build flash monitor
```

`sdkconfig` (the generated file with your actual WiFi credentials in plaintext) is gitignored - only `sdkconfig.defaults` (placeholder values) is tracked.

Note: `idf.py monitor` resets the board on open (RTS/DTR toggle), which also wipes any runtime state set over MQTT (mode, AUTO thresholds) since `IncubatorState` is in-memory only.
