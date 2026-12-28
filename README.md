# P180 ESPHome Component

Monitor an **AFERIY P180 / P180 Pro** power station over Bluetooth from
ESPHome and Home Assistant — battery level, input and output power, runtime
estimates, which outputs are on, and the station's own settings.

The component is **read-only by default**. The only optional write is the
[AC charge ceiling](#optional-ac-charge-ceiling) on supported P180 V1 units.

> **Register map and reverse-engineering notes** live in
> **[REGISTERS.md](REGISTERS.md)**: what each register means, how much evidence
> is behind it, and the workflow for mapping the ones that are still unknown.
> You don't need any of it to use the component.

## What it does

An ESP32 connects to the P180 over BLE and polls it. Every entity below is a
plain ESPHome entity, so it shows up in Home Assistant with no extra glue:

- **Battery** — level, discharge power, remaining runtime, time to full
- **AC** — input/output voltage and frequency, output power, charging power
- **Outputs** — AC, DC, USB and light on/off, light mode, USB watts
- **Grid** — an outage binary sensor that flips when mains is lost
- **Settings** — standby timers, screen timeout, charge/discharge limits,
  firmware versions, read from the station's settings table
- **Anything else** — any register or status bit can be exposed straight from
  YAML, with no C++ change

## Why

The AFERIY app is the only supported way to see any of this, and it is
phone-only, cloud-attached and has no automation hooks. This puts the same data
on your own network, in Home Assistant, where you can graph it, alert on it and
automate against it — in particular `grid_power`, which is a genuine outage
trigger.

## How it works

The P180 speaks **Modbus RTU wrapped in BLE GATT notifications**: the component
writes a request to characteristic `c304` on service `a002` and the station
answers on `c305`. Framing is standard Modbus with a CRC-16, with one quirk —
replies echo the request's start address and count, so a frame is
`addr | func | start | count | data | crc` rather than carrying the usual
byte-count header.

Two register tables are polled: the 100-register **status** table (`0x04`) every
`polling_interval`, and the 80-register **settings** table (`0x03`) every
`settings_interval`. The station also **pushes a status frame when something
changes**, so toggling an output shows up in about 100 ms rather than at the
next poll.

Everything else — the register offsets, and what evidence backs each one — is in
[REGISTERS.md](REGISTERS.md).

## Requirements

- An ESP32 within Bluetooth range of the station
- **ESPHome 2026.11.0 or newer** for the config as written below, which uses a
  sub-device with `relation: via`. The component itself builds on 2025.7.0 and
  later — see [Sub-device vs. flat node](#sub-device-vs-flat-node) to run on
  older versions
- The station's BLE MAC address — either from the official app or any BLE scanner app (look for a device named `AFERIY`, `FOSSIBOT` or `POWER`).

## Example configuration

A complete, working config exposing everything the component currently names.
Drop whatever you don't want; every entity is optional.

```yaml
esphome:
  # This names the ESP32 itself: its hostname and OTA identity, not the battery.
  name: esp32-ble-gateway
  friendly_name: ESP32 BLE Gateway
  min_version: 2026.11.0
  # The battery is a sub-device, so its entities group under "AFERIY P180" in
  # Home Assistant instead of taking over the whole node.
  devices:
    - id: p180_device
      name: "AFERIY P180"
      # A separate physical device reached through this node, not part of it.
      relation: via

esp32:
  board: esp32dev
  framework:
    type: esp-idf

api:
  encryption:
    key: "your_api_encryption_key_here"

wifi:
  ssid: !secret wifi_ssid
  password: !secret wifi_password

logger:
  level: INFO

external_components:
  - source:
      type: git
      url: https://github.com/ulope/esphome-p180
      ref: main
    components: [p180]

ble_client:
  - mac_address: "AA:BB:CC:DD:EE:FF"   # your P180's BLE MAC
    id: p180_ble

p180:
  id: p180_main
  ble_client_id: p180_ble
  polling_interval: 5s
  settings_interval: 60s

sensor:
  - platform: p180
    p180_id: p180_main

    # --- battery ---
    battery_percent:
      name: "Battery"
      device_id: p180_device
    # The station's own runtime estimate. Reads 0 while charging, when time to
    # empty is meaningless - use time_to_full then.
    remaining_time:
      name: "Remaining Time"
      device_id: p180_device
    time_to_full:
      name: "Time To Full"
      device_id: p180_device
    # Read REGISTERS.md before using this for energy accounting: it over-reads
    # while AC output is on, by an amount that is steady within a session but
    # varies between sessions.
    battery_discharge_power:
      name: "Battery Discharge Power"
      device_id: p180_device

    # --- AC ---
    ac_in_voltage:
      name: "AC Input Voltage"
      device_id: p180_device
    ac_in_frequency:
      name: "AC Input Frequency"
      device_id: p180_device
    ac_out_voltage:
      name: "AC Output Voltage"
      device_id: p180_device
    ac_out_frequency:
      name: "AC Output Frequency"
      device_id: p180_device
    output_power:
      name: "Output Power"
      device_id: p180_device
    # AC -> battery only. Total wall draw is this plus output_power; no single
    # register reports it.
    charging_power:
      name: "Charging Power"
      device_id: p180_device
    # Signed: + is AC output on battery, - is charging when grid-connected.
    ac_power:
      name: "AC Power"
      device_id: p180_device
    # Tracks the rear 1000 W / 500 W input switch.
    charge_rate_step:
      name: "Charge Rate Step"
      device_id: p180_device

    # --- outputs ---
    usb_output_power:
      name: "USB Output Power"
      device_id: p180_device

    # --- settings, read from the 0x03 table ---
    discharge_limit:
      name: "Discharge Limit"
      device_id: p180_device
    ac_charge_limit:
      name: "AC Charge Limit"
      device_id: p180_device
    silent_charge_current:
      name: "Silent Charge Current"
      device_id: p180_device
    screen_timeout:
      name: "Screen Timeout"
      device_id: p180_device
    ac_standby_time:
      name: "AC Standby Time"
      device_id: p180_device
    dc_standby_time:
      name: "DC Standby Time"
      device_id: p180_device
    usb_standby_time:
      name: "USB Standby Time"
      device_id: p180_device
    device_shutdown_time:
      name: "Device Shutdown Time"
      device_id: p180_device

    # --- firmware versions, constants ---
    ac_firmware_version:
      name: "AC Firmware"
      entity_category: diagnostic
      device_id: p180_device
    bms_firmware_version:
      name: "BMS Firmware"
      entity_category: diagnostic
      device_id: p180_device
    pv_firmware_version:
      name: "PV Firmware"
      entity_category: diagnostic
      device_id: p180_device
    panel_firmware_version:
      name: "Panel Firmware"
      entity_category: diagnostic
      device_id: p180_device

text_sensor:
  - platform: p180
    p180_id: p180_main

    # Off / On / SOS / Flash. The raw 0-3 number is also available as the
    # `light_mode` key on the `sensor:` platform if you prefer it.
    light_mode:
      name: "Light Mode"
      device_id: p180_device

binary_sensor:
  - platform: p180
    p180_id: p180_main

    connected:
      name: "P180 Connected"
      device_id: p180_device
    # Your outage sensor: off means mains was lost and the station switched to
    # battery.
    grid_power:
      name: "Grid Power"
      device_id: p180_device

    # --- outputs ---
    ac_output:
      name: "AC Output"
      device_id: p180_device
    dc_output:
      name: "DC Output"
      device_id: p180_device
    usb_output:
      name: "USB Output"
      device_id: p180_device
    light:
      name: "Light"
      device_id: p180_device

    # --- modes ---
    silent_charging:
      name: "Silent AC Charging"
      device_id: p180_device
    # On = DC, off = PV.
    dc_input_type:
      name: "DC Input Type is DC"
      device_id: p180_device
```

In Home Assistant, `binary_sensor.grid_power` going `off` means the P180 lost
AC input and switched to battery — that is the automation trigger you want for
outage alerts.

### Sub-device vs. flat node

The ESP32 and the battery are two different things, so the config keeps them
apart: the `esphome:` block names the ESP32, and the battery is a sub-device
that entities attach to with `device_id:`.

You get an "ESP32 BLE Gateway" device in Home Assistant with an "AFERIY P180"
nested under it, and the ESP32 stays free for anything else you put on it —
another BLE client, a second power station — each as its own sub-device, without
one of them claiming the node's identity. Each sub-device also accepts
`area_id:`.

Since **ESPHome 2026.11.0** every sub-device needs a `relation:`. The battery is
`via`: a separate physical device reached through the ESP32. (`child` is for a
logical part of the node itself.) Without it 2026.11 rejects the config with
`'relation' is a required option for [devices]`.

Older versions do not know the key, so pin `min_version:` to match what you run:

| ESPHome | What to change |
|---|---|
| 2026.11.0 and newer | nothing — the example as written |
| 2025.7.0 – 2026.10.x | drop the `relation:` line, set `min_version: 2025.7.0` |
| older | drop the `devices:` block and every `device_id:` line for a flat node |

**Migrating an existing install:** adding `device_id:` re-parents entities onto
the sub-device. Entity IDs are preserved, but anything referencing the *device*
(device triggers, device conditions, area assignment) changes, so check those.
Changing `name:` also changes the hostname — update your DNS/OTA target.

## Configuration reference

### `p180:` component

| Option | Default | Meaning |
|---|---|---|
| `ble_client_id` | *required* | The `ble_client:` to talk over |
| `allow_h27_write` | `false` | Enable confirmed AC charge ceiling changes on this station |
| `polling_interval` | `5s` | How often to read the status table (`0x04`) |
| `settings_interval` | `60s` | How often to read the settings table (`0x03`). `0s` disables |
| `log_changes` | `false` | Log registers that changed since the previous frame |
| `debug_dump` | `false` | Dump the whole table every poll (very noisy) |
| `ignore_registers` | `[]` | Status-table registers to exclude from change logging. Does not affect the settings table |
| `change_threshold` | `0` | Suppress changes of this magnitude or less |

The last four are for [register discovery](REGISTERS.md) and can be ignored for
normal use.

### `sensor:` platform

From the status table (`0x04`):

| Key | Unit | Key | Unit |
|---|---|---|---|
| `battery_percent` | % | `output_power` | W |
| `remaining_time` | min | `charging_power` | W |
| `time_to_full` | min | `ac_power` | W, signed |
| `battery_discharge_power` | W | `usb_output_power` | W |
| `ac_in_voltage` | V | `ac_out_voltage` | V |
| `ac_in_frequency` | Hz | `ac_out_frequency` | Hz |
| `charge_rate_step` | — | `light_mode` | — (raw 0-3; see `text_sensor:`) |

From the settings table (`0x03`):

| Key | Unit | Key | Unit |
|---|---|---|---|
| `discharge_limit` | % | `screen_timeout` | s |
| `ac_charge_limit` | % | `ac_standby_time` | min |
| `silent_charge_current` | A | `dc_standby_time` | min |
| `ac_firmware_version` | — | `usb_standby_time` | min |
| `bms_firmware_version` | — | `device_shutdown_time` | min |
| `pv_firmware_version` | — | `panel_firmware_version` | — |

Generic — expose any register without touching C++:

```yaml
raw_registers:
  - register: 56          # 0-99
    name: "Reg 56"
    source: holding       # `input` (0x04, default) or `holding` (0x03)
    scale: 0.1            # default 1.0
    signed: true          # default false; two's-complement
```

### `text_sensor:` platform

| Key | Meaning |
|---|---|
| `light_mode` | `Off` / `On` / `SOS` / `Flash` |

A value outside the known set publishes `Unknown (N)` rather than mapping to a
neighbour. The same register is also available as a raw 0-3 number under
`light_mode` on the `sensor:` platform — the keys are on different platforms,
so you can have either or both.

### `binary_sensor:` platform

| Key | Meaning |
|---|---|
| `connected` | BLE link state |
| `grid_power` | Mains present — **the outage sensor** |
| `ac_output` / `dc_output` / `usb_output` / `light` | Output on/off |
| `silent_charging` | Silent AC charging mode |
| `dc_input_type` | On = DC, off = PV |

Generic:

```yaml
raw_bits:
  - register: 75
    bitmask: 0x0040
    name: "Some Bit"
    source: input         # default
```

### `button:` platform

Register-discovery tools, all reads — none of them writes to the station.

| `action:` | What it does |
|---|---|
| `reset_baseline` | Clear the change-logging baseline and dump the new reference |
| `dump_input` | Dump the 100-register status table |
| `dump_holding` | Dump the 80-register settings table |

These are `entity_category: diagnostic` and **`disabled_by_default: true`**, so
they will not clutter the device page on a normal install. Enable the one you
want in Home Assistant when you need it (Settings → Devices → the battery →
*+N disabled entities*), or set `disabled_by_default: false` in YAML — which is
what [`example-discovery.yaml`](example-discovery.yaml) does.

Every entity on every platform also accepts the standard ESPHome `device_id:`,
used above to attach it to the battery sub-device.

## Optional AC charge ceiling

The default configuration only reads registers. On P180 V1 hardware with
the documented H27 mapping, you can explicitly opt in to a single setting.
Check compatibility first. Other models and protocol versions are unverified.

Add `allow_h27_write: true` to the existing `p180:` block and merge the
following entities into your configuration. Keep the default polling
intervals (5 s for live data, 60 s for settings). Wait for a live frame
and the first settings read. Use the existing `ac_charge_limit` sensor
for the actual value.

```yaml
number:
  - platform: template
    name: "Proposed AC limit"
    min_value: 60
    max_value: 100
    step: 1
    mode: box
    unit_of_measurement: "%"
    update_interval: 1s
    lambda: return id(p180_main).proposed_limit();
    set_action:
      - lambda: id(p180_main).stage_limit(x);

button:
  - platform: template
    name: "Confirm AC limit"
    on_press:
      - lambda: id(p180_main).confirm_limit();

text_sensor:
  - platform: template
    name: "AC limit result"
    update_interval: 1s
    lambda: return id(p180_main).limit_status();
```

A proposal expires after 60 seconds. Confirmation requests a new settings
table. A changed baseline cancels the command. The only possible write is
one word at H27, 600–1000 in multiples of ten. A separate read after 1.5 s
checks the result. A missing reply leaves the result unknown. Check the
sensor before trying again. There is no automatic write retry or restore.
The action requires live data within 10 s and settings within 75 s.

Run `c++ -std=c++17 tests/charge_limit.cpp -o /tmp/p180-limit && /tmp/p180-limit`
to exercise the transaction without BLE.

## Why writes are restricted

The upstream P280
reverse-engineering work documents two hazards on the settings table:

- **Holding register 68 permanently bricks the station when written `0`.** The
  vendor app omits the value entirely, which independently corroborates it.
- **Registers 25/26 toggle on *any* write**, regardless of the value sent.

The encoder hardcodes H27 and the word count. There is no general register
write action. Without an explicit opt-in, the write path is compiled out.

## Troubleshooting

**Nothing connects / no sensors populate.** Raise the log level:

```yaml
logger:
  level: DEBUG
  logs:
    p180: DEBUG
```

Set `debug_dump: true` and you should see a full set of `input regs 000-015:` …
`input regs 096-099:` lines every polling interval. Nothing at all usually means
the service/characteristic UUIDs (`a002`/`c304`/`c305`) don't match your unit —
check with nRF Connect what it actually exposes.

A per-tag level may not be *more* verbose than the global `level:`; ESPHome
rejects the config outright if it is. Logger settings are compiled in, so
changing them needs a rebuild and upload, not a restart.

**Values look wrong** — battery reads 500 %, power spikes to absurd numbers. The
register offsets may differ on your firmware. Use the discovery workflow in
[REGISTERS.md](REGISTERS.md) to re-derive them; that is exactly what it is for.

**The log is a wall of `[S][sensor]` lines.** Those are *not* device logs and no
`logger:` setting will suppress them — `aioesphomeapi` renders them host-side
from the API state stream. Tell them apart by the missing source line:

```
[D][p180:330]: input reg 72: 0x1196 -> 0x12C2   <- device, filterable
[S][sensor]: 'Battery' >> 64 %                  <- host-side
```

Use `esphome logs your-device.yaml --no-states`, or set
`ESPHOME_LOG_STATES=false`. The ESPHome dashboard and the Home Assistant
**ESPHome Device Builder** add-on pass no flag and default to showing them, so
run the CLI for a clean log. Entities *also* log on-device at `VERBOSE`; those
the logger does control, via `sensor: WARN` and friends.

**CRC mismatch warnings.** Frames are arriving but getting corrupted. A full
status frame is 208 bytes; below the negotiated MTU it arrives split across
notifications and is reassembled. Persistent failures after a clean reassembly
usually mean interference or range problems.

**`Frame declares N registers, outside 1..160`.** Something other than a
status/settings reply is arriving on the notify characteristic. Harmless — it is
discarded — but worth a look at `VERBOSE`.

## Status

- ✅ Battery, AC input/output, output power, runtime estimates, charging
- ✅ Outage detection (`grid_power`) — confirmed by direct test
- ✅ Output and mode flags: AC/DC/USB/light, silent charging, DC input type
- ✅ Settings table read, with 12 of its 15 non-zero registers named
- ✅ Any register or status bit exposed from YAML, no C++ change
- ✅ Discovery tooling: change logging, chunked dumps, probe buttons, and
  offline diffing (`tools/regdiff.py`)
- ⬜ Per-port USB watts, temperatures, fan state — no register found for these
  yet; see [REGISTERS.md](REGISTERS.md)
- ❌ Output control and arbitrary writes — see [Why writes are restricted](#why-writes-are-restricted)

## Credits

Protocol framing and the initial register hypotheses come from
[`Ylianst/ESP-FBot`](https://github.com/Ylianst/ESP-FBot) (AFERIY P310) and
[`olofd/kraftverk`](https://github.com/olofd/kraftverk) (AFERIY P280). 
The initial work for P180 support happened in [enelson493/esphome-p180](https://github.com/enelson493/esphome-p180).
The P180 shares the BLE UUIDs and Modbus framing but has its own register
table — see [REGISTERS.md](REGISTERS.md) for how far the upstream maps do and do not carry over.
