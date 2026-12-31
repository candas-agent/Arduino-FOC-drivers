# Motor characteriser

Measures the constants of a BLDC or [stepper](#stepper-motors) motor with the board that drives it, in 5 to 20 seconds:

- phase resistance, d and q axis inductances
- KV
- inertia, dry friction and viscous friction of what turns (motor and load)
- voltage lost in the dead time of the driver
- with an angle sensor: error of the electrical zero found by `initFOC()`, delay of the sensor

Each value comes with a margin.

> :warning: **Tested on a simulated board only**, not yet on real hardware. The motor turns, fast: remove what could be hit, and use a supply with a current limit for the first run.

## Usage

Add one object to your sketch and call `run()` after the usual `initFOC()`:

```c++
#include <SimpleFOC.h>
#include "SimpleFOCDrivers.h"
#include "utilities/motorcharacteriser/MotorCharacteriser.h"

MotorCharacteriser meter(motor);

void setup() {
  // ... sensor, driver, current sense, motor.init() as usual
  motor.initFOC();

  if (meter.run()) {                    // blocking, the motor turns
    motor.tuneCurrentController(200);   // has now all it needs
  }
  meter.print();                        // the values, or the reason of the refusal
}
```

Nothing else to change: the measurement uses the sensor, driver and current sense already linked to the motor. At the end the motor is disabled, and the gains and filters of your current loop are as they were. Call `motor.enable()` to go on.

`print()` writes on the debug output of Simple FOC, so call `SimpleFOCDebug::enable(&Serial)` first. With the build flag `SIMPLEFOC_DISABLE_DEBUG` it does nothing, and its texts are not in the program. It uses small units (milliohm, microhenry...) because this output has two decimals.

You need this only once: copy the values into your sketch, and remove the measurement.

```c++
BLDCMotor motor = BLDCMotor(15, R, KV);  // R in [ohm]: 155 mOhm is 0.155
motor.axis_inductance = {Ld, Lq};        // [H]: 358 uH is 358e-6
```

A complete sketch: [motor_characteriser.ino](../../../examples/utilities/motor_characteriser/motor_characteriser.ino).

### Without blocking

`run()` waits between its steps. To keep the program running, call `step()` at a fixed rate instead, once every whole number of PWM periods, until it returns `false`:

```c++
meter.start(125e-6f);   // time between two steps [s]
// then every 125 us
if (!meter.step()) { /* finished: meter.stage is DONE or REFUSED */ }
```

`run(limit, periods)` accepts a current limit for the measurement only, and the number of PWM periods per step. Without it, `run()` times the MCU and chooses.

## What it needs

- `BLDCMotor`, a 3PWM or 6PWM driver (`StepperMotor` and `HybridStepperMotor`: see [below](#stepper-motors)), and current sensing on two or three phases (6PWM with three: same precision on the simulated board) that gives a reading at each step, taken at the same instant of the PWM period (low-side sensing with a hardware trigger).
- Between 62 and 250 us per step. At 500 us it still works on the motor tested, with more retries.
- A rotor at rest when it starts, free to turn, and nothing that changes its load during the test. If the rotor still turns at the start, the measurement waits for it to stop, and refuses after 6 seconds. A fast one is not braked: the driver is switched off meanwhile.
- About 17.6 kB of flash and 2 kB of RAM on STM32F103 (17 kB on STM32G431), about 1.5 kB of flash less without `print()` and `reason()`, or with `SIMPLEFOC_DISABLE_DEBUG`. Only the code for the type of motor of the program is linked. A program with it does not fit in an STM32F103C8 (64 kB) by about 1.7 kB, unless it is built with `SIMPLEFOC_DISABLE_DEBUG` (about 7 kB less in all). Declare the object inside a function, and its RAM is free again afterwards.
- A Simple FOC version that has `tuneCurrentController()` and `axis_inductance` (2.4.0). KV can be 2 % off with the `_sqrt()` of 2.4.0, which has an error of a few percent; with an accurate one the error is 0.1 % on the same motor.

## What it does with what you give

| You give | What it is used for |
|---|---|
| **Pole pairs** | Must be right. With an encoder or a magnetic sensor an error is refused (`SENSOR_DIFFERS`), and `pole_pairs_seen` gives the number found. With Hall sensors or no sensor it is not seen: 14 instead of 15 gives KV 7 % too high, inertia 12 % too low |
| **`driver.voltage_power_supply`** | Must be right: all the results follow it. An error is seen only if you give the KV, see [below](#what-it-cannot-see-alone). Measure it, or give the reading of the board |
| `motor.current_limit` | The test uses 60 % of it, and stops above it. Too low (2 A on a motor of 0.2 ohm) the voltage lost in the dead time hides the rest: refused. Raise it only as far as the motor and the driver allow. Motors under 0.1 ohm need more: see [below](#very-low-resistance) |
| `motor.voltage_sensor_align` | The first voltage ramp never goes above 1.5 times this value. Too low: refused for lack of current |
| `motor.voltage_limit`, `driver.voltage_limit` | Limit the speed reached and, with the value above, the first ramp. Too low for the resistance of the motor: refused |
| Shunt and gain of the current sense | They must suit the motor, see [small currents](#small-currents). The scale of the results: both phases 20 % low give R and L 25 % too high, without a warning |
| A sensor (Hall, encoder, magnetic, SPI or I2C...) | Tells where the rotor is at low speed. Its zero is checked, and `motor.zero_electric_angle` corrected if it is more than 2 degrees off. A slow I2C sensor needs 125 us per step |
| No sensor | Set `motor.controller = MotionControlType::velocity_openloop` before `initFOC()`, as for any sketch without sensor. A current vector turns the rotor, slowly faster, until its back-EMF is seen. Same precision |
| `phase_resistance`, `KV_rating` already given (`BLDCMotor(15, R, KV)`) | Not used by the measurement, and replaced by the measured values. Compared with them at the end: see [below](#what-it-cannot-see-alone) |
| `current_sense.skip_align = true` | For motors under about 0.1 ohm, see below |

After a success it writes into the motor: `phase_resistance`, `phase_inductance`, `axis_inductance`, `KV_rating`, and `zero_electric_angle` as said above. `phase_resistance` and `KV_rating` also change how SimpleFOC computes voltages in some modes, in particular voltage and estimated current control. After a refusal, the resistance and the inductances may already have been written if the first part succeeded: `KV_rating` has not.

| In the object | |
|---|---|
| `phase_resistance`, `axis_inductance.d`, `axis_inductance.q` | [ohm], [H] |
| `flux_linkage` | flux linkage [Wb]; KV is in `motor.KV_rating` |
| `inertia`, `dry_friction`, `viscous_friction` | [kg.m2], [N.m], [N.m.s/rad] |
| `phase_resistance_margin`, `axis_inductance_margin.d`... | the real value should be within this, about 9 times out of 10 |
| `deadtime_voltage` | voltage lost by each phase [V] |
| `zero_shift`, `sensor_lag` | with a sensor: error of the zero [rad, electrical], delay of the sensor [s] |
| `refusal_cause`, `reason()` | why it was refused |
| `seconds`, `tries` | duration, number of times the rotor was launched |

## How it works

In short; the details and the formulas are in the comments of [MotorCharacteriser.cpp](MotorCharacteriser.cpp), stage by stage.

1. **Rotor held.** The voltage rises slowly until the test current flows, which brings the rotor in place. Then twelve voltage levels, up and down: the slope gives the resistance, the rest is what the dead time takes. Then small voltage steps along the magnets and across them: how fast the current changes gives Ld and Lq.
2. **Rotor turning.** The current loop, tuned with these values, pushes the rotor forward and back several times. The voltage left once resistance, inductance and dead time are taken out is the back-EMF: its size gives KV, its direction gives the angle of the rotor. The change of speed for a known torque gives inertia and friction, all found together by least squares over at least one turn. Every other time, the rotor first slows down for up to 0.3 s without any current: then only the friction slows it, whatever the errors of the current sense.
3. **Checks.** The first and second half of the turning test must agree, and the spread between parts of the test gives the margins. If they are not good enough, the turning test is done once more, for 4 seconds instead of 1. With an angle sensor, it must have turned as much as the back-EMF.

The noise of the current sensors is measured first. If it is large for the current of the test, everything lasts longer, up to 4 times.

If the rotor is lost, it is left to slow down and launched again with less current, up to 7 times, and for about 45 seconds at most.

A rotor pushed back at speed sends its energy to the supply, and a lab supply does not take it: the voltage of the board rises. So the measurement brakes the rotor only as much as the resistance of the motor can turn into heat, with the rest of the current along the magnets, where it heats and gives no torque.

The method for the mechanical part is the regression used by SINDy (sparse identification of nonlinear dynamics), with the terms of the motor equations chosen in advance.

## Precision

Simulated motors, 125 us per step, encoder. 100 random motors (0.03 to 3 ohm, 4 to 20 pole pairs, 12 to 36 V), with noise, dead time, cogging and current sensor errors of a real board: 98 measured. 50 others, never used before: 48 with an encoder or no sensor, 47 with a magnetic sensor, 46 with Hall sensors.

| | median error | 9 motors out of 10 within | the 50 others |
|---|---|---|---|
| R | 0.1 % | 0.4 % | 0.4 % |
| Ld | 0.5 % | 1.3 % | 1.3 % |
| Lq | 0.9 % | 1.8 % | 2.3 % |
| KV | 0.3 % | 1.1 % | 1.2 % |
| inertia | 0.7 % | 1.7 % | 2.4 % |
| total friction | 1.1 % | 5 % | 9 % |

The worst inertia was 11 % wrong, outside its margin, and the worst friction 72 % (without sensor).

Dry and viscous friction taken separately are much less precise: only their sum at the speeds of the test is reliable. On a real board, the scale errors of the current sense (often a few percent) and of the bus voltage are added to these.

### Very low resistance

49 other motors of 0.015 to 0.06 ohm, 125 us per step, `motor.current_limit` of 20 A (so 12 A in the motor): 48 measured with an encoder, 46 without sensor. An earlier version measured 29 of 30 at 10 A and 23 of 30 at 5 A, with larger errors. The voltage of the resistance is then small against what the dead time takes, and more current makes it larger.

| | median error | 9 motors out of 10 within |
|---|---|---|
| R | 0.1 % | 0.3 % |
| Ld | 0.3 % | 0.7 % |
| Lq | 0.4 % | 1.3 % |
| KV | 0.9 % | 2.2 % |
| inertia | 1 % | 3.6 % |
| total friction | 2.4 % | 23 % |

With such a small inductance the current ripples by several amperes in each PWM period, which changes what the dead time takes: the measurement calculates this ripple from the inductance and the PWM frequency. With 250 us per step the KV and the friction are about twice less exact.

### Small currents

Gimbal motors are measured with a few hundred milliamperes, and only a few tens of them go into the friction. A current sense made for 40 A does not see that well. Simulated with `motor.current_limit` of 1 A, 4 starts, each kind of sensor:

| | usual sense of small boards (0.5 V/A) | B-G431B-ESC1 (0.027 V/A) |
|---|---|---|
| GM5208 (7.6 ohm, KV 24) | all measured, 6 s; R, KV 1 %, inductances 1 %, inertia 2 %, friction 6 % | 3 or 4 of 4, about 18 s; inertia 4 %, friction 7 % |
| 2804 (2.5 ohm, KV 220) | all measured, 6 to 12 s; everything within 2 % | all measured, 12 to 23 s; friction 6 % |

With 1.5 A the GM5208 is measured every time on that second board. So: if it answers `HALVES_DIFFER`, raise the current limit as far as the motor allows. With a heavy camera on it, use a board made for small currents: the inertia was 12 % wrong on the ESC1.

An encoder with its own bearings adds its friction and inertia to those of a small motor: they are part of the result.

### Stepper motors

The same object and the same code: `MotorCharacteriser meter(motor)` with a `StepperMotor` (two H-bridges, 4PWM driver) or a `HybridStepperMotor` (three phase driver: coil A between phases A and C, coil B between B and C).

- The resistance and the inductances are those of one coil, as in the data sheet. The KV is the one SimpleFOC uses for steppers: speed in rpm / (peak back-EMF of a coil x sqrt(2)).
- `StepperMotor` needs the current of each coil **with its sign**: inline current sensing. A shunt under the H-bridge gives only the size.
- On a three phase driver, phase C carries the current of both coils: up to 1.41 times the current of a coil. In the simulated tests, at 60 % of `motor.current_limit` per coil, phase C reached the limit itself. Choose it for the driver too.
- The rotor of a bare stepper is very light: the test speeds it up about 50 times faster than a wheel. Use 62 or 125 us per step. At 250 us it was refused bare and measured with a load. A slow I2C sensor needs 125.
- `current_limit` close to the rated current of the motor: with 1 A on a motor made for 1.7 A, 1 start out of 3 was refused with some sensors.
- 0.9 degree motors (100 pole pairs): `initFOC()` finds the movement of its test too small and fails. Set `motor.sensor_direction` before calling it.

Simulated NEMA 17 (17HS4401: 1.7 A, 1.5 ohm, 2.8 mH, 24 V; friction estimated), current sense of 0.5 V/A, 125 us, encoder, magnetic sensor or none, both wirings: about 5 s. R within 0.1 %, Ld 1 %, Lq 3 %, KV 0.5 %, inertia 3 %, friction 7 %. At 12 V on a three phase driver, KV 2 %. With a coarse sense (0.027 V/A), the friction of the bare motor is up to 37 % wrong; with a load it is correct.

49 random motors, never used before: 47 or 48 measured.

| 9 motors out of 10 within | two H-bridges | three phase driver |
|---|---|---|
| R | 0.1 % | 0.1 % |
| Ld | 0.4 % | 0.5 % |
| Lq | 2.4 % | 2.5 % |
| KV | 0.3 % | 0.5 % |
| inertia | 1.4 % | 1.9 % |
| total friction | 22 % | 5 % |

The large friction errors are on motors that have almost none (under 0.4 % of the holding torque). The torque that holds the rotor without current (detent) is not measured.

Faults tried on it, as for the other motors: a dead or inverted current sensor, an open coil and a stopped rotor are refused. Not seen: the same as [below](#what-it-cannot-see-alone), and without sensor a supply that falls during the test. A sensor that dies while the motor turns let 7.5 A through at worst for a limit of 1.7 A, above 2.2 A for 20 ms, and both sensors 3.8 A for 67 ms.

## When it refuses

| `refusal_cause` | Meaning | What to do |
|---|---|---|
| `NOT_READY` | `initFOC()` failed, or there is no driver or current sense | Read the debug output of `initFOC()`. For a motor under 0.1 ohm: see below |
| `OVERCURRENT` | Current above the limit, several times | Shorter steps |
| `NO_CURRENT` | The test current is not reached | Wires, current sensors, `voltage_sensor_align`, `voltage_limit` |
| `SENSE_WRONG` | The current is not where the voltage puts it, or does not follow | Current sensor dead, swapped or inverted, phase open |
| `BAD_FIT` | The readings match no motor | Shorter steps for a very small inductance, more current |
| `NOT_FOLLOWED` | The rotor does not turn, or was lost | Free the rotor, check the angle sensor, change the current limit |
| `HALVES_DIFFER` | The two halves of the test disagree | Something changed during the test: load, supply. Or a current too small for the current sensors: raise the limit |
| `ROTOR_TURNS` | The rotor still turned after 6 seconds | Let it stop first |
| `SENSOR_DIFFERS` | The angle sensor did not turn as much as the back-EMF | Number of pole pairs, see `pole_pairs_seen`. Sensor stuck or slipping on the shaft |
| `TOO_SLOW` | `step()` comes too late | More PWM periods per step |

Motors that are hard to measure, whatever the settings:

- **Very low resistance** (under about 0.1 ohm): the check of the current sensors in `initFOC()` applies a voltage that the dead time takes almost entirely, and fails for lack of current. If you know that your current sensing is right (order and signs of the phases), set `current_sense.skip_align = true`: the measurement applies its own ramp, and still refuses a sensor that is dead or inverted. Raise the current limit too, see [below](#very-low-resistance).
- **Very small inductance** (under about 0.015 mH): the inductances are less exact, see below.
- **Large inductance for weak magnets** (inductance x current more than twice the flux of the magnets): the inductance hides the back-EMF. Lower the current limit.
- **Strong friction** (more than a quarter of the torque of the test) with a light rotor and a high resistance: it stops too quickly to be followed.
- **High resistance with a low voltage limit**: no voltage left to turn.

## What it cannot see alone

A value that is wrong everywhere in the same way: supply voltage, scale of the current sense, pole pairs without an encoder or magnetic sensor. Something known from elsewhere can show it. Give the KV and the phase resistance of the data sheet (half of the value between two wires) when you create the motor:

| Field | Meaning | `print()` warns |
|---|---|---|
| `supply_scale` | real supply voltage / `voltage_power_supply`, if the KV given is right | more than 12 % from 1. Also the sign of wrong pole pairs |
| `sense_scale` | current read / real current, if the KV and the resistance given are right | more than 15 % from 1 |

It is a warning, not a refusal: data sheets are often 5 to 10 % off, and the resistance changes by 0.4 % per degree. On the simulated board: 22 V instead of 26 gives 0.84, sensors that read 30 % too much give 1.30.

Still not seen: a bad contact of 0.1 ohm on one phase, which is taken for resistance, a constant extra load, which is taken for friction, and 14 pole pairs instead of 15 without an encoder or magnetic sensor. Compare with a multimeter once.

## Protection

Simulated with a lab supply that takes no energy back and 470 uF on the board, 100 random motors: the voltage rises by 1 % in most cases, 4 % for 9 motors out of 10, 45 % for the worst one. The class does not know the voltage of your board: with a board or a supply that is close to its limit, use a battery, or watch the voltage and call `motor.disable()`.

The measurement stops above `motor.current_limit`, but this stop reads the same current sensors. Before each launch it checks that they still see the current. If one dies later, while the motor turns, the loop pushes the real current up until the fault is seen: on the simulated board, for a limit of 5 A and faults at 14 different moments, 21 A at worst, above 6.5 A for 6 ms at most. If the program itself is held up for 5 ms while the motor turns, nothing can react: 27 A for 4 ms on the same board. Keep long interrupts away, and keep the overcurrent protection of your driver on.
