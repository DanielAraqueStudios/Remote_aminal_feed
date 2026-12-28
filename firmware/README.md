# Firmware — ESP32-S3 Pump Controller

Target board: generic ESP32-S3-DevKitC-1 (N16R8-class), Arduino framework, latest Arduino-ESP32 core (3.x). Pin choices that depend on the exact board variant are marked `[VERIFY FOR YOUR S3 BOARD]`.

## Layout

Each sketch is **self-contained**: no shared `lib/` folder. Every test sketch and the final main sketch carries its own copy of any shared logic (e.g. the logger) inline in its single `.ino` file.

```
firmware/
├── pump_controller/         (main sketch — not yet created; will fold in all proven sprints)
└── tests/
    ├── t01_serial_cli/      (DONE — this sprint)
    ├── t02_wifi/
    ├── t03_mqtt/
    ├── t04_hbridge_pump/
    └── t05_integration/
```

## Sprint plan

Each sprint: self-contained test sketch → bench procedure → user runs on hardware → sign-off → its logic gets folded into `pump_controller/pump_controller.ino` once all sprints are done.

1. Serial CLI + leveled logger
2. WiFi manager (connect, reconnect, `wifi status` command)
3. MQTT manager (TLS connect to the new independent broker, subscribe `pump/station1/command`, publish `pump/station1/state`)
4. L298N pump driver (direction pins fixed, enable pin on/off, max-run-time cutoff enforced in the driver itself, boots OFF)
5. Integration: safety supervisor (WiFi/MQTT loss → pump off), full MQTT command→pump→state round trip, failure-mode bench tests

## t01_serial_cli — bench test

**Wiring:** none needed — just USB serial to the ESP32-S3.

**Procedure:**

1. Flash `tests/t01_serial_cli/t01_serial_cli.ino` (fully self-contained, nothing else to include).
2. Open a serial monitor at **115200 baud**.
3. On boot, confirm a ready message is printed in the `[millis][LEVEL][module] message` format.
4. Type `help` — verify all four commands are listed.
5. Type `status` — verify firmware name, sprint label, free heap, and uptime (ms) are printed.
6. Type `loglevel DEBUG` — verify the logger confirms the new level; repeat for `ERROR`, `WARN`, `INFO`. Type `loglevel BOGUS` — verify an ERROR-level message names the bad argument, no crash.
7. Type an unrecognized command (e.g. `foo`) — verify an ERROR-level message names the unrecognized input, no crash.
8. Type `reboot` — verify the device restarts and reprints the ready message.

**Pass/fail criteria:**

- Pass: all commands in step 4–8 behave exactly as described, device never hangs or crashes, no `delay()`-induced input lag, log lines always follow the `[millis][LEVEL][module] message` format.
- Fail: any unhandled input crashes or hangs the sketch, any command fails to produce the described output, or log formatting deviates.

## t02_wifi — bench test

**Wiring:** none needed — just USB serial to the ESP32-S3; a reachable 2.4GHz WiFi network.

**Procedure:**

1. Edit the CREDENTIALS block at the top of `tests/t02_wifi/t02_wifi.ino` directly and fill in real `WIFI_SSID`/`WIFI_PASSWORD` before flashing.
2. Flash `tests/t02_wifi/t02_wifi.ino`, open serial monitor at 115200 baud. WiFi connect/reconnect runs in a task pinned to Core 0; the serial CLI runs in a task pinned to Core 1.
3. On boot, confirm an INFO "connecting" log, then an INFO "connected" log with IP and RSSI once joined.
4. Type `status` — verify wifi connected state, SSID, IP, RSSI, and uptime are printed.
5. Type `wifi disconnect` — verify a disconnect log and that `status` reports disconnected with no further reconnect attempts.
6. Leave it disconnected and confirm no reconnect attempts occur (manual disconnect suppresses backoff).
7. Type `wifi connect` — verify it reconnects and logs success.
8. Power off the AP briefly (or otherwise force a drop) and confirm WARN "disconnected" log, then repeated INFO reconnect-attempt logs with increasing backoff (1s/2s/4s/8s/.../capped ~30s), then reconnect on AP return.
9. Type `reboot` — verify restart and reconnection.

**Pass/fail criteria:**

- Pass: connect/disconnect/reconnect events log at the correct levels, backoff increases and caps as specified, `loop()` never blocks on `delay()`, manual disconnect/connect CLI commands work as described.
- Fail: sketch blocks or hangs during reconnect, backoff does not increase/cap, or manual disconnect still auto-reconnects.

## t03_mqtt — bench test

**Wiring:** none needed — just USB serial; WiFi network; reachable MQTT broker over TLS (not yet deployed — this test can only be fully exercised once a broker exists; until then, verify logs and CLI behave sensibly through the WiFi-connected/MQTT-disconnected state).

**Procedure:**

1. Edit the CREDENTIALS block at the top of `tests/t03_mqtt/t03_mqtt.ino` directly and fill in real WiFi + MQTT host/port/username/password/CA cert before flashing.
2. Flash `tests/t03_mqtt/t03_mqtt.ino`, open serial monitor at 115200 baud. WiFi + MQTT connect/reconnect/loop() run in a task pinned to Core 0; the serial CLI runs in a task pinned to Core 1.
3. Confirm WiFi connects, then MQTT connect attempts begin logging with increasing backoff if the broker is unreachable.
4. Once connected to a real broker: confirm an INFO "connected" log, a subscribe to `pump/station1/command`, and an initial state publish `{"status":"OFF","reason":"command"}`.
5. Publish `"ON"` to `pump/station1/command` from another MQTT client — verify an INFO log of the received command and a state publish `{"status":"ON","reason":"command"}`. Repeat for `"OFF"`.
6. Type `status` — verify wifi/mqtt connection state, broker host, and last message in/out are printed.
7. Type `mqtt pub ON` — verify a manual test publish to the state topic.
8. Kill the broker connection and confirm non-blocking reconnect with backoff, then resumed subscription on reconnect.
9. Type `reboot` — verify restart and reconnection.

**Pass/fail criteria:**

- Pass: MQTT reconnect never blocks `loop()`, received commands are logged and published correctly, CLI commands behave as described, no pump hardware is touched by this sketch.
- Fail: sketch blocks on MQTT connect/reconnect, commands are mis-parsed, or state payloads don't match the documented JSON shape.

## t04_hbridge_pump — bench test

**Wiring:** L298N H-bridge driving a 12V DC pump. IN1 → GPIO4, IN2 → GPIO5 (both `[VERIFY FOR YOUR S3 BOARD]`). ENA tied HIGH via onboard jumper, or if removed, driven from GPIO6 (`[VERIFY FOR YOUR S3 BOARD]`). Pump's own power from a 12V supply through the L298N's motor output, not from the ESP32.

**SAFETY:** dry-running damages many pumps — do not run `pump on` without water/fluid present unless the pump is rated for dry-run. Observe first power-on closely.

**Procedure:**

1. Flash `tests/t04_hbridge_pump/t04_hbridge_pump.ino`, open serial monitor at 115200 baud.
2. Confirm on boot the pump is OFF (no motor spin) and a WARN dry-run reminder is logged.
3. Type `status` — verify pump state OFF and default max run time (600000 ms / 10 minutes) are printed.
4. With fluid present, type `pump on` — verify the pump runs and `status` shows elapsed run time increasing.
5. Type `pump off` — verify the pump stops immediately.
6. Type `maxrun 10` then `pump on` — verify the pump auto-shuts-off after ~10s with a WARN "PUMP" log naming the cutoff reason.
7. Type `reboot` — verify restart and that the pump is OFF immediately after boot.

**Pass/fail criteria:**

- Pass: pump boots OFF, `pump on`/`pump off` work immediately, max-run-time cutoff fires within the configured window using only `millis()` (no `delay()` in `loop()`), `maxrun` changes the limit at runtime.
- Fail: pump is ever energized unexpectedly (e.g. on boot), max-run-time cutoff fails to fire or blocks `loop()`, or GPIO pins don't match the board after verification.

## t05_integration — bench test

**Wiring:** same as t04 (L298N + pump) plus WiFi/MQTT as in t02/t03.

**SAFETY:** dry-running damages many pumps — do not run `pump on` without water/fluid present unless the pump is rated for dry-run.

**Procedure:**

1. Edit the CREDENTIALS block at the top of `tests/t05_integration/t05_integration.ino` directly and fill in real WiFi + MQTT values before flashing.
2. Flash `tests/t05_integration/t05_integration.ino`, open serial monitor at 115200 baud. WiFi + MQTT connect/reconnect/loop() run in a task pinned to Core 0; the serial CLI, pump control, and safety supervisor run in a task pinned to Core 1.
3. Confirm pump boots OFF, WiFi and MQTT connect, and an initial state publish occurs.
4. Publish `"ON"` to `pump/station1/command` — verify the pump actually turns on and a state publish `{"status":"ON","reason":"command"}` follows. Publish `"OFF"` — verify it turns off similarly.
5. Type `maxrun 10`, send `"ON"` via MQTT, and confirm auto-shutoff after ~10s with a WARN "PUMP" log and a state publish `{"status":"OFF","reason":"max_runtime"}`.
6. With the pump ON, disconnect WiFi (e.g. disable the AP) for more than the grace period (default 10s) — verify a WARN "PUMP" log force-cutting the pump, then once WiFi/MQTT reconnect, a deferred state publish `{"status":"OFF","reason":"wifi_loss"}`.
7. Repeat step 6 but drop only the MQTT broker connection (WiFi stays up) — verify the same cutoff behavior with `reason: "mqtt_loss"`.
8. Type `pump on` / `pump off` locally via CLI — verify the same safety rules (max runtime, connectivity-loss cutoff) still apply, and that state is published matching local overrides.
9. Type `status` — verify full system status (wifi, mqtt, pump, uptime) is printed.
10. Type `reboot` — verify restart, pump OFF on boot, and reconnection.

**Pass/fail criteria:**

- Pass: pump boots OFF, MQTT commands and local CLI both drive the pump correctly, max-run-time and connectivity-loss cutoffs both fire using only `millis()`-based timing (no `delay()` in `loop()`), state publishes carry the correct `reason` in each case, deferred publishes land once connectivity returns.
- Fail: pump is driven unsafely (e.g. stays on past a cutoff, or turns on unexpectedly), any cutoff blocks `loop()`, or published `reason` values don't match the triggering event.
