# CAN-MIDI-Organ-Test – wersja lite (bez can-lib)

## Cel
Krok wstecz: sprawdzić, czy trzy Nano (MASTER, LOGIC, PRESENTATION) poprawnie wymieniają dane
o urządzeniach I/O po CAN, bez silnika niezawodności. Jeśli lite działa, winny jest can-lib /
logika startu i będzie można go dokładać krok po kroku.

## Zakres
- **Cele:** przyciski i LED-y (MCP23017), potencjometr, enkoder, LCD działają end-to-end przez CAN.
- **Poza zakresem:** MIDI, EEPROM, ACK/retransmisje, handshake (MASTER/SLAVE/SYSTEM_READY), heartbeat, can-lib.
- **Porażka mimo „działania”:** kod znowu rozrośnie się w mini-protokół; logi blokujące pętlę.

## Podejścia
- **A. Bez can-lib (wybrane przez użytkownika)** – prosty protokół jak w CAN-Ping-Test. Najmniej ruchomych części.
- B. can-lib bez MIDI/EEPROM/ACK – odrzucone: dalej testuje maszynę stanów biblioteki, główny podejrzany.

## Projekt
- Ten sam szkic, rola wybierana `MODE` w CONFIG (jak teraz). Sterownik MCP2515 jak w Ping-Test:
  polling, **bez filtrów** (odbiór wszystkiego, filtrowanie po ID w kodzie).
- Zworki D6–D9 tylko odczytywane i wypisywane na Serial (weryfikacja okablowania), nie decydują o roli.
- Ramki (standardowe 11-bit, DLC 4):

| ID | Kierunek | Dane |
|---|---|---|
| `0x110` | LOGIC → MASTER | `[kind, dev, lo, hi]` kind: 1 = przycisk (0/1), 2 = potencjometr (0–1023), 3 = licznik enkodera (u16) |
| `0x201` | MASTER → LOGIC | `[dev, on, 0, 0]` – LED |
| `0x202` | MASTER → PRESENTATION | `[dev, lo, hi, 0]` – dev 1 = żaluzja (0–1023), 2 = crescendo (0–127) |

- **LOGIC:** debounce przycisków GPA0–1, wysyła przy zmianie; potencjometr przy zmianie ≥ 3;
  enkoder (PCINT, jak teraz) przy zmianie, max co 20 ms. Dodatkowo **co 500 ms pełny stan**
  (zastępuje ACK – zgubioną ramkę leczy następna). Odbiera `0x201` → OLATB (active-low).
  `Wire.setWireTimeout()` żeby I2C nie zawiesił pętli.
- **MASTER:** wciśnięcie przycisku przełącza rejestr → `0x201`; potencjometr → `0x202` dev 1;
  różnica licznika enkodera → stopień crescendo 0–127 → `0x202` dev 2. Co 500 ms ponawia stan LED i prezentacji.
- **PRESENTATION:** LCD: wiersz żaluzji (pasek + %), wiersz crescendo, licznik odebranych ramek i czas od ostatniej.
- **Serial (115200):** każdy węzeł wypisuje krótkie linie TX/RX, ale ograniczone (zmiany + podsumowanie co 1 s), żeby nie blokować pętli.
- Usuwamy: `CAN-MIDI-Organ-Test-CAN.*` w obecnej postaci (zastąpiony lekkim sterownikiem), `#define PIN 1` z `.ino`, EEPROM, MIDI.

## Moje decyzje (do sprawdzenia)
- Rola z `MODE`, nie ze zworek.
- Okresowe odświeżanie 500 ms zamiast ACK.
- Pliki `.ino`/`*-MASTER/LOGIC/PRESENTATION.cpp` zostają (przepisane), can-lib w repo nietknięta.
