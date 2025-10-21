/**
 * MSP432 I2C Slave Motor Controller
 *
 * Ported from Arduino Nano main.ino
 *
 * Functionality:
 * - I2C slave at address 0x10 on EUSCI_B0 (P1.6 SDA, P1.7 SCL)
 * - Receives 2 bytes: motor number (0/1) and speed value (-128 to +127)
 * - Controls 2 DC motors via MC33926 dual motor driver
 * - Speed value is multiplied by 4 (range ±512, clamped to ±400)
 *
 * Hardware:
 * - MSP432P401R LaunchPad
 * - MC33926 Dual Motor Driver Shield
 * - I2C master device sending motor commands
 */

#include "msp432.h"
#include <stdint.h>
#include <stdio.h>
#include "motor-driver/mc33926_driver.h"

/* I2C Configuration */
#define I2C_SLAVE_ADDRESS   0x10

/* Global variables for I2C communication */
volatile uint8_t n_motore = 0;      // Motor number: 0 or 1
volatile int16_t value = 0;         // Speed value: -128 to +127 (will be multiplied by 4)
volatile uint8_t byte_count = 0;    // Byte counter for I2C transaction

/* Global variables for deferred UART debug printing */
volatile uint8_t debug_ready = 0;   // Flag: new debug message ready to print
volatile uint8_t debug_motor = 0;   // Motor number for debug message
volatile int16_t debug_value = 0;   // Value for debug message

/* Function prototypes */
static void initSystemClock(void);
static void initUART(void);
static void uartPrint(const char* str);
static void uartPrintInt(int32_t value);
static void initI2CSlave(void);
static void decodeAndSetMotor(void);

/**
 * @brief Main function
 */
int main(void)
{
    /* Stop watchdog timer */
    WDT_A->CTL = WDT_A_CTL_PW | WDT_A_CTL_HOLD;

    /* Initialize system clock to 48MHz */
    initSystemClock();

    /* Initialize UART for debug output */
    initUART();

    /* Initialize I2C slave on EUSCI_B0 */
    initI2CSlave();

    /* Initialize MC33926 motor driver */
    MC33926_Init();

    /* Enable global interrupts */
    __enable_irq();

    /* Main loop - handles deferred UART debug printing */
    while (1)
    {
        /* Check if debug message is ready to print */
        if (debug_ready)
        {
            /* Copy debug data with interrupts disabled to avoid race conditions */
            __disable_irq();
            uint8_t motor = debug_motor;
            int16_t val = debug_value;
            debug_ready = 0;
            __enable_irq();

            /* Print debug message (safe to do outside ISR) */
            char debug_msg[16];
            sprintf(debug_msg, "M%d:%+d\r\n", motor, (int)val);
            uartPrint(debug_msg);
        }

        /* Enter low power mode 0 (CPU off, peripherals active)
         * Will wake up on I2C interrupt */
        __sleep();
    }
}

/**
 * @brief Initialize system clock to 48MHz DCO
 */
static void initSystemClock(void)
{
    /* Configure Flash wait states for 48MHz operation */
    FLCTL->BANK0_RDCTL = (FLCTL->BANK0_RDCTL & ~FLCTL_BANK0_RDCTL_WAIT_MASK) |
                         FLCTL_BANK0_RDCTL_WAIT_1;
    FLCTL->BANK1_RDCTL = (FLCTL->BANK1_RDCTL & ~FLCTL_BANK1_RDCTL_WAIT_MASK) |
                         FLCTL_BANK1_RDCTL_WAIT_1;

    /* Configure DCO to 48MHz */
    CS->KEY = CS_KEY_VAL;                   // Unlock CS registers
    CS->CTL0 = CS_CTL0_DCORSEL_5;          // Set DCO to 48MHz

    /* Select DCO as source for MCLK and SMCLK with divider = 1 */
    CS->CTL1 = CS_CTL1_SELM__DCOCLK |      // MCLK = DCO
               CS_CTL1_DIVM__1 |           // MCLK divider = 1
               CS_CTL1_SELS__DCOCLK |      // SMCLK = DCO
               CS_CTL1_DIVS__1;            // SMCLK divider = 1

    CS->KEY = 0;                            // Lock CS registers
}

/**
 * @brief Initialize UART on EUSCI_A0 for debug output
 *
 * Pins: P1.2 (RX), P1.3 (TX)
 * Baud rate: 115200
 * Clock source: SMCLK (48MHz)
 *
 * Baud rate calculation for 115200 @ 48MHz:
 * N = 48000000 / 115200 = 416.67
 * Using oversampling mode (OS16):
 * UCBRx = INT(N/16) = INT(416.67/16) = 26
 * UCBRFx = INT([(N/16) - INT(N/16)] × 16) = 0
 * UCBRSx = lookup table for fractional part ≈ 0xD6 (0.67)
 */
static void initUART(void)
{
    /* Configure UART pins P1.2 (RX) and P1.3 (TX)
     * Primary module function: SEL0 = 1, SEL1 = 0
     */
    P1->SEL0 |= (BIT2 | BIT3);
    P1->SEL1 &= ~(BIT2 | BIT3);

    /* Put EUSCI_A0 in reset state while configuring */
    EUSCI_A0->CTLW0 |= EUSCI_A_CTLW0_SWRST;

    /* Configure EUSCI_A0:
     * - EUSCI_A_CTLW0_SSEL__SMCLK: SMCLK as clock source
     * - EUSCI_A_CTLW0_SWRST: Keep in reset
     */
    EUSCI_A0->CTLW0 = EUSCI_A_CTLW0_SWRST |
                      EUSCI_A_CTLW0_SSEL__SMCLK;

    /* Baud rate configuration for 115200 @ 48MHz */
    EUSCI_A0->BRW = 26;                     // Clock prescaler (UCBRx)
    EUSCI_A0->MCTLW = (0xD6 << EUSCI_A_MCTLW_BRS_OFS) |  // UCBRSx = 0xD6
                      (0 << EUSCI_A_MCTLW_BRF_OFS) |      // UCBRFx = 0
                      EUSCI_A_MCTLW_OS16;                  // Oversampling mode

    /* Release from reset */
    EUSCI_A0->CTLW0 &= ~EUSCI_A_CTLW0_SWRST;
}

/**
 * @brief Print string via UART
 */
static void uartPrint(const char* str)
{
    while (*str)
    {
        /* Wait for TX buffer to be ready */
        while (!(EUSCI_A0->IFG & EUSCI_A_IFG_TXIFG));

        /* Transmit character */
        EUSCI_A0->TXBUF = *str++;
    }
}

/**
 * @brief Print integer via UART
 */
static void uartPrintInt(int32_t value)
{
    char buffer[12];
    sprintf(buffer, "%ld", value);
    uartPrint(buffer);
}

/**
 * @brief Initialize I2C slave mode on EUSCI_B0
 *
 * Pins: P1.6 (SDA), P1.7 (SCL)
 * Address: 0x10 (7-bit)
 * Mode: Slave receiver with interrupt
 */
static void initI2CSlave(void)
{
    /* Configure I2C pins P1.6 (SDA) and P1.7 (SCL)
     * Primary module function: SEL0 = 1, SEL1 = 0
     */
    P1->SEL0 |= (BIT6 | BIT7);
    P1->SEL1 &= ~(BIT6 | BIT7);

    /* Put EUSCI_B0 in reset state while configuring */
    EUSCI_B0->CTLW0 = EUSCI_B_CTLW0_SWRST;

    /* Configure EUSCI_B0 for I2C mode:
     * - EUSCI_B_CTLW0_MODE_3: I2C mode
     * - EUSCI_B_CTLW0_SYNC: Synchronous mode
     * - UCMST = 0 (default): Slave mode
     * - EUSCI_B_CTLW0_SSEL__SMCLK: SMCLK as clock source
     */
    EUSCI_B0->CTLW0 = EUSCI_B_CTLW0_SWRST |
                      EUSCI_B_CTLW0_MODE_3 |
                      EUSCI_B_CTLW0_SYNC |
                      EUSCI_B_CTLW0_SSEL__SMCLK;

    /* Set own slave address (7-bit) and enable it
     * I2COA0: Own address register 0
     * UCOAEN: Own address enable
     */
    EUSCI_B0->I2COA0 = I2C_SLAVE_ADDRESS | EUSCI_B_I2COA0_OAEN;

    /* Release from reset */
    EUSCI_B0->CTLW0 &= ~EUSCI_B_CTLW0_SWRST;

    /* Enable I2C interrupts:
     * - RXIE0: Receive interrupt enable
     * - STPIE: Stop condition interrupt enable
     * - STTIE: Start condition interrupt enable (for reliable transaction detection)
     */
    EUSCI_B0->IE |= EUSCI_B_IE_RXIE0 | EUSCI_B_IE_STPIE | EUSCI_B_IE_STTIE;

    /* Enable EUSCI_B0 interrupt in NVIC */
    NVIC_EnableIRQ(EUSCIB0_IRQn);
    NVIC_SetPriority(EUSCIB0_IRQn, 2);
}

/**
 * @brief Decode received I2C data and set motor speed
 *
 * Same logic as Arduino code:
 * - Converts signed byte (-128 to +127) to motor speed
 * - Multiplies by 4 (range becomes ±512, clamped to ±400 by driver)
 * - Sets appropriate motor speed
 */
static void decodeAndSetMotor(void)
{
    int16_t motor_speed = value;

    /* Check if motor number is valid */
    if (n_motore == 0 || n_motore == 1)
    {
        /* Convert signed byte if needed (value is already int16_t from cast) */
        /* Multiply by 4 to get motor speed range */
        motor_speed = value * 4;
    }

    /* Set motor speed based on motor number */
    if (n_motore == 0)
    {
        MC33926_SetMotor1Speed(motor_speed);
    }
    else if (n_motore == 1)
    {
        MC33926_SetMotor2Speed(motor_speed);
    }
}

/**
 * @brief EUSCI_B0 I2C Interrupt Handler
 *
 * Receives 2 bytes from I2C master:
 * - Byte 0: Motor number (0 or 1)
 * - Byte 1: Speed value (signed byte: -128 to +127)
 *
 * After receiving both bytes, calls decodeAndSetMotor() and sets
 * debug flag for deferred UART printing (to avoid blocking in ISR).
 *
 * Also handles START and STOP conditions to maintain transaction state.
 */
void EUSCIB0_IRQHandler(void)
{
    uint16_t status = EUSCI_B0->IFG;

    /* Receive interrupt */
    if (status & EUSCI_B_IFG_RXIFG0)
    {
        /* Read received byte from RX buffer */
        uint8_t received_byte = EUSCI_B0->RXBUF;

        /* Process bytes based on count */
        if (byte_count == 0)
        {
            /* First byte: motor number */
            n_motore = received_byte;
            byte_count = 1;
        }
        else if (byte_count == 1)
        {
            /* Second byte: speed value (convert to signed) */
            value = (int8_t)received_byte;

            /* Decode and set motor speed */
            decodeAndSetMotor();

            /* Set flag for deferred UART debug printing (non-blocking) */
            debug_motor = n_motore;
            debug_value = value;
            debug_ready = 1;

            /* Reset byte counter for next transaction */
            byte_count = 0;
        }
    }

    /* Start condition interrupt - reset state for new transaction */
    if (status & EUSCI_B_IFG_STTIFG)
    {
        /* Clear start condition flag */
        EUSCI_B0->IFG &= ~EUSCI_B_IFG_STTIFG;

        /* Reset byte counter for new transaction */
        byte_count = 0;
    }

    /* Stop condition interrupt */
    if (status & EUSCI_B_IFG_STPIFG)
    {
        /* Clear stop condition flag */
        EUSCI_B0->IFG &= ~EUSCI_B_IFG_STPIFG;

        /* Reset byte counter (in case of incomplete transaction) */
        byte_count = 0;
    }
}
