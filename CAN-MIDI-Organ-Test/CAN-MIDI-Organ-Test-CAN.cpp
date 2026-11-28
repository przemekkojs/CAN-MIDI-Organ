#include "CAN-MIDI-Organ-Test-CAN.h"
#include <SPI.h>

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

uint16_t can_tx_count, can_tx_busy, can_rx_count, can_rx_ovr;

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

static void wr_id(uint8_t reg, uint16_t id)
{
    wr(reg, (uint8_t)(id >> 3));
    wr((uint8_t)(reg + 1), (uint8_t)((id & 7) << 5));   // EXIDE = 0: tylko ramki standardowe
}

bool can_begin(uint16_t m0, uint16_t f0, uint16_t f1,
               uint16_t m1, uint16_t f2, uint16_t f3, uint16_t f4, uint16_t f5)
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

    // Filtry: RXF0 0x00, RXF1 0x04, RXF2 0x08, RXF3 0x10, RXF4 0x14, RXF5 0x18, RXM0 0x20, RXM1 0x24
    wr_id(0x20, m0); wr_id(0x24, m1);
    wr_id(0x00, f0); wr_id(0x04, f1);
    wr_id(0x08, f2); wr_id(0x10, f3); wr_id(0x14, f4); wr_id(0x18, f5);
    wr(REG_RXB0CTRL, 0x04);   // RXM=00 (filtry włączone), rollover RXB0 -> RXB1
    wr(REG_RXB1CTRL, 0x00);
    wr(REG_CANINTE, 0x00);    // polling

    wr(REG_CANCTRL, 0x00);    // tryb normalny
    return (rd(REG_CANSTAT) & 0xE0) == 0x00;
}

bool can_tx(uint16_t id, const uint8_t *data, uint8_t len)
{
    uint8_t s = status();
    uint8_t n;

    if (len > 8) len = 8;
    if (!(s & 0x04)) n = 0;        // TXB0REQ
    else if (!(s & 0x10)) n = 1;   // TXB1REQ
    else if (!(s & 0x40)) n = 2;   // TXB2REQ
    else { can_tx_busy++; return false; }

    sel();
    SPI.transfer(MCP_LOAD_TX | (n << 1));
    SPI.transfer((uint8_t)(id >> 3));
    SPI.transfer((uint8_t)((id & 7) << 5));
    SPI.transfer(0); SPI.transfer(0);
    SPI.transfer(len);
    for (uint8_t i = 0; i < len; i++) SPI.transfer(data[i]);
    desel();

    sel(); SPI.transfer(MCP_RTS | (1 << n)); desel();
    can_tx_count++;
    return true;
}

bool can_rx(can_frame_t *f)
{
    uint8_t s = status();
    uint8_t n, sidh, sidl, dlc;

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
    for (uint8_t i = 0; i < dlc; i++) f->data[i] = SPI.transfer(0);
    desel();

    if (sidl & 0x08) return false;      // ramka rozszerzona - ignoruj
    f->id = (uint16_t)(((uint16_t)sidh << 3) | (sidl >> 5));
    f->len = dlc;
    can_rx_count++;
    return true;
}

#define REG_EFLG 0x2D

void can_check_overflow()
{
    uint8_t e = rd(REG_EFLG);
    if (!(e & 0xC0)) return;           // RX1OVR | RX0OVR
    if (e & 0x40) can_rx_ovr++;
    if (e & 0x80) can_rx_ovr++;
    wr(REG_EFLG, (uint8_t)(e & 0x3F)); // kasuje flagi przepełnienia (pozostałe bity tylko do odczytu)
}

uint8_t read_jumper_address()
{
    uint8_t id = 0;
    for (uint8_t i = 0; i < 4; i++) {
        pinMode(PIN_ADDR0 + i, INPUT_PULLUP);
        if (digitalRead(PIN_ADDR0 + i) == LOW) id |= (1 << i);
    }
    return id;
}

void can_heartbeat(uint32_t now, uint8_t role)
{
    static uint32_t t;
    static uint8_t addr = 0xFF;
#if MODE == 'M'
    addr = 0;                                        // master: adres 0, zworki nieczytane
#else
    if (addr == 0xFF) addr = read_jumper_address();
#endif
    if (now - t < HEARTBEAT_MS) return;
    t = now;
    can_tx((uint16_t)(ID_HEARTBEAT_BASE + addr), &role, 1);
}

#if SERIAL_DEBUG
// (Task 3 uzupełnia próbkowanie)
void can_diag_window(can_diag_t *out) { memset(out, 0, sizeof(*out)); }
void can_diag_tick(uint32_t now) { (void)now; }
#endif
