# TMAG5124D1 stand-alone — dobór rezystora pomiarowego dla zasilania 5 V

## Kontekst

Bazowy wariant (`TMAG5124D1_Standalone_Technical_Spec.txt`) opisuje konfigurację pomiaru prądu po stronie wysokiej (high-side) dla zasilania **3,3 V** z rezystorem **R1106 = 33 Ω**. Poniżej przeliczenie tej samej koncepcji dla zasilania **5 V**.

Zależności bazowe (z dokumentu źródłowego, sekcja 5):

```
V_sense = VDD - I * R
kod ADC = 4095 * V_sense / VDD
```

gdzie `I` to prąd czujnika TMAG5124D1 (ICC(L) = 2–5 mA typ. 3,5 mA; ICC(H) = 12–17 mA typ. 14,5 mA), ADC 12-bit, referencja = VDD.

## 1. Wartość "idealna" rezystora dla 5 V

Aby zachować dokładnie te same kody ADC / progi decyzyjne co w wariancie 3,3 V/33 Ω, rezystor trzeba skalować proporcjonalnie do napięcia zasilania:

```
R(5V) = 33 Ω × (5 / 3,3) = 50 Ω  (dokładnie)
```

Przy R = 50 Ω stosunek spadku napięcia do VDD jest identyczny jak w wariancie 3,3 V, więc kody ADC (3200 / 3400–3604 / 3747 / 3890–4013 / 4050 / 4095) wychodzą **dokładnie takie same**.

Standardowa wartość z szeregu E96 1%: **49,9 Ω**.

## 2. Porównanie wartości standardowych (zgodność kodów)

| R | Odchylenie od idealnych 50 Ω | Kod @17 mA | Kod @2 mA | Prąd zwarcia (5V) | Moc zwarcia (VDD²/R) |
|---|---|---|---|---|---|
| 47 Ω | −6% | 3441 (vs 3400, +41) | 4018 (vs 4013, +5) | 106 mA | 0,53 W |
| **50 Ω (idealny)** | 0% | 3400 | 4013 | 100 mA | 0,50 W |
| 51 Ω | +2% | 3385 (vs 3400, −15) | 4011 (vs 4013, −2) | 98 mA | 0,49 W |
| 56 Ω | +12% | 3315 (vs 3400, −85) | 4004 (vs 4013, −9) | 89 mA | 0,45 W |

**Wniosek:** 51 Ω jest bliżej idealnej wartości niż 47 Ω (błąd 2% vs 6%). Każda z tych wartości wymaga przeliczenia progów dekodera w firmware pod faktyczny R — nie da się użyć stałych z wariantu 3,3 V/33 Ω bez modyfikacji.

## 3. Pełna tabela dla R = 56 Ω, VDD = 5 V

Czułość: 56·4095/5·0,001 ≈ **45,9 kodu/mA**.

| Stan | Prąd | U na węźle | Kod ADC |
|---|---|---|---|
| Magnes obecny (B > BOP) | 2–5 mA | 4,888–4,72 V | 4004–3866 |
| Próg decyzyjny | 8,5 mA | 4,524 V | 3705 |
| Brak magnesu (B < BRP) | 12–17 mA | 4,328–4,048 V | 3546–3315 |
| Obwód otwarty | 0 mA | 5,0 V | 4095 |

Okna dekodera (progi diagnostyczne przeliczone z prądów ~1,1 mA i ~21,9 mA z dokumentu źródłowego):

```
kod > 4045   -> FAULT (obwód otwarty / prąd < ~1,1 mA)
3705 .. 4045    magnes obecny
3091 .. 3704    magnes nieobecny
kod < 3091   -> FAULT (nadmierny prąd / zwarcie, ~21,9 mA)
```

Moc zwarcia przy 56 Ω: I = 5/56 ≈ 89,3 mA, P = 5²/56 ≈ **0,45 W**.

## 4. Ograniczenie termiczne — obudowa 1206

Problem: moc strat przy zwarciu linii VCC czujnika do GND jest stanem **ciągłym**, nie impulsowym — w obwodzie nie ma bezpiecznika ani PTC, więc prąd/moc płyną nieprzerwanie, dopóki zasilanie jest włączone.

- Standardowy 1206 (rating 0,25 W wg typowej krzywej derating IPC, pełna moc do ~70°C otoczenia): przy 0,45 W to **180% ratingu** — zdecydowanie za dużo, realne ryzyko uszkodzenia (pęknięcie ceramiki, zwęglenie warstwy rezystywnej, uszkodzenie lutowia).
- 1206 "high power" (0,5 W, np. niektóre serie Vishay/Panasonic/Susumu): 0,45 W to 90% ratingu — formalnie w specyfikacji, ale za mały margines na pracę ciągłą (dobra praktyka: ≤50–70% ratingu).

### Konflikt projektowy

Zwiększanie R obniża moc strat (`P = VDD²/R`), ale jednocześnie zwiększa spadek napięcia na rezystorze przy normalnej pracy, zmniejszając margines zasilania czujnika (TMAG5124D1 wymaga VCC ≥ 2,5 V przy I = 17 mA, najgorszy przypadek):

```
VDD - I_max·R - margines ≥ VCC_min
5 - 0,017·R - 0,3 ≥ 2,5
R ≤ ~129 Ω   (margines 0,3 V, zgodnie z praktyką z wariantu 3,3 V, tam margines ~0,24 V)
```

Powyżej ~130 Ω brakuje zapasu napięcia na czujniku przy maksymalnym prądzie — górny limit R niezależny od wyboru obudowy rezystora.

### Porównanie opcji

| R | I zwarcia | P zwarcia | % ratingu 0,25 W | % ratingu 0,5 W | VCC @17 mA | Margines VCC |
|---|---|---|---|---|---|---|
| 56 Ω | 89 mA | 0,45 W | 179% | 89% | 4,05 V | 1,55 V |
| 82 Ω | 61 mA | 0,30 W | 122% | 61% | 3,61 V | 1,11 V |
| **120 Ω** | **42 mA** | **0,21 W** | **83%** | **42%** | **2,96 V** | **0,46 V** |
| 130 Ω | 38 mA | 0,19 W | 77% | 38% | 2,79 V | 0,29 V |
| 150 Ω | 33 mA | 0,17 W | 67% | 33% | 2,45 V | **ujemny — niedopuszczalne** |

150 Ω łamie wymóg VCC ≥ 2,5 V przy 17 mA — nie do użycia.

## 5. Rekomendacja

**R = 120 Ω (E24, 1%)**, rezystor 1206 w wersji "high power" z ratingiem **≥ 0,5 W**.

- Moc strat przy zwarciu: ~0,21 W → 42% ratingu 0,5 W (bezpieczny margines dla pracy ciągłej).
- Margines VCC czujnika przy 17 mA: 0,46 V ponad wymagane minimum 2,5 V (lepszy niż w oryginalnym projekcie 3,3 V/33 Ω: 0,24 V).
- Rozdzielczość ADC pozostaje dobra (czułość ~98 kodów/mA, pełen zakres prądu wykorzystuje ok. 1470 kodów z 4095, bez ryzyka ucięcia zakresu).

**Zastrzeżenie:** jeśli dostępny jest wyłącznie standardowy 1206 0,25 W, nie da się jednocześnie spełnić wymogu marginesu termicznego (≤50–70% ratingu) i wymogu VCC ≥ 2,5 V przy 5 V — żadna wartość R tego nie pogodzi w obudowie 1206 0,25 W. W takim wypadku należy przejść na większą obudowę (1210 lub 2010/2512) zamiast dalej podnosić R.

Progi dekodera w firmware trzeba przeliczyć pod wybrane R = 120 Ω (nie kopiować stałych z wariantu 3,3 V ani z tabeli dla 56 Ω powyżej).

## 6. Źródło

Analiza bazuje na `docs/variants/TMAG5124D1_X1/TMAG5124D1_Standalone_Technical_Spec.txt` (sekcje 2–7), przeliczona dla VDD = 5 V. Wartości wymagają potwierdzenia na prototypie, zgodnie z zasadami sekcji 9–10 dokumentu źródłowego.
