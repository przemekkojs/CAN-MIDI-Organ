# CAN-MIDI-Organ-Test: optymalizacja (GPIOAB, licznik crescendo, nowy LCD)

## Cel

- LOGIC jest „głupi”: czyta i zapisuje MCP23017 słowem 16-bit (GPIOAB),
  wysyła zmiany wejść, wykonuje zmiany wyjść. Cały stan trzyma master.
- Crescendo: LOGIC nie zna wartości, wysyła licznik kroków; master przelicza
  go na wartość MIDI z regulowaną prędkością.
- Prezentacja: płynny, czytelny ekran w nowym układzie, bez logiki.

Zachowane z poprzedniej iteracji: ACK z ponawianiem (RETRY_MS 25, RETRY_MAX 20)
dla danych dyskretnych, dane ciągłe bez ACK, heartbeat 1 s, LOST/BACK, filtry
sprzętowe, polling bez przerwań, master jedynym źródłem prawdy.

## Nie-cele (następne iteracje, ale projekt ma je przewidywać)

- Drugi MCP23017 (przyciski na jednym, LED-y na kolejnym adresie).
- Rejestr przesuwny zamiast surowych pinów D4-D7 mastera.
- Właściwa interpretacja przycisków (kombinacje, bank, MIDI IN).
- Wyświetlanie błędów i kodów błędów.

## Podejścia (crescendo)

- Przyrost (delta) w ramce - zgubiona ramka trwale gubi kroki. Odrzucone.
- **Zawijany licznik u16** - master liczy różnicę od poprzedniej ramki,
  zgubiona ramka niczego nie traci; LOGIC nadal nie zna wartości. **Wybrane.**

## Model stanu w masterze

- `in_bits[16]`, `out_bits[16]` - 128 bitów wejść (przycisk wciśnięty) i 128
  bitów wyjść (LED). Indeks globalny = `słowo * 16 + bit`; słowo 0 = MCP 0x20.
- Teraz: słowo 0, wejścia maska `0x00FF` (GPA = przyciski), wyjścia maska
  `0xFF00` (GPB = LED) - zgodnie z okablowaniem. Stałe w CONFIG.
- Mapowanie tymczasowe (do testów): zbocze wciśnięcia wejścia bit `b`
  przełącza wyjście bit `b + 8` tego samego słowa.
- `cresc_midi` 0-127 (jedyna wartość crescendo; w przyszłości także z MIDI IN),
  `swell1`, `swell2` 0-1023 (surowe), `bank` 0-99, `combo_cur`, `combo_next`
  0-9999 (na razie 0).

## Ramki

| ID | Kierunek | Dane |
|----|----------|------|
| 0x100 IN_STATE | L→M | [słowo, lo, hi, seq] stan wejść (tylko bity maski), ponawiany do IN_ACK |
| 0x101 IN_ACK | M→L | [słowo, seq] |
| 0x102 OUT_SET | M→L | [słowo, lo, hi, seq] stan wyjść, ponawiany do OUT_ACK |
| 0x103 OUT_ACK | L→M | [słowo, seq, lo, hi] |
| 0x110 ANALOG | L→M | [kind, lo, hi]: 1 = swell1 (A0), 2 = swell2 (A1), 3 = licznik crescendo u16 |
| 0x200 DISP_A | M→P | [s1 0-120, s2 0-120, cr 0-120, flagi, prędkość 1-10, bank] |
| 0x201 DISP_B | M→P | [C lo, C hi, I lo, I hi] |
| 0x700+adres | każdy | heartbeat |

Flagi DISP_A: bit0 S1 aktywna, bit1 S1 odwrócona, bit2 S2 akt., bit3 S2 odwr.,
bit4 CR akt., bit5 CR odwr. DISP_A i DISP_B co 100 ms.

## LOGIC

- MCP23017: IOCON.BANK=0, odczyt GPIO od 0x12 dwoma bajtami (GPA, GPB),
  zapis OLAT od 0x14 dwoma bajtami; zapis tylko bitów maski wyjść.
  IODIR wg masek (wejścia = 1). LED active-low: LOGIC odwraca bity przy zapisie
  (master operuje logicznie: 1 = świeci).
- Wejścia z debounce (20 ms), zmiana słowa -> IN_STATE z nowym seq (start
  losowy), ponawiany do IN_ACK z pasującym seq. Stan bezwzględny = duplikat
  nieszkodliwy.
- OUT_SET -> zapis OLAT, odpowiedź OUT_ACK (także na duplikat).
- Enkoder D4/D5 polling, licznik u16 ±1 na ząbek, ANALOG kind 3 przy zmianie,
  max co 20 ms. Swell1 A0, swell2 A1 bezwzględnie (próg 3), max co 20 ms.
- I2C 400 kHz (limit TWI ATmega328P; 1,7 MHz MCP nie osiągnie z Nano).

## MASTER

- Nie czyta zworek (adres 0 na stałe) - D6/D7 wolne.
- Piny INPUT_PULLUP, aktywne przy zwarciu do GND: D4 crescendo aktywne,
  D5 crescendo odwrócone, D6 swell1 odwrócony, D7 swell2 odwrócony.
  Swell1/2 zawsze aktywne (flaga pełna).
- Potencjometr A0 -> prędkość 1-10.
- Crescendo: `d = (int16_t)(licznik - poprzedni)`; pierwsza ramka po BACK LOGIC
  tylko ustawia bazę. Gdy nieaktywne - kroki odrzucane. Odwrócone - `d = -d`.
  `acc += d`; dzielnik = `CRESC_STEPS_PER_SPEED * (11 - prędkość)`;
  póki `|acc| >= dzielnik` - `cresc_midi ±= 1`, `acc ∓= dzielnik`.
  Na krańcu 0/127 nadmiar kasowany. `CRESC_STEPS_PER_SPEED` w CONFIG
  (domyślnie 1 dla enkodera 20 imp./obrót, liczonego na ząbek).
- Swell odwrócony: wyświetlana wartość = 1023 - surowa.
- Paski: `s = v * 120 / 1023`, `cr = cresc_midi * 120 / 127`.
- OUT_SET ponawiany, `out_bits` zmienia się dopiero po OUT_ACK. Po BACK LOGIC -
  OUT_SET wszystkich słów (resync diod).

## PRESENTATION

- Układ 20x4:
  ```
  CCCC IIII    SS   BB
  S1 ############   AI
  S2 ############   AI
  CR ############   AI
  ```
  C/I 4 cyfry z zerami, S prędkość 2 cyfry, B bank 2 cyfry.
- 6 znaków własnych (CGRAM 0-5): pusty (sama linia), 1-4 kolumny, pełny,
  wg wzorów użytkownika; wzór 5-wierszowy w dolnych wierszach znaku 5x8.
  Pasek 12 bloków x 5 = 120 stopni. A/I: pełny blok = prawda, pusty = fałsz.
- Rysuje wszystko, co przyjdzie (bez oceniania zmian w danych); kopia ekranu
  w RAM i wysyłka do LCD tylko znaków różnych od kopii - wyłącznie optymalizacja
  I2C. I2C 400 kHz (PCF8574 formalnie 100 kHz - stała w CONFIG do cofnięcia).
- Start: `INITIALISING ...` do pierwszej ramki DISP_A. Brak ramek > 2 s:
  `DISCONNECTED ...` (wraca do ekranu po kolejnej ramce).

## Do decyzji wykonawcy

- Dokładne wiersze wzorów w znaku 5x8, kolejność odczytu enkodera, nazwy stałych.
