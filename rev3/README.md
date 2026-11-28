English | [日本語](README.ja.md)

# Electrostatic Level Meter

![Photo of the board](./img/cover.jpg)

## Overview

The Electrostatic Level Meter is a simple instrument that shows the polarity and strength of the static charge on a nearby object, on a scale of five levels each for positive and negative charge. It can be used for experiments with static electricity and for education.

![Parts of the board](./img/part_description.png)

## How It Works

It relies on the fact that a MOSFET with an open (floating) gate responds to static electricity.

1. When the antenna becomes charged, charge flows into the gate of the MOSFET, and current flows between its drain and source.
2. Thanks to the forward voltage drops of the series-connected diodes, transistors turn on according to the charge level, lighting the LEDs.

## Purchase

~~Planned to be sold~~ (sold out) on [BOOTH](https://shapoco.booth.pm/).

## Differences Between rev.0.1 and rev.0.2

- The sensitivity trimmer (`RV1`) turns in the opposite direction.
- The silkscreen on the antenna area is different.
- Otherwise they are almost the same.

## Assembling the Kit

The kit requires soldering surface-mount parts. Match the part numbers written on the bags or tapes with the silkscreen (white text) on the board, and solder each part in the right place. Mounting the parts from the lowest to the tallest makes the work easier.

:warning: MOSFETs, transistors, LEDs and so on cannot be told apart once parts with different values get mixed up, so take them out of their bags and mount them one type at a time.

1. Resistors (`R1-R21`)
    - Not polarized.
2. LEDs (`D11-20`)
    - The marked side is the cathode, although the marking is hard to see.
3. Diodes (`D1-10`)
    - The side with the holes in the tape is the cathode.
        - :warning: The band printed on the chip is very hard to see, and once a diode is out of the tape its polarity can no longer be told. Pick it up with tweezers directly from the tape.

            ![Diode orientation](./img/diode_tape.png)

4. MOSFETs (`Q1-2`)
5. Transistors (`Q3-Q12`)
6. CR2032 holder (back side)
    - The right side is positive.
7. Tactile switch (`SW2`)
    - Not polarized.
8. Trimmers (`RV1-2`)
    - The one marked 105 is RV1, and the one marked 504 is RV2.
    - Place the marked face toward the top of the board.
9. Slide switch (`SW1`)
    - Not polarized.
10. Spacers
    - Screw them into the holes at the bottom of the board.

![Mounting order](./img/part_layout.png)

For how to solder surface-mount parts, [this site (Japanese)](https://www.kogadenshi.co.jp/%E5%8D%8A%E7%94%B0%E4%BB%98%E3%81%91%E3%83%86%E3%82%AF%E3%83%8B%E3%83%83%E3%82%AF/%E8%A1%A8%E9%9D%A2%E5%AE%9F%E8%A3%85%E9%83%A8%E5%93%81-smd-%E3%81%AE%E5%8D%8A%E7%94%B0%E4%BB%98%E3%81%91/) and similar resources may help.

## Adjustment

Adjust the meter before using it for the first time.

1. Turn on the power switch (`SW1`).
2. Hold down the reset switch (`SW2`).
3. Turn the sensitivity trimmer (`RV1`) to bring the level to maximum.
4. Turn the balance trimmer (`RV2`) to balance the positive and negative levels.
5. Turn the sensitivity trimmer (`RV1`) to bring the level to minimum (only one LED lit on each side).
6. Release the reset switch (`SW2`).

## Usage

1. Turn on the power switch (`SW1`).
2. Press the reset switch (`SW2`) to reset the level.
    - Keep your hands off the parts and traces on the board while doing this. If you touch them, the level may not reset correctly.
3. Bring a charged object close to the antenna (the top of the board), and the LEDs show the charge level. Red LEDs indicate positive charge, and blue LEDs indicate negative charge.

## Precautions

- :warning: Do not touch the antenna directly with a charged object. The MOSFETs may be damaged.
- :warning: Do not touch the meter while your own body is charged. The MOSFETs may be damaged.
- :warning: Turn off the power when not in use. The LEDs keep drawing current, so the meter cannot be left on permanently.

## References

- [Schematic](https://kicanvas.org/?github=https://github.com/shapoco/staticmeter/blob/main/rev3/kicad/StaticElectricityLevelMeter.kicad_sch)
- [PCB layout](./img/layout.png)
