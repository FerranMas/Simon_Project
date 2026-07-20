# Simon Project - Hardware Pinout Ground Truth

This document serves as the absolute reference for all wiring connections to the BeagleBone Black for the Simon project.

## 1. Game Inputs (Physical Buttons)
All buttons must be wired using a **Pull-Down** circuit (3.3V -> Button -> GPIO pin & 10kΩ resistor to GND).
* **Game Button 0 (Yellow):** `P8_11`
* **Game Button 1 (Green):** `P8_12`
* **Game Button 2 (Blue):** `P8_14`
* **Game Button 3 (Red):** `P8_15`

## 2. Control Inputs
* **Start/Pause Button (White):** `P8_16`
* **Reset Button (Black):** `P8_17`

## 3. Game Outputs (LEDs via Transistors)
All LEDs are switched using an NPN transistor (Low-side switching). The BeagleBone GPIO connects to the transistor Base via a 1kΩ - 10kΩ resistor.
* **Game LED 0 (Yellow):** `P9_12`
* **Game LED 1 (Green):** `P9_15`
* **Game LED 2 (Blue):** `P9_23`
* **Game LED 3 (Red):** `P9_25`
* **Pause/Status LED (White):** `P9_11`

## 4. Analog Inputs (Difficulty Dials)
Potentiometers connected between 1.8V (`VDD_ADC`, P9_32) and `GNDA_ADC` (P9_34). The middle wiper pin goes to the ADC input.
* **Potentiometer 1 (Speed):** `P9_39` (AIN0)
* **Potentiometer 2 (Timeout):** `P9_40` (AIN1)

## 5. PWM Outputs
* **Servo 1 (Speed Indicator):** `P9_14` (EHRPWM1A)
* **Servo 2 (Timeout Indicator):** `P9_22` (EHRPWM0A)
* **Buzzer (Sound/Tones):** `P8_13` (EHRPWM2B)

## Note on Hardware Changes
*The Green LED was moved from `P9_14` to `P9_15` to free up the hardware PWM pin needed for the Servomotor.*
