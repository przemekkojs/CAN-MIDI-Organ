# CAN-MIDI-Organ-Test: diagnostyka + cięcie ruchu Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Zobaczyć w liczbach, dlaczego trzy MCU zwalniają (diagnostyka pod `SERIAL_DEBUG`), obciąć zbędny ruch na CAN (za flagami) i naprawić niewykryty szybki restart LOGIC.

**Architecture:** Nowy moduł `DIAG` (bufor kołowy + nieblokujący `Serial`, liczniki okna 1 s, CSV) kompilowany tylko przy `SERIAL_DEBUG 1`; sterownik MCP2515 dostaje próbkowanie TEC/REC/EFLG/CANINTF/TXBnCTRL. Czyste funkcje (kwantyzacja żaluzji, skala paska) w `UTIL.h` z testami `static_assert` (brak kompilatora hosta - testy wykonuje avr-gcc przy kompilacji). Protokół: nowa ramka `ID_POTS`, heartbeat z `boot_id`.

**Tech Stack:** Arduino Nano (ATmega328P), MCP2515, MCP23017, LiquidCrystal_I2C, arduino-cli (z Arduino IDE), avr-gcc C++11.

**Spec:** `docs/superpowers/specs/2026-11-28-can-test-diag-design.md`

## Global Constraints

- `SERIAL_DEBUG` w CONFIG zostaje **0** (domyślnie); przy 0 kod diagnostyki nie trafia do binarki.
- Serial nigdy nie blokuje pętli (zapis tylko do `Serial.availableForWrite()`); 115200 bd.
- Bufor diag `DIAG_BUF_SIZE` = 320 B; linia nieprzyjęta w całości = odrzucona i policzona (`drop`).
- Flagi: `DISP_ON_CHANGE` (domyślnie 1), `POT_BITS` (domyślnie 7; 10 = dotychczasowa dokładność), `DISPLAY_MIN_MS` 50, `DISP_KEEPALIVE_MS` 1000, `POT_THRESHOLD` 3, `ANALOG_PERIOD_MS` 20.
- Nowe ID: `ID_POTS` 0x111 `[sw1, sw2]` (1 bajt każda dla `POT_BITS <= 8`, inaczej 2 bajty lo/hi), L->M. `ID_ANALOG` 0x110 tylko kind 3 (licznik crescendo); `ANALOG_SWELL1/2` usunięte.
- Heartbeat: `[rola, boot_lo, boot_hi]`; `boot_id` losowy 16-bit z startu.
- Każda rola MUSI się kompilować: `MODE` 77 (M), 76 (L), 80 (P), każda z `SERIAL_DEBUG` 0 i 1.
- Kompilacja: `arduino-cli` = `D:\Program Files\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe`, FQBN `arduino:avr:nano:cpu=atmega328`, szkic `CAN-MIDI-Organ-Test`.
- Commity wyłącznie na gałęzi roboczej (nie na `main`), każdy kończy się linią `Co-Authored-By: Claude Sonnet 5.5 <noreply@anthropic.com>`.

## Review Focus

- Drgania surowego ADC na granicy kubełka nie mogą przestawiać wartości (`pot_quant` stabilne): test w Task 1.
- `POT_BITS 10` musi dawać dotychczasowe zachowanie progu (zmiana przy `|d| >= POT_THRESHOLD`) i osiągać 0 oraz 1023: test w Task 1.
- Heartbeat bez bajtów `boot` (len 1, stary firmware) nie może wywracać mastera ani wywoływać fałszywych restartów: Task 3/5.
- Zmiana samego DISP_B (bez DISP_A) musi odświeżyć ekran; keepalive 1 s odtwarza ekran po restarcie PRES: Task 5/6.
- Pełny `Serial` (nikt nie czyta portu) nie może zatrzymać pętli, tylko zwiększać `drop`: Task 2.

---

### Task 1: Gałąź, skrypt budowania, CONFIG i czyste funkcje (UTIL)

**Files:**
- Create: `tools/build-check.ps1`, `CAN-MIDI-Organ-Test/CAN-MIDI-Organ-Test-UTIL.h`
- Modify: `CAN-MIDI-Organ-Test/CAN-MIDI-Organ-Test-CONFIG.h`

**Interfaces:**
- Produces (UTIL.h, `constexpr`, C++11 - jedno `return`):
  `uint16_t pot_max(uint8_t bits)` = `(1<<bits)-1`;
  `int16_t pot_quant(int16_t raw, int16_t q_prev, uint8_t bits, uint8_t h)`;
  `uint8_t bar_scale(uint16_t v, uint16_t max)` = `(v*BAR_MAX + max/2)/max`;
  `uint16_t pot_invert(uint16_t v, uint16_t max)` = `max - v`.
- Produces (CONFIG): `#ifndef SERIAL_DEBUG` -> `#define SERIAL_DEBUG 0`; `DISP_ON_CHANGE`, `DISPLAY_MIN_MS`, `DISP_KEEPALIVE_MS`, `POT_BITS`, `ID_POTS`, `DIAG_BUF_SIZE` (każde w `#ifndef`, wartości z Global Constraints). `ANALOG_SWELL1/2` zostają do Task 4.

`pot_quant`: `raw` 0-1023 z ADC, `q_prev` ostatnia wysłana (-1 = brak: wynik `raw >> (10-bits)`); `raw == 0` -> 0, `raw >= 1023` -> `pot_max(bits)`; inaczej kubełek `[lo, hi]` = `[q_prev<<s, lo+(1<<s)-1]`, `s = 10-bits`: gdy `raw + h <= lo` lub `raw >= hi + h` wynik `raw >> s`, w przeciwnym razie `q_prev`.

- [ ] **Step 1: Gałąź i pomiar bazowy.** `git switch -c test-diag`. W CONFIG zamień `#define SERIAL_DEBUG 0` na wersję w `#ifndef`. Napisz `tools/build-check.ps1` (parametry: brak): dla `MODE` w {77,76,80} i `SERIAL_DEBUG` w {0,1} woła arduino-cli `compile --fqbn arduino:avr:nano:cpu=atmega328 --build-property "compiler.cpp.extra_flags=-DMODE=<m> -DSERIAL_DEBUG=<d>" CAN-MIDI-Organ-Test`, wypisuje wiersz `rola dbg flash ram`, kończy kodem != 0 przy pierwszym błędzie.
- [ ] **Step 2: Uruchom** `powershell -File tools/build-check.ps1` (z katalogu repozytorium). Expected: 6 wierszy bez błędów. **Zapisz tę tabelę rozmiarów** (baseline do Task 7).
- [ ] **Step 3: Napisz testy.** Utwórz `UTIL.h` zawierający na końcu tylko `static_assert`y, dołączony na końcu CONFIG (`#include "CAN-MIDI-Organ-Test-UTIL.h"` po definicji `BAR_MAX`):
  `pot_quant(100,12,7,3)==12`, `(93,12,7,3)==11`, `(106,12,7,3)==13`, `(105,12,7,3)==12`, `(0,1,7,3)==0`, `(1023,126,7,3)==127`, `(500,-1,7,3)==62`;
  jitter na granicy: `pot_quant(96,12,7,3)==12`, `(95,12,7,3)==12`, `(94,12,7,3)==12` (granica kubełka 12 to 96..103, dolny próg zmiany `raw <= 93`);
  10 bitów: `pot_quant(498,498,10,3)==498`, `(500,498,10,3)==498`, `(501,498,10,3)==501`, `(495,498,10,3)==495`, `(496,498,10,3)==498`, `(0,5,10,3)==0`, `(1023,5,10,3)==1023`;
  `bar_scale(0,127)==0`, `(127,127)==120`, `(1023,1023)==120`, `(512,1023)==60`; `pot_invert(0,127)==127`.
- [ ] **Step 4: Uruchom skrypt - ma się NIE skompilować** (brak definicji funkcji). Expected: błąd `pot_quant was not declared`.
- [ ] **Step 5: Zaimplementuj** cztery funkcje nad `static_assert`ami (pomocnik `constexpr` dozwolony).
- [ ] **Step 6: Uruchom skrypt.** Expected: 6 wierszy, rozmiary takie same jak baseline (±0).
- [ ] **Step 7: Commit** `feat(test): flaga SERIAL_DEBUG przez -D, czyste funkcje UTIL ze static_assert, skrypt build-check`.

### Task 2: Moduł DIAG

**Files:**
- Create: `CAN-MIDI-Organ-Test/CAN-MIDI-Organ-Test-DIAG.h`, `CAN-MIDI-Organ-Test/CAN-MIDI-Organ-Test-DIAG.cpp`
- Modify: `CAN-MIDI-Organ-Test/CAN-MIDI-Organ-Test-CONFIG.h` (dołącz DIAG.h na samym końcu)

**Interfaces:**
- Consumes: `MODE`, `SERIAL_DEBUG`, `DIAG_BUF_SIZE`, `SERIAL_BAUD`; z Task 3: `can_diag_window()` (poniżej).
- Produces (DIAG.h; przy `SERIAL_DEBUG 0` wszystkie makra = `do {} while (0)`, a `DIAG_SEC(s, stmt)` = `stmt`):
  `DIAG_BEGIN(role)`, `DIAG_LOOP(now)`, `DIAG_EVENT(code, a, b)` (`code` = `F("...")`), `DIAG_COUNT(c)`, `DIAG_MAX(m, v)`, `DIAG_AVG(a, v)`, `DIAG_SEC(s, stmt)`, `DIAG_FRAME(id)`.
  Funkcje (tylko przy 1): `void diag_begin(char role)`, `void diag_loop(uint32_t now)`, `void diag_event(const __FlashStringHelper*, int32_t, int32_t)`, `void diag_count(diag_c_t, uint16_t n = 1)`, `void diag_max(diag_m_t, uint32_t)`, `void diag_avg(diag_a_t, uint32_t)`, `void diag_sec_add(diag_s_t, uint32_t us)`, `void diag_frame(uint16_t can_id)`.
  Enumy (okno 1 s, zerowane po emisji): `diag_s_t { DS_CAN, DS_BUS, DS_AN, DS_COUNT }`; `diag_a_t { DA_ACK, DA_COUNT }` (suma+n, wypis średniej); `diag_m_t { DM_ACK_MS, DM_I2C_US, DM_HB_GAP_L, DM_HB_GAP_P, DM_DISP_GAP, DM_REND_US, DM_COUNT }`; `diag_c_t { DC_IN_RAW, DC_IN_ACC, DC_IN_TX, DC_IN_RETRY, DC_IN_TMO, DC_POT_EV, DC_POT_TX, DC_ENC_STEPS, DC_ENC_BAD, DC_ENC_TX, DC_I2C_ERR, DC_WIRE_TO, DC_IN_NEW, DC_IN_DUP, DC_OUT_TX, DC_OUT_RETRY, DC_OUT_TMO, DC_CR_STEPS, DC_DISP_TX, DC_DISP_SKIP, DC_LOST, DC_BACK, DC_RESTART, DC_DISP_RX, DC_REND, DC_CHARS, DC_COUNT }`.
  Mapowanie ID -> kolumna `f_*` (`diag_frame`): 0x100 `in`, 0x101 `inack`, 0x102 `outset`, 0x103 `outack`, 0x110 `an`, 0x111 `pots`, 0x200 `da`, 0x201 `db`, 0x700-0x70F `hb` (liczy tx i rx razem). Dodaj `ID_POTS` do CONFIG tu, jeśli nie ma.
- Consumes z CAN (Task 3), deklaracja w `CAN.h` pod `#if SERIAL_DEBUG`: `struct can_diag_t { uint8_t tec, rec, eflg; uint16_t err_ev, txerr, mloa; uint16_t tx_stuck_ms; uint8_t rxq; }; void can_diag_window(can_diag_t *out);` (zwraca i zeruje okno; `tec`/`rec` = maksimum z okna).

**Format wyjścia** (kolumny dokładnie w tej kolejności; nagłówki wypisz na starcie jako `# D: ...` i `# R: ...`):
`D,ms,role,loops,lp_avg,lp_max,ram_min,tec,rec,eflg,err_ev,txerr,mloa,tx_stuck,tx,busy,rx,ovr,rxq_max,cpu_can,cpu_bus,cpu_an,mx_can,mx_bus,mx_an,f_in,f_inack,f_outset,f_outack,f_an,f_pots,f_da,f_db,f_hb,drop`
(`lp_*` µs; `cpu_*` suma ms w oknie; `mx_*` max µs; `tx,busy,rx,ovr` narastająco z `can_tx_count/busy/rx_count/rx_ovr`; `eflg` hex; reszta okno.)
`R,` (po `D` w tej samej sekundzie), zależnie od roli:
- L: `in_raw,in_acc,in_tx,in_retry,in_tmo,ack_avg,ack_max,pot_ev,pot_tx,enc_steps,enc_bad,enc_tx,i2c_err,wire_to,i2c_max`
- M: `in_new,in_dup,out_tx,out_retry,out_tmo,ack_avg,ack_max,cr_steps,disp_tx,disp_skip,lost,back,restart,hb_gap_l,hb_gap_p`
- P: `disp_rx,gap_max,rend,chars,rend_max,i2c_err,wire_to`
Zdarzenia: `E,<ms>,<rola>,<kod>,<a>,<b>`.

- [ ] **Step 1: Szkielet i kompilacja.** Utwórz DIAG.h z makrami i enumami (przy 0 puste) oraz DIAG.cpp otoczony `#if SERIAL_DEBUG`; uruchom `build-check.ps1`. Expected: 6 wierszy OK; rozmiary przy `SERIAL_DEBUG 0` identyczne z baseline.
- [ ] **Step 2: Zaimplementuj `diag_begin`**: `Serial.begin`, nagłówki, zdarzenie `RST` z `MCUSR` (a = wartość, potem wyzeruj `MCUSR`; na bootloaderze kasującym rejestr wynik może być 0 - zostaw komentarz).
- [ ] **Step 3: Bufor kołowy `DIAG_BUF_SIZE` i `static void diag_pump()`**: zapis `min(Serial.availableForWrite(), zajęte)` bajtów, bez czekania. Linia (D, R albo E) budowana do tymczasowego bufora i wstawiana do kołowego tylko w całości; brak miejsca -> `dg_drop++`. Liczby wypisuj własną funkcją (bez `printf`/`String`).
- [ ] **Step 4: `diag_loop(now)`**: na każde wywołanie: okres pętli (avg/max µs z `micros()`), `loops++`, próbka wolnego RAM (`__brkval`/`__heap_start`, minimum nigdy nie rośnie; próbkuj też w `diag_frame`), `diag_pump()`; co 1000 ms: pobierz `can_diag_window()`, zbuduj linie D i R, wyzeruj okno.
- [ ] **Step 5: Reszta API** (`diag_count/max/avg/sec_add/frame/event`) zgodnie z Interfaces; `diag_avg` wypisuje `sum/n` (0 gdy n=0).
- [ ] **Step 6: Uruchom** `build-check.ps1`. Expected: 6 wierszy OK. Przy `SERIAL_DEBUG 1` zanotuj wzrost RAM (limit: wolny RAM nie spada poniżej ~300 B na żadnej roli - sprawdzane w Task 7).
- [ ] **Step 7: Commit** `feat(test): moduł DIAG (nieblokujące logowanie CSV pod SERIAL_DEBUG)`.

### Task 3: Sterownik CAN - diagnostyka i heartbeat z boot_id

**Files:**
- Modify: `CAN-MIDI-Organ-Test/CAN-MIDI-Organ-Test-CAN.h`, `CAN-MIDI-Organ-Test/CAN-MIDI-Organ-Test-CAN.cpp`

**Interfaces:**
- Consumes: `DIAG_FRAME`, `DIAG_COUNT`, makra z Task 2.
- Produces: `uint16_t can_boot_id();` (zawsze, losowa 16-bitowa wartość ustalana raz przy pierwszym wywołaniu/`can_begin`: `micros() ^ (analogRead(A2) << 5) ^ (analogRead(A3) << 9)`); `can_heartbeat(now, role)` wysyła `[role, boot_lo, boot_hi]` (3 bajty); `can_diag_window()` (pod `SERIAL_DEBUG`, struktura z Task 2); `void can_diag_tick(uint32_t now)` wołane z `diag_loop` co 10 ms.

- [ ] **Step 1: `can_diag_tick`**: TEC (0x1C), REC (0x1D) -> maksimum okna; `TXBnCTRL` (0x30/0x40/0x50): bity TXERR 0x10 i MLOA 0x20 -> `txerr`/`mloa`, `TXREQ` 0x08 ciągle ustawiony -> `tx_stuck_ms` = najdłuższy czas w oknie; `CANINTF` (0x2C): bity ERRIF 0x20 i MERRF 0x80 liczone w `err_ev` i kasowane **instrukcją BIT MODIFY (0x05, reg, maska, 0)**, nie zapisem całego rejestru (nie wolno zgubić RX0IF/RX1IF).
- [ ] **Step 2: `can_check_overflow()`** akumuluje OR całego `EFLG` w oknie (`eflg`); `rxq` w `can_diag_t` = największa liczba ramek zwróconych przez `can_rx` pod rząd w oknie (licznik zerowany, gdy `can_rx` zwróci false).
- [ ] **Step 3: `DIAG_FRAME(id)`** po udanym `can_tx` i po udanym `can_rx` (nie przy `busy`).
- [ ] **Step 4: `boot_id` i heartbeat** (nie pod `SERIAL_DEBUG`).
- [ ] **Step 5: Uruchom** `build-check.ps1`. Expected: 6 wierszy OK.
- [ ] **Step 6: Commit** `feat(test): diagnostyka MCP2515 (TEC/REC/EFLG/CANINTF/TXBnCTRL), heartbeat z boot_id`.

### Task 4: LOGIC - logowanie DIAG, kwantyzacja żaluzji, ramka POTS

**Files:**
- Modify: `CAN-MIDI-Organ-Test/CAN-MIDI-Organ_Test-LOGIC.cpp`, `CAN-MIDI-Organ-Test/CAN-MIDI-Organ-Test-CONFIG.h` (usuń `ANALOG_SWELL1/2`, `POT_THRESHOLD` zostaje)

**Interfaces:**
- Consumes: `pot_quant`, `pot_max` (Task 1), DIAG (Task 2), `ID_POTS`, `POT_BITS`.
- Produces: ramka `ID_POTS` `[sw1, sw2]` jak w Global Constraints; `ID_ANALOG` tylko kind 3.

- [ ] **Step 1: Żaluzje.** W `poll_analog`: co 5 ms `analogRead` obu pinów, `pot_q[i] = pot_quant(raw, pot_q[i], POT_BITS, POT_THRESHOLD)` (start -1); gdy któraś `pot_q[i] != pot_sent[i]` i minęło `ANALOG_PERIOD_MS` od ostatniej ramki -> jedna ramka `ID_POTS` z oboma aktualnymi wartościami (długość 2 lub 4 zależnie od `POT_BITS > 8`), potem `pot_sent = pot_q`. Pierwsza próbka też wysyła. Usuń kind 1-2.
- [ ] **Step 2: Metryki** (`DIAG_*`): `DC_IN_RAW` przy zmianie surowych wejść, `DC_IN_ACC` po debounce, `DC_IN_TX`/`DC_IN_RETRY`/`DC_IN_TMO`, opóźnienie ACK (od pierwszego wysłania stanu do pasującego `IN_ACK`) -> `DIAG_AVG(DA_ACK, ms)` i `DIAG_MAX(DM_ACK_MS, ms)`; `DC_POT_EV` przy zmianie `pot_q`, `DC_POT_TX`; `DC_ENC_STEPS` przy zmianie licznika, `DC_ENC_BAD` gdy `enc_poll` widzi zmianę stanu z wpisem 0 w tablicy przejść, `DC_ENC_TX`; I2C: `DC_I2C_ERR` przy `i2c_err != 0`, `DC_WIRE_TO` gdy `Wire.getWireTimeoutFlag()` (potem `clearWireTimeoutFlag()`), `DIAG_MAX(DM_I2C_US, czas operacji MCP)`.
- [ ] **Step 3: Sekcje i pętla.** `DIAG_LOOP(now)` jako pierwsza instrukcja `loop_LOGIC`; `DIAG_SEC(DS_CAN, ...)` wokół `handle_rx`, `can_check_overflow`, `can_heartbeat`; `DS_BUS` wokół `poll_inputs`+`retry_inputs`; `DS_AN` wokół `poll_analog`. W `setup_LOGIC` `DIAG_BEGIN('L')` zamiast `DBG_BEGIN`; zdarzenie `DIAG_EVENT(F("START"), TEST_MCP_I2C_ADDR, i2c_err)` po inicjalizacji MCP.
- [ ] **Step 3b:** Usuń wszystkie `DBG_*` i blok podsumowania `SUMMARY_MS` z LOGIC (zastępuje je diag).
- [ ] **Step 4: Uruchom** `build-check.ps1`. Expected: 6 wierszy OK; `grep -n DBG_ CAN-MIDI-Organ-Test/CAN-MIDI-Organ_Test-LOGIC.cpp` puste.
- [ ] **Step 5: Commit** `feat(test): LOGIC - DIAG, kwantyzacja żaluzji, ramka POTS`.

### Task 5: MASTER - DIAG, POTS, DISP na zmianę, wykrywanie restartu

**Files:**
- Modify: `CAN-MIDI-Organ-Test/CAN-MIDI-Organ_Test-MASTER.cpp`

**Interfaces:**
- Consumes: `pot_max`, `pot_invert`, `bar_scale`, `can_boot_id` format w heartbeat (Task 3), DIAG, flagi `DISP_ON_CHANGE`, `DISPLAY_MIN_MS`, `DISP_KEEPALIVE_MS`.
- Produces: `static void maybe_send_display(uint32_t now)`, `static void logic_resync()`.

- [ ] **Step 1: POTS.** `swell[2]` przechowuje wartość w skali `pot_max(POT_BITS)`; `on_analog` zostaje tylko dla kind 3; nowa obsługa `ID_POTS` (dla `POT_BITS > 8` wymaga `len >= 4`, inaczej `len >= 2`; wartości > `pot_max` ignoruj). `send_display`: `s = sw_inv ? pot_invert(swell, max) : swell`, pasek `bar_scale(s, max)`.
- [ ] **Step 2: DISP.** `maybe_send_display(now)` wołane co pętlę. `DISP_ON_CHANGE 0`: dotychczasowe wysyłanie co `DISPLAY_MS`. `DISP_ON_CHANGE 1`: wyślij **obie** ramki, gdy (dane różnią się od ostatnio wysłanych **i** minęło `DISPLAY_MIN_MS`) lub minęło `DISP_KEEPALIVE_MS` od ostatniej wysyłki; w przeciwnym razie `DC_DISP_SKIP`. Wysłane -> `DC_DISP_TX`.
- [ ] **Step 3: Restart.** `node_t` dostaje `uint16_t boot; bool boot_valid;`. `on_heartbeat`: gdy `len >= 3`, a `boot_valid && boot != f.boot` -> `DC_RESTART`, zdarzenie `RESTART`, ta sama obsługa co BACK (`alive` ustaw true); pierwszy heartbeat tylko zapamiętuje `boot`. Heartbeat z `len == 1` ignoruje pole `boot`. `logic_resync()` (wołane przy BACK i RESTART LOGIC): `enc_valid = false`, `in_bits[w] = 0` i wyczyszczenie bitu `in_seq_valid` dla `w < LOGIC_WORDS`, `out_request(w, out_target(w))`. Dla PRES tylko log zdarzenia.
- [ ] **Step 4: Metryki** (`DIAG_*`): `DC_IN_NEW`/`DC_IN_DUP`, `DC_OUT_TX`/`DC_OUT_RETRY`/`DC_OUT_TMO`, opóźnienie ACK wyjść (`DA_ACK`, `DM_ACK_MS`), `DC_CR_STEPS` przy każdym kroku `cresc_midi`, `DC_LOST`/`DC_BACK`, `DM_HB_GAP_L/P` = `now - t_seen` poprzedniego heartbeatu. Sekcje: `DS_CAN` wokół pętli odbioru + `can_check_overflow` + `can_heartbeat`; `DS_AN` wokół `poll_local`; `DS_BUS` puste. `DIAG_LOOP(now)` pierwsza w `loop_MASTER`, `DIAG_BEGIN('M')` w setup.
- [ ] **Step 5:** Usuń `DBG_*` i podsumowanie `SUMMARY_MS` z MASTER.
- [ ] **Step 6: Uruchom** `build-check.ps1`. Expected: 6 wierszy OK; brak `DBG_` w pliku.
- [ ] **Step 7: Commit** `feat(test): MASTER - DIAG, POTS, DISP na zmianę z keepalive, wykrywanie restartu LOGIC`.

### Task 6: PRESENTATION - DIAG i render po dowolnej ramce

**Files:**
- Modify: `CAN-MIDI-Organ-Test/CAN-MIDI-Organ_Test-PRESENTATION.cpp`

**Interfaces:**
- Consumes: DIAG (Task 2). Produces: `static uint8_t disp_a[6]` (ostatnia DISP_A) i render wołany po DISP_A **i** po DISP_B.

- [ ] **Step 1: Render po obu ramkach.** Zapamiętaj ostatnie dane DISP_A w `disp_a`; DISP_B kopiuje `combo_hdr` i też wywołuje `render(disp_a)`, o ile już była DISP_A. `state=1` i `t_last_rx` aktualizują obie ramki (keepalive mastera = 1 s, `NO_DATA_MS` 2000).
- [ ] **Step 2: Metryki:** `DC_DISP_RX`, `DM_DISP_GAP` (ms od poprzedniego DISP_A), `DC_REND`, `DC_CHARS` (znaki faktycznie wysłane w `flush`), `DM_REND_US` (render+flush), `DC_I2C_ERR`/`DC_WIRE_TO` (`getWireTimeoutFlag` jak w LOGIC). `DS_CAN` wokół odbioru, `DS_BUS` wokół `render`/`show_message`. `DIAG_LOOP(now)` pierwsza w `loop_PRESENTATION`, `DIAG_BEGIN('P')` w setup; usuń `DBG_*` i podsumowanie.
- [ ] **Step 3: Uruchom** `build-check.ps1`. Expected: 6 wierszy OK; brak `DBG_`.
- [ ] **Step 4: Commit** `feat(test): PRESENTATION - DIAG, render po DISP_A i DISP_B`.

### Task 7: Sprzątanie, README, weryfikacja końcowa

**Files:**
- Modify: `CAN-MIDI-Organ-Test/CAN-MIDI-Organ-Test-CONFIG.h` (usuń `DBG_*`, `SUMMARY_MS`), `README.md` (sekcja 3.4.4)

- [ ] **Step 1:** Usuń z CONFIG makra `DBG_BEGIN/PRINT/PRINTLN` i `SUMMARY_MS`; `grep -rn "DBG_\|SUMMARY_MS" CAN-MIDI-Organ-Test` ma być puste.
- [ ] **Step 2: README**: tabela ramek (0x110 tylko crescendo, nowa 0x111 POTS, DISP na zmianę + keepalive 1 s, heartbeat z `boot_id`), opis flag `DISP_ON_CHANGE`/`POT_BITS`, opis diagnostyki (`SERIAL_DEBUG`, linie `D`/`R`/`E`, jak przechwycić: terminal z logowaniem 115200, osobno każde Nano, zalecenie baseline `DISP_ON_CHANGE 0` + `POT_BITS 10` vs domyślne) i jak czytać TEC/REC/`tx_stuck`/`ovr`.
- [ ] **Step 3: Weryfikacja:** `build-check.ps1` - 6 wierszy OK. Porównaj z baseline z Task 1: przy `SERIAL_DEBUG 0` flash/RAM różnią się tylko o logikę zmian (POTS, boot_id, keepalive); przy `SERIAL_DEBUG 1` zanotuj wolny RAM = 2048 - `ram` na każdej roli (cel: >= ~300 B zapasu; jeśli mniej, zmniejsz `DIAG_BUF_SIZE` do 256 i odnotuj).
- [ ] **Step 4: Lista testów ręcznych dla użytkownika** (w odpowiedzi końcowej, nie w kodzie): (a) baseline vs cięcia przy kręceniu potencjometrami - porównaj `tec/rec/eflg/ovr/lp_max`; (b) reset LOGIC < 3 s przy zapalonej diodzie - dioda wraca, brak "przyklejonego" przycisku; (c) reset PRES - ekran wraca w <= 1 s; (d) `SERIAL_DEBUG 1` bez otwartego monitora portu - urządzenie działa normalnie, rośnie tylko `drop`.
- [ ] **Step 5: Commit** `docs: README - diagnostyka, POTS, DISP na zmianę, boot_id; usunięcie DBG_`.
