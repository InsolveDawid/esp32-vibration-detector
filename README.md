# ESP32 Vibration Detector

Detektor drgań stołu. ESP32 + akcelerometr ADXL345, przerwanie sprzętowe (INT1).

## Jak działa

1. ADXL345 mierzy przyspieszenie 100x/s
2. Gdy zmiana > próg → pin INT1 idzie HIGH
3. ESP32 łapie przerwanie → zapala LED na 1.5s + log na Serial

Brak pollingu — sensor sam sygnalizuje drganie.

## Połączenie

```
ADXL345       ESP32
GND    -----> GND
VCC    -----> 3.3V
SDA    -----> GPIO 21
SCL    -----> GPIO 22
CS     -----> 3.3V     (tryb I2C)
SDO    -----> GND      (adres 0x53)
INT1   -----> GPIO 4   (przerwanie)
```

LED: GPIO 2 (wbudowana na ESP32 DEVKIT V1).

## Wymagania

- ESP32 DEVKIT V1
- ADXL345 (moduł breakout)
- PlatformIO + Arduino framework

## Build & Upload

```bash
pio run --target upload
pio device monitor --baud 115200
```

## Czułość

`THRESH_ACT` w `main.cpp` — wartość 1-255, każda jednostka = 62.5 mg.

| Wartość | Czułość | Opis |
|---------|---------|------|
| 3-5 | Wysoka | Lekkie dotknięcie stołu |
| 8-15 | Średnia | Normalne uderzenie |
| 20-40 | Niska | Mocne uderzenie |

## Uwagi

- I2C na **100 kHz** — tanie moduły ADXL345 nie działają na 400 kHz
- Cooldown 500 ms zapobiega spamowi zdarzeń
