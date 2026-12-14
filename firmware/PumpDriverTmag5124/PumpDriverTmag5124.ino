/*
 * Sterownik pompki wody wyzwalanej czujnikiem Halla TMAG5124D1.
 * Platforma: Arduino Nano (ATmega328P, ADC 10-bit, AVCC = VDD czujnika;
 * przy zasilaniu z USB realne VCC bywa nizsze niz nominalne 5 V, np. ~4,7 V).
 *
 * Uklad pomiaru pradu czujnika: rezystor pomiarowy R = 120 ohm po stronie
 * wysokiej (high-side), zgodnie z rekomendacja w
 * TMAG5124D1_X1_5V_rezystor_pomiarowy.md (sekcja 5). Napiecie na wezle
 * (VCC - I*R) podawane jest wprost na wejscie ADC A3, referencja ADC =
 * domyslna AVCC = VCC czujnika (ta sama szyna zasilania). Potencjometr
 * 0-5V podlaczony do A0.
 *
 * Poniewaz realne VCC przy zasilaniu z USB odbiega od nominalnych 5 V
 * (zmierzono np. 4,71 V), klasyfikacja NIE opiera sie na sztywnych kodach
 * ADC, tylko na przeliczonym pradzie w mA: VCC jest mierzone w locie przez
 * wewnetrzne zrodlo referencyjne 1.1V (funkcja readVccMv()), a kod ADC
 * jest konwertowany na napiecie i prad wzgledem tego zmierzonego VCC.
 * Dzieki temu progi (w mA, wprost z dokumentacji TMAG5124D1) pozostaja
 * poprawne niezaleznie od wahan zasilania USB.
 *
 * Logika pracy:
 *   - IDLE: pompka wylaczona, system czeka na wykrycie magnesu.
 *   - Po wykryciu magnesu (stan MAGNET_PRESENT, po debouncingu): wlacz pompke na
 *     czas odczytany z potencjometru (10-120 s).
 *   - Po uplywie tego czasu wylacz pompke i sprawdz czujnik ponownie:
 *     jesli magnes nadal obecny -> nowy cykl (ponownie odczytany czas
 *     z potencjometru); jesli nie -> powrot do IDLE.
 *   - Stan FAULT (obwod otwarty lub nadmierny prad/zwarcie) natychmiast
 *     wylacza pompke niezaleznie od aktualnego stanu, dopoki fault sie
 *     nie wyczysci.
 *
 * UWAGA: progi pradowe (mA) ponizej pochodza z dokumentu
 * TMAG5124D1_X1_5V_rezystor_pomiarowy.md i WYMAGAJA potwierdzenia na
 * prototypie (patrz zastrzezenie w sekcji 5-6 tego dokumentu) zanim uklad
 * trafi do pracy produkcyjnej.
 *
 * Wyswietlacz: OLED SSD1306 128x64, magistrala I2C (Nano: SDA=A4, SCL=A5,
 * adres 0x3C - typowy dla modulow 0.96"). Wymagane biblioteki (Library
 * Manager w Arduino IDE): "Adafruit SSD1306" + "Adafruit GFX Library".
 */

#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// ---------------------------------------------------------------------
// Przypisanie pinow
// ---------------------------------------------------------------------
const uint8_t PIN_POT_ADC      = A0; // potencjometr 0-5V - czas zalaczenia pompki
const uint8_t PIN_SENSOR_ADC   = A3; // napiecie z wezla pomiarowego TMAG5124
const uint8_t PIN_PUMP_RELAY   = 8;  // sterowanie przekaznikiem pompki (aktywny HIGH)
const uint8_t PIN_FAULT_LED    = 7;  // opcjonalna dioda sygnalizujaca FAULT (aktywna HIGH)
const uint8_t PIN_PUMP_LED     = LED_BUILTIN; // wbudowana dioda = wskaznik pracy pompki

// ---------------------------------------------------------------------
// Wyswietlacz OLED SSD1306 (I2C: SDA=A4, SCL=A5 na Nano)
// ---------------------------------------------------------------------
const uint8_t SCREEN_WIDTH     = 128;
const uint8_t SCREEN_HEIGHT    = 64;
const int8_t  OLED_RESET       = -1;   // brak wlasnego pinu reset (dzielony z Nano)
const uint8_t SCREEN_I2C_ADDR  = 0x3C; // typowy adres modulow 0.96" SSD1306
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// ---------------------------------------------------------------------
// Progi pradowe [mA] (wprost z dokumentacji TMAG5124D1 / dok. zrodlowego)
//   I < 1,1 mA              -> FAULT (obwod otwarty, praktycznie brak przeplywu)
//   1,1 .. 8,5 mA           -> MAGNET_PRESENT (B > BOP, typowo 2..5 mA)
//   8,5 .. 21,9 mA          -> MAGNET_ABSENT  (B < BRP, typowo 12..17 mA)
//   I > 21,9 mA             -> FAULT (zwarcie / nadmierny prad)
// Prad liczony na biezaco z: I = (VCC_mierzone - V_sense) / R, gdzie VCC
// jest mierzone w locie (patrz readVccMv()), a nie zakladane na sztywno.
// ---------------------------------------------------------------------
const float R_SENSE_OHMS      = 120.0f; // rezystor pomiarowy high-side
const float FAULT_OPEN_I_MA   = 1.1f;   // ponizej -> FAULT (obwod otwarty)
const float DECISION_I_MA     = 8.5f;   // granica present/absent
const float FAULT_SHORT_I_MA  = 21.9f;  // powyzej -> FAULT (zwarcie/nadmierny prad)

const uint8_t ADC_OVERSAMPLE_COUNT = 8;   // liczba probek usredniania ADC
const unsigned long VCC_MEASURE_MS = 2000UL; // jak czesto odswiezac pomiar VCC

// ---------------------------------------------------------------------
// Parametry czasowe
// ---------------------------------------------------------------------
const unsigned long PUMP_TIME_MIN_MS = 10000UL; // 10 s - min. czas z potencjometru
const unsigned long PUMP_TIME_MAX_MS = 120000UL; // 120 s - maks. czas z potencjometru
const unsigned long DEBOUNCE_MS      = 150UL;   // czas stabilizacji odczytu czujnika
const unsigned long MIN_OFF_TIME_MS  = 1000UL;  // min. przerwa miedzy cyklami pompki
const unsigned long SAMPLE_INTERVAL_MS = 20UL;  // okres probkowania petli glownej
const unsigned long FAULT_BLINK_MS   = 250UL;   // okres mrugania diody FAULT
const unsigned long OLED_UPDATE_MS   = 250UL;   // okres odswiezania wyswietlacza
const unsigned long ADC_DEBUG_PRINT_MS = 500UL; // okres wypisywania surowego ADC na Serial

// ---------------------------------------------------------------------
// Typy stanow
// ---------------------------------------------------------------------
enum SensorReading {
  MAGNET_PRESENT, // magnes wykryty (B > BOP)
  MAGNET_ABSENT,  // magnes nie wykryty (B < BRP)
  SENSOR_FAULT    // obwod otwarty lub zwarcie/nadmierny prad
};

enum PumpState {
  PUMP_IDLE,
  PUMP_RUNNING
};

// ---------------------------------------------------------------------
// Stan programu
// ---------------------------------------------------------------------
SensorReading stableState   = MAGNET_ABSENT;
SensorReading candidateState = MAGNET_ABSENT;
unsigned long candidateSince = 0;
bool debounceArmed = false;

PumpState pumpState = PUMP_IDLE;
unsigned long pumpStartTime = 0;
unsigned long pumpOnDuration = PUMP_TIME_MIN_MS;
unsigned long pumpOffSince = 0;

unsigned long lastSampleTime = 0;
unsigned long lastFaultBlink = 0;
unsigned long lastOledUpdate = 0;
unsigned long lastAdcDebugPrint = 0;
unsigned long lastVccMeasure = 0;
long vccMv = 5000; // domyslna wartosc do czasu pierwszego pomiaru w setup()
int lastRawAdc = 0; // ostatni surowy odczyt ADC z czujnika (do OLED)
bool faultLedOn = false;
bool oledAvailable = false;

void setup() {
  pinMode(PIN_PUMP_RELAY, OUTPUT);
  pinMode(PIN_FAULT_LED, OUTPUT);
  pinMode(PIN_PUMP_LED, OUTPUT);
  digitalWrite(PIN_PUMP_RELAY, LOW);
  digitalWrite(PIN_FAULT_LED, LOW);
  digitalWrite(PIN_PUMP_LED, LOW);

  Serial.begin(9600);
  Serial.println(F("Pump_driver_Tmag5124 - start"));
  Serial.println(F("Progi pradowe: FAULT<1.1mA | MAGNET_PRESENT 1.1-8.5mA | MAGNET_ABSENT 8.5-21.9mA | FAULT>21.9mA"));

  vccMv = readVccMv();
  lastVccMeasure = millis();
  Serial.print(F("Zmierzone VCC [mV]: "));
  Serial.println(vccMv);

  oledAvailable = display.begin(SSD1306_SWITCHCAPVCC, SCREEN_I2C_ADDR);
  if (!oledAvailable) {
    Serial.println(F("Blad inicjalizacji OLED SSD1306 (sprawdz adres I2C / polaczenia)"));
  } else {
    display.clearDisplay();
    display.display();
  }

  pumpOffSince = millis(); // zeby MIN_OFF_TIME_MS nie blokowalo pierwszego startu bez powodu
}

void loop() {
  unsigned long now = millis();
  if (now - lastSampleTime < SAMPLE_INTERVAL_MS) {
    return;
  }
  lastSampleTime = now;

  if (now - lastVccMeasure >= VCC_MEASURE_MS) {
    lastVccMeasure = now;
    vccMv = readVccMv();
  }

  int rawAdc = readSensorAveraged();
  lastRawAdc = rawAdc;
  SensorReading immediate = classifyReading(rawAdc, vccMv);
  updateDebounce(immediate, now);
  printAdcDebug(rawAdc, now);

  if (stableState == SENSOR_FAULT) {
    handleFault(now);
    updateDisplay(now);
    return;
  }

  // Fault ustapil - upewnij sie ze dioda FAULT jest zgaszona
  if (faultLedOn) {
    faultLedOn = false;
    digitalWrite(PIN_FAULT_LED, LOW);
  }

  switch (pumpState) {
    case PUMP_IDLE:
      if (stableState == MAGNET_PRESENT && (now - pumpOffSince) >= MIN_OFF_TIME_MS) {
        startPumpCycle(now);
      }
      break;

    case PUMP_RUNNING:
      if (now - pumpStartTime >= pumpOnDuration) {
        stopPumpCycle(now);
        // Sprawdzenie czujnika nastapi w kolejnej iteracji petli (stan juz
        // jest zdebouncowany), co od razu wywola nowy cykl jesli magnes
        // nadal jest obecny - zgodnie z zalozeniem.
      }
      break;
  }

  updateDisplay(now);
}

// ---------------------------------------------------------------------
// Pomiar / klasyfikacja czujnika
// ---------------------------------------------------------------------
int readSensorAveraged() {
  long sum = 0;
  for (uint8_t i = 0; i < ADC_OVERSAMPLE_COUNT; i++) {
    sum += analogRead(PIN_SENSOR_ADC);
  }
  return (int)(sum / ADC_OVERSAMPLE_COUNT);
}

// Oblicza prad plynacy przez R_SENSE_OHMS na podstawie zmierzonego VCC
// i surowego kodu ADC (ratiometrycznie, wzgledem tej samej szyny zasilania).
float adcToCurrentMa(int adcCode, long vccMvValue) {
  long vSenseMv = (long)adcCode * vccMvValue / 1023L;
  return (float)(vccMvValue - vSenseMv) / R_SENSE_OHMS; // mV/ohm = mA
}

SensorReading classifyReading(int adcCode, long vccMvValue) {
  float iMa = adcToCurrentMa(adcCode, vccMvValue);

  if (iMa < FAULT_OPEN_I_MA) {
    return SENSOR_FAULT; // obwod otwarty - zbyt maly prad
  }
  if (iMa <= DECISION_I_MA) {
    return MAGNET_PRESENT;
  }
  if (iMa <= FAULT_SHORT_I_MA) {
    return MAGNET_ABSENT;
  }
  return SENSOR_FAULT; // zwarcie / nadmierny prad
}

// Pomiar realnego VCC [mV] przez wewnetrzne zrodlo referencyjne 1.1V
// (standardowy trik na ATmega328P - nie wymaga dzielnika ani zewn. referencji).
long readVccMv() {
  ADMUX = _BV(REFS0) | _BV(MUX3) | _BV(MUX2) | _BV(MUX1); // AVcc ref, wejscie = 1.1V bandgap
  delay(2); // czas ustabilizowania sie referencji
  ADCSRA |= _BV(ADSC);
  while (bit_is_set(ADCSRA, ADSC)) {}
  uint8_t low = ADCL;
  uint8_t high = ADCH;
  long result = (high << 8) | low;
  result = 1125300L / result; // 1.1V * 1023 * 1000, skalibrowane na mV
  return result;
}

void printAdcDebug(int rawAdc, unsigned long now) {
  if (now - lastAdcDebugPrint < ADC_DEBUG_PRINT_MS) {
    return;
  }
  lastAdcDebugPrint = now;

  float iMa = adcToCurrentMa(rawAdc, vccMv);

  Serial.print(F("VCC="));
  Serial.print(vccMv);
  Serial.print(F("mV ADC(A3)="));
  Serial.print(rawAdc);
  Serial.print(F(" I="));
  Serial.print(iMa, 2);
  Serial.print(F("mA -> "));
  Serial.println(sensorStateName(classifyReading(rawAdc, vccMv)));
}

void updateDebounce(SensorReading immediate, unsigned long now) {
  if (immediate != candidateState) {
    candidateState = immediate;
    candidateSince = now;
    debounceArmed = true;
  }

  if (debounceArmed && (now - candidateSince) >= DEBOUNCE_MS && candidateState != stableState) {
    stableState = candidateState;
    debounceArmed = false;

    Serial.print(F("Stan czujnika: "));
    Serial.println(sensorStateName(stableState));
  }
}

const __FlashStringHelper* sensorStateName(SensorReading state) {
  switch (state) {
    case MAGNET_PRESENT: return F("MAGNET_PRESENT (magnes obecny)");
    case MAGNET_ABSENT:  return F("MAGNET_ABSENT (magnes nieobecny)");
    default:             return F("SENSOR_FAULT");
  }
}

// Krotka etykieta na OLED (pelny opis z sensorStateName() nie miesci sie w linii)
const __FlashStringHelper* sensorStateShortLabel(SensorReading state) {
  switch (state) {
    case MAGNET_PRESENT: return F("ON");
    case MAGNET_ABSENT:  return F("OFF");
    default:             return F("FAULT");
  }
}

// ---------------------------------------------------------------------
// Sterowanie pompka
// ---------------------------------------------------------------------
void startPumpCycle(unsigned long now) {
  int potValue = analogRead(PIN_POT_ADC);
  pumpOnDuration = map(potValue, 0, 1023, PUMP_TIME_MIN_MS, PUMP_TIME_MAX_MS);

  pumpStartTime = now;
  pumpState = PUMP_RUNNING;
  digitalWrite(PIN_PUMP_RELAY, HIGH);
  digitalWrite(PIN_PUMP_LED, HIGH);

  Serial.print(F("Pompka ON, czas cyklu [ms]: "));
  Serial.println(pumpOnDuration);
}

void stopPumpCycle(unsigned long now) {
  digitalWrite(PIN_PUMP_RELAY, LOW);
  digitalWrite(PIN_PUMP_LED, LOW);
  pumpState = PUMP_IDLE;
  pumpOffSince = now;

  Serial.println(F("Pompka OFF"));
}

// ---------------------------------------------------------------------
// Wyswietlacz OLED - wskazanie czujnika, stan pompki, wartosc pota w [s],
// napiecie ADC z czujnika [V] (diagnostyka)
// ---------------------------------------------------------------------
void updateDisplay(unsigned long now) {
  if (!oledAvailable) {
    return;
  }
  if (now - lastOledUpdate < OLED_UPDATE_MS) {
    return;
  }
  lastOledUpdate = now;

  int potValue = analogRead(PIN_POT_ADC);
  unsigned long potSeconds = map(potValue, 0, 1023, PUMP_TIME_MIN_MS / 1000UL, PUMP_TIME_MAX_MS / 1000UL);

  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);

  display.setCursor(0, 0);
  display.print(F("Czujnik: "));
  display.println(sensorStateShortLabel(stableState));

  display.setCursor(0, 16);
  display.print(F("Pompka:  "));
  if (pumpState == PUMP_RUNNING) {
    unsigned long elapsed = now - pumpStartTime;
    unsigned long remainingMs = (elapsed < pumpOnDuration) ? (pumpOnDuration - elapsed) : 0;
    unsigned long remainingS = (remainingMs + 999UL) / 1000UL; // zaokraglenie w gore
    display.print(F("ON ("));
    display.print(remainingS);
    display.println(F("s)"));
  } else {
    display.println(F("OFF"));
  }

  display.setCursor(0, 32);
  display.print(F("Czas:    "));
  display.print(potSeconds);
  display.println(F(" s"));

  float vSenseVolts = ((long)lastRawAdc * vccMv / 1023L) / 1000.0f;
  float iMa = adcToCurrentMa(lastRawAdc, vccMv);
  display.setCursor(0, 48);
  display.print(F("Debug:"));
  display.print(vSenseVolts, 2);
  display.print(F("V / "));
  display.print(iMa, 1);
  display.println(F("mA"));

  display.display();
}

// ---------------------------------------------------------------------
// Obsluga stanu FAULT - bezpieczne wylaczenie pompki + sygnalizacja
// ---------------------------------------------------------------------
void handleFault(unsigned long now) {
  if (pumpState == PUMP_RUNNING) {
    stopPumpCycle(now);
    Serial.println(F("FAULT wykryty podczas pracy pompki - awaryjne wylaczenie"));
  }

  if (now - lastFaultBlink >= FAULT_BLINK_MS) {
    lastFaultBlink = now;
    faultLedOn = !faultLedOn;
    digitalWrite(PIN_FAULT_LED, faultLedOn ? HIGH : LOW);
  }
}
