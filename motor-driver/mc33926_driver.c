/**
 * mc33926_driver.c
 *
 * MSP432 driver for MC33926 dual motor controller
 * Implementation using direct register access
 */

#include "mc33926_driver.h"

/* Private function prototypes */
static void initGPIO(void);
static void initPWM(void);
static void initADC(void);
static uint16_t readADC(uint8_t memIndex);

/**
 * @brief Initialize all driver components
 */
void MC33926_Init(void)
{
    initGPIO();
    initPWM();
    initADC();
}

/**
 * @brief Configure GPIO pins for motor control
 */
static void initGPIO(void)
{
    /* Configure Motor 1 direction pin as output (P2.7) */
    M1_DIR_PORT->DIR |= M1_DIR_PIN;
    M1_DIR_PORT->OUT &= ~M1_DIR_PIN;    // Default: forward (LOW)

    /* Configure Motor 2 direction pin as output (P2.6) */
    M2_DIR_PORT->DIR |= M2_DIR_PIN;
    M2_DIR_PORT->OUT &= ~M2_DIR_PIN;    // Default: forward (LOW)

    /* Configure Enable pin (nD2) as output (P3.0) */
    ND2_PORT->DIR |= ND2_PIN;
    ND2_PORT->OUT |= ND2_PIN;           // Default: enabled (HIGH)

    /* Configure Fault pin (nSF) as input (P3.2) */
    NSF_PORT->DIR &= ~NSF_PIN;

    /* Configure PWM pins for Timer_A peripheral function
     * P2.4 (M1_PWM) = TA0.1
     * P2.5 (M2_PWM) = TA0.2
     *
     * For primary module function (Timer_A):
     * SEL0 = 1, SEL1 = 0
     */
    M1_PWM_PORT->SEL0 |= M1_PWM_PIN;
    M1_PWM_PORT->SEL1 &= ~M1_PWM_PIN;
    M1_PWM_PORT->DIR |= M1_PWM_PIN;     // Output direction

    M2_PWM_PORT->SEL0 |= M2_PWM_PIN;
    M2_PWM_PORT->SEL1 &= ~M2_PWM_PIN;
    M2_PWM_PORT->DIR |= M2_PWM_PIN;     // Output direction
}

/**
 * @brief Configure Timer_A0 for 20kHz PWM generation
 *
 * Configuration:
 * - SMCLK source (48MHz assumed)
 * - Up mode
 * - Period = 2400 ticks → 48MHz / 2400 = 20kHz
 * - CCR1 for Motor 1 PWM (P2.4)
 * - CCR2 for Motor 2 PWM (P2.5)
 * - Reset/Set output mode
 */
static void initPWM(void)
{
    /* Stop timer during configuration */
    TIMER_A0->CTL = 0;

    /* Configure Timer_A0 control register:
     * - TASSEL_2: Use SMCLK as clock source (bits 9-8 = 10b)
     * - MC_1: Up mode (count to CCR0) (bits 5-4 = 01b)
     * - TACLR: Clear timer counter (bit 2)
     */
    TIMER_A0->CTL = TASSEL_2 | MC_1 | TACLR;

    /* Set period (CCR0) for 20kHz PWM */
    TIMER_A0->CCR[0] = PWM_PERIOD;

    /* Configure CCR1 for Motor 1 PWM (P2.4 = TA0.1)
     * - OUTMOD_7: Reset/Set mode (set at CCR0, reset at CCR1)
     * - Initial duty cycle = 0
     */
    TIMER_A0->CCTL[1] = OUTMOD_7;
    TIMER_A0->CCR[1] = 0;

    /* Configure CCR2 for Motor 2 PWM (P2.5 = TA0.2)
     * - OUTMOD_7: Reset/Set mode
     * - Initial duty cycle = 0
     */
    TIMER_A0->CCTL[2] = OUTMOD_7;
    TIMER_A0->CCR[2] = 0;
}

/**
 * @brief Configure ADC14 for current sensing
 *
 * Configuration:
 * - 14-bit resolution
 * - AVCC reference (3.3V)
 * - Single-channel single-conversion mode
 * - A13 (P4.0) for Motor 1 feedback
 * - A11 (P4.2) for Motor 2 feedback
 */
static void initADC(void)
{
    /* Configure ADC pins as analog inputs (tertiary function)
     * P4.0 = A13 (Motor 1 feedback)
     * P4.2 = A11 (Motor 2 feedback)
     *
     * For tertiary module function:
     * SEL0 = 1, SEL1 = 1
     */
    P4->SEL0 |= (BIT0 | BIT2);
    P4->SEL1 |= (BIT0 | BIT2);

    /* Turn on ADC14 and configure:
     * - ADC14_CTL0_SHT0_2: Sample-and-hold time = 16 ADC clocks
     * - ADC14_CTL0_ON: Turn on ADC14
     * - ADC14_CTL0_SHP: SAMPCON signal sourced from sampling timer
     */
    ADC14->CTL0 = ADC14_CTL0_SHT0_2 |
                  ADC14_CTL0_SHP |
                  ADC14_CTL0_ON;

    /* Configure ADC14 control register 1:
     * - ADC14_CTL1_RES_3: 14-bit resolution
     */
    ADC14->CTL1 = ADC14_CTL1_RES_3;

    /* Configure Memory Control for Motor 1 (MEM13, channel A13)
     * - ADC14_MCTLN_INCH_13: Input channel A13
     * - AVCC reference (default)
     */
    ADC14->MCTL[M1_FB_MEM] = ADC14_MCTLN_INCH_13;

    /* Configure Memory Control for Motor 2 (MEM11, channel A11)
     * - ADC14_MCTLN_INCH_11: Input channel A11
     * - AVCC reference (default)
     */
    ADC14->MCTL[M2_FB_MEM] = ADC14_MCTLN_INCH_11;
}

/**
 * @brief Set Motor 1 speed and direction
 */
void MC33926_SetMotor1Speed(int16_t speed)
{
    uint8_t reverse = 0;

    /* Handle negative speeds (reverse direction) */
    if (speed < 0)
    {
        speed = -speed;
        reverse = 1;
    }

    /* Clamp to maximum speed */
    if (speed > MAX_SPEED)
        speed = MAX_SPEED;

    /* Set direction pin */
    if (reverse)
        M1_DIR_PORT->OUT |= M1_DIR_PIN;     // HIGH = reverse
    else
        M1_DIR_PORT->OUT &= ~M1_DIR_PIN;    // LOW = forward

    /* Set PWM duty cycle
     * Speed range: 0-400 maps to duty cycle 0-2400 (0-100%)
     */
    uint16_t dutyCycle = ((uint32_t)speed * PWM_PERIOD) / MAX_SPEED;
    TIMER_A0->CCR[1] = dutyCycle;
}

/**
 * @brief Set Motor 2 speed and direction
 */
void MC33926_SetMotor2Speed(int16_t speed)
{
    uint8_t reverse = 0;

    /* Handle negative speeds (reverse direction) */
    if (speed < 0)
    {
        speed = -speed;
        reverse = 1;
    }

    /* Clamp to maximum speed */
    if (speed > MAX_SPEED)
        speed = MAX_SPEED;

    /* Set direction pin */
    if (reverse)
        M2_DIR_PORT->OUT |= M2_DIR_PIN;     // HIGH = reverse
    else
        M2_DIR_PORT->OUT &= ~M2_DIR_PIN;    // LOW = forward

    /* Set PWM duty cycle */
    uint16_t dutyCycle = ((uint32_t)speed * PWM_PERIOD) / MAX_SPEED;
    TIMER_A0->CCR[2] = dutyCycle;
}

/**
 * @brief Set both motors' speed simultaneously
 */
void MC33926_SetSpeeds(int16_t m1Speed, int16_t m2Speed)
{
    MC33926_SetMotor1Speed(m1Speed);
    MC33926_SetMotor2Speed(m2Speed);
}

/**
 * @brief Read ADC value from specified memory location
 *
 * @param memIndex ADC14 memory index (0-31)
 * @return 14-bit ADC value (0-16383)
 */
static uint16_t readADC(uint8_t memIndex)
{
    /* Enable conversion and start */
    ADC14->CTL0 |= ADC14_CTL0_ENC | ADC14_CTL0_SC;

    /* Wait for conversion to complete
     * ADC14_CTL0_BUSY bit is set during conversion
     */
    while (ADC14->CTL0 & ADC14_CTL0_BUSY);

    /* Disable conversion */
    ADC14->CTL0 &= ~ADC14_CTL0_ENC;

    /* Return result from memory */
    return ADC14->MEM[memIndex];
}

/**
 * @brief Get Motor 1 current consumption
 */
uint16_t MC33926_GetMotor1Current(void)
{
    /* Read ADC value from Motor 1 feedback channel */
    uint16_t adcValue = readADC(M1_FB_MEM);

    /* Current calculation:
     * MC33926 current sense: 525mV per Ampere
     * MSP432 ADC: 14-bit (0-16383), 3.3V reference
     *
     * Voltage (V) = adcValue * 3.3 / 16384
     * Current (A) = Voltage / 0.525
     * Current (mA) = adcValue * 3.3 * 1000 / (0.525 * 16384)
     *              = adcValue * 3300 / 8601.6
     *              = adcValue * 0.3837
     *              ≈ adcValue * 6287 / 16384
     */
    uint32_t currentMilliamps = ((uint32_t)adcValue * 6287) / 16384;
    return (uint16_t)currentMilliamps;
}

/**
 * @brief Get Motor 2 current consumption
 */
uint16_t MC33926_GetMotor2Current(void)
{
    /* Read ADC value from Motor 2 feedback channel */
    uint16_t adcValue = readADC(M2_FB_MEM);

    /* Same calculation as Motor 1 */
    uint32_t currentMilliamps = ((uint32_t)adcValue * 6287) / 16384;
    return (uint16_t)currentMilliamps;
}

/**
 * @brief Check for fault condition
 */
uint8_t MC33926_GetFault(void)
{
    /* nSF pin is active LOW (LOW = fault present)
     * Read input and invert logic
     */
    return (NSF_PORT->IN & NSF_PIN) ? 0 : 1;
}

/**
 * @brief Enable motor driver outputs
 */
void MC33926_Enable(void)
{
    /* nD2 is active HIGH (HIGH = enabled) */
    ND2_PORT->OUT |= ND2_PIN;
}

/**
 * @brief Disable motor driver outputs
 */
void MC33926_Disable(void)
{
    /* nD2 is active HIGH (LOW = disabled, coast mode) */
    ND2_PORT->OUT &= ~ND2_PIN;
}
