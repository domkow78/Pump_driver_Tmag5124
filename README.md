# Pump_driver_Tmag5124

Sterownik pompki wody dla Arduino Nano, załączający pompkę na podstawie wskazań
czujnika Halla **TMAG5124D1** (pomiar obecności magnesu metodą prądową,
high-side current sense).

## Zasada działania

1. **IDLE** — pompka wyłączona, system czeka na wykrycie magnesu.
2. Gdy czujnik wykryje magnes (stan `MAGNET_PRESENT`, po debouncingu) —
   pompka włącza się na czas ustawiony potencjometrem (10–120 s).
3. Po upływie tego czasu pompka wyłącza się i czujnik jest sprawdzany
   ponownie:
   - jeśli magnes nadal obecny → nowy cykl (czas ponownie odczytany
     z potencjometru),
   - jeśli nie → powrót do `IDLE`.
4. Stan `SENSOR_FAULT` (obwód otwarty lub zwarcie/nadmierny prąd w obwodzie
   pomiarowym czujnika) natychmiast i bezwarunkowo wyłącza pompkę,
   niezależnie od aktualnego stanu cyklu.

Firmware znajduje się w [`firmware/PumpDriverTmag5124/PumpDriverTmag5124.ino`](firmware/PumpDriverTmag5124/PumpDriverTmag5124.ino).

## Sprzęt

- **Arduino Nano** (ATmega328P, ADC 10-bit, zasilanie 5 V, referencja ADC =
  domyślna AVCC = 5 V).
- **TMAG5124D1** zasilany 5 V, rezystor pomiarowy po stronie wysokiej
  **R = 120 Ω** — dobór i wyprowadzenie progów opisane w
  [`TMAG5124D1_X1_5V_rezystor_pomiarowy.md`](TMAG5124D1_X1_5V_rezystor_pomiarowy.md).
- **Potencjometr** 0–5 V ustawiający czas pracy pompki (10–120 s).
- **Przekaźnik** sterujący pompką, wejście sterujące aktywne HIGH.
- **Wyświetlacz OLED SSD1306** 128×64, magistrala I2C, adres `0x3C`.
- Opcjonalna dioda LED sygnalizująca stan `SENSOR_FAULT`.

### Przypisanie pinów (Arduino Nano)

| Pin | Funkcja |
|---|---|
| `A0` | Potencjometr 0–5 V (czas załączenia pompki) |
| `A3` | Napięcie z węzła pomiarowego TMAG5124 (R = 120 Ω) |
| `A4` (SDA) / `A5` (SCL) | OLED SSD1306 (I2C) |
| `D8` | Sterowanie przekaźnikiem pompki (aktywne HIGH) |
| `D7` | Dioda sygnalizująca `SENSOR_FAULT` (aktywna HIGH, opcjonalna) |
| `D13` (`LED_BUILTIN`) | Wskaźnik pracy pompki |

## Klasyfikacja odczytu czujnika

Napięcie na wejściu ADC (`A3`) wynika ze wzoru `V = VDD - I*R`, gdzie `I` to
prąd pobierany przez TMAG5124D1. Dla ADC 10-bit, `VDD = 5 V`, `R = 120 Ω`:

```
code > 996        -> SENSOR_FAULT   (obwód otwarty, I < ~1,1 mA)
815 .. 996        -> MAGNET_PRESENT (magnes obecny,  B > BOP, I = 2..5 mA)
485 .. 814        -> MAGNET_ABSENT  (magnes nieobecny, B < BRP, I = 12..17 mA)
code < 485        -> SENSOR_FAULT   (zwarcie / nadmierny prąd, I > ~21,9 mA)
```

Odczyt jest uśredniany (8 próbek) i debouncowany (150 ms stabilnego stanu),
zanim zostanie zaakceptowany jako nowy stan czujnika.

**Uwaga:** powyższe progi zostały przeliczone analitycznie na podstawie
dokumentu `TMAG5124D1_X1_5V_rezystor_pomiarowy.md` i wymagają potwierdzenia
pomiarem na prototypie przed wdrożeniem produkcyjnym.

Do kalibracji na sprzęcie firmware wypisuje na Serial (9600 baud) surowy
odczyt ADC z `A3` wraz z klasyfikacją, co 500 ms, np.:

```
ADC (A3) = 942 -> MAGNET_PRESENT (magnes obecny)
```

## Wyświetlacz OLED

Ekran (odświeżany co 250 ms) pokazuje:

- `Czujnik:` — krótka etykieta `ON` (magnes obecny) / `OFF` (magnes nieobecny) /
  `FAULT`; pełne nazwy stanów (`MAGNET_PRESENT` / `MAGNET_ABSENT` /
  `SENSOR_FAULT`) trafiają na Serial,
- `Pompka:` — `ON (Xs)` z odliczaniem pozostałego czasu cyklu, albo `OFF`,
- `Czas:` — aktualne ustawienie potencjometru przeliczone na sekundy (10–120 s).

Jeśli inicjalizacja wyświetlacza się nie powiedzie (zły adres I2C, brak
połączenia), firmware kontynuuje pracę bez OLED i zgłasza błąd przez Serial.

## Wymagane biblioteki (Arduino IDE / Library Manager)

- `Adafruit SSD1306`
- `Adafruit GFX Library`
- `Adafruit BusIO` (instalowana automatycznie jako zależność)

## Wgrywanie

Otwórz `firmware/PumpDriverTmag5124/PumpDriverTmag5124.ino` w Arduino IDE,
wybierz płytkę **Arduino Nano** i odpowiedni port, doinstaluj powyższe
biblioteki, skompiluj i wgraj. Diagnostyka stanów i czasów cyklu jest
wypisywana na Serial (9600 baud) — przydatna do kalibracji progów na
docelowym sprzęcie.
