/*
 * CAN-Ping-Test - niezależny test łączności CAN (3x Arduino Nano + MCP2515).
 * Bez MIDI, bez can-lib, bez innych plików projektu.
 *
 * Każde urządzenie cyklicznie nadaje jedną ramkę z własnym numerem:
 *   urządzenie 1 -> co 300 ms
 *   urządzenie 2 -> co 400 ms
 *   urządzenie 3 -> co 500 ms
 *
 * Serial (115200) - format: <nr urządzenia> <TX|RX> <wartość>
 *   1 TX 1      (urządzenie 1 nadało wartość 1)
 *   2 RX 1      (urządzenie 2 odebrało wartość 1, czyli od urządzenia 1)
 *
 * Wartość w ramce == numer nadawcy, więc z RX widać, kto nadał.
 *
 * Wybór urządzenia: zmień DEVICE poniżej (1, 2 lub 3) i wgraj na każdą płytkę.
 * Okablowanie MCP2515: CS = D10, SCK/MISO/MOSI = D13/D12/D11, kwarc 8 MHz, 500 kbit/s.
 */

#include <Arduino.h>
#include <SPI.h>

// ====== KONFIGURACJA ======
#define DEVICE        1          // 1, 2 albo 3

#define PIN_CAN_CS    10
#define SERIAL_BAUD   115200UL
#define CAN_BASE_ID   0x100      // ramka nadawcy N ma ID = CAN_BASE_ID + N

#if DEVICE == 1
  #define TX_PERIOD_MS 300
#elif DEVICE == 2
  #define TX_PERIOD_MS 400
#elif DEVICE == 3
  #define TX_PERIOD_MS 500
#else
  #error "DEVICE musi byc 1, 2 lub 3"
#endif

// ====== MCP2515 (minimalny sterownik, polling) ======
#define MCP_RESET     0xC0
#define MCP_READ      0x03
#define MCP_WRITE     0x02
#define MCP_STATUS    0xA0
#define MCP_LOAD_TX   0x40   // | (n << 1)
#define MCP_RTS       0x80   // | (1 << n)
#define MCP_READ_RX   0x90   // | (n << 1)

#define REG_CANSTAT   0x0E
#define REG_CANCTRL   0x0F
#define REG_CNF3      0x28
#define REG_CNF2      0x29
#define REG_CNF1      0x2A
#define REG_CANINTE   0x2B
#define REG_RXB0CTRL  0x60
#define REG_RXB1CTRL  0x70

static const SPISettings spiCfg(4000000, MSBFIRST, SPI_MODE0);

static inline void sel()   { SPI.beginTransaction(spiCfg); digitalWrite(PIN_CAN_CS, LOW); }
static inline void desel() { digitalWrite(PIN_CAN_CS, HIGH); SPI.endTransaction(); }

static void wr(uint8_t reg, uint8_t v)
{
    sel(); SPI.transfer(MCP_WRITE); SPI.transfer(reg); SPI.transfer(v); desel();
}

static uint8_t rd(uint8_t reg)
{
    uint8_t v;
    sel(); SPI.transfer(MCP_READ); SPI.transfer(reg); v = SPI.transfer(0); desel();
    return v;
}

static uint8_t status()
{
    uint8_t v;
    sel(); SPI.transfer(MCP_STATUS); v = SPI.transfer(0); desel();
    return v;
}

static bool canBegin()
{
    pinMode(PIN_CAN_CS, OUTPUT);
    digitalWrite(PIN_CAN_CS, HIGH);
    SPI.begin();

    sel(); SPI.transfer(MCP_RESET); desel();
    delay(10);
    if ((rd(REG_CANSTAT) & 0xE0) != 0x80) return false;   // po resecie: tryb konfiguracji

    wr(REG_CNF1, 0x00);   // 8 MHz, 500 kbit/s
    wr(REG_CNF2, 0x90);
    wr(REG_CNF3, 0x02);

    wr(REG_RXB0CTRL, 0x64);   // odbieraj wszystko (bez filtrów), rollover RXB0 -> RXB1
    wr(REG_RXB1CTRL, 0x60);
    wr(REG_CANINTE, 0x00);    // polling

    wr(REG_CANCTRL, 0x00);    // tryb normalny
    return (rd(REG_CANSTAT) & 0xE0) == 0x00;
}

// 0 = wysłano, 1 = wszystkie bufory zajęte
static int canSend(uint16_t id, uint8_t value)
{
    uint8_t s = status();
    uint8_t n;

    if (!(s & 0x04)) n = 0;        // TXB0REQ
    else if (!(s & 0x10)) n = 1;   // TXB1REQ
    else if (!(s & 0x40)) n = 2;   // TXB2REQ
    else return 1;

    sel();
    SPI.transfer(MCP_LOAD_TX | (n << 1));
    SPI.transfer((uint8_t)(id >> 3));
    SPI.transfer((uint8_t)((id & 7) << 5));
    SPI.transfer(0); SPI.transfer(0);
    SPI.transfer(1);               // DLC = 1
    SPI.transfer(value);
    desel();

    sel(); SPI.transfer(MCP_RTS | (1 << n)); desel();
    return 0;
}

static bool canReceive(uint16_t *id, uint8_t *value)
{
    uint8_t s = status();
    uint8_t n, sidh, sidl, dlc, b0 = 0;

    if (s & 0x01) n = 0;
    else if (s & 0x02) n = 1;
    else return false;

    sel();
    SPI.transfer(MCP_READ_RX | (n << 1));
    sidh = SPI.transfer(0);
    sidl = SPI.transfer(0);
    SPI.transfer(0); SPI.transfer(0);   // EID8, EID0
    dlc = SPI.transfer(0) & 0x0F;
    if (dlc > 8) dlc = 8;
    for (uint8_t i = 0; i < dlc; i++) {
        uint8_t d = SPI.transfer(0);
        if (i == 0) b0 = d;
    }
    desel();

    if ((sidl & 0x08) || dlc < 1) return false;   // ramka rozszerzona / pusta
    *id = (uint16_t)(((uint16_t)sidh << 3) | (sidl >> 5));
    *value = b0;
    return true;
}

// ====== Program ======
static uint32_t lastTx = 0;

void setup()
{
    Serial.begin(SERIAL_BAUD);
    Serial.print(DEVICE);
    Serial.println(F(" START"));

    while (!canBegin()) {
        Serial.print(DEVICE);
        Serial.println(F(" CAN INIT FAIL, retry"));
        delay(1000);
    }
    Serial.print(DEVICE);
    Serial.println(F(" CAN OK"));
}

void loop()
{
    uint32_t now = millis();

    if (now - lastTx >= TX_PERIOD_MS) {
        lastTx += TX_PERIOD_MS;
        if (canSend(CAN_BASE_ID + DEVICE, DEVICE) == 0) {
            Serial.print(DEVICE);
            Serial.print(F(" TX "));
            Serial.println(DEVICE);
        } else {
            Serial.print(DEVICE);
            Serial.println(F(" TX BUSY"));
        }
    }

    uint16_t id;
    uint8_t value;
    while (canReceive(&id, &value)) {
        Serial.print(DEVICE);
        Serial.print(F(" RX "));
        Serial.println(value);
    }
}
