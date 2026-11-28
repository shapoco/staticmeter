English | [日本語](README.ja.md)

# Electrostatic Level Meter

A simple instrument that shows the polarity and strength of the static charge on a nearby object as a level on LEDs. It relies on the sensitivity of an open MOSFET gate to static electricity, and is intended for experiments and education. From rev4, the readings can also be output over USB / UART.

- [rev3](rev3/): Initial version
- [rev4](rev4/): More levels, USB support

## How It Works

It relies on the fact that a MOSFET with an open (floating) gate responds to static electricity.

1. When the antenna becomes charged, charge flows into the gate of the MOSFET, and current flows between its drain and source.
2. Thanks to the forward voltage drops of the series-connected diodes, transistors turn on according to the charge level, lighting the LEDs.
