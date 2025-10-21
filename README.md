# MSP432P401R - Controllore Motori I2C

Controller I2C slave per due motori DC tramite driver MC33926.

## Connessione Seriale con PuTTY

Per visualizzare i messaggi di debug:

1. Collegare l'MSP432 LaunchPad via USB al PC
2. Aprire **PuTTY** e configurare:
   - **Connection type:** Serial
   - **Serial line:** COM3 (o la porta assegnata dal sistema - verificare in Gestione Dispositivi)
   - **Speed:** 115200

3. In **Category → Connection → Serial** impostare:
   - Speed: 115200
   - Data bits: 8
   - Stop bits: 1
   - Parity: None
   - Flow control: None

4. Cliccare **Open**

**Output debug:** Ogni comando ricevuto via I2C viene stampato nel formato:
```
M0:+100
M1:-50
```

## Configurazione Pin

### Comunicazione

| Funzione | Pin MSP432 | Descrizione |
|----------|-----------|-------------|
| UART TX  | P1.3      | Trasmissione debug (115200 baud) |
| UART RX  | P1.2      | Ricezione (non usata) |
| I2C SDA  | P1.6      | Dati I2C (indirizzo slave: 0x10) |
| I2C SCL  | P1.7      | Clock I2C |

### Motore 1

| Funzione | Pin MSP432 | Descrizione |
|----------|-----------|-------------|
| M1 DIR   | P2.7      | Direzione motore 1 (GPIO) |
| M1 PWM   | P2.4      | PWM motore 1 (Timer_A0.1, 20kHz) |
| M1 FB    | P4.0      | Feedback corrente motore 1 (ADC A13) |

### Motore 2

| Funzione | Pin MSP432 | Descrizione |
|----------|-----------|-------------|
| M2 DIR   | P2.6      | Direzione motore 2 (GPIO) |
| M2 PWM   | P2.5      | PWM motore 2 (Timer_A0.2, 20kHz) |
| M2 FB    | P4.2      | Feedback corrente motore 2 (ADC A11) |

### Controllo Driver MC33926

| Funzione | Pin MSP432 | Descrizione |
|----------|-----------|-------------|
| Enable   | P3.0      | Abilitazione driver (nD2) |
| Fault    | P3.2      | Rilevamento guasti (nSF, attivo LOW) |

## Protocollo I2C

**Indirizzo slave:** 0x10 (7-bit)

**Formato comando (2 byte):**
- Byte 0: Numero motore (0 o 1)
- Byte 1: Velocità (valore signed -128...+127)

La velocità viene moltiplicata per 4 internamente (range finale: -512...+508).

**Esempio con python  Raspberry Pi:**
```python
import busio
from board import SCL, SDA
from adafruit_bus_device import i2c_device

class Motors():

    M_LEFT = 1
    M_RIGHT = 0
    
    def __init__(self):
        i2c_bus = busio.I2C(SCL, SDA)
        self.arduinoi2c = i2c_device.I2CDevice(i2c_bus, 0x10)
    
    def send_motor_power(self, motor, power):
        if(power > 100):
            power = 100
        if(power < -100):
            power = -100
        
        if (power < 0):
            power = 256 - abs(power)
        
        data = [motor, power]
        try:
            self.arduinoi2c.write(bytes(data))
        except:
            print("i2c nel drifting")
        
    def motors(self, m1_power, m2_power):
        self.send_motor_power(self.M_LEFT, m1_power)
        self.send_motor_power(self.M_RIGHT, m2_power)

        
motors = Motors()

motors.motors(50, 50)
```