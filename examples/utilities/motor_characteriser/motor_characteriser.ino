/**
 * Measures the constants of a motor: phase resistance, Ld, Lq, KV, inertia and friction.
 *
 * It is the usual setup() of a SimpleFOC program with low-side current sensing, and one more line at the end.
 * Send G on the serial monitor to start: THE MOTOR TURNS, it must be free to turn. It takes about 5 seconds.
 * See src/utilities/motorcharacteriser/README.md first, for the settings and the limits.
 *
 * Change the pins, the pole pairs, the supply voltage and the limits to those of your board and motor.
 */
#include <Arduino.h>
#include <SimpleFOC.h>
#include "SimpleFOCDrivers.h"
#include "utilities/motorcharacteriser/MotorCharacteriser.h"

#define USE_SENSOR 1  // 0: motor without sensor

BLDCMotor motor = BLDCMotor(7);  // pole pairs: must be right
BLDCDriver3PWM driver = BLDCDriver3PWM(PA8, PA9, PA10, PB12);
LowsideCurrentSense current_sense = LowsideCurrentSense(0.01f, 20.0f, PA0, PA1);  // shunt [ohm], gain of the amplifier
#if USE_SENSOR
Encoder sensor = Encoder(PB6, PB7, 2048);
void doA() { sensor.handleA(); }
void doB() { sensor.handleB(); }
#endif

MotorCharacteriser meter(motor);

void setup() {
  Serial.begin(115200);
  SimpleFOCDebug::enable(&Serial);

#if USE_SENSOR
  sensor.init();
  sensor.enableInterrupts(doA, doB);
  motor.linkSensor(&sensor);
#else
  motor.controller = MotionControlType::velocity_openloop;  // initFOC() accepts a motor without sensor in open loop only
#endif

  driver.voltage_power_supply = 24;  // must be right: every result depends on it
  driver.init();
  motor.linkDriver(&driver);
  current_sense.linkDriver(&driver);
  current_sense.init();
  motor.linkCurrentSense(&current_sense);

  motor.voltage_sensor_align = 1;  // start low, raise it until the alignment is firm
  motor.current_limit = 5;         // the measurement uses 60 % of it, and stops above it
  motor.init();
  motor.initFOC();
  motor.disable();

  Serial.println("Send G to measure: the motor will turn");
}

void loop() {
  if (Serial.read() != 'G') return;
  if (meter.run()) {
    // the motor object now has its resistance, inductances and KV: the current loop can be tuned from them
    motor.tuneCurrentController(200);
  }
  meter.print(Serial);
}
