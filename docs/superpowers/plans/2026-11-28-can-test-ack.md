# CAN-MIDI-Organ-Test: protokół z potwierdzeniami - plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Zastąpić protokół lite (powtórki + odświeżanie) protokołem: rejestry z ACK i ponawianiem (master źródłem prawdy), dane ciągłe cyklicznie bez ACK, heartbeat, filtry sprzętowe.

**Architecture:** Trzy role w jednym szkicu (`MODE` M/L/P), sterownik MCP2515 w `-CAN.cpp`, polling bez przerwań. Każda rola w swoim pliku `.cpp`.

**Tech Stack:** Arduino Nano, MCP2515 (SPI, polling), MCP23017 + LCD przez Wire, arduino-cli.

**Spec:** docs/superpowers/specs/2026-11-28-can-test-ack-design.md

## Global Constraints

- Bez MIDI, EEPROM, CAN-lib, bez przerwań w kodzie projektu.
- Ramki standardowe 11-bit; ID: BTN_EVT 0x100, BTN_ACK 0x101, REG_SET 0x102, REG_ACK 0x103, ANALOG 0x110, DISPLAY 0x200, HEARTBEAT 0x700+adres.
- Ponawianie co 25 ms, max 20 prób, potem log `TIMEOUT`.
- ANALOG przy zmianie, najwyżej co 20 ms na rodzaj; DISPLAY co 100 ms; heartbeat co 1000 ms; master `LOST` po 3000 ms ciszy.
- Test = kompilacja każdej roli bez błędów i ostrzeżeń w kodzie projektu:
  `arduino-cli compile -b arduino:avr:nano --build-property "compiler.cpp.extra_flags=-DMODE=77|76|80" CAN-MIDI-Organ-Test`
  (arduino-cli: `"/d/Program Files/Arduino IDE/resources/app/lib/backend/resources/arduino-cli.exe"`), plus test na sprzęcie przez użytkownika.

## Review Focus

- Zgubiony BTN_ACK: ponowienie z tym samym `seq` nie może przełączyć rejestru drugi raz.
- Restart LOGIC przy działającym masterze: diody muszą wrócić (REG_SET po `BACK`), pierwsze wciśnięcie nie może być zgubione jako duplikat.
- Restart mastera: rejestry startują jako 0, LOGIC dostaje REG_SET przy pierwszym heartbeat.
- Enkoder przy krańcach 0/127: kręcenie dalej nie może przesunąć zera.
- Filtry: master musi przyjmować heartbeat z dowolnego adresu 0-15.

---

### Task 1: Konfiguracja i sterownik CAN (ID, filtry)

**Files:** Modify `CAN-MIDI-Organ-Test/CAN-MIDI-Organ-Test-CONFIG.h`, `-CAN.h`, `-CAN.cpp`

**Produces:**
- Stałe `ID_BTN_EVT, ID_BTN_ACK, ID_REG_SET, ID_REG_ACK, ID_ANALOG, ID_DISPLAY, ID_HEARTBEAT_BASE`, `ANALOG_SWELL 1`, `ANALOG_CRESC 2`, `RETRY_MS 25`, `RETRY_MAX 20`, `ANALOG_PERIOD_MS 20`, `DISPLAY_MS 100`, `HEARTBEAT_MS 1000`, `LOST_MS 3000`; usunięte stałe lite (ID_LOGIC_STATE, ID_LED_SET, ID_PRES_SET, KIND_*, BURST_*, REFRESH_MS).
- `bool can_begin(uint16_t mask0, uint16_t f0, uint16_t f1, uint16_t mask1, uint16_t f2, uint16_t f3, uint16_t f4, uint16_t f5)` - filtry standardowe RXB0 (RXF0-1, RXM0) i RXB1 (RXF2-5, RXM1), RXBnCTRL z włączonymi filtrami (RXM=00) i rollover.
- `void can_heartbeat(uint32_t now, uint8_t role)` - wysyła co HEARTBEAT_MS ramkę `ID_HEARTBEAT_BASE + read_jumper_address()`.

- [ ] Step 1: zmień pliki zgodnie z Produces.
- [ ] Step 2: kompilacja M/L/P - oczekiwane błędy tylko w plikach ról (stare stałe) - potwierdza, że sterownik się kompiluje.
- [ ] Step 3: commit razem z Task 2-4 (role muszą się kompilować).

### Task 2: LOGIC

**Files:** Modify `CAN-MIDI-Organ_Test-LOGIC.cpp`

Filtry: RXB0 mask 0x7FF f 0x101/0x102; RXB1 mask 0x7FF f 0x101/0x102/0x101/0x102.
- Przyciski: zbocze wciśnięcia po debounce -> `seq[dev]++` (start z `micros()`), pending; wysyłka BTN_EVT [dev, seq] od razu i co RETRY_MS do BTN_ACK z pasującym dev/seq lub RETRY_MAX (`L TIMEOUT BTN n`).
- BTN_ACK / REG_SET: ustaw LED `on` (OLATB active-low). REG_SET -> odeślij REG_ACK [dev, seq, on] (na każdą ramkę, także duplikat).
- Crescendo: `cresc` 0-127 w LOGIC, enkoder +/-1 na ząbek z obcięciem. ANALOG cresc i swell przy zmianie (pot próg 3), max co 20 ms na rodzaj.
- `can_heartbeat(now, 'L')`; podsumowanie Serial co 1 s (btn, led, pot, cresc, tx, busy, rx, ovr, i2c_err).

### Task 3: MASTER

**Files:** Modify `CAN-MIDI-Organ_Test-MASTER.cpp`

Filtry: RXB0 mask 0x7FC f 0x100 (0x100-0x103) / 0x110; RXB1 mask 0x7F0 f 0x700 x4.
- BTN_EVT: `seq != last_seq[dev]` (lub pierwszy) -> `regs ^= bit`, log; zawsze BTN_ACK [dev, seq, on].
- REG_SET: kolejka pending per dev (seq, wartość, próby), ponawianie co RETRY_MS, `regs` zmienia się dopiero po REG_ACK z pasującym seq; RETRY_MAX -> `M TIMEOUT REG n`.
- Heartbeat: śledzenie LOGIC (adres 1) i PRES (adres 2); `M LOST x` / `M BACK x`; przy pierwszym/powrocie LOGIC - REG_SET dla wszystkich rejestrów z bieżącym `regs` (seq nowy).
  Uwaga: REG_SET przy resync nie zmienia stanu - master już ma ten stan; po ACK `regs` bez zmian.
- ANALOG -> `swell`/`cresc` (wartość bezwzględna, walidacja zakresu).
- DISPLAY co 100 ms [swell lo, hi, cresc, regs]; `can_heartbeat(now,'M')`; podsumowanie co 1 s.

### Task 4: PRESENTATION + README

**Files:** Modify `CAN-MIDI-Organ_Test-PRESENTATION.cpp`, `README.md` (uwagi w tabeli okablowania)

Filtry: oba bufory mask 0x7FF f 0x200.
- DISPLAY -> swell/cresc/regs, rysowanie tylko po odbiorze (wiersze zmienione); wiersz 1 dodatkowo `REG 0:x 1:x`; NO DATA po 2 s; heartbeat; podsumowanie.
- README: MCP23017 wymaga VDD/VSS; SDA/SCL pull-up 4,7 kΩ do 5 V.
- [ ] Kompilacja M/L/P bez błędów -> commit `feat(test): protokół z ACK, heartbeat, filtry`.
