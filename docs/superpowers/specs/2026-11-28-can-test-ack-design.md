# CAN-MIDI-Organ-Test: protokół z potwierdzeniami (master źródłem prawdy)

## Cel i powód

Wersja lite (bez ACK, z powtórkami i odświeżaniem co 500 ms) w praktyce gubi
zmiany LED i rozjeżdża crescendo (LOGIC 39, PRESENTATION 43). Nowy protokół
rozdziela dane na dwa rodzaje i każdy obsługuje inaczej:

- **dane ciągłe** (żaluzja, crescendo, wyświetlacz) - bez potwierdzeń,
  wysyłana zawsze ostatnia aktualna wartość, cyklicznie;
- **dane dyskretne** (rejestry) - z potwierdzeniem i szybkim ponawianiem,
  zmiana rejestru < 100 ms nawet przy zgubionych ramkach.

Master jest jedynym źródłem prawdy o stanie rejestrów (wariant B).

## Cele / nie-cele

- Cel: LED zawsze odpowiada stanowi rejestru w masterze; crescendo i żaluzja
  na PRESENTATION zawsze równe wartościom w LOGIC (po max ~100 ms).
- Cel: heartbeat co 1 s od każdego urządzenia, master loguje zanik.
- Nie-cel: MIDI, EEPROM, CAN-lib, przerwania w kodzie (zostaje polling).
- Anty-cel: rozjazd stanu, który utrzymuje się po ustaniu zakłóceń.

## Rozważone podejścia

- **A. LOGIC przełącza rejestr, master przyjmuje stan** - dioda od razu, ale
  stan chwilowo (lub trwale przy martwym masterze) różni się od mastera;
  dwa źródła prawdy, gdy master też będzie ustawiał rejestry. Odrzucone.
- **B. Master przełącza, LOGIC zgłasza wciśnięcie z numerem kolejnym** -
  jedno źródło prawdy, dioda czeka 1-3 ms (25 ms przy zgubieniu). **Wybrane.**
- Lite z powtórkami (obecne) - nie daje gwarancji, odrzucone przez testy.

## Ramki (standardowe 11-bit, mniejsze ID = wyższy priorytet)

| ID | Kierunek | Dane | Znaczenie |
|----|----------|------|-----------|
| 0x100 BTN_EVT | LOGIC→M | [dev, seq] | wciśnięcie przycisku; ponawiane co 25 ms do ACK |
| 0x101 BTN_ACK | M→LOGIC | [dev, seq, on] | potwierdzenie + aktualny stan rejestru |
| 0x102 REG_SET | M→LOGIC | [dev, seq, on] | rozkaz mastera; ponawiany co 25 ms do ACK |
| 0x103 REG_ACK | LOGIC→M | [dev, seq, on] | LOGIC wykonał rozkaz |
| 0x110 ANALOG | LOGIC→M | [kind, lo, hi] | kind 1 = żaluzja 0-1023, 2 = crescendo 0-127 |
| 0x200 DISPLAY | M→PRES | [swell lo, swell hi, cresc, regs] | co 100 ms, jedna ramka |
| 0x700+adres HEARTBEAT | każdy | [rola] | co 1000 ms |

## Zachowanie

**Przycisk (LOGIC → master):**
1. LOGIC wykrywa zbocze wciśnięcia (po debounce), zwiększa `seq` przycisku,
   wysyła BTN_EVT i ponawia co 25 ms, aż przyjdzie BTN_ACK z tym `dev`/`seq`.
   Puszczenie nie jest wysyłane.
2. Master: jeśli `seq` ≠ ostatnio przyjęty dla `dev` - przełącza rejestr;
   w obu przypadkach odsyła BTN_ACK z aktualnym stanem (duplikat nie przełącza).
3. LOGIC po BTN_ACK ustawia LED na `on`. LED zmienia się wyłącznie z ramek mastera.
4. Nowe wciśnięcie w trakcie ponawiania zastępuje stare (nowy `seq`).

**Rozkaz mastera (master → LOGIC):** master wysyła REG_SET, ponawia co 25 ms,
zmienia swój stan dopiero po REG_ACK. Używane do synchronizacji: gdy master
zobaczy heartbeat LOGIC po raz pierwszy lub po zaniku, wysyła REG_SET dla
wszystkich rejestrów (LOGIC po restarcie dostaje stan diod).

**Dane ciągłe:**
- LOGIC trzyma pozycję crescendo 0-127 sam (enkoder z obcięciem na krańcach)
  i wysyła wartość bezwzględną - master niczego nie sumuje.
- LOGIC wysyła ANALOG przy zmianie, najwyżej co 20 ms na rodzaj.
- Master wysyła DISPLAY co 100 ms niezależnie od zmian. PRESENTATION rysuje
  tylko po odebraniu DISPLAY, nic nie potwierdza; "NO DATA" po 2 s ciszy.

**Heartbeat:** każde urządzenie co 1 s. Master śledzi LOGIC i PRESENTATION,
loguje `LOST` po 3 s ciszy i `BACK` po powrocie. Inne reakcje - później.

**Filtry sprzętowe MCP2515:** każda rola przyjmuje tylko swoje ID
(LOGIC: 0x101, 0x102; PRES: 0x200; master: 0x100, 0x103, 0x110, 0x700-0x70F),
żeby 2 bufory RX nie zapychały się cudzymi ramkami.

## Zostaje bez zmian

Polling enkodera (bez przerwań), sterownik MCP2515 z CAN-Ping-Test, okablowanie,
adresy ze zworek, układ LCD, liczniki diagnostyczne (tx/busy/rx/ovr) w Serialu.

## Do decyzji wykonawcy

- Limit ponowień (propozycja: po 20 próbach = 500 ms log `TIMEOUT` i rezygnacja).
- Dokładne maski filtrów.
- Początkowy `seq` po restarcie LOGIC (np. z `micros()`), żeby pierwsze
  wciśnięcie nie zostało wzięte za duplikat.

## README

Dopisać w uwagach tabeli okablowania: MCP23017 musi mieć zasilanie VDD/VSS;
na SDA/SCL wymagane pull-upy 4,7 kΩ do 5 V (oba busy I2C: LOGIC i PRESENTATION).
