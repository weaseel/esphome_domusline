# ESPHome Domus Line light

ESPHome external light component for controlling Domus Line tunable-white lights through a CC2500 radio module. This packages the former custom component as a normal ESPHome light platform.

## Installation

Add the external component to your ESPHome device configuration:

```yaml
external_components:
  - source:
      type: git
      url: https://github.com/weaseel/esphome_domusline
      ref: main
    components: [domusline]

spi:
  # Seeed Studio XIAO ESP32C6: D8, D10, and D9 respectively.
  clk_pin: 19
  mosi_pin: 18
  miso_pin: 20

light:
  - platform: domusline
    rx_enabled: false
    payload_id: 0x7AEF
    output_id: domusline_radio
    name: "Domus Line"
    cs_pin: 0
    gdo0_pin: 2
```

This pin example is for the Seeed Studio XIAO ESP32C6 and requires ESP-IDF. The CC2500 wiring is SCLK to D8 (GPIO19), MOSI to D10 (GPIO18), MISO/SO to D9 (GPIO20), CSN to D0 (GPIO0), and optional GDO0 to D2 (GPIO2). `rx_enabled: false` disables receive polling and the GDO0 interrupt; GDO0 can be left unconnected in this configuration.

`rx_enabled` controls reception and defaults to `true`. Set it to `false` to disable RX; the CC2500 then stays idle between transmissions, FIFO polling and the optional GDO0 interrupt are disabled, and commands from the physical remote will not synchronize Home Assistant state. SPI MISO is still required for CC2500 readiness during transmission.

The component defaults to `cs_pin: 5`, matching the original implementation. It automatically uses the SPI bus `miso_pin` as the CC2500 ready signal, so no separate `ready_pin` setting is needed. Existing configurations may keep `ready_pin`, but it must match `miso_pin`. `gdo0_pin` is optional when RX is enabled: when configured, the CC2500 signals a CRC-valid received packet on GDO0 and the ESP32 handles it by interrupt; without it, the component polls the receive FIFO every 5 ms.

`payload_id` is the two-byte Domus Line network/device ID in the frame prefix. It accepts a 16-bit hexadecimal value and defaults to `0x7AEF`. Configure it as `payload_id: 0x1234` to transmit `12 34` and accept only frames using the same ID for receive filtering.

### Wiring

Use the SPI pins configured in the ESPHome `spi:` block; their numbers depend on the selected board. For a common ESP32 DevKit, wire:

| CC2500 board pin | Signal | ESP32 DevKit pin | Purpose |
| --- | --- | --- | --- |
| 1 | GND | GND | Common ground. |
| 2 | VCC | 3V3 | 3.3 V supply; do not connect to 5 V. |
| 3 | SI / MOSI | GPIO23 | SPI controller-to-radio data. |
| 4 | SCLK | GPIO18 | SPI clock. |
| 5 | SO / MISO | GPIO19 | SPI radio-to-controller data and the configured ready signal (`ready_pin`). |
| 6 | GDO2 | - | Not connected in this example. |
| 7 | GDO0 | GPIO4 | Optional receive interrupt (`gdo0_pin`). Leave unconnected when using polling. |
| 8 | CSN | GPIO5 | Chip select (`cs_pin`). |

For an ESP32-C6-DevKitC-1, the corresponding CC2500 wiring is:

| CC2500 board pin | Signal | ESP32-C6-DevKitC-1 pin | Purpose |
| --- | --- | --- | --- |
| 1 | GND | GND | Common ground. |
| 2 | VCC | 3V3 | 3.3 V supply; do not connect to 5 V. |
| 3 | SI / MOSI | GPIO7 | SPI controller-to-radio data. |
| 4 | SCLK | GPIO6 | SPI clock. |
| 5 | SO / MISO | GPIO3 | SPI radio-to-controller data and the ready signal. |
| 6 | GDO2 | - | Not connected. |
| 7 | GDO0 | GPIO2 | Optional receive interrupt (`gdo0_pin`). Leave unconnected when using polling. |
| 8 | CSN | GPIO0 | Chip select (`cs_pin`). |

The ESP32-C6-DevKitC-1 GPIOs used above (GPIO0, GPIO2, GPIO3, GPIO6, and GPIO7) are available on the board headers; GPIO3 is J1 pin 13. GPIO6 and GPIO7 are also the external JTAG MTCK and MTDO pins, respectively, so avoid using them for SPI if you need external JTAG debugging. This GPIO3 connection applies to the DevKitC-1, not the XIAO.

For the Seeed Studio XIAO ESP32C6, use the D labels on its headers as shown below. This is a different board from the ESP32-C6-DevKitC-1, so do not use the DevKitC-1 GPIO assignments for the XIAO.

| CC2500 board pin | Signal | XIAO pin | GPIO | Purpose |
| --- | --- | --- | --- | --- |
| 1 | GND | GND | - | Common ground. |
| 2 | VCC | 3V3 | - | 3.3 V supply; do not connect to 5 V. |
| 3 | SI / MOSI | D10 | GPIO18 | SPI controller-to-radio data. |
| 4 | SCLK | D8 | GPIO19 | SPI clock. |
| 5 | SO / MISO | D9 | GPIO20 | SPI radio-to-controller data and ready signal. |
| 6 | GDO2 | - | - | Not connected. |
| 7 | GDO0 | D2 | GPIO2 | Optional receive interrupt (`gdo0_pin`); unused when RX is disabled. |
| 8 | CSN | D0 | GPIO0 | Chip select (`cs_pin`). |

XIAO D-pin mapping: D0=GPIO0, D1=GPIO1, D2=GPIO2, D3=GPIO21, D4=GPIO22, D5=GPIO23, D6=GPIO16, D7=GPIO17, D8=GPIO19, D9=GPIO20, and D10=GPIO18. GPIO3 is used for the XIAO's RF-switch power and is not one of its D0-D10 header pins; use D9/GPIO20 for MISO. See Seeed's [XIAO ESP32C6 pin map](https://wiki.seeedstudio.com/xiao_esp32c6_getting_started/#pin-map).

If your board uses different SPI pins, configure `clk_pin`, `mosi_pin`, and `miso_pin` for those pins. The component automatically uses the configured MISO GPIO as the ready signal. Configure `cs_pin` and `gdo0_pin` to match your wiring. ESP32-C6 requires the ESP-IDF framework; this component uses ESPHome's SPI and GPIO interfaces and works with ESP-IDF. The ESP32 and CC2500 must share ground and use 3.3 V logic.

Use an ESP32 board and ensure the SPI and GPIO pin numbers match your wiring. ESP32-C6 requires the ESP-IDF framework. The light supports on/off, brightness, and tunable white from 175 to 333 mireds.

### Seeed Studio XIAO ESP32C6 example

See [example-esp32-c6.yaml](./example-esp32-c6.yaml) for a complete ESP-IDF configuration for the XIAO. It uses D8/GPIO19 for SCLK, D10/GPIO18 for MOSI, D9/GPIO20 for MISO, and D0/GPIO0 for CSN. The optional GDO0 pin is D2/GPIO2; it is unused while RX is disabled.

## CC2500 data format

The component uses the CC2500 SPI interface to load each Domus Line command into the transmit FIFO, then issues the `STX` command strobe. The leading `0x7F` below is the CC2500 SPI burst-write header for its TX FIFO; it is not part of the FIFO contents or the Domus Line command:

```text
SPI write:  7F | 0E 68 05 7A EF OP ARG 00 00 00 00 00 00 XOR 16 FF
             ^    `-----------------------------------------------'
             |                  CC2500 TX FIFO data
             +-- TX FIFO burst-write header
```

The FIFO bytes are laid out as follows:

| FIFO offset | Value | Meaning |
| --- | --- | --- |
| 0 | `0x0E` | CC2500 variable packet length: 14 bytes follow in the RF payload, through the `0x16` trailer. |
| 1 | `0x68` | Fixed protocol framing byte. |
| 2-4 | `0x05 0x7A 0xEF` | Domus Line command prefix; `0x7A 0xEF` is configurable through `payload_id` and defaults to `0x7AEF`. |
| 5 | `OP` | Domus Line operation code. |
| 6 | `ARG` | Operation argument; color-temperature commands use the current temperature value. |
| 7-12 | six `0x00` bytes | Reserved/padding bytes included in the checksum. |
| 13 | `XOR` | XOR of FIFO payload offsets 2-12, i.e. the 11-byte Domus Line command payload. |
| 14 | `0x16` | Fixed protocol trailer; included in the 14 bytes counted by the length field. |
| 15 | `0xFF` | Additional byte written to the FIFO by the original implementation, beyond the length-delimited RF payload. |

The operation values and their apparent meanings, based on how this component calls them, are:

| `OP` | Apparent operation |
| --- | --- |
| `0x01` | Turn light on |
| `0x02` | Turn light off |
| `0x11` | Increase brightness |
| `0x21` | Decrease brightness |
| `0x50` | Set color temperature |

These operation codes and the XOR checksum belong to the Domus Line protocol, not the CC2500. Their meanings are inferred from the existing call sites; the CC2500 itself only handles the SPI strobes, FIFO, and radio transmission. Commands are repeated by the component to match the original behavior.

### Testing candidate opcodes from Home Assistant

The example exposes an `api.actions` action named `test_domusline_command`. After flashing the example, call `esphome.domus_line_example_test_domusline_command` from Home Assistant's Developer Tools or an automation with integer fields `opcode`, `argument`, and `repetitions`. The component sends the candidate using the normal Domus Line frame and checksum, then returns to receive mode. Values are limited to 0-255, and repetitions to 1-6.

For example, to test opcode `0x50` with argument `0x80` once:

```yaml
action: esphome.domus_line_example_test_domusline_command
data:
  opcode: 80
  argument: 128
  repetitions: 1
```

To look for an absolute-brightness command, first use the remote to set several known levels and compare the received opcode/argument logs. If the remote only emits `0x11`/`0x21` with no level argument, those are relative step commands. Then test candidate opcodes and arguments at low repetition counts, changing one value at a time and recording the resulting lamp level. A command that consistently produces the requested level from different starting levels is evidence of an absolute set command. Test only while you can observe the lamp; unknown opcodes may have undocumented effects.

## Receiving remote commands

After initialization and after each transmitted command, the CC2500 returns to receive mode. The component polls the RX FIFO every 5 ms, waits for the variable-length packet and the two appended CC2500 status bytes, then checks the radio CRC, Domus Line prefix/trailer, and XOR checksum. Valid frames are logged at INFO level, for example:

```text
[I][domusline]: Received Domus Line RF command: brightness up (opcode 0x11, argument 0x00)
```

Unknown opcodes with otherwise valid framing are logged as `unknown`. Invalid radio CRCs and malformed Domus Line checksums are reported as warnings. Valid remote on/off and color-temperature commands are also mirrored into the ESPHome light state without retransmitting them. Relative brightness-up/down commands are logged but do not change the Home Assistant brightness value. Recognition assumes the remote uses the same RF profile and Domus Line frame format described above. If an ESPHome light transition is in progress, an external state update may be rejected to avoid interrupting that transition.

## Local development

For local testing, place this repository next to the ESPHome YAML file and point `external_components` at its `components` directory:

```yaml
external_components:
  - source:
      type: local
      path: ./esphome_domusline/components
    components: [domusline]
```

Then use the same `light:` configuration shown above.
