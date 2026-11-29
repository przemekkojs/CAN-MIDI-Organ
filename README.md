# CAN MIDI Board

Projekt jest organową konsolą gry (stołem gry) bazującą na wymianie informacji z pomocą:

a) protokołu **MIDI** (informacje dochodzące do instrumentu oraz z niego wychodzące),\
b) protokołu **CAN** (wymiana informacji między mikrokontrolerami).

Konsola składa się z niezależnych modułów (rejestry, klawiatury, pistony, pomoce, żaluzje i crescendo, prezentacja, dodatki), z których każdy ma własny mikrokontroler. Moduły łączy wspólna magistrala CAN, a centralny moduł (**master**) zamienia zdarzenia z magistrali na komunikaty MIDI i odwrotnie.

Pełna lista urządzeń peryferyjnych znajduje się w rozdziale 8. Przegląd mikrokontrolerów i urządzeń peryferyjnych do poszczególnych warstw (minimum, dobry wybór, zapas mocy) jest w pliku [DEVICES.md](DEVICES.md).

## Spis treści

1. [Stadia rozwoju projektu](#1-stadia-rozwoju-projektu)
2. [Architektura](#2-architektura)
3. [Schematy](#3-schematy)
4. [Komunikacja CAN](#4-komunikacja-can)
5. [Niezawodność i obsługa awarii](#5-niezawodność-i-obsługa-awarii)
6. [Biblioteka `can-lib`](#6-biblioteka-can-lib)
7. [Zakres projektu i zastosowania](#7-zakres-projektu-i-zastosowania)
8. [Pełna lista urządzeń peryferyjnych](#8-pełna-lista-urządzeń-peryferyjnych)

---

## 1. Stadia rozwoju projektu

### 1.1. Wersja 0.1
Oparta na jednym MCU (Arduino Leonardo), do którego bezpośrednio wpięto 16 przycisków. Umożliwiała komunikację wyłącznie MIDI IN.

### 1.2. Wersja 1.0
Obecnie działająca, oparta na jednym MCU (Arduino Leonardo), rozszerzona o komunikację MIDI IN/OUT oraz o urządzenia peryferyjne: ekspandery MCP23017, potencjometry hallotronowe do żaluzji oraz enkoder A/B do wałka Crescendo.

### 1.3. Wersja 2.0
Wersja, która jest obecnie rozwijana. Każdy moduł instrumentu ma własny, niezależny mikrokontroler (najprawdopodobniej Arduino Nano). Sieć MCU jest spięta protokołem CAN z wykorzystaniem modułów MCP2515 oraz MCP2562. Zamieniają one CAN na SPI i uniezależniają moduły od zastosowanego modelu MCU.

---

## 2. Architektura

Każdy z mikrokontrolerów realizuje własną, niezależną funkcję. W celu rozbudowy instrumentu wystarczy wpiąć nowy moduł i w jego implementacji korzystać z już dostępnych komunikatów (rozdział 4).

### 2.1. Architektura docelowa

Moduł jest **grupą funkcjonalną**: obejmuje urządzenia wejściowe i ich wyjścia (np. moduł rejestrów obsługuje przyciski rejestrów razem z ich diodami LED).

| Adres | Moduł | MCU | Zadanie |
|---|---|---|---|
| `0x0` | **Master** | ESP32-S3 | Zbiera komunikaty z magistrali CAN i zamienia je na wychodzący MIDI. Odbiera MIDI z hosta. Synchronizuje moduły w sieci |
| `0x1`–`0xE` | Rejestry | Arduino Nano | Przyciski rejestrów + ich diody LED (MCP23017 lub rejestry przesuwne) |
| | Klawiatury | Arduino Nano | Jeden moduł = jedna klawiatura (manuał lub pedał) |
| | Pistony | Arduino Nano | Jeden moduł = zestaw pistonów |
| | Pomoce | Arduino Nano | Przyciski i wskaźniki pomocnicze |
| | Żaluzje + crescendo | Arduino Nano | Dwie żaluzje ekspresyjne (potencjometry) i wałek crescendo (enkoder) |
| | Prezentacja | Arduino Nano + LCD | Wyświetla stan instrumentu (patrz 4.6) |
| | Dodatki | Arduino Nano | Jeden moduł na typ dodatku |
| `0xF` | *Broadcast* | – | Adres rozgłoszeniowy (nie jest modułem) |

Adresów modułów podrzędnych jest **14** (`0x1`–`0xE`). Dla dużego, symfonicznego instrumentu (3 manuały + pedał, pomoce, żaluzje) to ok. 10–12 modułów, więc zapas jest wystarczający.

> **[RYSUNEK: schemat blokowy całej sieci CAN – master, moduły, terminatory]**

### 2.2. Architektura testowa

1. **Mikrokontroler główny** (`MODE 'M'`, adres 0) – Arduino Nano – jedyne źródło prawdy: trzyma stan 128 wejść i 128 wyjść, przelicza crescendo, steruje ekranem. Moduł MIDI jest przygotowany (3.4.5), ale jeszcze nie podłączony do logiki mastera.
2. **Warstwa prezentacji** (`MODE 'P'`, adres 2) – Arduino Nano + ekran LCD 20x4 – wyświetla wyłącznie to, co przyśle master.
3. **Warstwa logiki** (`MODE 'L'`, adres 1) – Arduino Nano + potencjometry, enkoder, MCP23017 – bez własnego stanu: zgłasza zmiany wejść i wykonuje polecenia wyjść.

Szczegóły testu (piny, ramki, ekran) – rozdział 3.4.

---

## 3. Schematy

Każdy mikrokontroler jest domyślnie wyposażony w moduł CAN-SPI, złożony z **MCP2515** (kontroler CAN, SPI) oraz **MCP2562** (transceiver). Dokumentacje: [MCP2515](https://www.alldatasheet.com/datasheet-pdf/download/166907/MICROCHIP/MCP2515-ISLASHP.html), [MCP2562](https://www.alldatasheet.com/datasheet-pdf/download/1244687/MICROCHIP/MCP2562FD-ESLASHP.html).

### 3.1. Parametry magistrali CAN

| Parametr | Wartość |
|---|---|
| Prędkość | 500 kbit/s |
| Kwarc modułu MCP2515 | 8 MHz |
| Maksymalna długość magistrali | 1 m |
| Terminacja | 120 &Omega; na obu końcach |
| Format ramki | Standardowa (11-bitowy identyfikator), do 8 B danych |

Pierwszym elementem brzegowym sieci jest master, ostatnim moduł prezentacji. Te dwa moduły mają zwarty rezystor 120 &Omega; dostępny na płytce modułu CAN. Wszystkie parametry są wspólne dla całej sieci.

### 3.2. Piny wspólne dla wszystkich modułów (Arduino Nano)

Wszystkie moduły oparte na Nano używają tego samego przypisania pinów dla CAN i adresu, dzięki czemu ten sam układ zworek i okablowania działa w każdym z nich.

| Pin | Funkcja | Uwagi |
|---|---|---|
| D2 | INT z MCP2515 | Przerwanie przy odebranej ramce |
| D10 | CS (MCP2515) | |
| D11 / D12 / D13 | MOSI / MISO / SCK | SPI do MCP2515 |
| A4 / A5 | SDA / SCL | I2C: MCP23017, LCD. Wymagane pull-upy 4,7 k&Omega; do 5 V na SDA i SCL; MCP23017 musi mieć podpięte zasilanie VDD (pin 9) i VSS (pin 10) - bez tego `Wire` zwraca błąd 2 (NACK adresu) |
| **D6, D7, D8, D9** | **Adres modułu (bity 0–3)** | Zworki do GND, `INPUT_PULLUP`; odczyt jednorazowy w `setup()` |
| D3, D4, D5, A0–A3 | Wolne | Do wykorzystania przez funkcję modułu |
| D0, D1 | Unikać | Serial / USB |

**Adres modułu** to 4 bity: zworka założona (pin zwarty do GND) oznacza `1`. Adres odczytywany jest raz w `setup()`; zmiana zworek wymaga resetu. Adresy `0x0` (master) i `0xF` (broadcast) są niedozwolone – moduł z takim adresem nie startuje i sygnalizuje błąd.

```cpp
const uint8_t ADDR_PINS[4] = {6, 7, 8, 9};
uint8_t moduleId = 0;
for (uint8_t i = 0; i < 4; i++) {
  pinMode(ADDR_PINS[i], INPUT_PULLUP);
  if (digitalRead(ADDR_PINS[i]) == LOW) moduleId |= (1 << i);
}
```

### 3.3. Architektura docelowa

Ta część zostanie uzupełniona po przetestowaniu architektury testowej.

#### 3.3.1. Master

**MCU**: [ESP32-S3](https://www.esp32-s3.com)\
**Konwerter stanów logicznych 3,3V &lrarr; 5V**: [Konwerter](https://5v3v3.com)\
**Diody stanu sieci**: 14 diod LED (jedna na adres modułu): świeci – moduł odpowiada, mruga – trwa retransmisja, nie świeci – moduł niedostępny.

| Urządzenie IN | Pin IN | Urządzenie OUT | Pin OUT | Uwagi |
|---|---|---|---|---|
| *do uzupełnienia* | | | | |

#### 3.3.2. Prezentacja

**MCU**: [Arduino Nano](https://www.arduinonano.com)\
**LCD**: [LCD I2C + HD44780](https://lcdi2c.com), 20&times;4

| Urządzenie IN | Pin IN | Urządzenie OUT | Pin OUT | Uwagi |
|---|---|---|---|---|
| *do uzupełnienia* | | | | |

#### 3.3.3. Żaluzje + crescendo

**MCU**: [Arduino Nano](https://www.arduinonano.com)

| Urządzenie IN | Pin IN | Urządzenie OUT | Pin OUT | Uwagi |
|---|---|---|---|---|
| *do uzupełnienia* | | | | |

#### 3.3.4. Rejestry, klawiatury, pistony, pomoce, dodatki

**MCU**: [Arduino Nano](https://www.arduinonano.com)

| Urządzenie IN | Pin IN | Urządzenie OUT | Pin OUT | Uwagi |
|---|---|---|---|---|
| *do uzupełnienia* | | | | |

### 3.4. Architektura testowa

#### 3.4.1. Mikrokontroler główny

**MCU**: [Arduino Nano](https://www.arduinonano.com)

Master nie czyta zworek adresu (adres 0 na stałe). Piny D4–D7 są `INPUT_PULLUP`, aktywne przy zwarciu do GND (docelowo zastąpi je rejestr przesuwny).

| Pin | Funkcja | Uwagi |
|---|---|---|
| D4 | Crescendo aktywne | Flaga na przyszłość – teraz tylko wyświetlana |
| D5 | Crescendo odwrócone | Odwraca kierunek kroku enkodera |
| D6 | Żaluzja 1 odwrócona | Wartość = 1024 − odczyt |
| D7 | Żaluzja 2 odwrócona | Wartość = 1024 − odczyt |
| A0 | Potencjometr prędkości crescendo | 1–10 |

Crescendo: LOGIC wysyła zawijany licznik kroków (u16), master liczy różnicę od poprzedniej ramki (zgubiona ramka nie gubi kroków), sumuje ją i co `CRESC_STEPS_PER_SPEED * (11 − prędkość)` kroków zmienia wartość MIDI 0–127 o 1. Po powrocie LOGIC (lub skoku > 200 kroków) licznik tylko ustawia nową bazę.

#### 3.4.2. Warstwa prezentacji

**MCU**: [Arduino Nano](https://www.arduinonano.com)\
**LCD**: [LCD I2C + HD44780](https://lcdi2c.com)

| Urządzenie IN | Pin IN | Urządzenie OUT | Pin OUT | Uwagi |
|---|---|---|---|---|
| LCD | VCC | MCU | 5V | Ekran zasilany napięciem 5V |
| LCD | GND | MCU | GND | Masa |
| LCD | SDA | MCU | A4 | A4 na Arduino Nano to SDA |
| LCD | SCL | MCU | A5 | A5 na Arduino Nano to SCL |

Układ ekranu (I2C 400 kHz, do LCD wysyłane są tylko zmienione znaki):

```
CCCC IIII    SS   BB      C/I - kombinacja bieżąca/następna, S - prędkość crescendo, B - bank
S1 ############   AI      pasek 12 bloków x 5 stopni = 120 (6 znaków własnych CGRAM)
S2 ############   AI      A - aktywne, I - odwrócone (pełny blok = tak)
CR ############   AI
```

Na starcie `INITIALISING ...`, po 2 s bez ramek od mastera `DISCONNECTED ...`.

#### 3.4.3. Warstwa logiki

**MCU**: [Arduino Nano](https://www.arduinonano.com)\
**Przycisk**: [Przełącznik ON-OFF monostabilny](https://botland.com.pl/przelaczniki-przyciskowe-i-elektryczne/9794-przelacznik-on-off-monostabilny-pbw-12b-2a-250v-5904422314248.html)\
**LED**: [Dioda LED 5mm biała ciepła clear](https://botland.com.pl/diody-led/545-dioda-led-5mm-biala-ciepla-clear-5szt-5904422372859.html)\
**N-MOSFET**: [2N7000](https://botland.com.pl/n-mosfet/8318-tranzystor-n-mosfet-2n7000-10szt-5904422308063.html)\
**MCP23017**: [MCP23017](https://botland.com.pl/?controller=attachment&id_attachment=777)\
**Enkoder A/B**: [KY-040](https://botland.com.pl/enkodery/16558-czujnik-obrotu-enkoder-20-impulsow-okystar-ky-040-5904422366278.html)\
**Potencjometr**: [Potencjometr obrotowy](https://botland.com.pl/potencjometry-obrotowe-suwakowe-i-liniowe/2168-potencjometr-obrotowy-10k-liniowy-1-8w-5904422303716.html)

Podzespoły można wymienić na:\
**Enkoder optyczny**: [Incremental Photoelectric Rotary Encoder](https://www.dfrobot.com/product-1601.html)\
**Potencjometr Halla**: [360 Degree Hall Angle Sensor](https://www.dfrobot.com/product-1553.html)\
**Przycisk z LED**: [Przycisk Chwilowy Wandaloodporny ON/OFF 5V ziel](https://allegro.pl/produkt/przycisk-chwilowy-wandaloodporny-on-off-5v-ziel-c76dd745-8bc8-429b-b784-0ba2d46b2624?offerId=11552750573)\
**Tranzystor BJT NPN** (zamiast MOSFET-a): [BC337](https://www.datasheets.com/multicomp/bc337#datasheet)

Adresowanie MCP23017:

| Adres | A2 | A1 | A0 |
|-------|----|----|----|
| 0x20 | GND | GND | GND |
| 0x21 | GND | GND | 5V |
| 0x22 | GND | 5V | GND |
| 0x23 | GND | 5V | 5V |
| 0x24 | 5V | GND | GND |
| 0x25 | 5V | GND | 5V |
| 0x26 | 5V | 5V | GND |
| 0x27 | 5V | 5V | 5V |

| Urządzenie IN | Pin IN | Urządzenie OUT | Pin OUT | Uwagi |
|---------------|--------|----------------|---------|-------|
| MCP23017 | SDA | MCU | A4 | A4 na Arduino Nano to SDA |
| MCP23017 | SCL | MCU | A5 | A5 na Arduino Nano to SCL |
| MCP23017 | VDD | MCU | 5V | **Wymagane** – bez zasilania układ nie odpowiada, a LOGIC zgłasza `I2C ERR 2` (brak ACK adresu) |
| MCP23017 | VSS | MCU | GND | Wspólna masa z MCU |
| MCP23017 | RST | MCU | 5V | Przez rezystor 10 k&Omega; |
| SDA, SCL | – | MCU | 5V | Pull-up 4,7 k&Omega; na każdej linii I2C (jeden komplet na magistralę) |
| Enkoder A/B | CLK | MCU | D4 | Podciągany do VCC przez 10 k&Omega;. Odczyt przez polling (bez przerwań) |
| Enkoder A/B | DT | MCU | D5 | Podciągany do VCC przez 10 k&Omega;. Odczyt przez polling (bez przerwań) |
| Enkoder A/B | + | MCU | 5V ||
| Enkoder A/B | GND | MCU | GND ||
| Potencjometr | + | MCU | 5V ||
| Potencjometr | A | MCU | A0 | Żaluzja 1 |
| Potencjometr 2 | A | MCU | A1 | Żaluzja 2 (opcjonalnie) |
| Potencjometr | - | MCU | GND ||
| Przycisk | A | MCP23017 | GND ||
| Przycisk | B | MCP23017 | GPIO | Dowolny GPIO (A/B, 0–7), zewnętrzny pull-up 10 k&Omega; do VCC. **Wciśnięty = stan niski (`0`)**, wewnętrzny pull-up MCP23017 nie jest używany |
| N-MOSFET | **S**ource | Układ | GND | LED pobiera dużo prądu, więc jest odizolowany od zasilania MCU/MCP23017 |
| N-MOSFET | **G**ate | MCP23017 | GPIO | Dowolny GPIO (A/B, 0–7), przez 1 k&Omega; szeregowo, dodatkowo pull-down 10 k&Omega; do GND |
| N-MOSFET | **D**rain | LED | − (katoda) ||
| LED | + (anoda) | Układ | 5V | Przez rezystor 100–330 &Omega;. Wartość zależna od LED |

> **[RYSUNEK: schemat jednego kanału przycisk + LED z MCP23017]**

W obecnym okablowaniu testowym: **GPA0–7 = przyciski** (maska `0x00FF`), **GPB0–7 = LED** (maska `0xFF00`) podłączone bezpośrednio, anoda przez 330 &Omega; do VCC – **LED świeci przy stanie niskim** (LOGIC odwraca bity). MCP23017 jest czytany i zapisywany słowem 16-bit (GPIOAB). Mapowanie testowe w masterze: wciśnięcie przycisku `b` przełącza LED `b + 8`.

#### 3.4.4. Protokół testowy

Magistrala 500 kbit/s, MCP2515 8 MHz, filtry sprzętowe (patrz niżej) – każdy węzeł odbiera tylko swoje ramki. Dane dyskretne są potwierdzane i ponawiane co 25 ms (max 20 razy), dane ciągłe idą bez potwierdzeń. `out_bits` w masterze zmienia się dopiero po `OUT_ACK`.

| ID | Kierunek | Dane |
|----|----------|------|
| 0x100 IN_STATE | L→M | [słowo, lo, hi, seq] stan wejść, ponawiany do IN_ACK |
| 0x101 IN_ACK | M→L | [słowo, seq] |
| 0x102 OUT_SET | M→L | [słowo, lo, hi, seq] stan wyjść, ponawiany do OUT_ACK |
| 0x103 OUT_ACK | L→M | [słowo, seq, lo, hi] |
| 0x110 ANALOG | L→M | [kind=3, lo, hi]: licznik kroków crescendo (u16, zawijany); max co 20 ms |
| 0x111 POTS | L→M | [sw1, sw2]: żaluzje po 1 bajcie (`POT_BITS` ≤ 8, domyślnie 7 bitów) albo po 2 (lo, hi); przy zmianie, max co 20 ms |
| 0x200 DISP_A | M→P | [s1 0–120, s2 0–120, cr 0–120, flagi, prędkość, bank], przy zmianie (min. 50 ms) + keepalive co 1 s |
| 0x201 DISP_B | M→P | [C lo, C hi, I lo, I hi], jak DISP_A (obie ramki razem) |
| 0x700 + adres | każdy | heartbeat co 1 s: [rola, boot_lo, boot_hi]; brak przez 3 s = utrata węzła, zmiana `boot_id` = restart węzła |

Gdy master zobaczy powrót LOGIC (po utracie albo po restarcie wykrytym przez zmianę `boot_id`), zeruje stan wejść i bazę enkodera oraz wysyła ponownie wszystkie słowa wyjść (resync diod). Numer `seq` startuje losowo, więc duplikat ramki jest nieszkodliwy.

**Filtry sprzętowe MCP2515.** MCP2515 ma dwa bufory odbiorcze: RXB0 (maska `RXM0`, filtry `RXF0–1`) i RXB1 (maska `RXM1`, filtry `RXF2–5`). Ramka jest przyjmowana, gdy jej ID zgadza się z którymś filtrem na bitach wybranych przez maskę. Każdy węzeł ustawia własny zestaw w `can_begin()`:

| Węzeł | RXB0: maska → filtry | RXB1: maska → filtry | Przyjmuje |
|---|---|---|---|
| Master (M) | `0x7FC` → `0x100`, `0x110` | `0x7F0` → `0x700` (×4) | `0x100–0x103`, `0x110–0x113`, heartbeaty `0x700–0x70F` |
| Logika (L) | `0x7FF` → `0x101`, `0x102` | `0x7FF` → `0x101`, `0x102` (×2) | tylko `IN_ACK`, `OUT_SET` |
| Prezentacja (P) | `0x7FE` → `0x200` | `0x7FE` → `0x200` (×4) | `0x200–0x201` (DISP) |

Przyjęte w implementacji ustalenia:

- Przyjmowane są tylko ramki standardowe (11 bit); rozszerzone `can_rx()` pomija. `RXB0CTRL = 0x04` włącza rollover: gdy RXB0 jest zajęty, ramka trafia do RXB1 (bez sprawdzania filtrów RXB1).
- `can_begin()` po zapisie masek i filtrów czyta je z powrotem i porównuje (do 3 prób). Przy niezgodności zwraca `false` (`CAN_INIT_FAIL`), zamiast po cichu przyjmować wszystko (maska zerowa = brak filtrowania). Uwaga: w trybie normalnym rejestry `RXFn`/`RXMn` odczytują się jako `0`, więc zrzut rejestrów po starcie nie dowodzi, że filtry są puste.
- Odczyt bufora instrukcją `READ RX BUFFER` powinien sam zgasić flagę `RXnIF`. W praktyce (zaobserwowane w RXB1 przy rollover) flaga potrafiła zostać, więc `can_rx()` czytał w kółko ten sam bufor: do 8 fałszywych „ramek" na pętlę, ok. 90% CPU w sekcji CAN i przepełnienie RX (`ovr`), przez co prawdziwe ramki dochodziły z 100–200 ms opóźnieniem lub ginęły. `can_rx()` sprawdza więc status po odczycie i w razie potrzeby kasuje flagę jawnie (`BITMOD` na `CANINTF`). Po poprawce: `rx` ≈ prawdziwy ruch, `ovr` = 0, pętla mastera ok. 210 µs zamiast ok. 890 µs, a diody przestały gubić naciśnięcia.
- Node ze starym kodem (bez tej poprawki) nadal cierpi na ten błąd: prawdopodobnie dlatego PRES ze starym kodem pokazywał `DISCONNECTED` przy szybkim naciskaniu przycisków (do potwierdzenia po wgraniu nowego kodu). Wszystkie trzy węzły muszą mieć ten sam kod CAN.

Flagi ograniczające ruch (CONFIG, do porównań przed/po): `DISP_ON_CHANGE` (1 = DISP tylko przy zmianie plus keepalive 1 s, 0 = co 100 ms) i `POT_BITS` (7 = żaluzje w 7 bitach z histerezą `POT_THRESHOLD`, 10 = pełna dokładność). Pomiar bazowy: `DISP_ON_CHANGE 0` i `POT_BITS 10`.

Diagnostyka: `SERIAL_DEBUG` w `CAN-MIDI-Organ-Test-CONFIG.h` – `0` = brak jakichkolwiek komunikatów Serial i kodu diagnostyki (domyślnie), `1` = moduł `DIAG`: co 1 s linia `D,...` (wspólna) i `R,...` (rola), zdarzenia `E,...` (reset, LOST/BACK/RESTART, timeouty); nagłówki kolumn `# D:` / `# R:` na starcie. Logowanie jest nieblokujące (przy pełnym buforze rośnie `drop`). Podłącz każde Nano osobno (115200 bd) i zapisuj wyjście terminala do plików. Najważniejsze kolumny: `tec`/`rec`/`eflg`/`err_ev` (błędy magistrali CAN – narastające TEC/REC to stan error-passive), `tx_stuck` (ms z zawieszonym buforem TX), `ovr` (przepełnienia RX), `lp_max` (najdłuższa iteracja pętli, µs), `ram_min` (wolny RAM), `ack_max` (opóźnienie potwierdzeń). Uwagi: liczniki `tx`, `busy`, `rx`, `ovr` są narastające i 16-bitowe (zawijają się po 65536 – licz różnice modulo 65536), reszta kolumn to okno 1 s. `emit_us` to czas emisji linii (koszt samej diagnostyki, nie wchodzi do `lp_*`). Otwarcie terminala resetuje Nano przez DTR, więc `RST`/`RESTART`/`LOST` zaraz po podłączeniu terminala nie oznaczają awarii. Zdarzenia `RST` i `RESTART` podają `boot_id`, żeby ocenić, jak często się powtarza. Kompilacja roli: `-DMODE=77` (M), `76` (L), `80` (P), diagnostyka: `-DSERIAL_DEBUG=1`; skrypt `tools/build-check.ps1` buduje wszystkie warianty (także warianty modułu MIDI na Leonardo).

Diagnostyka śledcza magistrali CAN ma osobne przełączniki (działają tylko przy `SERIAL_DEBUG 1`, domyślnie `0` = brak kodu): `-DDIAG_CAN_REGS=1` – po starcie zrzut rejestrów MCP2515 (`E,ms,rola,REG,adres,wartość`: filtry, maski, `CNF1–3`, `RXBnCTRL`, `CANCTRL`), `-DDIAG_UNK_FRAMES=1` – log pierwszych 4 ramek o nieznanym ID (`E,ms,rola,UNK,id,dlc,dane,status,bufor,SIDH,SIDL`; `status` = status MCP2515 przed i po odczycie, `bufor` = numer bufora, bit 7 = flaga `RXnIF` nie zgasła sama). Wyłączone oszczędzają na masterze (`SERIAL_DEBUG 1`) ok. 390 B flash i 24 B RAM.

#### 3.4.5. Moduł MIDI

Pliki `CAN-MIDI-Organ-Test-Midi.h` / `.cpp` (w kodzie docelowym `CAN-MIDI-Organ-Midi.h` / `.cpp` – na razie puste). Moduł obsługuje wyłącznie trzy komunikaty kanałowe: **Note Off**, **Note On** i **Control Change**; inne komunikaty są przy odbiorze po cichu pomijane (dotyczy to także SysEx, Pitch Bend i zegara).

| Funkcja | Opis |
|---|---|
| `midi_begin()` | Inicjalizacja transportu |
| `midi_send_note_off(kanał, nuta, velocity)` | Wysłanie Note Off |
| `midi_send_note_on(kanał, nuta, velocity)` | Wysłanie Note On |
| `midi_send_cc(kanał, kontroler, wartość)` | Wysłanie Control Change |
| `midi_flush()` | Wypchnięcie zakolejkowanych danych (potrzebne dla USB) |
| `midi_receive(&msg)` | `true` = `msg` = następny obsługiwany komunikat (`type`, `channel`, `d1`, `d2`); wołać w pętli do skutku |

Kanały mają numerację 0–15 (kanał MIDI 1 = 0), dane 0–127. Przy odbiorze Note On z velocity 0 jest zwracany jako Note Off. Funkcje wysyłające zwracają `false`, gdy nie ma miejsca w buforze (nigdy nie blokują pętli).

Transport wybiera `MIDI_TRANSPORT` w CONFIG:

| Wartość | Transport | Uwagi |
|---|---|---|
| `MIDI_TR_NONE` (0, domyślnie) | brak | Atrapy funkcji, zero kodu i RAM |
| `MIDI_TR_SERIAL` (1) | UART 31250 bd (DIN) | Własny kod bez biblioteki; odbiór z running status, pomijanie real-time i SysEx. Domyślnie `Serial1` (`MIDI_SERIAL` można nadpisać); na Nano jest tylko `Serial`, zajęty przez diagnostykę |
| `MIDI_TR_USB` (2) | USB-MIDI | Biblioteka `MIDIUSB`; tylko MCU z natywnym USB (Leonardo, Pro Micro, SAMD). Nano (ATmega328) USB-MIDI nie obsługuje |

Zbudowane i sprawdzone kompilacją na Leonardo (UART: 8404 B flash, USB: 8254 B flash dla całego szkicu mastera); działanie na sprzęcie nie było jeszcze testowane.

---

## 4. Komunikacja CAN

Urządzenia przesyłają ustandaryzowane komunikaty, których struktura nie zależy od rodzaju podłączonego urządzenia. Protokół rozróżnia **typ przesyłanych danych**, a nie funkcję urządzenia w instrumencie. Dzięki temu można podłączać różne kontrolery bez zmian w protokole. Funkcję urządzenia (rejestr, żaluzja, crescendo, …) przypisuje wyłącznie konfiguracja mastera.

Każda ramka CAN składa się z 11-bitowego identyfikatora i maksymalnie 8 bajtów danych.

### 4.1. Identyfikator CAN

Identyfikator zawiera priorytet, nadawcę i adresata:

| Bity | Pole | Rozmiar | Znaczenie |
|---|---|---|---|
| 10–8 | `PRIORITY` | 3 bity | Priorytet komunikatu (0–7, **0 = najwyższy**) |
| 7–4 | `SOURCE` | 4 bity | Adres modułu wysyłającego |
| 3–0 | `TARGET` | 4 bity | Adres modułu docelowego (`0xF` = broadcast) |

`CAN_ID = (PRIORITY << 8) | (SOURCE << 4) | TARGET`

Niższa wartość identyfikatora oznacza wyższy priorytet w arbitrażu magistrali. Ponieważ `SOURCE` jest częścią identyfikatora, dwa różne moduły nigdy nie wysyłają ramek o tym samym identyfikatorze.

Adresowanie w identyfikatorze pozwala wykorzystać **filtry sprzętowe MCP2515**: moduł odbiera wyłącznie ramki zaadresowane do siebie i broadcasty, a obce ramki są odrzucane bez angażowania MCU.

**Przykład:** moduł `0x3` wysyła do mastera (`0x0`) komunikat o priorytecie 2: `CAN_ID = (2 << 8) | (3 << 4) | 0 = 0x230`.

### 4.2. Struktura danych

| Bajt | Pole | Znaczenie |
|---|---|---|
| `DATA 1` | `MESSAGE_TYPE` | Rodzaj danych (bity 6–0) + flaga `ACK_REQUEST` (bit 7) |
| `DATA 2` | `DEVICE_ID` | Identyfikator urządzenia w obrębie modułu |
| `DATA 3` | `SEQUENCE` | Numer kolejny ramki nadawcy (0–255) |
| `DATA 4–8` | `PAYLOAD` | Dane właściwe dla typu komunikatu (5 B) |

`MESSAGE_TYPE` – bity 6–0 określają typ komunikatu i sposób interpretacji `PAYLOAD`. Bit 7 (`ACK_REQUEST`) ustawiony przez nadawcę oznacza, że wymagane jest potwierdzenie `ACK` (patrz 5.1).

`DEVICE_ID` – identyfikuje konkretne urządzenie obsługiwane przez moduł (przycisk, klawisz, potencjometr, enkoder itp.). Jeden moduł może obsługiwać do 256 urządzeń.

`SEQUENCE` – jeden licznik na nadawcę, zwiększany przy każdej nowej ramce. Po osiągnięciu 255 wraca do 0. Retransmisja używa tego samego numeru.

Wielobajtowe wartości są przesyłane w kolejności **little-endian** (najmłodszy bajt pierwszy).

### 4.3. Priorytety

Priorytet jest przypisany do typu komunikatu, nie do modułu.

| Priorytet | Komunikaty |
|---|---|
| 0 | Systemowe: `MASTER_READY`, `SYSTEM_READY`, `NACK` |
| 1 | `ACK` |
| 2 | `STATE` z klawiatur (nuty) |
| 3 | `STATE` / `PULSE` z rejestrów, pistonów i pomocy, polecenia `*_SET` i `*_COMMAND` |
| 4 | `ABSOLUTE` (żaluzje, licznik crescendo) |
| 5 | `RELATIVE`, `MODULE_STATUS` |
| 6 | `SLAVE_READY` |
| 7 | `HEARTBEAT` |

### 4.4. Rodzaje komunikatów

| MESSAGE_TYPE | Nazwa | Znaczenie |
|---|---|---|
| `0x01` | `PULSE` | Jednorazowe zdarzenie lub impuls |
| `0x02` | `STATE` | Zmiana stanu logicznego ON/OFF |
| `0x03` | `ABSOLUTE` | Bezwzględna wartość parametru |
| `0x04` | `RELATIVE` | Względna zmiana wartości parametru |
| `0x05` | `MIDI` | Gotowy komunikat MIDI (od hosta, przez mastera, do modułów) |
| `0x10` | `STATE_SET` | Polecenie ustawienia stanu logicznego |
| `0x11` | `VALUE_SET` | Polecenie ustawienia wartości parametru |
| `0x12` | `PULSE_COMMAND` | Polecenie wykonania jednorazowej operacji |
| `0x20` | `ACK` | Potwierdzenie odebrania i przetworzenia komunikatu |
| `0x21` | `NACK` | Informacja o błędzie przetwarzania komunikatu |
| `0x30` | `MODULE_STATUS` | Informacja o stanie i błędach modułu |
| `0x31` | `HEARTBEAT` | Okresowy sygnał obecności |
| `0x32` | `MASTER_READY` | Master zaczyna inicjalizację |
| `0x33` | `SLAVE_READY` | Moduł zgłasza gotowość i swoje parametry |
| `0x34` | `SYSTEM_READY` | Rozpoczęcie normalnej pracy |

Typ można rozszerzać wraz z rozwojem projektu. Kody `0x40`–`0x7F` są zarezerwowane na przyszłe rozszerzenia.

#### 4.4.1. PULSE

Jednorazowe zdarzenie niewymagające utrzymywania stanu.

| DATA 4 | DATA 5–8 |
|---|---|
| `EVENT_ID` | `PARAMETER` |

`EVENT_ID` – rodzaj zdarzenia. `PARAMETER` – opcjonalne dane dodatkowe.

#### 4.4.2. STATE

Stan logiczny urządzenia (przycisk, klawisz, rejestr). Wciśnięcie klawisza i jego puszczenie to dwie osobne zmiany stanu. Prędkość uderzenia (velocity) nie jest przesyłana.

| DATA 4 | DATA 5–8 |
|---|---|
| `STATE` | `RESERVED` |

`STATE`: `0` – wyłączone, `1` – włączone.

#### 4.4.3. ABSOLUTE

Bezwzględna wartość parametru, niezależna od stanu poprzedniego (potencjometry, licznik enkodera, czujniki).

| DATA 4–5 | DATA 6–8 |
|---|---|
| `VALUE` (16 bit, bez znaku) | `RESERVED` |

`VALUE` – wartość 0–65535.

#### 4.4.4. RELATIVE

Zmiana wartości względem stanu poprzedniego.

| DATA 4–5 | DATA 6–8 |
|---|---|
| `DELTA` (16 bit, ze znakiem) | `RESERVED` |

`DELTA` – dodatnia oznacza zwiększenie, ujemna zmniejszenie.

#### 4.4.5. MIDI

Gotowy komunikat MIDI. Moduły wejściowe **nie** wysyłają MIDI (tłumaczenie zdarzeń na MIDI należy do mastera). Typ służy do przekazywania ruchu od hosta, przez mastera, do modułów.

| DATA 4 | DATA 5 | DATA 6 | DATA 7 | DATA 8 |
|---|---|---|---|---|
| `STATUS` | `DATA1` | `DATA2` | `LENGTH` | `RESERVED` |

`LENGTH` – liczba bajtów komunikatu MIDI (1–3). Dłuższe komunikaty (SysEx) wymagają osobnego mechanizmu i nie wchodzą w zakres tej wersji.

#### 4.4.6. STATE_SET / VALUE_SET / PULSE_COMMAND

Polecenia z mastera do modułów. Struktura `PAYLOAD` jest taka sama jak w odpowiednich komunikatach zdarzeniowych (`STATE`, `ABSOLUTE`/`RELATIVE`, `PULSE`). Komunikaty zdarzeniowe informują o stanie wykrytym przez moduł, a `*_SET` i `*_COMMAND` nakazują wykonanie operacji. Przykład: master wysyła `STATE_SET` żeby zapalić diodę LED rejestru.

#### 4.4.7. ACK / NACK

| DATA 4 | DATA 5 | DATA 6–8 |
|---|---|---|
| `ACKED_TYPE` | `STATUS` | `RESERVED` |

Potwierdzenie jest wysyłane z modułu docelowego do nadawcy: `SOURCE` i `TARGET` są zamienione, a `SEQUENCE` i `DEVICE_ID` kopiowane z potwierdzanej ramki.

| `STATUS` | Nazwa | Rodzaj | Znaczenie |
|---|---|---|---|
| `0x00` | `OK` | ACK | Przetworzono |
| `0x01` | `DUPLICATE` | ACK | Operacja już wykonana (retransmisja), nie wykonano jej ponownie |
| `0x10` | `UNKNOWN_TYPE` | NACK | Nieobsługiwany `MESSAGE_TYPE` |
| `0x11` | `UNKNOWN_DEVICE` | NACK | Nieistniejący `DEVICE_ID` w tym module |
| `0x12` | `INVALID_PAYLOAD` | NACK | Dane poza zakresem lub w złym formacie |
| `0x13` | `BUSY` | NACK | Moduł chwilowo zajęty – spróbuj później |
| `0x14` | `NOT_READY` | NACK | Moduł przed `SYSTEM_READY` |
| `0xFF` | `UNSPECIFIED` | NACK | Inny błąd |

`BUSY` i `NOT_READY` są błędami przejściowymi (nadawca ponawia próbę). Pozostałe są trwałe: nadawca porzuca ramkę i zgłasza błąd (zwykle niezgodność konfiguracji).

#### 4.4.8. Komunikaty zarządzania

| Komunikat | DATA 4 | DATA 5 | DATA 6 | DATA 7 | DATA 8 |
|---|---|---|---|---|---|
| `MASTER_READY` / `SYSTEM_READY` | `PROTOCOL_VERSION` | `RESERVED` | | | |
| `SLAVE_READY` | `MODULE_TYPE` | `PROTOCOL_VERSION` | `DEVICE_COUNT` | `FLAGS` | `RESERVED` |
| `HEARTBEAT` | `MODULE_STATE` | `ERROR_FLAGS` | `RESERVED` | | |
| `MODULE_STATUS` | `ERROR_CODE` | `DETAIL` | `RESERVED` | | |

`MODULE_STATE` – `0` inicjalizacja, `1` oczekiwanie na mastera, `2` praca, `3` błąd.

**Typy modułów** (`MODULE_TYPE`):

| Kod | Moduł |
|---|---|
| `0x01` | Rejestry |
| `0x02` | Klawiatura |
| `0x03` | Pistony |
| `0x04` | Pomoce |
| `0x05` | Żaluzje + crescendo |
| `0x06` | Prezentacja |
| `0x0F` | Dodatki |

### 4.5. Przetwarzanie danych w modułach

Moduł wejściowy odpowiada za lokalną obsługę urządzeń, filtrację i przygotowanie danych:

- **Przyciski i klawisze** – eliminacja drgań styków, wysyłanie `STATE` przy każdej zmianie.
- **Potencjometry** – wysyłanie `ABSOLUTE` dopiero po przekroczeniu progu zmiany wartości.
- **Enkoder crescendo** – wałek obraca się w nieskończoność, więc moduł wysyła **bezwzględny, zawijany licznik** (`ABSOLUTE`, 16 bit), obsługiwany przerwaniami pin-change. Master wylicza z różnicy kierunek zmiany (+/−). Zgubiona ramka nie powoduje dryfu, bo kolejna niesie pełną informację.

Master interpretuje komunikaty na podstawie swojej konfiguracji i zamienia je na MIDI. Moduły nie znają funkcji obsługiwanych urządzeń; przypisanie przycisku do rejestru, żaluzji czy crescendo odbywa się wyłącznie w konfiguracji mastera. W celu dodania urządzeń wystarczy podłączyć nowy moduł, ustawić mu unikalny adres zworkami i zdefiniować identyfikatory jego urządzeń. Nie trzeba modyfikować innych modułów ani definiować nowych typów komunikatów.

### 4.6. Moduł prezentacji

Moduł prezentacji pracuje na **danych**, nie na gotowym obrazie. Master wysyła surowe wartości, a moduł sam decyduje, jak je pokazać. Dzięki temu wyświetlacz można wymienić bez zmiany protokołu. Wartości są niezależne: wyświetlacz obsługuje to, co przyszło.

| `DEVICE_ID` | Parametr | Komunikat | Wartość | Potwierdzenie |
|---|---|---|---|---|
| 1 | Aktywna kombinacja | `VALUE_SET` | numer | tak |
| 2 | Przygotowana kombinacja | `VALUE_SET` | numer | tak |
| 3 | Crescendo | `RELATIVE` | kierunek: dodatni = +, ujemny = − | nie |
| 4 | Żaluzja 1 | `ABSOLUTE` | 0–65535 | nie |
| 5 | Żaluzja 2 | `ABSOLUTE` | 0–65535 | nie |

Crescendo pokazuje wyłącznie kierunek zmiany, ponieważ wałek obraca się bez końca. Master wysyła wartość tylko przy jej zmianie. Wszystkie pozostałe informacje (rejestry, pistony, pomoce) są sygnalizowane diodami LED lub innymi wskaźnikami.

> **[RYSUNEK: układ ekranu 20×4 z parametrami z tabeli]**

### 4.7. Inicjalizacja i synchronizacja

1. Po uruchomieniu master wysyła `MASTER_READY` (broadcast) i powtarza go co ok. 1 s.
2. Każdy moduł odpowiada `SLAVE_READY` do mastera z typem, wersją protokołu i liczbą urządzeń. Master potwierdza `ACK`. Moduł uruchomiony później sam wysyła `SLAVE_READY` co kilka sekund, aż master odpowie.
3. Master rejestruje moduł w swojej liście (adres → typ, w pamięci nieulotnej), a następnie **wysyła mu cały aktualny stan**.
4. Master czeka **3 s** na moduły z zapisanej listy, po czym wysyła `SYSTEM_READY` (broadcast). **Do tego momentu instrument nie reaguje na nic.** Moduł dołączający później otrzymuje stan i `SYSTEM_READY` jednym ciągiem.
5. W normalnej pracy każdy moduł wysyła `HEARTBEAT` do mastera co ok. 1 s, a master wysyła `HEARTBEAT` broadcastem.

Stan sieci pokazuje master 14 diodami LED (patrz 3.3.1). Moduł prezentacji może w trakcie startu pokazać własny komunikat (np. „STARTING"), ustawiony w jego kodzie niezależnie od mastera.

Master ostrzega o konfliktach w trzech sytuacjach:

- brakuje modułu, który był na liście przy poprzednim starcie (tylko ostrzeżenie),
- dwa moduły zgłaszają ten sam adres (oba pozostają wyłączone),
- typ zgłoszony różni się od typu zapisanego dla adresu (moduł pozostaje wyłączony do wyjaśnienia).

---

## 5. Niezawodność i obsługa awarii

### 5.1. Potwierdzanie

Potwierdzenie ustawia nadawca per ramka, bitem `ACK_REQUEST` w `MESSAGE_TYPE`.

- **Z potwierdzeniem**: wszystkie zdarzenia i polecenia (wciśnięcie i puszczenie przycisku lub klawisza, `STATE`, `PULSE`, `*_SET`, `*_COMMAND`, `SLAVE_READY`). Zgubienie wciśnięcia lub puszczenia jest niedopuszczalne.
- **Bez potwierdzenia**: dane ciągłe (potencjometry, enkodery, `HEARTBEAT`) oraz komunikaty broadcast. Utratę leczy następna próbka.

Mechanizm sprzętowy CAN informuje wyłącznie, że ramkę odebrał co najmniej jeden węzeł, więc nie zastępuje potwierdzenia aplikacyjnego.

### 5.2. Retransmisja i duplikaty

1. Nadawca wysyła ramkę z nowym `SEQUENCE` i czeka na `ACK` z tym samym numerem.
2. Brak `ACK` w ciągu 10–20 ms powoduje ponowienie z **tym samym** `SEQUENCE`, maksymalnie 3–5 razy.
3. Odbiorca, który dostaje duplikat, odsyła `ACK` (`DUPLICATE`), ale nie wykonuje operacji ponownie. W tym celu pamięta ostatnio przetworzone numery `SEQUENCE` dla każdego nadawcy.
4. Zdarzenia z jednego urządzenia (`DEVICE_ID`) nie mogą się wyprzedzać: kolejna ramka z tego urządzenia czeka na `ACK` poprzedniej. Dzięki temu puszczenie klawisza nigdy nie dotrze przed jego wciśnięciem.
5. Jeśli bufor ramek oczekujących jest pełny, nowa ramka jest odrzucana i generowane jest zdarzenie przepełnienia.

### 5.3. Wykrywanie awarii

- **Szybka ścieżka:** wyczerpanie ponowień przy `ACK` oznacza moduł jako niedostępny.
- **Wolna ścieżka:** brak trzech kolejnych `HEARTBEAT` modułu oznacza niedostępność (dotyczy też modułów niewysyłających zdarzeń, np. prezentacji).
- Moduł, który przez kilka sekund nie słyszy `HEARTBEAT` mastera, uznaje go za niedostępny i przechodzi w stan oczekiwania.

### 5.4. Reakcja na utratę modułu

Wszystkie ramki oczekujące na potwierdzenie od niedostępnego modułu są porzucane. Master reaguje zależnie od modułu:

| Moduł | Reakcja mastera |
|---|---|
| Klawiatura | `Note Off` dla wszystkich nut tej klawiatury |
| Żaluzje | Zachowana ostatnia wartość |
| Crescendo | Stopień wraca do zera (rejestry zostają) |
| Rejestry, pistony | Stan zostaje bez zmian |
| Moduły wyjściowe (LED, LCD) bez mastera | Wyjścia wygaszone lub ustawione na wartość domyślną |

### 5.5. Odzyskiwanie łączności

Master próbuje w tle przywrócić łączność z modułem w rosnących odstępach (np. 1 s, 2 s, 5 s, a dalej co 5 s), aby nie obciążać magistrali. Moduł oczekujący sam wysyła `SLAVE_READY`. Po odzyskaniu łączności master wysyła modułowi **cały aktualny stan** (zawsze, dla każdego typu modułu), a moduł wejściowy wysyła aktualny stan swoich wejść. Oznacza to, że klawisz trzymany w chwili powrotu klawiatury zostanie zagrany od nowa.

---

## 6. Biblioteka `can-lib`

`can-lib.h` realizuje protokół z rozdziałów 4 i 5 i jest wspólna dla wszystkich modułów.

- **Czysty C**, w postaci headers-only, bez zależności od Arduino. Działa na Nano, ESP32-S3 i da się testować na komputerze.
- **Pełny silnik niezawodności**: numeracja `SEQUENCE`, oczekiwanie na `ACK`, retransmisje, wykrywanie duplikatów, `HEARTBEAT`, inicjalizacja. Aplikacja wywołuje w pętli funkcję `tick` z aktualnym czasem i odbiera zdarzenia przez callback.
- **Brak zależności sprzętowych**: wysłanie ramki CAN, odczyt czasu (ms) i odbiornik zdarzeń diagnostycznych są przekazywane do biblioteki jako wskaźniki na funkcje. Biblioteka nie zawiera `printf`, `Serial`, SPI ani `millis()`.
- **Statyczne bufory**, bez `malloc`. Rozmiary są stałymi czasu kompilacji (np. `CAN_TX_PENDING`, domyślnie 8; master może ustawić więcej).
- **Budżet pamięci** dla Arduino Nano: cel to nie więcej niż ok. 300 B RAM biblioteki (sumaryczne zużycie RAM szkicu poniżej 70%).

| Element | Rozmiar (szacunek) |
|---|---|
| Ramki czekające na `ACK` (8 &times; ok. 14 B) | ok. 112 B |
| Tablica modułów (16 &times; ok. 6 B) | ok. 96 B |
| Wykrywanie duplikatów (16 &times; 4 B) | ok. 64 B |
| Liczniki i maski | ok. 30 B |

Pliki: `can-lib.h`, `can-diag-lite.h`, `can-diag-debug.h` (w katalogu głównym repozytorium). Zmierzone na avr-gcc 7.3 (ATmega328P, `-Os`): `can_t` zajmuje 331 B RAM (lite) / 335 B (debug).

Przyjęte w implementacji ustalenia:

- Czas jest liczony 16-bitowo (modulo 65536 ms), `can_tick()` należy wywoływać częściej niż co ok. 5 ms.
- Okno ACK 15 ms, 4 ponowienia, `HEARTBEAT` co 1 s, utrata modułu po 3,5 s ciszy (mastera po 4 s); wszystkie wartości można nadpisać makrami `CAN_*` przed `#include`.
- Konflikt adresów jest wykrywany heurystycznie: dwa `HEARTBEAT` tego samego adresu bliżej niż 240 ms. Moduł zostaje wyłączony do wywołania `can_master_release()`.
- Lista modułów w pamięci nieulotnej jest po stronie aplikacji: master wczytuje ją przez `can_master_set_known()`, a nowe wpisy dostaje w zdarzeniu `CAN_EVT_MODULE_ONLINE`.
- Sondy odzyskiwania łączności to adresowany `MASTER_READY` (po 1 s, 2 s, 5 s, potem co 5 s); moduł oczekujący odpowiada `SLAVE_READY`.

### 6.1. Diagnostyka

Diagnostyka ma dwie wersje o tym samym API, wybierane przez podmianę `#include`:

| Plik | Zawartość |
|---|---|
| `can-diag-lite.h` | Dwie 16-bitowe maski: „moduł odpowiada" i „trwa retransmisja" (bit = adres). MCU sam decyduje, jak je pokazać (np. 14 diod w masterze) |
| `can-diag-debug.h` | Pełne zdarzenia: wysłano, odebrano, `ACK`/`NACK` z kodem, ponowienie, utrata modułu, konflikt adresów, przepełnienie |

Biblioteka przekazuje zdarzenia jako struktury (kod, źródło, cel, typ, status), a ich formatowanie i wyświetlanie należy do MCU.

---

## 7. Zakres projektu i zastosowania

Projekt może być bazą rozwojową dla dowolnego elektrycznego stołu gry. Umożliwia przetwarzanie dowolnych komunikatów MIDI i rozszerzanie o kolejne moduły dzięki protokołowi CAN. Do integracji z zewnętrznym stołem gry wystarczy sterownik, który zamieni komunikaty MIDI na dane dla elektromagnesów, co jest materiałem na osobny projekt.

**Poza zakresem tej wersji:**

- pamięć kombinacji rejestrów (zbierane są tylko numery: aktywnej i przygotowanej kombinacji),
- prędkość uderzenia (velocity),
- komunikaty SysEx,
- sterowanie elektromagnesami instrumentu.

---

## 8. Pełna lista urządzeń peryferyjnych

*Do uzupełnienia.*
