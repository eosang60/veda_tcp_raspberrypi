#ifndef PINS_H
#define PINS_H

/*
 * BCM GPIO map based on the submitted breadboard image.
 * LED is shown on BCM12(PWM0_0). If the real jumper wiring differs, edit only
 * this file before building on the Raspberry Pi.
 */

#define PIN_LED_BCM 12
#define PIN_BUZZER_BCM 21
#define PIN_LIGHT_SENSOR_BCM 11

/*
 * Pull-up LED circuit:
 * logical ON  -> GPIO LOW  (sink current)
 * logical OFF -> GPIO HIGH
 */
#define LED_ACTIVE_LOW 1

/*
 * 7-segment is common-anode and driven by 74LS47.
 * Raspberry Pi controls only the 74LS47 BCD inputs.
 * A is LSB, D is MSB. BCD input itself is active-high binary.
 */
#define SEGMENT_COMMON_ANODE 1
#define SEGMENT_DRIVER_74LS47 1
#define PIN_SEG_A_BCM 14
#define PIN_SEG_B_BCM 15
#define PIN_SEG_C_BCM 18
#define PIN_SEG_D_BCM 23

/*
 * Most simple LDR divider/comparator examples read 1 when light is detected.
 * Change this to 0 if your actual sensor circuit is inverted.
 */
#define LIGHT_DETECTED_VALUE 0

#endif
