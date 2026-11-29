# CAN-MIDI-Organ-Test: diagnostyka spowolnienia + cięcie ruchu

## Po co

Po dłuższej pracy wszystkie trzy MCU zwalniają (LOGIC gubi przyciski, PRESENTATION
wolniej rysuje, MASTER wolniej przetwarza). Reset LOGIC zwykle pomaga, raz trzeba było
zresetować też MASTERa. Zwalnia szybciej, gdy dużo kręci się potencjometrami.

Obserwacje z kodu: obciążenie magistrali (500 kbit/s) i CPU jest stałe i małe, a nic nie
rośnie w pamięci, więc przepustowość nie tłumaczy *narastającego* spowolnienia. MASTER nie
ma I2C ani LCD, a też zwalniał, więc wspólny jest CAN (SPI + MCP2515). Reset MCU robi
`RESET` kontrolera MCP2515 i zeruje liczniki błędów. **Hipoteza robocza (niesprawdzona):**
narastające TEC/REC -> stan error-passive/bus-off. Obecna diagnostyka nie czyta TEC, REC
ani EFLG, więc tego nie widać. Cel: zobaczyć przyczynę w liczbach i jednocześnie obciąć
oczywiście zbędny ruch.

## Cele

- Diagnostyka tak mocna, jak się da, **bez zmiany zachowania** i bez zniekształcania pomiaru.
- Bezpieczne cięcia ruchu, każde z możliwością cofnięcia flagą w CONFIG
  (pomiar przed/po na tych samych licznikach).
- Poprawka błędu: szybki restart LOGIC (< 3 s) nie jest wykrywany przez MASTERa.

## Nie-cele

- Sniffer na czwartym Nano (MCP2515 w trybie listen-only) - osobny szkic, ewentualnie później.
- Skrypt PC do zapisu z trzech portów COM (wystarczy dowolny terminal z logowaniem).
- Przebudowa na wiele LOGIC-ów, drugi MCP23017, histereza/debounce sprzętowo - po odczycie danych.
- Zmiana filtrów MCP2515 w masterze (już sprzętowe, minimalne).
- Anty-cele: diagnostyka nie może blokować pętli (Serial) ani zmieniać timingów wyraźnie;
  przy `SERIAL_DEBUG 0` kod diagnostyki nie trafia do binarki.

## Podejścia

- A. Tylko instrumentacja - bezpieczne, ale zostawia oczywisty zbędny ruch.
- B. Optymalizacja bez pomiarów - można naprawić nie to, co trzeba.
- **C (wybrane przez użytkownika): instrumentacja + cięcia za flagami.** Najpierw pomiar
  baseline (flagi cięć = 0), potem z cięciami.

## Diagnostyka

**Włączanie:** `SERIAL_DEBUG` w CONFIG, **zostaje 0** (użytkownik włączy sam). Wszystko
poniżej kompiluje się tylko przy `SERIAL_DEBUG 1`. Makra `DBG_*` zastępuje moduł
`CAN-MIDI-Organ-Test-DIAG.h/.cpp` (makra `DIAG_*` puste przy 0).

**Wyjście nieblokujące.** Linie budowane w buforze kołowym (~256 B), opróżnianym w pętli tylko
tyle bajtów, ile pozwala `Serial.availableForWrite()` (`diag_pump()`). Brak miejsca = linia
odrzucona i policzona (`dg_drop`). Serial nigdy nie czeka. 115200 bd.

**Format:** tekst CSV, nagłówek `# kolumny...` na starcie, potem jedna linia `D,...` co 1 s
(okno 1 s, liczniki okna zerowane po wypisaniu, błędy narastająco), linie zdarzeń
`E,<ms>,<rola>,<kod>,<a>,<b>` (reset i jego przyczyna z `MCUSR`, LOST/BACK, TIMEOUT, bus-off,
błąd I2C pierwszy raz, restart wykryty).

**Wspólne kolumny (wszystkie role):**
- czas: `ms`, liczba pętli, okres pętli avg/max [µs], czas sekcji (max µs i suma): CAN, I2C/LCD, analog;
  minimalny wolny RAM (próbkowany także w głębokich wywołaniach) - wyklucza wyciek.
- zdrowie CAN: TEC, REC (rejestry 0x1C/0x1D) co 1 s; EFLG sumowane (OR) z całego okna
  (czytane co pętlę w `can_check_overflow`); liczba zdarzeń ERRIF/MERRF z CANINTF
  (kasowane `BIT MODIFY`, nie zapisem całego rejestru - nie gubić RX0IF/RX1IF);
  TXERR/MLOA próbkowane z TXBnCTRL co 10 ms; najdłuższy czas, gdy TXREQ wisi bez wysłania
  (utknięcie TX); `tx_n`, `tx_busy`, `rx_n`, `rx_ovr`; max ramek odebranych w jednym przebiegu pętli.
- ruch: liczniki okna per ID: IN_STATE, IN_ACK, OUT_SET, OUT_ACK, ANALOG, POTS, DISP_A, DISP_B, HB (tx i rx).
- `dg_drop` (linie diag odrzucone).

**LOGIC:** zmiany surowe wejść vs zaakceptowane po debounce; IN_STATE wysłane/ponowienia/timeouty;
opóźnienie ACK avg/max [ms]; zdarzenia żaluzji, wysłane ramki POTS; kroki enkodera, **nieprawidłowe
przejścia enkodera** (tablica daje 0 dla skoku o 2 / szumu); I2C: kody błędów, liczba timeoutów
Wire (`getWireTimeoutFlag`), najdłuższa operacja MCP [µs].

**MASTER:** IN_STATE nowe/duplikaty, OUT_SET wysłane/ponowienia/timeouty, opóźnienie ACK avg/max,
kroki crescendo, DISP wysłane/pominięte, największy odstęp między heartbeatami każdego węzła,
liczba LOST/BACK/restartów wykrytych.

**PRESENTATION:** DISP_A/B odebrane, największy odstęp między DISP_A [ms], liczba renderów,
znaków wysłanych do LCD na okno, najdłuższy render+flush [µs], błędy/timeouty I2C.

## Cięcia ruchu (flagi w CONFIG)

- `DISP_ON_CHANGE` (domyślnie 1): MASTER wysyła DISP_A/DISP_B tylko przy zmianie (najwyżej co
  `DISPLAY_MIN_MS` = 50 ms, wysyła ostatnią wartość) oraz jako keepalive co `DISP_KEEPALIVE_MS`
  = 1000 ms (obie ramki). 0 = jak dotąd, co `DISPLAY_MS`. PRES renderuje po dowolnej z dwóch ramek
  (dziś tylko po DISP_A), `NO_DATA_MS` 2000 > keepalive. Restart PRES: ekran w <= 1 s.
- `POT_BITS` (domyślnie 7; 10 = dotychczasowa dokładność): LOGIC kwantyzuje żaluzje do `POT_BITS`
  bitów **z histerezą w skali surowej** (nowa wartość dopiero po wyjściu poza kubełek o
  `POT_THRESHOLD`, krańce 0 i max osiągalne). Obie żaluzje w **jednej** nowej ramce
  `ID_POTS` 0x111 `[sw1, sw2]` (po 1 bajcie dla 7 bitów, po 2 dla 10), wysyłanej przy zmianie
  którejkolwiek, najwyżej co `ANALOG_PERIOD_MS`. `ID_ANALOG` 0x110 zostaje dla licznika
  crescendo (kind 3); kinds 1-2 znikają. Filtr MASTERa 0x7FC pokrywa 0x110-0x113.
  MASTER: słowo `v` z POTS, odwrócenie = `max - v`, pasek `v * 120 / max`.
- Pakowanie bitów: stan we/wy i flagi DISP są już w `uint16_t` / bajcie flag, tablice bool nie
  występują - bez zmian. Histereza crescendo = licznik ząbków (zmiana o 1 ząbek jest
  prawdziwym krokiem), więc histerezy 1 nie dodajemy; filtruje je tablica przejść enkodera.
- Zostaje: heartbeaty 1 s, ACK dla danych dyskretnych, ANALOG crescendo co <= 20 ms.

## Poprawka: niewykryty szybki restart LOGIC

Dziś MASTER resynchronizuje (nowa baza enkodera, ponowne OUT_SET) dopiero po LOST (3 s) i BACK.
Restart szybszy niż 3 s przechodzi niezauważony: diody gasną, a stary stan wejść i baza
enkodera zostają. Zmiany:

- Heartbeat: `[rola, boot_lo, boot_hi]`; `boot_id` = losowa 16-bitowa wartość z startu
  (jak start `seq`, z szumu `micros()`/ADC). MASTER zapamiętuje `boot_id` węzła; inny `boot_id`
  = restart = to samo, co BACK.
- Obsługa BACK LOGIC (nowa i dotychczasowa): `enc_valid = false`; `out_request` wszystkich słów
  (resync diod); **nowe:** zerowanie `in_bits` tych słów i `in_seq_valid` (przycisk wciśnięty
  przed restartem nie zostaje na zawsze). 1/65536 szansy, że `boot_id` się powtórzy - akceptowane.
- Dla PRES (`boot_id` zapisywany, tylko log zdarzenia).

## Do decyzji wykonawcy

Dokładne nazwy i kolejność kolumn, wielkość bufora diag (zmieścić się w RAM mastera/PRES - raportuje
`ram_min`), sposób zliczania ID w tablicy, napisy kodów zdarzeń.

## Weryfikacja

- Kompilacja trzech ról (`MODE` L, M, P) przy `SERIAL_DEBUG 0` i 1 (arduino-cli, jeśli jest);
  przy 0 rozmiar binarki ~ taki jak dziś (brak kodu diag); przy 1 raport RAM.
- Test sprzętowy robi użytkownik: baseline (`DISP_ON_CHANGE 0`, `POT_BITS 10`) vs cięcia, ten sam
  scenariusz (kręcenie potencjometrami), porównanie TEC/REC, `rx_ovr`, okres pętli.
- Restart LOGIC w < 3 s: diody wracają do stanu z mastera, brak "przyklejonego" przycisku.
- README: opis flag i kolumn.
