# CAN MIDI Board

Projekt jest organową konsolą gry (stołem gry) bazującym na wymianie informacji z pomocą\
a) protokołu MIDI (informacje dochodzące do instrumentu oraz z niego wychodzące),\
b) protokołu CAN (wymiana informacji między mikrokontrolerami)

Pełna lista urządzeń peryferyjnych została wymieniona w rozdziale 4.

## 1. Stadia rozwoju projektu

### 1.1. Wersja 0.1
Była oparta na jednym MCU (Arduino Leonardo), do którego bezpośrednio zostało wpiętych 16 przycisków.
Pozwalał na komunikację tylko MIDI IN.

### 1.2. Wersja 1.0
Obecnie działająca, oparta na jednym MCU (Arduino Leonardo), ale rozszerzona o komunikację MIDI IN/OUT
oraz wykorzystanie urządzeń peryferyjnych (MCP2317, potencjometry hallotronowe do żaluzji oraz enkoder A/B
do wałka Crescendo).

### 1.3. Wersja 2.0
Ta, którą chcę rozwinąć teraz. Każda jednostka organów (Ekran LCD, Żaluzje, Crescendo, Rejestry, Pomoce, Pistony),
ma własny, niezależny mikrokontroler (najprawdopodobniej Arduino NANO). Sieć MCU jest spięta protokołem CAN
poprzez wykorzystanie modułów MCP2515 oraz MCP2562, które umożliwiają na zamianę protokołu CAN na SPI oraz
uniezależniają jednostki operacyjne od wykorzystanych modeli MCU.

#### 1.3.1. Architektura docelowa
1. Mikrokontroler główny - ESP32-S3 - zbiera wszystkie komunikaty, zamienia je na wychodzący sygnał MIDI,
odbiera sygnały MIDI z hosta oraz synchronizuje MCU w sieci CAN
2. Warstwa prezentacji - Arduino NANO + Ekran LCD - wyświetla informacje wizualne o stanie instrumentu
(np. poziomy otwarcia żaluzji, crescendo itd.)
3. Warstwa ekspresji - Arduino NANO + Potencjometry, Enkoder - zawiera 2 żaluzje ekspresyjne oraz wałek crescendo,
z kontrolami aktywności oraz kierunku działania
4. Warstwa przycisków - Arduino NANO + Rejestry przesuwające / MCP23017 - zawiera wszystkie przyciski instrumentu
oraz zapewnia ich obsługę
5. Warstwa LED - Arduino NANO + Rejestry przesuwające / MCP23017 - zawiera kontrolki LED, które informują
dodatkowo o stanie instrumentu

#### 1.3.2. Architektura testowa
1. Mikrokontroler główny - Arduino NANO - zbiera komunikaty, obsługuje MIDI I/O (poprzez Hairless-MIDISerial)
2. Warstwa prezentacji - Arduino NANO + Ekran LCD
3. Warstwa logiki - Arduino NANO + Potencjometry, Enkoder, Rejestry przesuwające / MCP23017 - obsługuje wejściowe
i wyjściowe urządzenia peryferyjne

## 2. Schematy

Każdy z mikrokontrolerów domyślnie wykorzystany jest w moduł CAN-SPI, składający się z modułów **MCP2515** oraz **MCP2562**. Szczegóły w dokumentacjach: [MCP2515](https://www.alldatasheet.com/datasheet-pdf/download/166907/MICROCHIP/MCP2515-ISLASHP.html), 
[MCP2562](https://www.alldatasheet.com/datasheet-pdf/download/1244687/MICROCHIP/MCP2562FD-ESLASHP.html).

Pierwszym elementem brzegowym sieci CAN jest mikrokontroler główny, ostatnim jest warstwa prezentacji - te moduły mają zwarty rezystor 120 &Omega; dostępny na płyce.

Urządzenia przesyłają ustandaryzowane komunikaty, które zostały opisane w rozdziale 3. Każdy z mikrokontrolerów dysponuje własnym,
niezależnym od innych kodem - w celu rozbudowy urządzenia wystarczy wpinać nowe kontrolery oraz korzystać w ich implementacji z
już dostępnych sygnałów.

### 2.1. Architektura docelowa

Ta część zostanie uzupełniona po odpowiednim przetestowaniu architektury testowej.

#### 2.1.1. Mikrokontroler główny

**MCU**: [ESP32-S3](https://www.esp32-s3.com)\
**Konwerter stanów logicznych 3,3V &lrarr; 5V**: [Konwerter](https://5v3v3.com)

| Urządzenie IN | Pin IN | Urzadzenie OUT | Pin OUT | Uwagi |
|---------------|--------|----------------|---------|-------|
||||||

#### 2.1.2. Warstwa prezentacji

**MCU**: [Arduino Nano](https://www.arduinonano.com)\
**LCD**: [LCD I2C + HD44780](https://lcdi2c.com)

| Urządzenie IN | Pin IN | Urzadzenie OUT | Pin OUT | Uwagi |
|---------------|--------|----------------|---------|-------|
||||||

#### 2.1.3. Warstwa ekspresji

**MCU**: [Arduino Nano](https://www.arduinonano.com)

| Urządzenie IN | Pin IN | Urzadzenie OUT | Pin OUT | Uwagi |
|---------------|--------|----------------|---------|-------|
||||||

#### 2.1.4. Warstwa przycisków

**MCU**: [Arduino Nano](https://www.arduinonano.com)

| Urządzenie IN | Pin IN | Urzadzenie OUT | Pin OUT | Uwagi |
|---------------|--------|----------------|---------|-------|
||||||

#### 2.1.5. Warstwa LED

**MCU**: [Arduino Nano](https://www.arduinonano.com)

| Urządzenie IN | Pin IN | Urzadzenie OUT | Pin OUT | Uwagi |
|---------------|--------|----------------|---------|-------|
||||||

### 2.2. Architektura testowa

#### 2.2.1. Mikrokontroler główny

**MCU**: [Arduino Nano](https://www.arduinonano.com)

#### 2.2.2. Warstwa prezentacji

**MCU**: [Arduino Nano](https://www.arduinonano.com)\
**LCD**: [LCD I2C + HD44780](https://lcdi2c.com)

| Urządzenie IN | Pin IN | Urzadzenie OUT | Pin OUT | Uwagi |
|---------------|--------|----------------|---------|------ |
| LCD | VCC | MCU | 5V | Ekran jest zasilany napięciem 5V |
| LCD | GND | MCU | GND | Masa |
| LCD | SDA | MCU | A4 | A4 na Arduino Nano to SDA |
| LCD | SCL | MCU | A5 | A5 na Arduino Nano to SCL |

#### 2.2.3. Warstwa logiki

**MCU**: [Arduino Nano](https://www.arduinonano.com)\
**Przycisk**: [Przełącznik ON-OFF monostabilny](https://botland.com.pl/przelaczniki-przyciskowe-i-elektryczne/9794-przelacznik-on-off-monostabilny-pbw-12b-2a-250v-5904422314248.html)\
**LED**: [Dioda LED 5mm biała ciepła clear](https://botland.com.pl/diody-led/545-dioda-led-5mm-biala-ciepla-clear-5szt-5904422372859.html)\
**Tranzystor NPN**: [Tranzystor BJT NPN BC337](https://www.datasheets.com/multicomp/bc337#datasheet)\
**MCP 23017**: [MCP 23017](https://botland.com.pl/?controller=attachment&id_attachment=777)\
**Enkoder A/B**: [KY-040](https://botland.com.pl/enkodery/16558-czujnik-obrotu-enkoder-20-impulsow-okystar-ky-040-5904422366278.html)\
**Potencjometr**: [Potencjometr obrotowy](https://botland.com.pl/potencjometry-obrotowe-suwakowe-i-liniowe/2168-potencjometr-obrotowy-10k-liniowy-1-8w-5904422303716.html)

Można również wymienić odpowiednie podzespoły na:
**Enkoder optyczny**: [Incremental Photoelectric Rotary Encoder](https://www.dfrobot.com/product-1601.html)\
**Potencjometr Halla**: [360 Degree Hall Angle Sensor](https://www.dfrobot.com/product-1553.html)\
**Przycisk z LED**: [Przycisk Chwilowy Wandaloodporny ON/OFF 5V ziel](https://allegro.pl/produkt/przycisk-chwilowy-wandaloodporny-on-off-5v-ziel-c76dd745-8bc8-429b-b784-0ba2d46b2624?offerId=11552750573)
**N-MOSFET**: [2N7000](https://botland.com.pl/n-mosfet/8318-tranzystor-n-mosfet-2n7000-10szt-5904422308063.html)

Adresowanie MCP 23017:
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

| Urządzenie IN | Pin IN | Urzadzenie OUT | Pin OUT | Uwagi |
|---------------|--------|----------------|---------|-------|
| MCP 23017 | SDA | MCU | A4 | A4 na Arduino Nano to SDA |
| MCP 23017 | SCL | MCU | A5 | A5 na Arduino Nano to SCL |
| MCP 23017 | VDD | MCU | 5V ||
| MCP 23017 | VSS | MCU | GND ||
| MCP 23017 | RST | MCU | 5V | Przez rezystor 10 kOhm |
| Enkoder A/B | CLK | MCU | D4 | Podciągany do VCC przez 10 kOhm |
| Enkoder A/B | DT | MCU | D5 | Podciągany do VCC przez 10 kOhm |
| Enkoder A/B | + | MCU | 5V ||
| Enkoder A/B | GND | MCU | GND ||
| Potencjometr | + | MCU | 5V ||
| Potencjometr | A | MCU | A0 | Kabel sygnałowy |
| Potencjometr | - | MCU | GND ||
| Przycisk | A | MCP 23017 | VCC ||
| przycisk | B | MCP 23017 | GPIO | Dowolny GPIO (A/B, 0-7), równolegle podciągany przez 10 kOhm |
| Tranzystor NPN | **E**mitter / **S**ource | Układ | GND | LED pobiera dużo prądu, więc są odizolowane od prądu MCU/MCP 23017 |
| Tranzystor NPN | **B**ase / **G**ate | MCP 23017 | GPIO | Dowolne GPIO (A/B, 0-7), ściągana do masy przez 10 kOhm, szeregowo przez 1 kOhm |
| Tranzystor NPN | **C**ollector / **D**rain | Układ | 5V | LED pobiera dużo prądu, więc są odizolowane od prądu MCU/MCP 23017 |
| LED | - | Tranzystor NPN | **C**ollector / **D**rain ||
| LED | + | Tranzystor NPN | **E**mitter / **S**ource | przez rezystor 100-330 Ohm. Wartość rezystora zależna od LED |

## 3. Komunikacja CAN

Urządzenia przesyłają ustandaryzowane komunikaty, których struktura jest niezależna od rodzaju podłączonego urządzenia. Protokół rozróżnia przede wszystkim typ przesyłanych danych, a nie funkcję, jaką dane urządzenie pełni w instrumencie. Dzięki temu możliwe jest podłączanie różnych kontrolerów bez konieczności modyfikowania protokołu dla każdego z nich.

Każda ramka CAN składa się z identyfikatora oraz maksymalnie 8 bajtów danych (`DATA`). Identyfikator CAN zawiera informację o priorytecie transmisji i module wysyłającym, natomiast właściwy typ komunikatu znajduje się w pierwszym bajcie danych.

### 3.1. Identyfikator CAN

Identyfikator CAN ma długość 11 bitów i jest podzielony na dwie części:

| Pole | Rozmiar | Znaczenie |
|---|---:|---|
| `PRIORITY` | 3 bity | Priorytet komunikatu (0–7) |
| `SOURCE_ID` | 8 bitów | Identyfikator modułu wysyłającego (0–255) |

Identyfikator jest wyliczany według wzoru:

`CAN_ID = (PRIORITY << 8) | SOURCE_ID`

Niższa wartość identyfikatora oznacza wyższy priorytet transmisji. Dzięki umieszczeniu `SOURCE_ID` w identyfikatorze CAN każdy moduł ma własną przestrzeń identyfikatorów, co pozwala uniknąć sytuacji, w której kilka modułów jednocześnie wysyła różne dane z identycznym identyfikatorem CAN.

Przykładowo, moduł o identyfikatorze `0x03`, wysyłający komunikat z priorytetem `1`, otrzymuje identyfikator CAN `0x103`.

### 3.2. Struktura danych

Każdy komunikat zawiera wspólny nagłówek oraz dane właściwe dla danego typu komunikatu.

| DATA | Pole | Znaczenie |
|---|---|---|
| `DATA 1` | `TARGET_ID` | Identyfikator modułu docelowego |
| `DATA 2` | `MESSAGE_TYPE` | Rodzaj przesyłanych danych |
| `DATA 3` | `DEVICE_ID` | Identyfikator urządzenia w obrębie modułu |
| `DATA 4` | `SEQUENCE` | Numer kolejny komunikatu (0–255) |
| `DATA 5–8` | `PAYLOAD` | Dane właściwe dla komunikatu |

`SOURCE_ID` – identyfikator modułu wysyłającego, odczytywany z identyfikatora CAN.

`TARGET_ID` – identyfikator modułu docelowego. Wartość `0xFF` oznacza transmisję rozgłoszeniową (broadcast), czyli komunikat przeznaczony dla wszystkich modułów.

`MESSAGE_TYPE` – określa rodzaj przesyłanych danych i sposób interpretacji pola `PAYLOAD`.

`DEVICE_ID` – identyfikuje konkretne urządzenie obsługiwane przez dany moduł. Przykładowo, jeden moduł może obsługiwać kilka potencjometrów, przycisków lub enkoderów, z których każdy posiada własny identyfikator.

`SEQUENCE` – numer kolejny komunikatu, zwiększany przy każdej nowej transmisji. Po osiągnięciu wartości 255 licznik wraca do 0.

`PAYLOAD` – maksymalnie 4 bajty danych, których znaczenie zależy od typu komunikatu.

### 3.3. Rodzaje komunikatów

Komunikaty zostały podzielone według charakteru przesyłanych danych. Poniższa tabela przedstawia podstawowy zestaw typów, który można rozszerzać w miarę rozwoju projektu.

| MESSAGE_TYPE | Nazwa | Znaczenie |
|---|---|---|
| `0x01` | `PULSE` | Jednorazowe zdarzenie lub impuls |
| `0x02` | `STATE` | Zmiana stanu logicznego ON/OFF |
| `0x03` | `ABSOLUTE` | Bezwzględna wartość parametru |
| `0x04` | `RELATIVE` | Względna zmiana wartości parametru |
| `0x05` | `MIDI` | Gotowy komunikat MIDI |
| `0x10` | `STATE_SET` | Polecenie ustawienia stanu logicznego |
| `0x11` | `VALUE_SET` | Polecenie ustawienia wartości parametru |
| `0x12` | `PULSE_COMMAND` | Polecenie wykonania jednorazowej operacji |
| `0x20` | `ACK` | Potwierdzenie odebrania i przetworzenia komunikatu |
| `0x21` | `NACK` | Informacja o błędzie przetwarzania komunikatu |
| `0x30` | `MODULE_STATUS` | Informacja o stanie modułu |
| `0x31` | `HEARTBEAT` | Okresowy sygnał obecności modułu |
| `0x32` | `MASTER_READY` | Informacja o gotowości mastera |
| `0x33` | `SLAVE_READY` | Informacja o gotowości modułu podrzędnego |
| `0x34` | `SYSTEM_READY` | Informacja o rozpoczęciu normalnej pracy systemu |

#### 3.3.1. PULSE

Komunikat służy do przesyłania jednorazowych zdarzeń, które nie wymagają utrzymywania stanu. Może być wykorzystywany np. przez przyciski wywołujące określoną operację.

| DATA 5 | DATA 6–8 |
|---|---|
| EVENT_ID | PARAMETER |

`EVENT_ID` – identyfikator rodzaju zdarzenia.

`PARAMETER` – opcjonalne dane dodatkowe.

#### 3.3.2. STATE

Komunikat służy do przesyłania stanu logicznego urządzenia.

| DATA 5 | DATA 6–8 |
|---|---|
| STATE | RESERVED |

`STATE` – stan urządzenia: `0` – wyłączone, `1` – włączone.

#### 3.3.3. ABSOLUTE

Komunikat służy do przesyłania bezwzględnej wartości parametru, niezależnej od jego poprzedniego stanu. Może być wykorzystywany np. przez potencjometry, czujniki położenia czy inne kontrolery analogowe.

| DATA 5–6 | DATA 7–8 |
|---|---|
| VALUE (16-bit) | RESERVED |

`VALUE` – aktualna wartość parametru w zakresie 0–65535.

#### 3.3.4. RELATIVE

Komunikat służy do przesyłania zmiany wartości parametru względem poprzedniego stanu. Może być wykorzystywany np. przez enkodery obrotowe.

| DATA 5–6 | DATA 7–8 |
|---|---|
| DELTA (16-bit signed) | RESERVED |

`DELTA` – liczba kroków lub jednostek zmiany. Wartość dodatnia oznacza zwiększenie parametru, a ujemna jego zmniejszenie.

#### 3.3.5. MIDI

Komunikat służy do przesyłania gotowych komunikatów MIDI, które mogą zostać bezpośrednio przekazane przez mastera do zewnętrznego interfejsu MIDI.

| DATA 5 | DATA 6 | DATA 7 | DATA 8 |
|---|---|---|---|
| STATUS | DATA 1 | DATA 2 | LENGTH |

`STATUS` – bajt statusu komunikatu MIDI.

`DATA 1`, `DATA 2` – bajty danych komunikatu MIDI.

`LENGTH` – liczba bajtów komunikatu MIDI (1–3).

W ten sposób możliwe jest przesyłanie m.in. komunikatów Note On, Note Off, Control Change czy Program Change. Dłuższe komunikaty, takie jak SysEx, wymagają osobnego mechanizmu dzielenia danych na kilka ramek CAN.

#### 3.3.6. STATE_SET / VALUE_SET / PULSE_COMMAND

Komunikaty te służą do przesyłania poleceń z mastera do modułów podrzędnych. Ich struktura danych jest analogiczna do odpowiednich komunikatów zdarzeniowych. Różnica polega na tym, że komunikaty zdarzeniowe informują o stanie lub zmianie wykrytej przez moduł, natomiast komunikaty typu `*_SET` i `*_COMMAND` nakazują wykonanie określonej operacji.

Przykładowo, master może wysłać `STATE_SET` w celu włączenia diody LED albo `VALUE_SET` w celu ustawienia wartości wyjścia sterowanego przez dany moduł.

### 3.4. Potwierdzanie transmisji

W celu zapewnienia poprawności komunikacji przewidziano komunikaty `ACK` oraz `NACK`.

`ACK` – potwierdzenie poprawnego odebrania i przetworzenia komunikatu przez moduł docelowy.

`NACK` – informacja o błędzie, np. nieobsługiwanym poleceniu, nieprawidłowym identyfikatorze urządzenia lub błędnych danych.

| DATA 5 | DATA 6 | DATA 7–8 |
|---|---|---|
| ACKED_TYPE | STATUS | RESERVED |

`ACKED_TYPE` – typ komunikatu, którego dotyczy potwierdzenie.

`STATUS` – kod wyniku przetwarzania komunikatu.

Potwierdzenie jest wysyłane z modułu docelowego do modułu, który zainicjował transmisję. W tym celu `SOURCE_ID` i `TARGET_ID` zostają zamienione miejscami, a numer `SEQUENCE` pozostaje taki sam jak w potwierdzanym komunikacie.

Nie wszystkie komunikaty wymagają potwierdzenia. W szczególności częste aktualizacje wartości potencjometrów nie powinny generować osobnego potwierdzenia dla każdej ramki. W przypadku komunikatów, których utrata mogłaby prowadzić do nieprawidłowego działania systemu, np. poleceń sterujących lub zdarzeń inkrementalnych, można zastosować potwierdzanie i retransmisję.

Należy przy tym rozróżnić sprzętowe potwierdzenie CAN od potwierdzenia aplikacyjnego. Mechanizm sprzętowy informuje jedynie, że przynajmniej jeden węzeł poprawnie odebrał ramkę. Nie gwarantuje natomiast, że właściwy moduł docelowy ją przetworzył.

`SEQUENCE` umożliwia identyfikowanie retransmitowanych komunikatów i wykrywanie duplikatów. Moduł docelowy powinien zapamiętywać ostatnio przetworzone numery sekwencyjne dla poszczególnych źródeł i urządzeń, aby ponowne odebranie tej samej operacji nie powodowało jej wielokrotnego wykonania.

### 3.5. Inicjalizacja i synchronizacja modułów

Po uruchomieniu systemu master rozpoczyna procedurę inicjalizacji, wysyłając komunikat `MASTER_READY`. Moduły podrzędne odpowiadają komunikatem `SLAVE_READY`, informując o swojej gotowości do pracy.

Master weryfikuje odpowiedzi i zapisuje informacje o dostępności poszczególnych modułów. W przypadku braku odpowiedzi ponawia próbę komunikacji. Po zakończeniu inicjalizacji wysyła `SYSTEM_READY`, informując wszystkie moduły o możliwości rozpoczęcia normalnej pracy.

Komunikaty inicjalizacyjne powinny być ponawiane okresowo, aby moduł uruchomiony z opóźnieniem również mógł dołączyć do sieci. W normalnej pracy moduły mogą dodatkowo wysyłać okresowe komunikaty `HEARTBEAT` lub `MODULE_STATUS`, umożliwiające monitorowanie ich dostępności.

### 3.6. Przetwarzanie danych

Każdy mikrokontroler realizuje własną, niezależną funkcję. Moduł odczytujący urządzenia wejściowe odpowiada za ich lokalną obsługę, filtrację i przygotowanie danych do transmisji. Przykładowo, potencjometr powinien wysyłać aktualizację dopiero po przekroczeniu ustalonego progu zmiany wartości, natomiast enkoder powinien samodzielnie eliminować drgania styków i przesyłać zagregowaną liczbę wykonanych kroków wraz z kierunkiem zmiany.

Master odbiera komunikaty, interpretuje je na podstawie konfiguracji systemu i przekształca na odpowiednie komunikaty MIDI. Dzięki temu moduły podrzędne nie muszą znać funkcji, jaką pełnią obsługiwane przez nie urządzenia w instrumencie. Przypisanie konkretnego kontrolera do rejestru, żaluzji, crescendo czy innej funkcji odbywa się centralnie, w konfiguracji mastera.

Takie rozwiązanie pozwala na niezależną rozbudowę systemu. W celu dodania kolejnych urządzeń wystarczy podłączyć nowy moduł, nadać mu unikalny `SOURCE_ID` oraz przypisać identyfikatory obsługiwanych urządzeń. Nie ma konieczności modyfikowania pozostałych modułów ani definiowania nowych komunikatów CAN dla każdej funkcji instrumentu.

## 4. Zastosowania
Projekt może stanowić doskonałą bazę rozwojową dla dowolnego elektrycznego stołu gry - umożliwia przetwarzanie dowolnych komunikatów MIDI oraz
rozszerzalność o inne moduły ze względu na obecność protokołu CAN. W celu integracji z zewnętrznym stołem gry wystarczy stworzyć sterownik, który
przetworzy komunikaty MIDI na faktyczne dane do elektromagnesów - to jednak materiał na osobny projekt.

## 5. Pełna lista urządzeń peryferyjnych