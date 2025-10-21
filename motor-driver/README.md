# MC33926 Motor Driver Library for MSP432

Libreria driver in **C puro** per il controller dual motor MC33926, ottimizzata per MSP432P401R con **accesso diretto ai registri** tramite `msp432.h`.

Basata sulla libreria Pololu DualMC33926MotorShield per Arduino, completamente riscritta per MSP432 utilizzando programmazione register-level bare-metal.

## Caratteristiche

- **C puro** - Nessuna dipendenza da C++ o DriverLib
- **Accesso diretto ai registri** - Controllo completo tramite `msp432.h`
- **Controllo di 2 motori DC** con direzione e velocità variabile
- **PWM hardware a 20kHz** usando Timer_A0 per controllo motori silenzioso ed efficiente
- **Lettura corrente** tramite ADC14 a 14-bit per monitoraggio consumo
- **Rilevamento fault** (sovracorrente, sovratemperatura, undervoltage)
- **API funzionale semplice** - Funzioni globali stateless
- **Portabile** - Compatibile con GCC, CCS, IAR
- **Configurazione statica** - Pin predefiniti per MSP432P401R LaunchPad

## Requisiti Hardware

- **Microcontrollore**: MSP432P401R LaunchPad
- **Motor Driver**: MC33926 Dual Motor Driver Shield/Board
- **Alimentazione**:
  - Motori: 5V-28V (tramite MC33926)
  - Logica: 3.3V (MSP432)

## Pin Mapping

La configurazione è definita in `mc33926_driver.h` e ottimizzata per MSP432P401R LaunchPad:

| Funzione | Pin MSP432 | Timer/ADC | Registro |
|----------|------------|-----------|----------|
| Motor 1 DIR | P2.7 | - | P2->OUT BIT7 |
| Motor 1 PWM | P2.4 | TA0.1 | TIMER_A0->CCR[1] |
| Motor 1 FB | P4.0 | A13 | ADC14->MEM[13] |
| Motor 2 DIR | P2.6 | - | P2->OUT BIT6 |
| Motor 2 PWM | P2.5 | TA0.2 | TIMER_A0->CCR[2] |
| Motor 2 FB | P4.2 | A11 | ADC14->MEM[11] |
| nD2 (Enable) | P3.0 | - | P3->OUT BIT0 |
| nSF (Fault) | P3.2 | - | P3->IN BIT2 |

## Installazione

1. Copia i file nella tua cartella di progetto:
   ```
   your_project/
   ├── mc33926_driver.h
   ├── mc33926_driver.c
   └── main.c
   ```

2. Assicurati di avere:
   - **Code Composer Studio** (CCS), GCC ARM, o IAR
   - **msp432.h** header (incluso in qualsiasi toolchain MSP432)

3. **IMPORTANTE**: Configura il clock a 48MHz **prima** di chiamare `MC33926_Init()`

## Utilizzo Base

### Esempio Minimo

```c
#include "msp432.h"
#include "mc33926_driver.h"

int main(void)
{
    /* Stop watchdog */
    WDT_A->CTL = WDT_A_CTL_PW | WDT_A_CTL_HOLD;

    /* Configure clock to 48MHz (REQUIRED!) */
    CS->KEY = CS_KEY_VAL;
    CS->CTL0 = CS_CTL0_DCORSEL_5;           // DCO = 48MHz
    CS->CTL1 = CS_CTL1_SELM__DCOCLK |       // MCLK = DCO
               CS_CTL1_SELS__DCOCLK;        // SMCLK = DCO
    CS->KEY = 0;

    /* Initialize motor driver */
    MC33926_Init();

    /* Set motor speeds */
    MC33926_SetMotor1Speed(200);    // Motor 1 forward, half speed
    MC33926_SetMotor2Speed(-150);   // Motor 2 reverse, low speed

    while(1)
    {
        /* Check for fault */
        if (MC33926_GetFault())
        {
            MC33926_SetSpeeds(0, 0);    // Stop motors
            // Handle error...
        }

        /* Read current */
        uint16_t current1 = MC33926_GetMotor1Current();
        uint16_t current2 = MC33926_GetMotor2Current();
    }
}
```

### Controllo Velocità

La velocità è specificata con un valore intero da **-400 a +400**:
- **0**: Motore fermo
- **+400**: Massima velocità in avanti (100% duty cycle)
- **-400**: Massima velocità in retromarcia (100% duty cycle)

```c
/* Forward full speed */
MC33926_SetMotor1Speed(400);

/* Reverse half speed */
MC33926_SetMotor1Speed(-200);

/* Stop */
MC33926_SetMotor1Speed(0);

/* Set both motors simultaneously */
MC33926_SetSpeeds(300, 300);  // Both forward
```

### Lettura Corrente

```c
uint16_t current = MC33926_GetMotor1Current();
printf("Motor 1 current: %d mA\n", current);
```

La lettura della corrente utilizza:
- **ADC14** a 14-bit (0-16383)
- **Reference 3.3V** (AVCC)
- **Conversione**: Basata su 525mV/A del MC33926

### Rilevamento Fault

```c
if (MC33926_GetFault())
{
    /* Fault detected! Possible causes:
     * - Overcurrent (>5A per channel)
     * - Overtemperature (>150°C)
     * - Undervoltage (<5V)
     */

    MC33926_SetSpeeds(0, 0);    // Stop motors
    MC33926_Disable();           // Disable driver

    // Handle error...
}
```

### Enable/Disable

```c
/* Enable motor driver */
MC33926_Enable();

/* Disable motor driver (coast mode - motors free-wheeling) */
MC33926_Disable();
```

## API Reference

Tutte le funzioni sono dichiarate in `mc33926_driver.h`:

### `void MC33926_Init(void)`
Inizializza il driver: configura GPIO, Timer_A0 per PWM a 20kHz, e ADC14 per current sensing.

**Prerequisito**: Clock SMCLK deve essere configurato a 48MHz prima della chiamata.

### `void MC33926_SetMotor1Speed(int16_t speed)`
Imposta velocità e direzione del Motore 1.
- **Parametro**: `speed` da -400 a +400 (clamped automaticamente)

### `void MC33926_SetMotor2Speed(int16_t speed)`
Imposta velocità e direzione del Motore 2.
- **Parametro**: `speed` da -400 a +400

### `void MC33926_SetSpeeds(int16_t m1Speed, int16_t m2Speed)`
Imposta velocità di entrambi i motori contemporaneamente.

### `uint16_t MC33926_GetMotor1Current(void)`
Legge corrente consumata dal Motore 1.
- **Ritorna**: Corrente in milliampere (mA)

### `uint16_t MC33926_GetMotor2Current(void)`
Legge corrente consumata dal Motore 2.
- **Ritorna**: Corrente in milliampere (mA)

### `uint8_t MC33926_GetFault(void)`
Controlla se è presente una condizione di fault.
- **Ritorna**: `1` se fault rilevato, `0` se normale

### `void MC33926_Enable(void)`
Abilita gli output del driver motori (nD2 = HIGH).

### `void MC33926_Disable(void)`
Disabilita gli output del driver (nD2 = LOW, coast mode).

## Dettagli Tecnici

### Implementazione Register-Level

Questa libreria usa **accesso diretto ai registri** per massime prestazioni e controllo:

#### GPIO Configuration
```c
/* Direction pin output */
P2->DIR |= BIT7;            // Set as output
P2->OUT |= BIT7;            // Set HIGH (reverse)
P2->OUT &= ~BIT7;           // Set LOW (forward)

/* Input reading */
uint8_t fault = (P3->IN & BIT2) ? 0 : 1;
```

#### Timer_A PWM (20kHz @ 48MHz)
```c
/* Configure Timer_A0 */
TIMER_A0->CTL = TIMER_A_CTL_TASSEL__SMCLK |  // SMCLK source
                TIMER_A_CTL_MC__UP;           // Up mode
TIMER_A0->CCR[0] = 2400;                      // Period (20kHz)
TIMER_A0->CCR[1] = dutyCycle;                 // Motor 1 duty
TIMER_A0->CCTL[1] = TIMER_A_CCTLN_OUTMOD_7;  // Reset/Set mode

/* PWM pin peripheral function */
P2->SEL0 &= ~BIT4;          // P2.4 = TA0.1
P2->SEL1 |= BIT4;           // Primary module function
```

#### ADC14 Configuration (14-bit)
```c
/* Configure ADC14 */
ADC14->CTL0 = ADC14_CTL0_SHT0_2 |    // Sample time
              ADC14_CTL0_SHP |        // SAMPCON from timer
              ADC14_CTL0_ON;          // Turn on ADC
ADC14->CTL1 = ADC14_CTL1_RES_3;      // 14-bit resolution

/* Configure memory control */
ADC14->MCTL[13] = ADC14_MCTLN_INCH_13;  // Channel A13

/* Start conversion and read */
ADC14->CTL0 |= ADC14_CTL0_ENC | ADC14_CTL0_SC;
while (ADC14->CTL0 & ADC14_CTL0_BUSY);
uint16_t value = ADC14->MEM[13];
```

### PWM Configuration
- **Frequenza**: 20kHz (ultrasonico, riduce rumore acustico)
- **Timer**: Timer_A0 in Up mode
- **Clock**: SMCLK a 48MHz
- **Periodo**: 2400 tick (48MHz / 2400 = 20kHz)
- **Risoluzione**: 2400 step (0.04% per step)

### ADC Configuration
- **Modulo**: ADC14
- **Risoluzione**: 14-bit (0-16383)
- **Reference**: AVCC (3.3V)
- **Canali**: A13 (P4.0) per M1, A11 (P4.2) per M2
- **Modalità**: Single-channel single-conversion on-demand

### Current Sensing Calculation
```
MC33926 output: 525mV per Ampere
MSP432 ADC: 14-bit (0-16383), 3.3V reference

Voltage (V) = ADC_value × 3.3 / 16384
Current (A) = Voltage / 0.525
Current (mA) = ADC_value × 3.3 × 1000 / (0.525 × 16384)
             = ADC_value × 6287 / 16384
```

## Esempio Completo

Vedi `examples/Demo/main.c` per un esempio completo che:
- Inizializza sistema (clock 48MHz, UART backchannel, motor driver)
- Testa entrambi i motori attraverso vari range di velocità
- Monitora corrente periodicamente
- Gestisce fault detection
- Output via UART a 115200 baud (tramite registri EUSCI_A0)

## Differenze dalla Versione Arduino

| Caratteristica | Arduino | MSP432 (questa libreria) |
|----------------|---------|--------------------------|
| Linguaggio | C++ | C puro |
| Astrazione | DriverLib / Wiring | Registri diretti (msp432.h) |
| Clock | 16MHz | 48MHz |
| PWM Timer | Timer1 (OCR1A/B) | Timer_A0 (CCR[1]/CCR[2]) |
| ADC | 10-bit, 5V ref | 14-bit, 3.3V ref |
| GPIO | pinMode, digitalWrite | P2->DIR, P2->OUT |
| API Style | Classi C++ | Funzioni C globali |
| Naming | `setM1Speed` | `MC33926_SetMotor1Speed` |
| Dipendenze | Arduino core | Solo msp432.h |

## Troubleshooting

### Motori non si muovono
- **Verifica alimentazione motori** (5-28V su Vin del MC33926)
- **Controlla pin nD2** - deve essere HIGH (usare oscilloscopio su P3.0)
- **Verifica clock SMCLK** - deve essere 48MHz
- **Controlla PWM** - verificare con oscilloscopio su P2.4/P2.5
- **Leggi fault** - chiamare `MC33926_GetFault()`

### PWM non funziona
- **Verifica configurazione pin** - P2.4/P2.5 devono essere configurati come Timer peripheral (SEL0=0, SEL1=1)
- **Controlla registri Timer_A0**:
  ```c
  // Debug output
  printf("TA0CTL = 0x%04X\n", TIMER_A0->CTL);
  printf("TA0CCR0 = %d\n", TIMER_A0->CCR[0]);  // Dovrebbe essere 2400
  printf("TA0CCR1 = %d\n", TIMER_A0->CCR[1]);  // Duty cycle M1
  ```
- **Verifica SMCLK** - deve essere 48MHz

### Lettura corrente errata
- **Verifica pin ADC** - P4.0 e P4.2 devono essere configurati come analog (SEL0=1, SEL1=1)
- **Controlla reference ADC** - AVCC dovrebbe essere 3.3V
- **Testa lettura ADC**:
  ```c
  uint16_t raw = ADC14->MEM[13];
  printf("ADC raw value: %d\n", raw);  // 0-16383
  ```
- **Verifica calibrazione MC33926** - 525mV/A

### Fault continuo
- **Controlla corrente motori** - max 5A per canale
- **Verifica temperatura MC33926** - max 150°C junction
- **Controlla alimentazione driver** - min 5V su Vin
- **Cortocircuiti** - verifica connessioni motori
- **Leggi pin nSF**:
  ```c
  printf("nSF pin = %d\n", (P3->IN & BIT2) ? 1 : 0);  // 0 = fault
  ```

### Clock non configurato
Se `MC33926_Init()` viene chiamato senza configurare prima il clock a 48MHz, il PWM avrà frequenza errata.

**Soluzione**: Configurare sempre il clock prima:
```c
CS->KEY = CS_KEY_VAL;
CS->CTL0 = CS_CTL0_DCORSEL_5;           // DCO = 48MHz
CS->CTL1 = CS_CTL1_SELM__DCOCLK |
           CS_CTL1_SELS__DCOCLK;
CS->KEY = 0;

MC33926_Init();  // Ora è sicuro
```

## Vantaggi Accesso Diretto ai Registri

1. **Performance**: Nessun overhead di funzioni wrapper
2. **Dimensione codice**: Binario più compatto
3. **Portabilità**: Nessuna dipendenza da librerie esterne
4. **Controllo**: Accesso completo a tutte le funzionalità hardware
5. **Debugging**: Facile ispezionare stato registri
6. **Flessibilità**: Facile modificare/estendere per esigenze specifiche

## Licenza

Basato sul lavoro originale di Pololu Corporation.
Porting MSP432 register-level e ottimizzazioni: Claude Code

## Autore

Porting per MSP432 in C puro con accesso registri: Claude Code (2025)
Libreria originale Arduino: Pololu Corporation

## Riferimenti

- [MC33926 Datasheet](https://www.nxp.com/docs/en/data-sheet/MC33926.pdf)
- [MSP432P401R Datasheet](https://www.ti.com/product/MSP432P401R)
- [MSP432P4xx Technical Reference Manual](https://www.ti.com/lit/ug/slau356i/slau356i.pdf)
- [MSP432 msp432.h Header Reference](https://software-dl.ti.com/msp430/msp430_public_sw/mcu/msp430/MSP432_Driver_Library/latest/index.html)
- [Original Arduino Library](https://github.com/pololu/dual-mc33926-motor-shield)
