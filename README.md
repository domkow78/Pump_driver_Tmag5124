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

- **Arduino Nano** (ATmega328P, ADC 10-bit, referencja ADC = domyślna AVCC,
  czyli ta sama szyna co zasilanie czujnika — nominalnie 5 V, w praktyce
  przy zasilaniu z USB często niżej, np. ~4,7 V; firmware mierzy to w locie,
  patrz niżej).
- **TMAG5124D1** zasilany z tej samej szyny co Arduino, rezystor pomiarowy
  po stronie wysokiej **R = 120 Ω** — dobór i wyprowadzenie progów opisane w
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

Napięcie na wejściu ADC (`A3`) wynika ze wzoru `V = VCC - I*R`, gdzie `I` to
prąd pobierany przez TMAG5124D1, a `VCC` to **rzeczywiste** napięcie zasilania
(nie zakładane na sztywno 5 V). Ponieważ przy zasilaniu z USB `VCC` bywa
zauważalnie niższe od nominalnych 5 V (zmierzono np. 4,71 V), firmware mierzy
`VCC` w locie co 2 s przez wewnętrzne źródło referencyjne 1,1 V
(`readVccMv()`) i dopiero na tej podstawie przelicza kod ADC na prąd w mA.
Dzięki temu progi klasyfikacji (w mA, wprost z dokumentacji TMAG5124D1)
pozostają poprawne niezależnie od wahań napięcia USB:

```
I < 1,1 mA     -> SENSOR_FAULT   (obwód otwarty)
1,1 .. 8,5 mA   -> MAGNET_PRESENT (magnes obecny,    B > BOP, typowo 2..5 mA)
8,5 .. 21,9 mA  -> MAGNET_ABSENT  (magnes nieobecny, B < BRP, typowo 12..17 mA)
I > 21,9 mA     -> SENSOR_FAULT   (zwarcie / nadmierny prąd)
```

Odczyt ADC jest uśredniany (8 próbek) i debouncowany (150 ms stabilnego
stanu), zanim zostanie zaakceptowany jako nowy stan czujnika.

**Uwaga:** powyższe progi prądowe pochodzą z dokumentu
`TMAG5124D1_X1_5V_rezystor_pomiarowy.md` i wymagają potwierdzenia pomiarem
na prototypie przed wdrożeniem produkcyjnym.

Do kalibracji na sprzęcie firmware wypisuje na Serial (9600 baud) zmierzone
VCC, surowy odczyt ADC z `A3`, przeliczony prąd i klasyfikację, co 500 ms,
np.:

```
VCC=4710mV ADC(A3)=629 I=15.12mA -> MAGNET_ABSENT (magnes nieobecny)
```

## Wyświetlacz OLED

Ekran (odświeżany co 250 ms) pokazuje:

- `Czujnik:` — krótka etykieta `ON` (magnes obecny) / `OFF` (magnes nieobecny) /
  `FAULT`; pełne nazwy stanów (`MAGNET_PRESENT` / `MAGNET_ABSENT` /
  `SENSOR_FAULT`) trafiają na Serial,
- `Pompka:` — `ON (Xs)` z odliczaniem pozostałego czasu cyklu, albo `OFF`,
- `Czas:` — aktualne ustawienie potencjometru przeliczone na sekundy (10–120 s),
- `Debug:...V / ...mA` — napięcie na pinie zasilania czujnika (`A3`, węzeł
  między rezystorem R a TMAG5124D1) oraz przeliczony na jego podstawie
  prąd czujnika — diagnostyka na szybko, bez konieczności podłączania
  multimetru.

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

**Jeśli wgrywanie kończy się błędem** `avrdude: stk500_recv(): programmer
is not responding` — typowe dla klonów Nano (m.in. część płytek DFRobot) z
chipem CH340 zamiast oryginalnego FTDI: w Arduino IDE przejdź do
**Tools → Processor** i wybierz **"ATmega328P (Old Bootloader)"** zamiast
domyślnego "ATmega328P". Wiele takich klonów ma fabrycznie starszy
bootloader (57600 baud) zamiast nowszego Optiboot (115200 baud).
