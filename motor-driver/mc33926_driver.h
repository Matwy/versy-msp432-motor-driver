/**
 * mc33926_driver.h
 *
 * MSP432 driver for MC33926 dual motor controller
 * Pure C implementation with direct register access using msp432.h
 *
 * Based on Pololu DualMC33926MotorShield for Arduino
 * Ported to MSP432 register-level C by Claude Code
 *
 * Features:
 * - 2 DC motor control with direction and speed
 * - 20kHz hardware PWM using Timer_A0
 * - 14-bit ADC current sensing
 * - Fault detection
 * - Single instance design with static configuration
 */

#ifndef MC33926_DRIVER_H
#define MC33926_DRIVER_H

#include <stdint.h>
#include "msp432.h"

/* Pin Configuration (default for MSP432P401R LaunchPad) */

/* Motor 1 pins */
#define M1_DIR_PORT     P2          // Direction port
#define M1_DIR_PIN      BIT7        // Direction pin (P2.7)
#define M1_PWM_PORT     P2          // PWM port
#define M1_PWM_PIN      BIT4        // PWM pin (P2.4 = TA0.1)
#define M1_FB_ADC_CH    13          // Feedback ADC channel (A13 = P4.0)
#define M1_FB_MEM       13          // ADC memory location

/* Motor 2 pins */
#define M2_DIR_PORT     P2          // Direction port
#define M2_DIR_PIN      BIT6        // Direction pin (P2.6)
#define M2_PWM_PORT     P2          // PWM port
#define M2_PWM_PIN      BIT5        // PWM pin (P2.5 = TA0.2)
#define M2_FB_ADC_CH    11          // Feedback ADC channel (A11 = P4.2)
#define M2_FB_MEM       11          // ADC memory location

/* Control pins */
#define ND2_PORT        P3          // Enable port
#define ND2_PIN         BIT0        // Enable pin (P3.0) - active HIGH
#define NSF_PORT        P3          // Fault port
#define NSF_PIN         BIT2        // Fault pin (P3.2) - active LOW

/* PWM Configuration */
#define PWM_PERIOD      2400        // 48MHz / 2400 = 20kHz
#define MAX_SPEED       400         // Maximum speed value

/**
 * @brief Initialize the MC33926 motor driver
 *
 * Configures:
 * - GPIO pins for direction and control
 * - Timer_A0 for 20kHz PWM on both motors
 * - ADC14 for current sensing on both channels
 *
 * Prerequisites:
 * - System clock (MCLK/SMCLK) must be configured to 48MHz before calling
 *
 * @note Must be called once before using any other driver functions
 */
void MC33926_Init(void);

/**
 * @brief Set Motor 1 speed and direction
 *
 * @param speed Speed value from -400 to +400
 *              - Positive values: forward direction
 *              - Negative values: reverse direction
 *              - 0: motor stopped
 *              - Values outside range are clamped to [-400, 400]
 */
void MC33926_SetMotor1Speed(int16_t speed);

/**
 * @brief Set Motor 2 speed and direction
 *
 * @param speed Speed value from -400 to +400
 *              - Positive values: forward direction
 *              - Negative values: reverse direction
 *              - 0: motor stopped
 *              - Values outside range are clamped to [-400, 400]
 */
void MC33926_SetMotor2Speed(int16_t speed);

/**
 * @brief Set both motors' speed and direction simultaneously
 *
 * @param m1Speed Motor 1 speed (-400 to +400)
 * @param m2Speed Motor 2 speed (-400 to +400)
 */
void MC33926_SetSpeeds(int16_t m1Speed, int16_t m2Speed);

/**
 * @brief Get Motor 1 current consumption
 *
 * Reads ADC14 channel A13 and converts to milliamps based on
 * MC33926 current sense ratio (525mV/A) and 3.3V ADC reference.
 *
 * @return Current in milliamps (mA)
 */
uint16_t MC33926_GetMotor1Current(void);

/**
 * @brief Get Motor 2 current consumption
 *
 * Reads ADC14 channel A11 and converts to milliamps based on
 * MC33926 current sense ratio (525mV/A) and 3.3V ADC reference.
 *
 * @return Current in milliamps (mA)
 */
uint16_t MC33926_GetMotor2Current(void);

/**
 * @brief Check for fault condition
 *
 * Reads the nSF pin (active LOW fault indicator).
 * Faults can be caused by:
 * - Overcurrent (>5A per channel)
 * - Overtemperature (>150°C junction)
 * - Undervoltage (<5V supply)
 *
 * @return 1 if fault detected, 0 if operating normally
 */
uint8_t MC33926_GetFault(void);

/**
 * @brief Enable motor driver outputs
 *
 * Sets nD2 pin HIGH to enable the MC33926 driver.
 */
void MC33926_Enable(void);

/**
 * @brief Disable motor driver outputs
 *
 * Sets nD2 pin LOW to disable the MC33926 driver (coast mode).
 * Motors will spin freely when disabled.
 */
void MC33926_Disable(void);

#endif /* MC33926_DRIVER_H */
