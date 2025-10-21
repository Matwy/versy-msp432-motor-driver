# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

This is an **MSP432P401R** embedded C project that implements an **I2C slave motor controller** using the **MC33926 dual motor driver**. The project receives motor control commands via I2C and drives two DC motors with hardware PWM.

**Key characteristics:**
- **Target**: MSP432P401R (ARM Cortex-M4F) on LaunchPad development board
- **IDE**: Code Composer Studio (CCS) 12.8.0
- **Toolchain**: TI ARM GCC v20.2.7.LTS
- **Programming style**: Register-level bare-metal C (no DriverLib, direct `msp432.h` register access)
- **Clock**: 48MHz DCO (critical requirement for PWM and I2C timing)

## Build and Flash Commands

### Building the Project

In Code Composer Studio:
- **Build**: `Ctrl+B` or Project → Build Project
- **Clean**: Project → Clean
- **Output**: Compiled binary in `Debug/versy.out`

### Programming and Debugging

- **Debug/Flash**: `F11` or Run → Debug
  - Automatically loads code to MSP432 via XDS110 debugger (USB)
  - Enters debug mode with breakpoint at main()

- **Debug controls**:
  - `F8`: Resume execution
  - `F6`: Step Over
  - `F5`: Step Into
  - View → Expressions: Monitor variables

### Testing

Since this is an I2C slave device, testing requires:
1. **I2C master device** (Arduino, Raspberry Pi, or another MSP432) to send commands
2. **UART monitor** at 115200 baud on EUSCI_A0 (P1.2 RX, P1.3 TX) to view debug output
3. **Motors** connected to MC33926 driver shield

**I2C command format** (2 bytes):
- Byte 0: Motor number (0 or 1)
- Byte 1: Speed value (signed byte: -128 to +127, multiplied by 4 internally)

## Architecture

### Hardware Communication Layers

```
I2C Master (0x10) ──> EUSCI_B0 (P1.6/P1.7) ──> MSP432 ──> MC33926 Driver ──> DC Motors
                           │                      │
                           │                      └──> UART Debug (P1.2/P1.3)
                           └──> Interrupt Handler
```

### Code Organization

- **main.c**: I2C slave interrupt handler, system initialization, motor command decoder
- **motor-driver/**: MC33926 driver abstraction layer
  - `mc33926_driver.h/c`: Register-level PWM (Timer_A0), ADC (ADC14), GPIO control
  - Pure C implementation with direct MSP432 register access
- **system_msp432p401r.c**: Clock configuration (48MHz DCO setup)
- **startup_msp432p401r_ccs.c**: Interrupt vector table and reset handler
- **msp432p401r.cmd**: Linker script (256KB Flash, 64KB RAM memory map)

### I2C Communication Protocol

**Address**: 0x10 (7-bit)
**Mode**: Slave receiver with interrupt-driven state machine
**Pins**: P1.6 (SDA), P1.7 (SCL) on EUSCI_B0

**Transaction flow**:
1. Master sends START + address 0x10
2. Slave receives byte 0 → stores in `n_motore` (motor number)
3. Slave receives byte 1 → stores in `value` (speed), calls `decodeAndSetMotor()`
4. Master sends STOP → resets byte counter

Implemented in `EUSCIB0_IRQHandler()` in main.c:242-294

### Motor Control Architecture

The MC33926 driver provides a clean abstraction:

**API functions**:
- `MC33926_SetMotor1Speed(int16_t speed)`: -400 to +400 range
- `MC33926_SetMotor2Speed(int16_t speed)`: -400 to +400 range
- `MC33926_GetMotor1Current()`: Read current in mA via ADC
- `MC33926_GetFault()`: Check for overcurrent/overtemp/undervoltage

**Hardware implementation**:
- **PWM**: Timer_A0 at 20kHz (P2.4 = TA0.1, P2.5 = TA0.2)
  - Period: 2400 ticks @ 48MHz = 20kHz
  - Range: 0-400 maps to 0-100% duty cycle
- **Direction**: GPIO pins P2.7 (M1), P2.6 (M2)
- **Current sensing**: ADC14 channels A13 (P4.0) and A11 (P4.2)
  - 14-bit resolution, 3.3V reference
  - MC33926 outputs 525mV/A
- **Enable/Fault**: P3.0 (nD2 enable), P3.2 (nSF fault detection)

**Pin summary**:
| Function | MSP432 Pin | Peripheral |
|----------|-----------|------------|
| M1 DIR   | P2.7      | GPIO       |
| M1 PWM   | P2.4      | TA0.1      |
| M1 FB    | P4.0      | ADC A13    |
| M2 DIR   | P2.6      | GPIO       |
| M2 PWM   | P2.5      | TA0.2      |
| M2 FB    | P4.2      | ADC A11    |
| Enable   | P3.0      | GPIO       |
| Fault    | P3.2      | GPIO       |
| I2C SDA  | P1.6      | EUSCI_B0   |
| I2C SCL  | P1.7      | EUSCI_B0   |
| UART TX  | P1.3      | EUSCI_A0   |
| UART RX  | P1.2      | EUSCI_A0   |

## Critical System Requirements

### 48MHz Clock Configuration

**MANDATORY**: The system clock must be configured to 48MHz before calling `MC33926_Init()`.

The initialization sequence in main.c:73-92 is critical:
1. Configure Flash wait states for 48MHz
2. Set DCO to 48MHz (CS_CTL0_DCORSEL_5)
3. Select DCO for MCLK and SMCLK

**Why 48MHz matters**:
- PWM timing: 48MHz / 2400 = exactly 20kHz (above audible range)
- I2C timing: SMCLK-derived clock for EUSCI_B0
- UART baud rate: 115200 requires specific clock ratios

### Register-Level Programming Approach

This codebase uses **direct register manipulation** instead of TI DriverLib. When modifying code:

**GPIO example**:
```c
P2->DIR |= BIT7;           // Set P2.7 as output
P2->OUT |= BIT7;           // Set P2.7 HIGH
```

**Timer_A PWM example**:
```c
TIMER_A0->CTL = TASSEL_2 | MC_1 | TACLR;  // SMCLK, up mode
TIMER_A0->CCR[0] = 2400;                   // Period
TIMER_A0->CCR[1] = dutyCycle;              // Duty cycle
TIMER_A0->CCTL[1] = OUTMOD_7;              // Reset/Set mode
```

**ADC14 example**:
```c
ADC14->CTL0 |= ADC14_CTL0_ENC | ADC14_CTL0_SC;  // Start conversion
while (ADC14->CTL0 & ADC14_CTL0_BUSY);           // Wait
uint16_t value = ADC14->MEM[13];                 // Read result
```

This approach provides maximum control and minimal code size but requires understanding the MSP432 Technical Reference Manual.

## Common Development Tasks

### Modifying I2C Slave Address

Change `I2C_SLAVE_ADDRESS` in main.c:24 and update `EUSCI_B0->I2COA0` in `initI2CSlave()` at main.c:194.

### Changing Motor Speed Mapping

The current implementation multiplies I2C speed value by 4 (main.c:227). To change the scaling:
- Modify the multiplication factor in `decodeAndSetMotor()`
- Valid range to MC33926 driver is -400 to +400
- Values outside this range are automatically clamped

### Adding Additional I2C Commands

Extend the byte counter logic in `EUSCIB0_IRQHandler()`:
1. Increase byte count for multi-byte commands
2. Add new command parsing logic in `decodeAndSetMotor()`
3. Reset `byte_count` on STOP condition

### Adjusting PWM Frequency

Modify `PWM_PERIOD` in mc33926_driver.h:49:
- Current: 2400 ticks → 20kHz @ 48MHz
- Formula: `SMCLK_freq / desired_freq = period`
- Example: 24kHz → `48000000 / 24000 = 2000`

### Reading Motor Current

Call `MC33926_GetMotor1Current()` or `MC33926_GetMotor2Current()` to get current in milliamps. Useful for:
- Overcurrent detection (MC33926 limits at 5A per channel)
- Stall detection (sudden current spike)
- Power monitoring

### Handling Faults

Check `MC33926_GetFault()` periodically. Faults indicate:
- Overcurrent (>5A per channel)
- Overtemperature (>150°C junction)
- Undervoltage (<5V supply)

When fault detected:
1. Stop motors: `MC33926_SetSpeeds(0, 0)`
2. Optionally disable driver: `MC33926_Disable()`
3. Identify cause (check current, temperature, supply voltage)
4. Re-enable when safe: `MC33926_Enable()`

### Debugging via UART

UART debug output is configured at 115200 baud on EUSCI_A0 (P1.2/P1.3).

Current debug output format (main.c:276-278):
```
M0:+100\r\n    (Motor 0, speed +100)
M1:-50\r\n     (Motor 1, speed -50)
```

Use a serial terminal (PuTTY, screen, minicom) connected to the LaunchPad's backchannel UART to view debug messages.

## Memory Configuration

- **Flash**: 256KB (program storage)
- **RAM**: 64KB (variables, stack, heap)
- **Stack size**: 512 bytes (configurable in .cproject line 65 or msp432p401r.cmd)
- **Heap size**: 1024 bytes (configurable in .cproject line 66)

If you encounter stack overflow or heap exhaustion, increase these values in the linker configuration.

## Interrupt Priorities

- **EUSCI_B0 (I2C)**: Priority 2 (configured in main.c:207)

When adding new interrupts, ensure priorities are appropriate:
- Lower number = higher priority
- Range: 0-7 on Cortex-M4

## Project Origins

This code was ported from an Arduino Nano project using the Pololu MC33926 shield. The MSP432 implementation:
- Uses identical I2C protocol (address 0x10, 2-byte commands)
- Provides equivalent motor control functionality
- Replaces Arduino's PWM (analogWrite) with Timer_A hardware PWM
- Replaces Arduino's ADC (analogRead) with ADC14 14-bit conversion
- Uses MSP432 register-level programming instead of Arduino framework

See motor-driver/README.md for detailed comparison between Arduino and MSP432 implementations.
