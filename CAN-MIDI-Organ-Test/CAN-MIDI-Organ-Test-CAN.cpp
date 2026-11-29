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
#define MCP_BITMOD    0x05
#define REG_TEC       0x1C
#define REG_REC       0x1D
#define REG_CANINTF   0x2C
#define REG_TXB0CTRL  0x30   // TXB1 0x40, TXB2 0x50

uint16_t can_tx_count, can_tx_busy, can_rx_count, can_rx_ovr;

#if SERIAL_DEBUG
// Okno diagnostyczne (patrz can_diag_window)
static uint8_t  dg_tec, dg_rec, dg_eflg, dg_rxq, dg_rxq_run;
static uint16_t dg_err_ev, dg_txerr, dg_mloa, dg_stuck_ms;
static uint32_t dg_stuck_t0;
static bool     dg_stuck;
#endif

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

// Losowy identyfikator startu (z szumu ADC i micros) - odróżnia restart węzła w heartbeacie
uint16_t can_boot_id()
{
    static uint16_t id;
    static bool set;
    if (!set) {
        uint16_t h = (uint16_t)micros();
        for (uint8_t i = 0; i < 4; i++) h = (uint16_t)(h * 31u + analogRead(A2) + (analogRead(A3) << 5));
        id = h;
        set = true;
    }
    return id;
}

bool can_begin(uint16_t m0, uint16_t f0, uint16_t f1,
               uint16_t m1, uint16_t f2, uint16_t f3, uint16_t f4, uint16_t f5)
{
    can_boot_id();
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
    // Zapis maski/filtrów z odczytem zwrotnym: zera w tych rejestrach = przyjmowanie wszystkiego
    static const uint8_t fr[8] = { 0x20, 0x24, 0x00, 0x04, 0x08, 0x10, 0x14, 0x18 };
    const uint16_t fv[8] = { m0, m1, f0, f1, f2, f3, f4, f5 };
    bool filt_ok = false;
    for (uint8_t tries = 0; tries < 3 && !filt_ok; tries++) {
        for (uint8_t i = 0; i < 8; i++) wr_id(fr[i], fv[i]);
        filt_ok = true;
        for (uint8_t i = 0; i < 8; i++) {
            if (rd(fr[i]) != (uint8_t)(fv[i] >> 3) || rd((uint8_t)(fr[i] + 1)) != (uint8_t)((fv[i] & 7) << 5)) {
                filt_ok = false;
                DIAG_EVENT(F("FILT_BAD"), fr[i], rd(fr[i]));
            }
        }
    }
    if (!filt_ok) return false;   // lepiej widoczny CAN_INIT_FAIL niż odbiór wszystkiego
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
    DIAG_FRAME(id);
    return true;
}

bool can_rx(can_frame_t *f)
{
    uint8_t s = status();
    uint8_t n, sidh, sidl, dlc;

    if (s & 0x01) n = 0;
    else if (s & 0x02) n = 1;
    else {
#if SERIAL_DEBUG
        dg_rxq_run = 0;
#endif
        return false;
    }

    sel();
    SPI.transfer(MCP_READ_RX | (n << 1));
    sidh = SPI.transfer(0);
    sidl = SPI.transfer(0);
    SPI.transfer(0); SPI.transfer(0);   // EID8, EID0
    dlc = SPI.transfer(0) & 0x0F;
    if (dlc > 8) dlc = 8;
    for (uint8_t i = 0; i < dlc; i++) f->data[i] = SPI.transfer(0);
    desel();

    // Odczyt bufora powinien sam skasować RXnIF; jeśli flaga została, kasujemy ją jawnie
    // (inaczej ta sama ramka byłaby czytana w kółko)
    uint8_t s2 = status();
    bool stale = (s2 & (1 << n)) != 0;
    if (stale) {
        sel(); SPI.transfer(MCP_BITMOD); SPI.transfer(REG_CANINTF); SPI.transfer((uint8_t)(1 << n)); SPI.transfer(0x00); desel();
    }

    if (sidl & 0x08) return false;      // ramka rozszerzona - ignoruj
    f->id = (uint16_t)(((uint16_t)sidh << 3) | (sidl >> 5));
    f->len = dlc;
    can_rx_count++;
    DIAG_FRAME(f->id);
    DIAG_UNK(f->id, f->len, f->data, (uint8_t)((s << 4) | (s2 & 0x0F)), (uint8_t)(n | (stale ? 0x80 : 0)), sidh, sidl);
#if SERIAL_DEBUG
    if (++dg_rxq_run > dg_rxq) dg_rxq = dg_rxq_run;
#endif
    return true;
}

#define REG_EFLG 0x2D

void can_check_overflow()
{
    uint8_t e = rd(REG_EFLG);
#if SERIAL_DEBUG
    dg_eflg |= e;
#endif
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
    uint16_t boot = can_boot_id();
    uint8_t d[3] = { role, (uint8_t)boot, (uint8_t)(boot >> 8) };
    can_tx((uint16_t)(ID_HEARTBEAT_BASE + addr), d, 3);
}

#if SERIAL_DEBUG
// Próbkowanie co ~10 ms. TXERR/MLOA liczą próbki, w których flaga była ustawiona
// (flagi gasną dopiero przy kolejnym żądaniu wysyłki), nie pojedyncze zdarzenia.
void can_diag_tick(uint32_t now)
{
#if DIAG_CAN_REGS
    // Jednorazowy zrzut rejestrów konfiguracji, jedna linia na tick: "E,ms,rola,REG,adres,wartość".
    // Uwaga: w trybie normalnym RXFn/RXMn czytają się jako 0, mimo że zapis w can_begin jest weryfikowany.
    static const uint8_t regs[] = {
        0x00, 0x01, 0x04, 0x05, 0x08, 0x09, 0x10, 0x11, 0x14, 0x15, 0x18, 0x19,   // RXF0-5 (SIDH, SIDL)
        0x20, 0x21, 0x24, 0x25,                                                   // RXM0, RXM1
        0x28, 0x29, 0x2A, 0x60, 0x70, 0x0F                                        // CNF3-1, RXB0/1CTRL, CANCTRL
    };
    static uint8_t ri;
    if (ri < sizeof(regs)) { DIAG_EVENT(F("REG"), regs[ri], rd(regs[ri])); ri++; }
#endif

    uint8_t v = rd(REG_TEC); if (v > dg_tec) dg_tec = v;
    v = rd(REG_REC);         if (v > dg_rec) dg_rec = v;

    bool pending = false;
    for (uint8_t n = 0; n < 3; n++) {
        v = rd((uint8_t)(REG_TXB0CTRL + 0x10 * n));
        if (v & 0x10) dg_txerr++;
        if (v & 0x20) dg_mloa++;
        if (v & 0x08) pending = true;   // TXREQ
    }
    if (pending) {
        if (!dg_stuck) { dg_stuck = true; dg_stuck_t0 = now; }
        uint32_t d = now - dg_stuck_t0;
        if (d > 65535UL) d = 65535UL;
        if (d > dg_stuck_ms) dg_stuck_ms = (uint16_t)d;
    } else {
        dg_stuck = false;
    }

    v = rd(REG_CANINTF);
    if (v & 0xA0) {                      // ERRIF | MERRF
        dg_err_ev++;
        sel(); SPI.transfer(MCP_BITMOD); SPI.transfer(REG_CANINTF); SPI.transfer(0xA0); SPI.transfer(0x00); desel();
    }
}

void can_diag_window(can_diag_t *out)
{
    out->tec = dg_tec; out->rec = dg_rec; out->eflg = dg_eflg;
    out->err_ev = dg_err_ev; out->txerr = dg_txerr; out->mloa = dg_mloa;
    out->tx_stuck_ms = dg_stuck_ms; out->rxq = dg_rxq;
    dg_tec = dg_rec = dg_eflg = dg_rxq = 0;
    dg_err_ev = dg_txerr = dg_mloa = dg_stuck_ms = 0;
}
#endif
