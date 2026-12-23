# YoMigz Fuzz Pedal — Wiring Notes

## Confirmed build parts

- 1 × pre-assembled LM386 amplifier module
- 3 × 10K potentiometers:
  1. Replacement for the module's original blue potentiometer
  2. External volume control
  3. External tone/gain control
- 2 × 6.5 mm female audio jacks

See [README.md](./README.md) for the confirmed BOM.

## Functional signal-flow concept

```text
Guitar
  |
  v
[6.5 mm INPUT jack]
  |
  v
[LM386 module input / onboard circuit]
  |
  v
[External controls — exact circuit connection TBD]
  |
  v
[6.5 mm OUTPUT jack]
  |
  v
Amplifier
```

This is a functional overview only, not a soldering or pin-to-pin wiring diagram.

## Potentiometer roles

| Pot | Value | Intended function | Wiring status |
|---|---:|---|---|
| P1 | 10K | Replaces original blue module potentiometer | Exact pads and lug orientation not yet verified |
| P2 | 10K | External volume | Circuit position and wiring not yet verified |
| P3 | 10K | External tone/gain | Circuit position and wiring not yet verified |

## Important electrical verification

The LM386 is an amplifier IC commonly used as an audio power amplifier. The module's actual input, output, supply, ground, and potentiometer connections depend on its PCB design.

Do not assume the module output can be wired directly to a guitar amplifier input through an external 10K pot. The output stage, coupling components, grounding, and signal level must be checked first. Likewise, do not connect the two external potentiometers to guessed pins or pads.

## Information needed to finalize the pin-to-pin diagram

Add clear photographs of:
- The top of the LM386 module, showing all components and terminal labels.
- The underside of the PCB, showing copper tracks and solder pads.
- The original blue potentiometer and its three terminals, preferably before removal if available.
- Any printed labels for power, input, output, and ground.

Also record the module's supply-voltage rating and the labels printed beside its terminals.

## Current documentation status

- BOM: **CONFIRMED**
- Potentiometer values and intended roles: **CONFIRMED**
- Exact module pinout: **PENDING PCB identification**
- External volume/tone circuit: **PENDING circuit verification**
- Final soldering diagram: **PENDING module photographs**

This document deliberately does not guess pin numbers or potentiometer lug connections. Update it after the actual module PCB has been identified.
