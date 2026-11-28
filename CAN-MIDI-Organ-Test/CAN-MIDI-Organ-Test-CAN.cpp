#include "CAN-MIDI-Organ-Test-CAN.h"
#include <SPI.h>

// Instrukcje i rejestry MCP2515
#define MCP_RESET      0xC0
#define MCP_READ       0x03
#define MCP_WRITE      0x02
#define MCP_STATUS     0xA0
#define MCP_LOAD_TX    0x40   // | (n << 1): bufor n od SIDH
#define MCP_RTS        0x80   // | (1 << n)
#define MCP_READ_RX    0x90   // | (n << 1): bufor n od SIDH (czyści flagę)

#define REG_CANSTAT    0x0E
#define REG_CANCTRL    0x0F
#define REG_CNF3       0x28
#define REG_CNF2       0x29
#define REG_CNF1       0x2A
#define REG_CANINTE    0x2B
#define REG_RXB0CTRL   0x60
#define REG_RXB1CTRL   0x70
#define REG_RXM0       0x20
#define REG_RXM1       0x24

uint16_t tcan_tx_count, tcan_tx_busy, tcan_last_rx_id;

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

// Maska lub filtr 11-bitowy: SIDH, SIDL, EID8, EID0
static void wr_id(uint8_t reg, uint16_t id)
{
    sel();
    SPI.transfer(MCP_WRITE); SPI.transfer(reg);
    SPI.transfer((uint8_t)(id >> 3));
    SPI.transfer((uint8_t)((id & 7) << 5));
    SPI.transfer(0); SPI.transfer(0);
    desel();
}

bool tcan_begin(uint8_t addr)
{
    static const uint8_t filt_reg[6] = {0x00, 0x04, 0x08, 0x10, 0x14, 0x18};
    can_hw_filter_t hf;

    pinMode(PIN_CAN_CS, OUTPUT);
    digitalWrite(PIN_CAN_CS, HIGH);
    SPI.begin();

    sel(); SPI.transfer(MCP_RESET); desel();
    delay(10);
    if ((rd(REG_CANSTAT) & 0xE0) != 0x80) return false;   // po resecie: tryb konfiguracji

    wr(REG_CNF1, 0x00);   // 8 MHz, 500 kbit/s
    wr(REG_CNF2, 0x90);
    wr(REG_CNF3, 0x02);

    can_hw_filter(addr, &hf);
    wr_id(REG_RXM0, hf.mask);
    wr_id(REG_RXM1, hf.mask);
    for (uint8_t i = 0; i < 6; i++) wr_id(filt_reg[i], hf.id[i & 1]);

    wr(REG_RXB0CTRL, 0x04);   // filtry włączone, rollover RXB0 -> RXB1
    wr(REG_RXB1CTRL, 0x00);
    wr(REG_CANINTE, 0x00);    // polling, bez przerwań (INT/D2 nieużywany)

    wr(REG_CANCTRL, 0x00);    // tryb normalny
    return (rd(REG_CANSTAT) & 0xE0) == 0x00;
}

bool tcan_receive(can_frame_t *f)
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
    tcan_last_rx_id = f->id;
    return true;
}

int tcan_send(const can_frame_t *f, void *user)
{
    (void)user;
    uint8_t s = status();
    uint8_t n;

    if (!(s & 0x04)) n = 0;        // TXB0REQ
    else if (!(s & 0x10)) n = 1;   // TXB1REQ
    else if (!(s & 0x40)) n = 2;   // TXB2REQ
    else { tcan_tx_busy++; return 1; }   // wszystkie bufory zajęte

    sel();
    SPI.transfer(MCP_LOAD_TX | (n << 1));
    SPI.transfer((uint8_t)(f->id >> 3));
    SPI.transfer((uint8_t)((f->id & 7) << 5));
    SPI.transfer(0); SPI.transfer(0);
    SPI.transfer(f->len & 0x0F);
    for (uint8_t i = 0; i < f->len; i++) SPI.transfer(f->data[i]);
    desel();

    sel(); SPI.transfer(MCP_RTS | (1 << n)); desel();
    tcan_tx_count++;
    return 0;
}

void tcan_diag(uint8_t *tec, uint8_t *rec, uint8_t *eflg, uint8_t *canstat)
{
    *tec = rd(0x1C);
    *rec = rd(0x1D);
    *eflg = rd(0x2D);
    *canstat = rd(REG_CANSTAT);
}

uint32_t tcan_now(void *user)
{
    (void)user;
    return millis();
}

uint8_t tcan_read_module_address()
{
    uint8_t id = 0;
    for (uint8_t i = 0; i < 4; i++) {
        pinMode(PIN_ADDR0 + i, INPUT_PULLUP);
        if (digitalRead(PIN_ADDR0 + i) == LOW) id |= (1 << i);
    }
    return id;
}

#if TEST_CAN_DEBUG
void tcan_diag_print(const can_diag_event_t *e, void *user)
{
    static const char *const names[] = {
        "?", "TX", "RX", "ACK", "NACK", "RETRY", "UP", "LOST",
        "ADDR_CONFLICT", "TYPE_CONFLICT", "OVERFLOW"
    };
    (void)user;
    Serial.print('['); Serial.print(millis()); Serial.print(F("] "));
    Serial.print(e->code <= CAN_DIAG_OVERFLOW ? names[e->code] : names[0]);
    Serial.print(F(" src=")); Serial.print(e->source, HEX);
    Serial.print(F(" tgt=")); Serial.print(e->target, HEX);
    Serial.print(F(" type=0x")); Serial.print(e->type, HEX);
    Serial.print(F(" st=0x")); Serial.println(e->status, HEX);
}
#endif
