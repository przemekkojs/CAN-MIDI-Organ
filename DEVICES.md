# Dobór mikrokontrolerów i urządzeń peryferyjnych

Przegląd dla każdej warstwy projektu: jakie mikrokontrolery wystarczą **minimalnie**, które są dobre **„tak po prostu"** i które dają **większy zapas** mocy, a także jakie urządzenia peryferyjne (czujniki, enkodery, ekspandery, multipleksery, bramki) warto rozważyć.

## Jak czytać ten dokument

- **Znaczniki wiarygodności.** ✔ = informacja potwierdzona w źródle z listy na końcu dokumentu. ◇ = moja wiedza ogólna, **nie zweryfikowana w tym przeglądzie sieciowym**; przed zakupem sprawdź w datasheecie. Informacje bez znacznika to opis, wnioski albo szacunek.
- **Ceny** są orientacyjne, pochodzą z pojedynczych ofert (głównie 2024–2025) i mogą być nieaktualne. Traktuj je jako rząd wielkości, nie jako wycenę.
- **Ocena „warto" (1–10)** w tabelach peryferiów to moja subiektywna ocena przydatności **w tym projekcie** (10 = pierwszy wybór, 1 = prawie nigdy).
- **Rodzina MCU nie ma znaczenia.** Brane są pod uwagę AVR, RP2040/RP2350, STM32, ESP32, Teensy i inne. Na magistrali CAN jedyne, co musi się zgadzać, to parametry: 500 kbit/s, ramki 11-bitowe i protokół z `README.md`.

## Wspólne wnioski, zanim przejdziemy do warstw

**1. Po wymianie Nano zniknie największy powód do trzymania MCP2515.** Wiele nowszych MCU ma własny kontroler CAN. Wystarczy wtedy sam transceiver (np. SN65HVD230 dla 3,3 V, ok. 5 USD za płytkę ✔). Jest to szybsze i prostsze niż MCP2515 po SPI. Wszystko, co w tym projekcie potrzebowało obejść błąd flagi `RXnIF` w MCP2515, z natywnym CAN znika.

| MCU | CAN | Uwagi |
|---|---|---|
| ESP32 / ESP32-S3 | TWAI (CAN 2.0) ✔ | Wymaga transceivera (np. SN65HVD230). Brak CAN FD |
| STM32F103 / F4 | bxCAN ◇ | Na F103 USB i CAN nie mogą pracować jednocześnie (wspólna pamięć) ◇ |
| STM32G0B1 / G4 / H7 | FDCAN ◇ | Najlepsza obsługa filtrów i buforów |
| Teensy 4.x | 3× FlexCAN (jeden FD) ◇ | Wymaga transceivera |
| RP2040 / RP2350 | brak sprzętowego | Programowy `can2040` na PIO, do 1 Mbit/s, bez ramek błędu i bez stanu bus-off ✔, albo MCP2515 po SPI |
| ATmega328P (Nano) | brak | MCP2515 po SPI (obecne rozwiązanie) |

**2. Poziomy napięć.** Nano pracuje na 5 V, a nowoczesne MCU (RP2040, STM32, ESP32, Teensy) na 3,3 V. Moduły MCP2515 z TJA1050 są zwykle 5 V; transceiver CAN dla 3,3 V (SN65HVD230, MCP2562 z VIO, TJA1051T/3) rozwiązuje problem bez konwerterów. Dla I2C/SPI do ekspanderów 5 V potrzebny jest konwerter poziomów (np. TXS0108E, 74LVC245) albo zasilenie ekspanderów 3,3 V (MCP23017 i 74HC/74HCT pracują już od 2 V; 74HC165 do 6 V ✔).

**3. Klony.** Tanie klony Nano (ATmega328P + CH340) kosztują ok. 3–4 USD ✔, są funkcjonalnie takie same jak oryginał i nie ma powodu płacić więcej. Z STM32F103 („Blue Pill") jest zupełnie inaczej: na rynku jest dużo klonów (CS32/CKS32, GD32, CH32F103) o subtelnie innym zachowaniu, część z brakami funkcji ✔. Do projektu, w którym niezawodność jest priorytetem, bierz STM32 od autoryzowanego dystrybutora albo z płytek znanych producentów.

**4. Wniosek z diagnostyki tego projektu.** Przyczyną gubienia przycisków był błąd odczytu bufora MCP2515 w oprogramowaniu, a nie szybkość MCU czy ekspandera. Szybszy MCU nie naprawia błędu w protokole czy sterowniku. Zapas mocy kupuje się po to, żeby nie myśleć o czasie pętli, a nie po to, żeby ukryć błędy.

---

## 1. Master z routerem MIDI-USB

### Wymagania

- Węzeł CAN (adres 0) trzymający stan 128 wejść i 128 wyjść, przeliczający crescendo, obsługujący ekran i heartbeaty.
- **Port USB-device** do komputera/hosta (urządzenie MIDI) oraz **port(y) USB-host** do kilku urządzeń MIDI-USB (przez hub). Router przesyła zdarzenia między portami.
- Wymaga **dwóch niezależnych kontrolerów USB** albo jednego w trybie host i drugiego w trybie device. To najważniejsze kryterium wyboru.
- Router ma obsługiwać tylko Note Off, Note On i CC (moduł Midi), czyli niski przepływ danych. Wąskim gardłem jest stos USB host, nie moc obliczeniowa.
- Zasilanie urządzeń z portu host: **trzeba użyć aktywnego (zasilanego) huba**. Hub zasilany z płytki MCU szybko przestaje dawać radę ✔.

### Mikrokontrolery

| Poziom | MCU (płytka) | Napięcie | Orient. cena | Uzasadnienie |
|---|---|---|---|---|
| **Minimum** | RP2040 (Raspberry Pi Pico) + biblioteki `usb_midi_host` / `Pico-PIO-USB` | 3,3 V | ok. 4–5 USD ◇ | Natywny USB device + host programowy na PIO (2 piny GPIO). Działa z hubem. Domyślnie 4 urządzenia MIDI ✔, port host jest niezgodny ze specyfikacją USB i bywa kapryśny ✔. Do CAN: `can2040` ✔ albo MCP2515 |
| **Minimum** | Dowolny MCU + układ **MAX3421E** (host po SPI) | zależy | ok. 10 USD ◇ | Prosty sposób na USB host na MCU, który go nie ma. Wolny, ale MIDI nie potrzebuje przepustowości. Wciąż potrzebny drugi port device |
| **Dobry „tak po prostu"** | **Teensy 4.1** (NXP i.MX RT1062, 600 MHz) | 3,3 V | 33,60 USD ✔ | Gotowy **USB device + osobny USB host** na tej samej płytce, biblioteka `USBHost_t36` obsługuje MIDI przez hub ✔. 3 kontrolery CAN ◇. Wymaga kabla host (ok. 3 USD ✔) i zasilanego huba. Ostrzeżenie z forum PJRC: przy wysyłaniu wielu komunikatów jednocześnie zdarzają się zepsute wiadomości, obejściem jest krótka przerwa ✔ |
| **Dobry** | **RP2350** (Raspberry Pi Pico 2) + `Pico-PIO-USB` | 3,3 V | 5 USD ✔ | Szybszy rdzeń i więcej RAM (520 kB ✔) niż RP2040, ten sam stos USB host z jego ograniczeniami. Tańsza alternatywa dla Teensy, kosztem mniej dojrzałego USB host |
| **Zapas** | **STM32H743 / F746** (płytki Nucleo, Black Pill H7 itp.) | 3,3 V | 20–40 USD ◇ | Dwa kontrolery USB OTG (FS + HS), FDCAN, dużo RAM. Wymaga pracy z HAL/TinyUSB i zależy od umiejętności zespołu |
| **Zapas** | Teensy 4.1 + zewnętrzny hub | 3,3 V | j.w. | Największy komfort „na gotowo": hub USB wpięty w port host, ewentualnie Ethernet (wbudowany na Teensy 4.1) ◇ |
| **Niezalecane** | **ESP32-S3** | 3,3 V | ok. 5–8 USD ◇ | Ma **jeden** kontroler USB OTG, więc nie zrobi jednocześnie host i device ◇. Stos USB host w ESP-IDF do wersji 5.x nie obsługiwał huba, dopiero 6.0 dodaje obsługę jednego huba za flagą Kconfig ✔. Jest też tylko jeden port. Dobrze nadaje się na master **bez** routera (sekcja 2) |

### Co i czemu

Router MIDI-USB to zadanie, w którym ważniejsza jest **dojrzałość stosu USB host** niż prędkość procesora. Teensy 4.1 jest tu bezkonkurencyjny pod względem wygody (osobny port host, sprawdzona biblioteka), ale jest jedyną płytką w tym zestawieniu bez dobrych klonów (producent PJRC sprzedaje własny sprzęt; „zamienniki" to inne płytki na tym samym i.MX RT1062 z nieprzewidywalnym wsparciem w Arduino). Tańszą ścieżką jest RP2040/RP2350 z PIO-USB. Wymaga to jednak świadomości jej ograniczeń: PIO 0 i drugi rdzeń CPU są zajęte obsługą USB ✔, a skrypt zależności TinyUSB nie pobiera już Pico-PIO-USB, więc trzeba go dodać ręcznie, a wersja pasująca do pico-sdk 2.0 wymaga dopasowania ✔. Dla niezawodności instrumentu (kościół, koncert) wybrałbym Teensy 4.1.

### Tańszy klon

Teensy 4.1 nie ma sensownego klona. **Pico** (RP2040) i **Pico 2** (RP2350) mają tanie odpowiedniki (np. RP2040-Zero ◇), ale PIO-USB host na klonie dodatkowo zależy od jakości zasilania linii D+/D−.

### Urządzenia peryferyjne dla mastera z routerem

| Urządzenie | Zastosowanie | Protokół / interfejs | Moc i szybkość | Możliwe problemy | Warto (1–10) |
|---|---|---|---|---|---|
| Aktywny hub USB 2.0 | Zasilanie i rozgałęzienie urządzeń MIDI-USB | USB 2.0 FS/HS | Zależy od zasilacza; dobierz 2 A lub więcej ✔ | Hub bez własnego zasilacza przeciąża port ✔; część tanich hubów gubi enumerację | 9 |
| Transceiver CAN (SN65HVD230 / TJA1051) | Warstwa fizyczna CAN przy natywnym CAN | CAN, 500 kbit/s | Wystarcza na całą magistralę | Wersja 3,3 V vs 5 V ✔; terminacja 120 Ω na końcach | 9 |
| MCP2515 + MCP2562 | CAN dla MCU bez natywnego CAN | SPI do 10 MHz ◇ | Pojedynczy węzeł, ok. 2000 ramek/s bez problemu | Błąd niegaszącej się flagi `RXnIF` (ten projekt); poziomy 5 V/3,3 V | 6 |
| MAX3421E (USB host) | USB host dla MCU bez USB host | SPI | Wystarcza dla MIDI | Wolniejszy, wymaga biblioteki, kolejny układ do kupienia | 5 |
| Gniazdo DIN-5 + optoizolator 6N138 / H11L1 | Klasyczny MIDI IN/OUT | UART 31250 bd, pętla prądowa 5 mA | 3125 komunikatów/s | Wymaga poprawnej izolacji i rezystorów; łatwo pomylić MIDI IN i OUT | 6 |
| Konwerter poziomów TXS0108E / 74LVC245 | Połączenie 5 V i 3,3 V | Bufor logiczny | Szybki | Nie nadaje się do magistrali I2C bez dodatkowej uwagi | 7 |
| Ekspander LED stanu sieci (74HC595) | 14 diod stanu adresów modułów | SPI-podobny, do kilkudziesięciu MHz ◇ | Wystarcza | Brak, prosty | 7 |
| Enkoder / przyciski lokalne (zob. sekcja 6) | Lokalne sterowanie masterem | zależy | – | – | 3 |

---

## 2. Master bez routera

### Wymagania

- Węzeł CAN (adres 0), ten sam stan i logika co wyżej.
- **Jedno** połączenie MIDI: USB-device do komputera (klasa MIDI) i/lub DIN MIDI IN/OUT. Bez hosta USB.
- Wymagania mocy są niskie: ok. 500 ramek/s CAN i kilka komunikatów MIDI na sekundę.

### Mikrokontrolery

| Poziom | MCU (płytka) | Napięcie | Orient. cena | Uzasadnienie |
|---|---|---|---|---|
| **Minimum** | **Arduino Nano / ATmega328P** + MCP2515 + MIDI DIN | 5 V | 3–4 USD ✔ | To, co jest teraz. 2 kB RAM wystarcza na stan 128+128 bitów. Brak natywnego USB (tylko UART przez CH340), więc MIDI idzie przez DIN i zewnętrzny konwerter DIN→USB, a Serial jest współdzielony z diagnostyką ✔ |
| **Minimum** | **Arduino Leonardo / Pro Micro** (ATmega32U4) + MCP2515 | 5 V | 4–6 USD ◇ | Natywny USB-MIDI (biblioteka MIDIUSB, jak w wersji 1.0 projektu), 5 V, ten sam kod pinów co Nano. 2,5 kB RAM, brak zapasu na rozbudowę |
| **Dobry „tak po prostu"** | **RP2040 (Pico)** + transceiver CAN (`can2040` albo MCP2515) | 3,3 V | 4–5 USD ◇ | Natywny USB-MIDI przez TinyUSB, 264 kB RAM ✔, dwa rdzenie. Jest tanio i wygodnie; wymaga zadbania o poziomy 3,3 V |
| **Dobry** | **ESP32-S3** (DevKitC) + SN65HVD230 | 3,3 V | 5–8 USD ◇ | Wbudowany CAN (TWAI ✔) i USB-device MIDI, 240 MHz, duży RAM, Wi-Fi/BLE do konfiguracji. Sprawdza się w roli mastera bez routera. Uwaga na ograniczenia z sekcji 1 (jedno USB) |
| **Dobry** | **STM32G431** (Nucleo-G431KB/RB, WeAct core board) | 3,3 V | 12–15 USD ✔ | FDCAN ◇ i USB device ◇, szybki ADC, bardzo niezawodny w automatyce. Wymaga kompilatora/IDE STM32 lub rdzenia Arduino STM32 |
| **Zapas** | **Teensy 4.0 / 4.1** | 3,3 V | Teensy 4.1: 33,60 USD ✔; 4.0 taniej ◇ | 600 MHz, 3 CAN ◇, USB-MIDI. Absurdalnie dużo mocy w stosunku do zadania, ale pozwala dodać router później bez zmiany płytki (Teensy 4.1) |
| **Zapas** | **RP2350** (Pico 2) | 3,3 V | 5 USD ✔ | Więcej RAM (520 kB ✔) i szybszy rdzeń niż RP2040 za podobną cenę |

### Co i czemu

Dla tego zadania **wszystko z tabeli wystarczy**. Czyli wybór to kwestia wygody i planów: jeśli nie planujesz routera, **ESP32-S3** albo **RP2040** dają natywny USB-MIDI i znacznie więcej RAM za podobną cenę co Nano. **ESP32-S3** ma tę zaletę, że TWAI jest wbudowany ✔, więc pozbywasz się MCP2515 i całej klasy błędów z nim związanych. **Leonardo** jest zachowawczym wyborem 5 V z poprzedniej wersji projektu.

### Tańszy klon

Klony Nano z CH340 (3–4 USD ✔) i klony Pico (RP2040-Zero ◇) są tanie i funkcjonalnie takie same. Przy STM32 uważaj na klony (CS32/CKS32/GD32) ✔; płytki WeAct dla G431 są sprawdzone ✔, ale to nie jest najtańsza opcja.

### Urządzenia peryferyjne dla mastera bez routera

| Urządzenie | Zastosowanie | Protokół / interfejs | Moc i szybkość | Możliwe problemy | Warto (1–10) |
|---|---|---|---|---|---|
| Transceiver CAN (SN65HVD230 / TJA1051) | CAN przy natywnym kontrolerze (ESP32, STM32, RP2040+`can2040`) | CAN 500 kbit/s | – | Poziomy 3,3 V / 5 V ✔; terminacja | 9 |
| MCP2515 + MCP2562 | CAN dla Nano/Leonardo/RP2040 | SPI do 10 MHz ◇ | ok. 2000 ramek/s | Błąd `RXnIF` w tym projekcie; zapis filtrów trzeba weryfikować | 6 |
| Złącze DIN-5 + optoizolator (6N138) | MIDI IN/OUT na DIN | UART 31250 bd, pętla prądowa 5 mA | 3125 komunikatów/s | Moduł Midi (`MIDI_TR_SERIAL`) wymaga drugiego UART-a niż diagnostyka | 6 |
| USB-MIDI (natywne) | MIDI do komputera | USB 2.0 FS, klasa audio/MIDI | do 1000 pakietów/s | Tylko MCU z natywnym USB | 9 |
| Ekspander MCP23017 (I2C) | Diody stanu 14 adresów, przyciski lokalne | I2C 100/400 kHz (do 1,7 MHz w trybie HS ◇) | 16 wejść/wyjść jednym odczytem | Adres 0x20–0x27, pull-upy I2C 4,7 kΩ | 5 |
| Rejestr 74HC595 | 14 diod stanu | SPI-podobny | do kilkudziesięciu MHz ◇ | Brak sprzężenia zwrotnego (nie wiesz, czy zapisano) | 7 |
| Zegar RTC DS3231 | Znaczniki czasu logów | I2C | – | Zbędny w tym projekcie | 2 |

---

## 3. Prezentacja

### Wymagania

- Węzeł CAN (adres 2), odbiera ok. 20 ramek DISP/s, wyświetla na LCD 20×4 (HD44780 przez I2C) lub podobnym.
- Sama logika jest minimalna, więc **wymagania sprzętowe są niskie**. Zapas ma sens tylko wtedy, gdy ekran ma być bogatszy (graficzny, kolor).

### Mikrokontrolery

| Poziom | MCU (płytka) | Napięcie | Orient. cena | Uzasadnienie |
|---|---|---|---|---|
| **Minimum** | **Arduino Nano / ATmega328P** + MCP2515 | 5 V | 3–4 USD ✔ | To, co jest teraz. Wystarcza dla LCD znakowego |
| **Dobry „tak po prostu"** | **RP2040 (Pico)** | 3,3 V | 4–5 USD ◇ | Więcej RAM (264 kB ✔), szybszy I2C, mniej problemów przy odświeżaniu LCD; CAN przez `can2040` ✔ lub MCP2515 |
| **Dobry** | **ESP32-C3 / ESP32-S3** | 3,3 V | 3–8 USD ◇ | Wbudowany CAN (TWAI ✔ na S3; C3 również ◇), duży RAM, Wi-Fi do aktualizacji i konfiguracji |
| **Zapas** | **ESP32-S3** + wyświetlacz TFT/IPS 3,5–5" (np. LVGL) | 3,3 V | 10–25 USD ◇ | Pozwala pokazać pasek crescendo, nazwy rejestrów, kolory, wykres żaluzji. Standardowy stos biblioteki LVGL |
| **Zapas** | **RP2350** + wyświetlacz graficzny | 3,3 V | ok. 5 USD + ekran ✔ | Więcej mocy dla grafiki niż RP2040 |
| **Zapas** | **STM32H7 / Teensy 4.0** + wyświetlacz | 3,3 V | 20–30 USD ◇ | Sprzętowa obsługa LTDC/DMA; przesada, jeśli to nie ma być pełnoekranowy interfejs |

### Co i czemu

Prezentacja to **najmniej wymagająca** warstwa: kilkadziesiąt bajtów na sekundę. Nano wystarcza, o ile nie będzie obciążone błędami CAN, jak to się działo do tej pory (przy błędzie w sterowniku). Jeśli planujesz zmienić ekran na graficzny, od razu bierz 3,3 V MCU z dużą ilością RAM (ESP32-S3 albo RP2350); bufor ekranu 480×320 w 16 bitach to 300 kB, czego Nano nie obsłuży w żadnej formie.

### Tańszy klon

Dla prezentacji najlepszym tanim wyborem jest klon **Pico** (RP2040-Zero ◇) albo zwykłe **ESP32-C3 Super Mini** ◇ (kilka USD, natywny CAN). Klony Nano nadal działają.

### Urządzenia peryferyjne dla prezentacji

| Urządzenie | Zastosowanie | Protokół / interfejs | Moc i szybkość | Możliwe problemy | Warto (1–10) |
|---|---|---|---|---|---|
| LCD HD44780 20×4 + PCF8574 | Obecny ekran | I2C (zwykle 100 kHz; w projekcie 400 kHz) | ok. 40 µs na znak (limit kontrolera ◇) | Zły adres (0x27/0x3F); 400 kHz jest ponad specyfikację PCF8574; wolne odświeżanie pełnego ekranu | 7 |
| LCD HD44780 na GPIO (4-bit) | Szybszy ekran znakowy bez I2C | 6 pinów GPIO | Ograniczona kontrolerem ◇ | Zajmuje 6 pinów; zysk niewielki | 4 |
| OLED SSD1306/SH1106 128×64 | Mały graficzny | I2C do 400 kHz albo SPI do 10 MHz ◇ | I2C: ok. 25 ms pełne odświeżenie ◇ | Mały, trudny do odczytania z odległości | 6 |
| TFT 3,5" ILI9488 / ST7796 480×320 | Pełny graficzny interfejs | SPI do kilkudziesięciu MHz ◇ | Pełne odświeżenie w kilkadziesiąt ms ◇ | Wymaga RAM i biblioteki graficznej; 3,3 V | 8 |
| Wyświetlacz IPS z RGB/MIPI (ESP32-S3) | Duży wyświetlacz kolorowy | równoległy RGB | Bardzo szybki | Skomplikowane, dużo pinów, droższe | 4 |
| Dioda stanu / buzzer | Sygnał utraty łączności | GPIO | – | – | 6 |
| Przycisk menu + enkoder | Lokalna konfiguracja | GPIO | – | Zależy od układu | 5 |

---

## 4. Logika: przyciski

### Wymagania

- Moduł rejestrów/klawiatury/pistonów: od kilkunastu do kilkuset wejść. Wykrywanie zbocza z eliminacją drgań (20 ms), wysyłka `IN_STATE` z potwierdzeniem i ponawianiem.
- Moduły klawiatur: do 61 klawiszy plus pedał 32; skanowanie musi być szybkie i równomierne.
- Brak velocity w tej wersji (można go dodać wtedy sprzętowo).

### Mikrokontrolery

| Poziom | MCU (płytka) | Napięcie | Orient. cena | Uzasadnienie |
|---|---|---|---|---|
| **Minimum** | **Arduino Nano / ATmega328P** + MCP23017 (I2C) | 5 V | 3–4 USD ✔ | Obecne rozwiązanie, wystarcza dla 16 wejść na ekspander |
| **Dobry „tak po prostu"** | **RP2040 (Pico)** + 74HC165 (SPI) albo MCP23S17 | 3,3 V | 4–5 USD ◇ | 26 GPIO, SPI do kilkudziesięciu MHz, PIO do niestandardowego skanowania; CAN przez `can2040` ✔ lub MCP2515 |
| **Dobry** | **STM32G0B1 / G431** | 3,3 V | 10–15 USD ✔ | FDCAN ◇ z filtrami sprzętowymi, SPI z DMA. Skanowanie 128 wejść w tle bez udziału CPU |
| **Dobry** | **ESP32-S3** + 74HC165 | 3,3 V | 5–8 USD ◇ | TWAI ✔, SPI z DMA, dużo pinów. Uwaga na ograniczenia pinów rozruchowych |
| **Zapas** | **STM32G474 / H7** albo **Teensy 4.0** | 3,3 V | 15–30 USD ◇ | Zapas na pełne skanowanie matrycy z hardware'owym debounce, wielokrotna próbka w interwale ms |
| **Zapas** | **RP2350** | 3,3 V | 5 USD ✔ | Więcej mocy i RAM; PIO do równoległego skanu |

### Co i czemu

Tu **nie MCU jest wąskim gardłem, tylko sposób odczytu wejść i protokół**. Odczyt MCP23017 po I2C 400 kHz to ok. 0,2 ms, więc przy odpytywaniu co 2 ms z zapasem wystarcza. Zysk z 74HC165: odczyt 128 wejść w jednym przebiegu zegara 10 MHz zajmuje ok. 13 µs (128 bitów ÷ 10 MHz); TI podaje, że czas odczytu to liczba rejestrów podzielona przez częstotliwość zegara ✔. Czas ten wystarczy do próbkowania co 1 ms nawet dla całej klawiatury. Wniosek: dla **małych modułów** (do 16–32 wejść) Nano + MCP23017 wystarcza; dla **klawiatur i dużej liczby wejść** wybierz 3,3 V MCU z SPI i łańcuchem 74HC165, bo SPI z DMA jest szybsze i bardziej liniowo skalowalne niż I2C.

### Tańszy klon

Klon Nano (3–4 USD ✔) wystarczy dla małego modułu. Dla większych modułów najtańszym sensownym wyborem jest klon Pico / RP2040-Zero ◇ albo `STM32G431` z płytki WeAct ✔; **unikaj** niepewnych klonów STM32F103 ✔.

### Urządzenia peryferyjne dla przycisków

| Urządzenie | Zastosowanie | Protokół / interfejs | Moc i szybkość | Możliwe problemy | Warto (1–10) |
|---|---|---|---|---|---|
| **MCP23017** | 16 wejść/wyjść na układ, do 8 układów na magistrali (adresy 0x20–0x27) | I2C 100/400 kHz (do 1,7 MHz HS ◇) | Odczyt 16 bitów ok. 0,2 ms przy 400 kHz | Zależność od I2C: jedna wada może zawiesić magistralę (potrzebny timeout `Wire`); adresy ograniczone do 8 | 8 |
| **MCP23S17** (wersja SPI) | To samo co wyżej, ale SPI | SPI do 10 MHz ◇ | Kilkanaście µs na układ ◇ | Wymaga linii CS na każdy układ albo adresowania sprzętowego | 8 |
| **74HC165** (PISO) | Skalowalny odczyt wielu przycisków | Zegar + zatrzask, bez adresu; zegar do ok. 31 MHz przy 4,5 V ✔ | 128 wejść w kilkanaście µs przy 10 MHz | Długi łańcuch: rozbieżności zbocza zegara mogą gubić dane ✔; trzeba osobnych pull-upów | 9 |
| **CD4021B** (PISO, 4000-series) | Odczyt wejść w układach o wyższym napięciu | j.w. | Wolniejszy od 74HC | Dla 3,3 V MCU wymaga zasilania 3–15 V | 5 |
| **PCF8574 / PCF8575** | Prosty ekspander I2C | I2C 100/400 kHz | 8/16 bitów | Wyjścia quasi-dwukierunkowe, słabszy prąd; brak sensu, skoro jest MCP23017 | 3 |
| **Matryca z diodami** (np. 8×8) + 74HC138 / 74HC595 | Klawiatury (61 klawiszy = 8×8) | GPIO + dekoder | Pełny skan w ok. 1 ms | Wymaga diod na każdym klawiszu (ghosting); rośnie liczba lutowań | 7 |
| **Multiplekser 74HC4051 / CD74HC4067** | Odczyt wielu wejść cyfrowych na jednym pinie | Adres 3/4 bity + wejście | Rezystancja ON ok. 70 Ω przy 4,5 V ✔ | Wolne przełączanie; sensowne dla analogowych, nie cyfrowych | 3 |
| **74HC14 (Schmitt)** + RC | Sprzętowy debounce zamiast programowego | – | Ułamki µs | Wymaga elementów RC na każde wejście; w pełni zastępuje 20 ms debounce w kodzie | 5 |
| **74HC245 / TXS0108E** | Konwersja poziomów 5 V ↔ 3,3 V | – | Szybkie | Zużywa miejsce; potrzebne tylko przy mieszaniu napięć | 6 |
| **Przycisk wandaloodporny z LED** | Rejestry, piston | styk NO + dioda | – | Potrzebny osobny zasilacz LED | 8 |
| **Kontaktron / czujnik Halla (cyfrowy)** | Bezdotykowe klawisze | wyjście cyfrowe | Do kilkudziesięciu kHz ◇ | Wymaga magnesów; wrażliwe na odległość | 5 |

---

## 5. Logika: LED

### Wymagania

- Moduł wyjść: sterowanie diodami LED rejestrów i pistonów, zwykle 16–128 diod. Poleceń jest niewiele (zmiana stanu po `OUT_SET`), prędkość mało istotna.
- Ważniejszy jest **prąd**: LED 5 mm to 10–20 mA, a przyciski z LED mogą potrzebować więcej. Bezpośrednie sterowanie z MCU przekroczy limit prądu portu.

### Mikrokontrolery

| Poziom | MCU (płytka) | Napięcie | Orient. cena | Uzasadnienie |
|---|---|---|---|---|
| **Minimum** | **Arduino Nano / ATmega328P** + MCP23017 + MOSFET 2N7000 | 5 V | 3–4 USD ✔ | Obecne rozwiązanie |
| **Minimum** | **ATtiny / ATmega328P** + łańcuch 74HC595 | 5 V | 1–4 USD ◇ | Wystarcza do prostego sterowania; łańcuch 595 skaluje się na setki wyjść |
| **Dobry „tak po prostu"** | **RP2040 (Pico)** + TPIC6B595 / 74HC595 | 3,3 V | 4–5 USD ◇ | Sprzętowy SPI/PIO, dużo pinów; CAN przez `can2040` ✔ |
| **Dobry** | **ESP32-C3 Super Mini** | 3,3 V | 3–5 USD ◇ | Tani, z natywnym CAN ◇ i wystarczającą liczbą pinów |
| **Zapas** | **STM32G0 / G4** | 3,3 V | 10–15 USD ✔ | Wiele timerów PWM sprzętowych dla ściemniania LED, FDCAN ◇ |
| **Zapas** | **RP2350** | 3,3 V | 5 USD ✔ | Zapas mocy dla animacji i PWM programowego na PIO |

### Co i czemu

To **najmniej wymagająca** warstwa logiczna: MCU tylko ustawia bity. O wyborze decyduje **prąd wyjść** i **skalowalność**, nie moc. Najlepszym wyborem dla dużych modułów jest łańcuch TPIC6B595 (wyjścia open-drain, do 150 mA na kanał ◇), bo sam driver zastępuje tranzystory. Nano z MCP23017 i 2N7000 działa, ale każda dioda to osobny tranzystor, czyli dużo lutowania.

### Tańszy klon

Klony Nano wystarczą (3–4 USD ✔). Dla bardzo prostych modułów wystarczy tańszy MCU (ESP32-C3 Super Mini, RP2040-Zero ◇).

### Urządzenia peryferyjne dla LED

| Urządzenie | Zastosowanie | Protokół / interfejs | Moc i szybkość | Możliwe problemy | Warto (1–10) |
|---|---|---|---|---|---|
| **MCP23017** + 2N7000 | Obecne rozwiązanie: LED przez MOSFET | I2C 100/400 kHz | Zapis 16 bitów ok. 0,2 ms | Każda dioda wymaga tranzystora i rezystora; port zapewnia ok. 25 mA ◇ | 7 |
| **74HC595** | Łańcuch wyjść, tanie | SPI-podobny, zegar do kilkudziesięciu MHz ◇ | ok. 35 mA/pin ◇, 70 mA/układ ◇ | Zbyt mały prąd dla jasnych LED; wymaga dodatkowych tranzystorów | 8 |
| **TPIC6B595N** | Łańcuch wyjść mocy (open-drain, do 150 mA/kanał ◇) | SPI-podobny | Wolniejszy od 595, wystarcza | Logika 5 V, wyjścia do 50 V ◇; droższy | 9 |
| **ULN2803 / UDN2981** | Matryca tranzystorów Darlingtona/źródeł prądu | – | 500 mA/kanał ◇ | Spadek napięcia ok. 1 V (Darlington) | 7 |
| **MAX7219 / MAX7221** | Sterownik 64 diod z multipleksowaniem | SPI do 10 MHz ◇ | Stały prąd regulowany jednym rezystorem | Niejasne ściemnianie przy jasnych LED; trudniej o diody do paneli | 6 |
| **TLC5947 / TLC59711** | 24/12 kanałów PWM 12/16-bit, ściemnianie | SPI | Dobre dla dużych paneli | Droższe, potrzebne tylko do ściemniania | 6 |
| **PCA9685** | 16 kanałów PWM 12-bit | I2C do 1 MHz ◇ | Znacznie wystarcza do ściemniania | Zależy od I2C | 6 |
| **WS2812 / SK6812 (adresowalne RGB)** | Efekty świetlne | 1-wire 800 kHz ◇ | 30 µs/LED ◇ | Wrażliwe na czas; pamięć na bufor; poziomy logiki | 4 |
| **MOSFET 2N7000 / BC337** | Przełączanie dużych LED lub przycisków z LED | – | – | Brak, ale dużo elementów | 8 |
| **Optoizolator (np. PC817)** | Rozdzielenie zasilania | – | – | Zbędny w typowym układzie | 2 |

---

## 6. Logika: enkoder + potencjometry

### Wymagania

- Dwie żaluzje (potencjometry/czujniki), wałek crescendo (enkoder A/B, dowolnie wiele obrotów, bez gubienia kroków).
- Czytanie ADC z rozdzielczością min. 7–10 bitów z histerezą; przekazanie przez `POTS` i `ANALOG`.
- Enkoder: **ciągły obrót** i szybki ruch ręką. Bez gubienia stanów (w obecnym kodzie przez polling co kilkaset µs; sprzętowe liczniki rozwiązują problem na stałe).

### Mikrokontrolery

| Poziom | MCU (płytka) | Napięcie | Orient. cena | Uzasadnienie |
|---|---|---|---|---|
| **Minimum** | **Arduino Nano / ATmega328P** | 5 V | 3–4 USD ✔ | Obecne rozwiązanie: 10-bit ADC ◇, enkoder przez polling. Wystarcza dla dwóch żaluzji i jednego enkodera przy wolnym ruchu |
| **Dobry „tak po prostu"** | **STM32G431 / G0B1** | 3,3 V | 12–15 USD ✔ | 12-bit ADC z sprzętowym oversamplingiem do 16 bitów ◇; **tryb enkodera w timerze** ◇ (liczy kroki bez udziału CPU); FDCAN ◇ |
| **Dobry** | **RP2040 (Pico)** | 3,3 V | 4–5 USD ◇ | 12-bit ADC (w praktyce ok. 9 efektywnych bitów ◇, więc słabszy od STM32), enkoder na PIO bez udziału CPU; CAN przez `can2040` ✔ |
| **Zapas** | **STM32G474 / H7** | 3,3 V | 15–30 USD ◇ | Kilka ADC z oversamplingiem sprzętowym, wiele timerów w trybie enkodera, DMA |
| **Zapas** | **Teensy 4.0 / 4.1** | 3,3 V | 4.1: 33,60 USD ✔ | 12-bit ADC (do 16 z uśrednianiem), sprzętowy kwadraturowy dekoder (`QuadTimer`/`ENC`) |
| **Niezalecane do analogu** | **ESP32 / ESP32-S3** (ADC wewnętrzny) | 3,3 V | – | Wewnętrzne ADC ma nieliniowość, martwą strefę poniżej 0,13 V i nasycenie powyżej 3,18 V w jednym teście; wymaga kalibracji ✔. Nadaje się, jeśli czytasz czujniki po I2C (AS5600) albo zewnętrznym ADC (ADS1115) |

### Co i czemu

Dla tej warstwy kluczowa jest **jakość przetwornika ADC i sposób zliczania enkodera**, a nie moc procesora. STM32 G-series daje najlepszy kompromis: sprzętowy oversampling i enkoder w timerze (niezawodne zliczanie przy szybkim obrocie). Nano z pollingiem działa, ale przy szybkim obrocie wałka crescendo można zgubić kroki. Jeśli zależy Ci na prostocie, **zewnętrzny czujnik magnetyczny z interfejsem cyfrowym** (AS5600, MT6701) eliminuje problem ADC: wartość przychodzi gotowa z czujnika.

### Tańszy klon

Klony Nano (3–4 USD ✔) wystarczą dla minimum. Dla G431 są sprawdzone płytki WeAct ✔; w razie wątpliwości wybierz oficjalne Nucleo (ok. 12 USD ✔).

### Urządzenia peryferyjne dla żaluzji i enkodera

#### Czujniki położenia (żaluzje)

| Urządzenie | Zastosowanie | Protokół / interfejs | Moc i szybkość | Możliwe problemy | Warto (1–10) |
|---|---|---|---|---|---|
| Potencjometr obrotowy/liniowy (węglowy, plastikowy przewodzący) | Obecne rozwiązanie, tanie | Analogowy 0–VCC, ADC | – | Zużycie mechaniczne (trzeszczenie); szum ADC; wymaga dobrego zasilania odniesienia | 6 |
| **Potencjometr Halla (obrotowy, 360°)** | Bezstykowe żaluzje | Analogowy (ratiometryczny) | – | Wymaga magnesu i dobrego ustawienia; zakres 5–95% napięcia | 8 |
| **Liniowy czujnik Halla** (SS49E, A1324, DRV5055) + magnes | Pedał żaluzji/ruchoma dźwignia | Analogowy 0–VCC | Odpowiedź w µs | Nieliniowość geometrii; temperatura | 8 |
| **AS5600** (magnetyczny enkoder kąta, 12 bitów) | Żaluzje i enkodery obrotowe | I2C (stały adres 0x36 ✔), analog lub PWM na pinie OUT ✔ | 4096 pozycji/obrót ✔ | Sam adres nie do zmiany (jedna sztuka na magistralę I2C; AS5600L ma adres konfigurowalny ✔); wyjście analogowe działa tylko przy małej odległości magnesu (1 mm tak, 3 mm już nie w jednym teście ✔) | 8 |
| **MT6701** (14 bitów) | Żaluzje i enkodery bez gubienia | I2C, SSI (CRC ✔), ABZ, analog/PWM ✔ | 14 bitów ✔, praca 3,3–5 V ✔ | Rejestry inne niż AS5600 ✔; I2C bez CRC ✔ | 9 |
| **AS5048A/B** | Wersja SPI/I2C 14-bit | SPI/I2C/PWM ◇ | – | Droższy | 6 |
| **TMAG5273** (3D Hall) | Zaawansowany czujnik pozycji | I2C ◇ | – | Wymaga obliczeń trygonometrycznych | 4 |
| Czujnik optyczny / odbiciowy | Alternatywa bezstykowa | analogowy/cyfrowy | – | Wrażliwy na światło zewnętrzne | 3 |

#### Enkodery (crescendo)

| Urządzenie | Zastosowanie | Protokół / interfejs | Moc i szybkość | Możliwe problemy | Warto (1–10) |
|---|---|---|---|---|---|
| **KY-040** (mechaniczny, 20 impulsów/obrót) | Obecne rozwiązanie | Kwadratura A/B | Zależy od odskoku | Drgania styków; wymaga filtracji lub sprzętowego debounce (RC + 74HC14) | 6 |
| **Enkoder optyczny inkrementalny** (np. E6B2-CWZ) | Dokładne i szybkie zliczanie | Kwadratura A/B (+Z) | Do kilkudziesięciu kHz ◇ | Wyjścia open-collector 5–24 V: poziomy ◇; droższy | 8 |
| **Enkoder magnetyczny** (AS5600/MT6701 jako enkoder bezwzględny) | Bezstykowy, dowolnie wiele obrotów (zliczanie programowe) | I2C/SSI/ABZ ✔ | – | Ograniczona prędkość odczytu I2C | 8 |
| **Enkoder pojemnościowy/magnetyczny AMT102** | Odporny na zabrudzenia | A/B/Z, do 4096 PPR ◇ | – | Droższy | 6 |
| **Timer w trybie enkodera** (STM32) / **PCNT** (ESP32) / **PIO** (RP2040) | Sprzętowe zliczanie kroków | – | Bez udziału CPU | Zależy od MCU | 9 |

#### Przetworniki i multipleksery

| Urządzenie | Zastosowanie | Protokół / interfejs | Moc i szybkość | Możliwe problemy | Warto (1–10) |
|---|---|---|---|---|---|
| **ADS1115** (16-bit, 4 kanały) | Dokładny odczyt kilku czujników analogowych | I2C | Najstabilniejszy w teście Hackaday spośród Arduino, ESP32 i ADS1115 ✔; do ok. 860 próbek/s ◇ | W trybie single-ended efektywnie 15 bitów ✔; wolniejszy niż ADC wbudowany | 8 |
| **ADS7828 / MCP3008** | Dodatkowe kanały ADC | I2C / SPI | 8 kanałów, 12/10 bitów ◇ | Wolniejszy niż ADC wewnętrzny | 6 |
| **Multiplekser CD74HC4067 / 4051** | Wiele czujników na jednym ADC | 4/3 bity adresu + analog | Rezystancja ON ok. 70 Ω ✔ | Wpływa na dokładność przy wysokiej impedancji źródła ✔; wymaga czasu ustalenia po przełączeniu | 6 |
| **Filtr RC / wtórnik na wzmacniaczu operacyjnym** | Redukcja szumu przed ADC | analog | – | Dodatkowe elementy | 7 |
| **Napięcie odniesienia (np. REF3025)** | Stabilna referencja ADC | – | – | Dodatkowy koszt; przy 3,3 V często zbędne | 5 |

---

## Podsumowanie rekomendacji

| Warstwa | Minimum | „Tak po prostu" | Zapas |
|---|---|---|---|
| Master z routerem | RP2040 + PIO-USB (ostrożnie) | **Teensy 4.1** | STM32H7 / Teensy 4.1 + hub |
| Master bez routera | Nano / Leonardo + MCP2515 | **ESP32-S3** lub **RP2040** | Teensy 4.x / RP2350 |
| Prezentacja | Nano + MCP2515 | RP2040 / ESP32-C3 | ESP32-S3 + TFT |
| Logika: przyciski | Nano + MCP23017 | RP2040 + 74HC165 | STM32G0B1/G4 / RP2350 |
| Logika: LED | Nano + MCP23017 + 2N7000 | RP2040 + TPIC6B595 | STM32G0/G4 |
| Logika: enkoder + potencjometry | Nano (polling) | **STM32G431** | STM32G474 / Teensy 4.x |

Najbardziej opłacalny **zestaw jednolity** (jedna rodzina na cały projekt, żeby ograniczyć liczbę bibliotek i błędów): **RP2040/RP2350** dla wszystkich warstw poza masterem z routerem, a dla routera **Teensy 4.1**. Alternatywa dla pasjonatów STM32: **STM32G431/G0B1** dla wszystkich węzłów (natywny FDCAN eliminuje MCP2515) i H7 dla mastera.

## Źródła

Źródła użyte w tym przeglądzie (wyszukiwanie z listopada 2026; wiele zawartości pochodzi z lat 2024–2025):

- Teensy 4.1: [PJRC – Teensy 4.1 Released](https://www.pjrc.com/teensy-4-1-released/), [PJRC – Teensy 4.1 pins/store](https://pjrc.com/store/teensy41_pins.html), [PJRC forum – T4.1 USB host z hubem](https://forum.pjrc.com/threads/72956-T4-1-USB-host-with-hub-circuit-questions?p=326967), [SparkFun – USB Host Cable](https://www.sparkfun.com/usb-host-cable-for-teensy-4-1-and-teensy-3-6.html), [PJRC forum – błąd USBHost MIDI](https://forum.pjrc.com/threads/73065-BUG-in-USBHost-MIDI-Code-found-with-workaround?p=330163).
- RP2040 / PIO-USB: [usb_midi_host](https://github.com/rppicomidi/usb_midi_host), [midi2piousbhub](https://github.com/rppicomidi/midi2piousbhub), [pico-usb-midi-filter](https://www.github.com/rppicomidi/pico-usb-midi-filter), [EZ_USB_MIDI_HOST](https://github.com/rppicomidi/EZ_USB_MIDI_HOST), [Adafruit – USB MIDI Host Messenger](https://learn.adafruit.com/usb-midi-host-messenger?view=all).
- can2040: [KevinOConnor/can2040](https://github.com/KevinOConnor/can2040), [CNX Software](https://www.cnx-software.com/2022/07/14/can2040-software-can-bus-raspberry-pi-rp2040/).
- Raspberry Pi Pico 2 / RP2350: [Raspberry Pi – Pico 2 on sale](https://www.raspberrypi.com/news/raspberry-Pi-Pico-2-our-new-5-microcontroller-board-on-sale-now/), [Tom's Hardware](https://tomshardware.com/raspberry-pi/raspberry-pi-pico/raspberry-pi-pico-2s-rp2350-soc-goes-on-general-sale), [Hackster](https://www.hackster.io/news/raspberry-pi-unveils-the-pico-2-powered-by-the-dual-architecture-quad-core-rp2350-605253ab1235).
- ESP32-S3: [Espressif – USB Host (ESP-IDF 6.0)](https://docs.espressif.com/projects/esp-idf/en/v6.0/esp32s3/api-reference/peripherals/usb_host.html), [Espressif – USB Host Maintainers Notes (5.2)](https://docs.espressif.com/projects/esp-idf/en/v5.2/esp32s3/api-reference/peripherals/usb_host/usb_host_notes_index.html), [Waveshare – SN65HVD230 CAN Board](https://www.waveshare.com/product/iot-communication/wired-comm-converter/rs232-rs485-can-dali2/sn65hvd230-can-board.htm).
- STM32 i klony: [Hackaday – STM32 clones](https://hackaday.com/2020/10/22/stm32-clones-the-good-the-bad-and-the-ugly/), [Greaseweazle – STM32 Fakes](https://github.com/keirf/greaseweazle/wiki/STM32-Fakes), [CNX – How to detect STM32 fakes](https://www.cnx-software.com/2020/03/22/how-to-detect-stm32-fakes/), [ST – NUCLEO-G431RB](https://www.st.com/en/evaluation-tools/nucleo-g431rb), [ST estore – NUCLEO-G431KB](https://estore.st.com/en/nucleo-g431kb-cpn.html).
- Nano i klony: [Kunkune – Nano V3](https://kunkune.co.uk/shop/compatible-with-arduino/arduino-nano-v3-0-compatible-atmega328p/), [Universal Solder – Nano V3 (compatible)](https://www.universal-solder.ca/product/arduino-nano-v3-compatible-atmega328p-au-and-ch340/).
- CH32 (WCH): [LCSC – CH32V307VCT6](https://lcsc.com/datasheet/lcsc_datasheet_2411041754_WCH-Jiangsu-Qin-Heng-CH32V307VCT6_C2943979.pdf), [LCSC – CH32V203K8T6](https://lcsc.com/datasheet/lcsc_datasheet_2409271302_WCH-Jiangsu-Qin-Heng-CH32V203K8T6_C5372188.pdf).
- Peryferia: [TI – SN74HC165 datasheet](https://www.ti.com/lit/gpn/SN74HC165), [TI – SCEA117 (porównanie rejestrów 164/165/595)](https://www.ti.com/document-viewer/lit/html/SCEA117/GUID-FD81347D-D1AB-439E-8729-38BDC674F2EF), [TI – CD74HC4067](https://www.ti.com/lit/gpn/CD74HC4067), [TI – SBAA408 (ADS1115 w układzie wielokanałowym)](https://www.ti.com/lit/pdf/sbaa408), [Hackaday.io – ADC: Arduino vs ESP32 vs ADS1115](https://hackaday.io/project/205380-adc-performance-arduino-vs-esp32-vs-ads1115), [Infineon – AS5600 datasheet](https://www.infineon.com/assets/row/public/documents/24/49/infineon-as5600-datasheet-en.pdf), [AS5600 – biblioteka RobTillaart](https://www.github.com/RobTillaart/AS5600), [SimpleFOC – AS5600 analog vs I2C](https://community.simplefoc.com/t/assalamualaikum-im-using-as5600-magnetic-encoder-sensor-for-one-of-my-project-when-i-setup-magnet-distance-1-mm-in-between-magnet-and-as5600-i-got-both-i2c-and-analog-signal-smoothly-but-when-the-distance-is-3mm-or-more-i-got-only-i2c-value-correctly/4586), [ESPHome – MT6701](https://esphome.io/components/sensor/mt6701/), [SimpleFOC – MT6701](https://community.simplefoc.com/t/mt6701-magnetic-position-encoder-support/2618).
