# CAN-MIDI-Organ-Test lite – plan wdrożenia

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Przepisać CAN-MIDI-Organ-Test na lekką wersję bez can-lib, MIDI, EEPROM i ACK.

**Architecture:** Jeden szkic, rola z `MODE`. Wspólny minimalny sterownik MCP2515 (kopia logiki z CAN-Ping-Test, bez filtrów) + trzy pliki ról wymieniające ramki `0x110`/`0x201`/`0x202`, z okresowym odświeżaniem stanu co 500 ms zamiast ACK.

**Tech Stack:** Arduino Nano (ATmega328P), Arduino AVR core 1.8.x, `SPI`, `Wire`, `LiquidCrystal_I2C`.

**Spec:** `docs/superpowers/specs/2026-11-28-can-test-lite-design.md`

## Global Constraints

- Nie dołączać `can-lib.h`, `can-diag-*.h`, `EEPROM.h`; nie wysyłać MIDI.
- MCP2515: 8 MHz, 500 kbit/s, `CNF1=0x00 CNF2=0x90 CNF3=0x02`, `RXB0CTRL=0x64`, `RXB1CTRL=0x60`, polling, CS = D10.
- Ramki standardowe, DLC 4: `0x110` LOGIC→MASTER `[kind, dev, lo, hi]` (kind 1 przycisk, 2 potencjometr 0–1023, 3 licznik enkodera u16); `0x201` MASTER→LOGIC `[dev, on, 0, 0]`; `0x202` MASTER→PRES `[dev, lo, hi, 0]` (dev 1 żaluzja 0–1023, dev 2 crescendo 0–127).
- Pełny stan co 500 ms (`REFRESH_MS 500`). Potencjometr: próg 3. Enkoder: max co 20 ms. Debounce 20 ms.
- Serial 115200; logi tylko przy zmianach + podsumowanie co 1 s. Nic nie może blokować pętli.
- LED active-low (GPB → katoda). Przyciski GPA0–1, wciśnięty = 0. `DEV_LOGIC_REG_COUNT 2`.
- Zworki D6–D9: tylko odczyt i wypis na Serial przy starcie.
- Katalog `CAN-lib/` i `CAN-Ping-Test/` bez zmian.

## Review Focus

- Odłączony/nieodpowiadający MCP23017 → pętla nie wisi (`Wire.setWireTimeout(3000, true)`), log „I2C ERR”, przyciski traktowane jako puszczone.
- MCP2515 nie odpowiada przy starcie → log „CAN INIT FAIL”, ponawianie co 1 s (jak Ping-Test), LCD pokazuje „CAN INIT FAIL”.
- Wszystkie 3 bufory TX zajęte (brak drugiego węzła na magistrali) → `can_tx` zwraca błąd, licznik `busy` w podsumowaniu, brak blokowania.
- Restart jednego węzła w trakcie pracy → w ≤ 500 ms stan LED / LCD znów zgodny (odświeżanie).
- Enkoder zawija się przez 0/65535 → master liczy różnicę `(int16_t)(v - last)`, crescendo zostaje w 0–127.

Testy: brak frameworka testów na AVR. Weryfikacja = kompilacja dla `arduino:avr:nano` w każdym `MODE` + test na sprzęcie wg listy w Task 5.

---

### Task 1: Wspólny sterownik CAN i konfiguracja

**Files:**
- Modify: `CAN-MIDI-Organ-Test/CAN-MIDI-Organ-Test-CONFIG.h` (usunąć MIDI, `TEST_CAN_DEBUG`, `DEV_*` z can-lib; dodać ID ramek i stałe z Global Constraints)
- Modify: `CAN-MIDI-Organ-Test/CAN-MIDI-Organ-Test-CAN.h`, `CAN-MIDI-Organ-Test-CAN.cpp` (przepisać)
- Modify: `CAN-MIDI-Organ-Test/CAN-MIDI-Organ-Test.ino` (usunąć `#define PIN 1` i jego użycia)

**Interfaces – Produces:**
- `struct can_frame_t { uint16_t id; uint8_t len; uint8_t data[8]; };`
- `bool can_begin();` – reset + konfiguracja, `true` = tryb normalny
- `bool can_tx(uint16_t id, const uint8_t *data, uint8_t len);` – `false` = bufory zajęte (zwiększa `can_tx_busy`)
- `bool can_rx(can_frame_t *f);`
- `uint8_t read_jumper_address();` – D6–D9, zwarte = 1
- `extern uint16_t can_tx_count, can_tx_busy, can_rx_count;`
- Stałe: `ID_LOGIC_STATE 0x110`, `ID_LED_SET 0x201`, `ID_PRES_SET 0x202`, `KIND_BUTTON 1`, `KIND_POT 2`, `KIND_ENCODER 3`, `PRES_SWELL 1`, `PRES_CRESC 2`, `REFRESH_MS 500`, `SUMMARY_MS 1000`

- [ ] Step 1: Przepisać pliki wg Interfaces; ciało sterownika jak w `CAN-Ping-Test.ino:58-154` (DLC zmienny zamiast 1).
- [ ] Step 2: Kompilacja się nie uda (role używają starego API) – to oczekiwane, sprawdzane w Task 2–4.
- [ ] Step 3: Commit `refactor(test): lekki sterownik MCP2515 bez can-lib`

### Task 2: LOGIC

**Files:** Modify: `CAN-MIDI-Organ-Test/CAN-MIDI-Organ_Test-LOGIC.cpp`

**Consumes:** Task 1.

- [ ] Step 1: `setup_LOGIC()`: Serial, wypis adresu zworek, `Wire.begin()`, `Wire.setClock(100000)`, `Wire.setWireTimeout(3000, true)`, IODIRA=0xFF, IODIRB=0x00, LED wygaszone (OLATB=0xFF), enkoder PCINT2 D4/D5 (ISR jak obecnie, `LOGIC.cpp:45-54`), `can_begin()` z ponawianiem co 1 s.
- [ ] Step 2: `loop_LOGIC()`: odbiór `ID_LED_SET` → bit w OLATB (active-low, dev < 2); przyciski co 2 ms z debounce → przy zmianie `KIND_BUTTON`; potencjometr co 20 ms przy |Δ| ≥ 3 → `KIND_POT`; enkoder przy zmianie, max co 20 ms → `KIND_ENCODER`; co `REFRESH_MS` wysłać wszystkie (2 przyciski, pot, enkoder); co `SUMMARY_MS` jedna linia: `btn pot enc tx busy rx i2c_err`.
- [ ] Step 3: Kompilacja `MODE 'L'` → bez błędów.
- [ ] Step 4: Commit `feat(test): LOGIC lite`

### Task 3: MASTER

**Files:** Modify: `CAN-MIDI-Organ-Test/CAN-MIDI-Organ_Test-MASTER.cpp`

**Consumes:** Task 1.

- [ ] Step 1: Odbiór `ID_LOGIC_STATE`: przycisk – zbocze wciśnięcia przełącza `regs` bit → natychmiast `ID_LED_SET`; pot → `swell`, `ID_PRES_SET` dev 1; enkoder → pierwsza wartość tylko zapamiętana, potem `cresc += (int16_t)(v - last)` przycięte do 0–127, przy zmianie `ID_PRES_SET` dev 2.
- [ ] Step 2: Co `REFRESH_MS` wysłać stan obu LED i obie wartości prezentacji. Log przy każdej zmianie (`BTN 0 -> REG ON`, `POT 512`, `CRESC 17`) + podsumowanie co `SUMMARY_MS`.
- [ ] Step 3: Kompilacja `MODE 'M'` → bez błędów.
- [ ] Step 4: Commit `feat(test): MASTER lite bez MIDI i EEPROM`

### Task 4: PRESENTATION

**Files:** Modify: `CAN-MIDI-Organ-Test/CAN-MIDI-Organ_Test-PRESENTATION.cpp`

**Consumes:** Task 1.

- [ ] Step 1: LCD 20×4 (`TEST_LCD_I2C_ADDR`): r0 `SWELL [########] 100%` (0–1023), r1 `CRESC 127`, r2 `RX:nnnnn  AGO:nnnnms`, r3 `CAN OK` / `CAN INIT FAIL` / `NO DATA` (brak ramek > 2 s). Rysować najwyżej co 100 ms i tylko zmienione wiersze.
- [ ] Step 2: Kompilacja `MODE 'P'` → bez błędów.
- [ ] Step 3: Commit `feat(test): PRESENTATION lite`

### Task 5: Test na sprzęcie (użytkownik)

- [ ] Wgrać 3× z odpowiednim `MODE`. Oczekiwane: przycisk GPA0/GPA1 przełącza LED GPB0/GPB1; potencjometr zmienia pasek SWELL; enkoder zmienia CRESC; logi mastera pokazują zdarzenia; reset dowolnej płytki → stan wraca w ≤ 0,5 s.
- [ ] Zaktualizować komentarz nagłówkowy w `.ino` (wersja lite, bez can-lib). Commit `docs(test): opis wersji lite`.
