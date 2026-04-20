// ============================================================================
// DETEKTOR DRGAŃ — ESP32 + ADXL345
// ============================================================================
//
// CO TO ROBI:
//   Wykrywa drgania stołu i zapala LED.
//   Używa sprzętowego przerwania (INT) — ESP32 nie musi ciągle odpytywać
//   sensora, to sensor sam mówi "wykryłem drganie".
//
// JAK DZIAŁA (krok po kroku):
//
//   1. ADXL345 to akcelerometr — mierzy przyspieszenie na 3 osiach (X, Y, Z)
//      Robi to sam, non-stop, 100 razy na sekundę.
//
//   2. Wewnątrz ADXL345 jest komparator. Porównuje ZMIANĘ przyspieszenia
//      z progiem (THRESH_ACT). Jeśli zmiana > próg = drganie wykryte.
//      Tryb AC oznacza że reaguje na ZMIANĘ, nie na stałą grawitację.
//
//   3. Gdy ADXL345 wykryje drganie, ustawia pin INT1 na HIGH (3.3V).
//      To jest fizyczny sygnał elektryczny na kablu INT1 → GPIO4.
//
//   4. ESP32 widzi zmianę napięcia na GPIO4 (LOW → HIGH) i natychmiast
//      wywołuje funkcję onVibration() — to jest PRZERWANIE SPRZĘTOWE.
//      Przerywa cokolwiek ESP32 robił, reaguje w mikrosekundach.
//
//   5. W głównej pętli (loop) ESP32 sprawdza flagę, zapala LED
//      i loguje zdarzenie na Serial.
//
//   6. Odczyt INT_SOURCE czyści flagę w ADXL345 — INT1 wraca na LOW,
//      gotowy na następne drganie.
//
// DLACZEGO INT A NIE POLLING:
//   Polling = ESP32 co 10ms pyta "było drganie?" — marnuje CPU.
//   INT     = ADXL345 sam mówi "hej, coś się stało" — ESP32 może spać.
//
// POŁĄCZENIE:
//   ADXL345       ESP32
//   GND    -----> GND
//   VCC    -----> 3.3V
//   SDA    -----> GPIO 21  (I2C dane)
//   SCL    -----> GPIO 22  (I2C zegar)
//   CS     -----> 3.3V     (wymusza tryb I2C)
//   SDO    -----> GND      (ustawia adres I2C na 0x53)
//   INT1   -----> GPIO 4   (przerwanie — sygnał drgania)
//
// LED: GPIO 2 (wbudowana na ESP32 DEVKIT V1)
//
// CZUŁOŚĆ (THRESH_ACT):
//   Wartość 1-255, każda jednostka = 62.5 mg
//   4 = 250mg (lekkie dotknięcie stołu)
//   15 = ~1g (mocne uderzenie)
//
// WYMAGANIA:
//   - ESP32 DEVKIT V1
//   - ADXL345 (moduł breakout)
//   - PlatformIO + Arduino framework
//   - I2C na 100kHz (tanie moduły nie działają na 400kHz)
// ============================================================================

#include <Arduino.h>
#include <Wire.h>

// --- Konfiguracja ---
#define THRESH_ACT       4       // czułość drgania (1-255, niżej = czulej)
#define LED_TIME_MS      1500    // czas świecenia LED po drganiu
#define COOLDOWN_MS      500     // min. przerwa między zdarzeniami

// --- Piny ---
#define SDA_PIN   21
#define SCL_PIN   22
#define INT1_PIN  4              // przerwanie z ADXL345
#define LED_PIN   2              // wbudowana LED

// --- Rejestry ADXL345 ---
#define ADDR              0x53   // adres I2C
#define REG_DEVID         0x00   // ID (powinno = 0xE5)
#define REG_THRESH_ACT    0x24   // próg aktywności
#define REG_ACT_INACT_CTL 0x27   // tryb detekcji (AC/DC, osie)
#define REG_BW_RATE       0x2C   // częstotliwość próbkowania
#define REG_POWER_CTL     0x2D   // włączenie pomiarów
#define REG_INT_ENABLE    0x2E   // które przerwania włączyć
#define REG_INT_MAP       0x2F   // mapowanie przerwań na piny
#define REG_INT_SOURCE    0x30   // źródło przerwania (odczyt czyści)
#define REG_DATA_FORMAT   0x31   // format danych

// --- Zmienne ---
volatile bool vibrationFlag = false;  // ustawiana w przerwaniu
unsigned long ledOnTime = 0;
unsigned long lastEvent = 0;
bool ledOn = false;
uint32_t count = 0;

// --- I2C: zapis/odczyt rejestru ---
void writeReg(uint8_t reg, uint8_t val) {
    Wire.beginTransmission(ADDR);
    Wire.write(reg);
    Wire.write(val);
    Wire.endTransmission();
}

uint8_t readReg(uint8_t reg) {
    Wire.beginTransmission(ADDR);
    Wire.write(reg);
    Wire.endTransmission(false);
    Wire.requestFrom((uint8_t)ADDR, (uint8_t)1);
    return Wire.read();
}

// --- Przerwanie: ADXL345 wykrył drganie, INT1 → HIGH ---
void IRAM_ATTR onVibration() {
    vibrationFlag = true;
}

// --- Setup ---
void setup() {
    Serial.begin(115200);
    delay(500);

    pinMode(LED_PIN, OUTPUT);
    digitalWrite(LED_PIN, LOW);

    // I2C — 100kHz (tanie moduły nie działają na 400kHz)
    Wire.begin(SDA_PIN, SCL_PIN);
    Wire.setClock(100000);

    // Sprawdź ADXL345
    if (readReg(REG_DEVID) != 0xE5) {
        Serial.println("ADXL345 nie wykryty!");
        while (true) { digitalWrite(LED_PIN, !digitalRead(LED_PIN)); delay(200); }
    }

    // Konfiguracja ADXL345
    writeReg(REG_POWER_CTL, 0x00);         // standby
    writeReg(REG_DATA_FORMAT, 0x09);        // ±4g
    writeReg(REG_BW_RATE, 0x0A);            // 100 Hz
    writeReg(REG_THRESH_ACT, THRESH_ACT);   // próg drgania
    writeReg(REG_ACT_INACT_CTL, 0xF0);      // AC mode, osie X+Y+Z
    writeReg(REG_INT_ENABLE, 0x10);          // włącz przerwanie Activity
    writeReg(REG_INT_MAP, 0x00);             // Activity → pin INT1
    readReg(REG_INT_SOURCE);                 // wyczyść oczekujące flagi
    writeReg(REG_POWER_CTL, 0x08);           // start pomiarów

    // Przerwanie na ESP32: reaguj na zbocze narastające (LOW→HIGH)
    pinMode(INT1_PIN, INPUT);
    attachInterrupt(digitalPinToInterrupt(INT1_PIN), onVibration, RISING);

    Serial.println("Gotowe. Czekam na drgania...");
}

// --- Loop ---
void loop() {
    // Czy przerwanie ustawiło flagę?
    if (vibrationFlag) {
        vibrationFlag = false;

        // Odczytaj INT_SOURCE — to czyści flagę w ADXL345 (INT1 → LOW)
        uint8_t src = readReg(REG_INT_SOURCE);

        // Bit 4 = Activity. Sprawdź + cooldown anty-spam
        if ((src & 0x10) && (millis() - lastEvent >= COOLDOWN_MS)) {
            count++;
            lastEvent = millis();

            Serial.print("Drganie #");
            Serial.println(count);

            // Zapal LED
            digitalWrite(LED_PIN, HIGH);
            ledOn = true;
            ledOnTime = millis();
        }
    }

    // Zgaś LED po czasie
    if (ledOn && (millis() - ledOnTime >= LED_TIME_MS)) {
        digitalWrite(LED_PIN, LOW);
        ledOn = false;
    }
}
