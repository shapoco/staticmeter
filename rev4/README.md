English | [日本語](README.ja.md)

# Electrostatic Level Meter rev4

## Overview

The Electrostatic Level Meter is a simple instrument that shows the polarity and strength of the static charge on a nearby object, on a scale of seven levels each for positive and negative charge. It can be used for experiments with static electricity and for education.

rev4 adds a microcontroller (CH552E) that outputs the readings to a PC or a microcontroller board over USB (virtual COM port) and UART.

[![](img/video_thumb.jpg)](https://x.com/shapoco/status/2128480749288559022)

## Purchase

In preparation for sale on [BOOTH](https://shapoco.booth.pm/).

## Differences from rev3

- The level display has been extended from five to seven levels each for positive and negative charge.
- The meter can be powered from USB Type-C (it also runs on a CR2032 battery).
- A CH552E microcontroller outputs the readings over USB and UART.
- The antenna input is now protected by a spark gap and Zener diodes.

## Parts of the Board

| Reference | Silkscreen | Function |
|---|---|---|
| `SW3` | PWR | Power switch (for battery operation) |
| `SW1` | Reset | Reset switch |
| `RV1` | Sensitivity | Sensitivity trimmer |
| `RV2` | Balance | Balance trimmer |
| `SW5` | Boot | For writing firmware |
| `J1` / `J2` | Serial | UART output (2.54 mm / 2.0 mm pitch) |
| `P1` | | USB Type-C |

## Adjustment (for Readjustment)

The meter is adjusted before shipping, so normally no adjustment is needed. If the positive/negative balance drifts or you want to change the sensitivity, readjust it as follows.

1. Turn on the power switch (`SW3`).
2. Hold down the reset switch (`SW1`).
3. Turn the sensitivity trimmer (`RV1`) to bring the level to maximum.
4. Turn the balance trimmer (`RV2`) to balance the positive and negative levels.
5. Turn the sensitivity trimmer (`RV1`) to bring the level to minimum (only one LED lit on each side).
6. Release the reset switch (`SW1`).

## Usage

1. Turn on the power switch (`SW3`), or connect a USB cable.
    - When powered from USB, the meter runs regardless of the power switch.
    - The microcontroller (reading output) runs only when powered from USB.
2. Press the reset switch (`SW1`) to reset the level.
    - Keep your hands off the parts and traces on the board while doing this. If you touch them, the level may not reset correctly.
3. Bring a charged object close to the antenna (the top of the board), and the LEDs show the charge level. Red LEDs indicate positive charge, and blue LEDs indicate negative charge.

### Reading Output

When connected to a PC over USB, the meter appears as a virtual COM port and outputs the readings as CSV lines. The same lines are also output over UART (115200 bps) from TXOUT on `J1` / `J2`.

```
<bias>, <P>, <N>
```

For details of the data format and commands, see [firmware/README.md](firmware/README.md) (Japanese). A sample that shows the readings as an analog meter on an M5Stack CoreS3 is in [monitor/](monitor/) (Japanese).

## Precautions

- :warning: Do not touch the antenna directly with a charged object. The MOSFETs may be damaged.
- :warning: Do not touch the meter while your own body is charged. The MOSFETs may be damaged.
- :warning: Turn off the power when not in use. The LEDs keep drawing current, so the meter cannot be left on permanently on battery.

## References

- [Schematic](https://kicanvas.org/?github=https://github.com/shapoco/staticmeter/blob/main/rev4/kicad/StaticElectricityLevelMeter.kicad_sch)
- [PCB layout](https://kicanvas.org/?github=https://github.com/shapoco/staticmeter/blob/main/rev4/kicad/StaticElectricityLevelMeter.kicad_pcb)
- [Firmware (CH552E)](firmware/)
- [Monitor (M5Stack CoreS3)](monitor/)
