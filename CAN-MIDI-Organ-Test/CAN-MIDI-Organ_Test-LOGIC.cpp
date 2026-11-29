#include "CAN-MIDI-Organ-Test-CONFIG.h"

#if MODE == 'L'

#include "CAN-MIDI-Organ-Test-LOGIC.h"
#include "CAN-MIDI-Organ-Test-CAN.h"
#include <Wire.h>

/*
 * Warstwa logiki: bez własnego stanu - czyta i zapisuje MCP23017 słowem 16-bit.
 *  - wejścia (IN_MASK) po debounce -> IN_STATE [słowo, lo, hi, seq], ponawiane do IN_ACK
 *  - OUT_SET -> zapis wyjść (OUT_MASK, active-low) i OUT_ACK
 *  - żaluzje A0/A1 kwantyzowane do POT_BITS z histerezą, obie w jednej ramce POTS;
 *    enkoder D4/D5 jako zawijany licznik (ANALOG kind 3) - bez ACK
 */

#define MCP_IODIRA 0x00
#define MCP_GPIOA  0x12
#define MCP_OLATA  0x14

static uint8_t i2c_err;

#if SERIAL_DEBUG
// Pomiar czasu operacji I2C, błędy i timeouty Wire
static void i2c_done(uint32_t t0)
{
    DIAG_MAX(DM_I2C_US, micros() - t0);
    if (i2c_err) DIAG_COUNT(DC_I2C_ERR);
    if (Wire.getWireTimeoutFlag()) { DIAG_COUNT(DC_WIRE_TO); Wire.clearWireTimeoutFlag(); }
}
#define I2C_BEGIN() uint32_t i2c_t0 = micros()
#define I2C_END()   i2c_done(i2c_t0)
#else
#define I2C_BEGIN() do {} while (0)
#define I2C_END()   do {} while (0)
#endif

// Wejścia (słowo 0)
static uint16_t in_raw_last, in_stable, in_sent;
static uint32_t t_in_change, t_in_rd, t_in_first;
static uint8_t  in_seq, in_tries;
static uint32_t t_in_try;
static uint16_t outs;            // ostatnio zapisane wyjścia (logicznie: 1 = świeci)

// Dane ciągłe
static int16_t  pot_q[2] = { -1, -1 }, pot_sent[2] = { -1, -1 };
static uint32_t t_pot_tx, t_pot_rd;
static uint16_t enc_count, enc_sent;
static bool     enc_sent_valid;
static uint32_t t_enc_tx;

// --- enkoder (polling, bez przerwań: D4 = CLK, D5 = DT) -----------------

static int8_t enc_acc;
static uint8_t enc_prev;

static void enc_poll()
{
    static const int8_t tbl[16] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};
    uint8_t cur = (PIND >> 4) & 0x03;
    if (cur == enc_prev) return;
    int8_t t = tbl[(enc_prev << 2) | cur];
    if (t == 0) DIAG_COUNT(DC_ENC_BAD);   // skok o 2 stany lub szum
    enc_acc += t;
    enc_prev = cur;
    if (enc_acc >= 4)       { enc_acc = 0; enc_count++; DIAG_COUNT(DC_ENC_STEPS); }
    else if (enc_acc <= -4) { enc_acc = 0; enc_count--; DIAG_COUNT(DC_ENC_STEPS); }
}

// --- MCP23017 (IOCON.BANK = 0: rejestry A/B parami) ----------------------

static void mcp_write16(uint8_t reg, uint16_t v)
{
    I2C_BEGIN();
    Wire.beginTransmission(TEST_MCP_I2C_ADDR);
    Wire.write(reg);
    Wire.write((uint8_t)v);          // A
    Wire.write((uint8_t)(v >> 8));   // B
    i2c_err = Wire.endTransmission();
    I2C_END();
}

// Odczyt GPIOAB; false przy błędzie I2C
static bool mcp_read16(uint8_t reg, uint16_t *v)
{
    I2C_BEGIN();
    bool ok = false;
    Wire.beginTransmission(TEST_MCP_I2C_ADDR);
    Wire.write(reg);
    i2c_err = Wire.endTransmission();
    if (!i2c_err) {
        if (Wire.requestFrom((uint8_t)TEST_MCP_I2C_ADDR, (uint8_t)2) != 2) {
            i2c_err = 9;
        } else {
            uint8_t a = (uint8_t)Wire.read();
            uint8_t b = (uint8_t)Wire.read();
            *v = (uint16_t)(a | ((uint16_t)b << 8));
            ok = true;
        }
    }
    I2C_END();
    return ok;
}

static void write_outs(uint16_t v)
{
    outs = (uint16_t)(v & OUT_MASK);
    mcp_write16(MCP_OLATA, (uint16_t)~outs);   // LED active-low
}

// --- CAN -----------------------------------------------------------------

static void send_in()
{
    uint8_t d[4] = { 0, (uint8_t)in_sent, (uint8_t)(in_sent >> 8), in_seq };
    can_tx(ID_IN_STATE, d, 4);
    t_in_try = millis();
    DIAG_COUNT(DC_IN_TX);
}

static void handle_rx()
{
    can_frame_t f;
    uint8_t n = 0;
    while (n < 4 && can_rx(&f)) {
        n++;
        if (f.data[0] >= LOGIC_WORDS) continue;
        if (f.id == ID_IN_ACK && f.len >= 2) {
            if (in_tries && f.data[1] == in_seq) {
                in_tries = 0;
                DIAG_AVG(DA_ACK, millis() - t_in_first);
                DIAG_MAX(DM_ACK_MS, millis() - t_in_first);
            }
        } else if (f.id == ID_OUT_SET && f.len >= 4) {
            uint16_t v = (uint16_t)(f.data[1] | ((uint16_t)f.data[2] << 8));
            if ((v & OUT_MASK) != outs) {
                write_outs(v);
            }
            uint8_t d[4] = { f.data[0], f.data[3], (uint8_t)outs, (uint8_t)(outs >> 8) };
            can_tx(ID_OUT_ACK, d, 4);   // także na duplikat
        }
    }
}

static void poll_inputs(uint32_t now)
{
    if (now - t_in_rd < 2) return;
    t_in_rd = now;
    uint16_t v;
    if (!mcp_read16(MCP_GPIOA, &v)) return;
    uint16_t raw = (uint16_t)(~v & IN_MASK);   // wciśnięty = 0 -> bit 1
    if (raw != in_raw_last) { in_raw_last = raw; t_in_change = now; DIAG_COUNT(DC_IN_RAW); }
    if (now - t_in_change < DEBOUNCE_MS || in_raw_last == in_stable) return;
    in_stable = in_raw_last;
    in_sent = in_stable;
    in_seq++;
    in_tries = 1;            // nowy stan zastępuje oczekujący
    t_in_first = now;
    DIAG_COUNT(DC_IN_ACC);
    send_in();
}

static void retry_inputs(uint32_t now)
{
    if (!in_tries || now - t_in_try < RETRY_MS) return;
    if (in_tries >= RETRY_MAX) {
        in_tries = 0;
        DIAG_COUNT(DC_IN_TMO);
        DIAG_EVENT(F("TIMEOUT_IN"), in_seq, 0);
        return;
    }
    in_tries++;
    DIAG_COUNT(DC_IN_RETRY);
    send_in();
}

static void send_analog(uint8_t kind, uint16_t v)
{
    uint8_t d[3] = { kind, (uint8_t)v, (uint8_t)(v >> 8) };
    can_tx(ID_ANALOG, d, 3);
}

static void poll_analog(uint32_t now)
{
    static const uint8_t pins[2] = { A0, A1 };
    if (now - t_pot_rd >= 5) {
        t_pot_rd = now;
        for (uint8_t i = 0; i < 2; i++) {
            int16_t q = pot_quant((int16_t)analogRead(pins[i]), pot_q[i], POT_BITS, POT_THRESHOLD);
            if (q != pot_q[i]) { pot_q[i] = q; DIAG_COUNT(DC_POT_EV); }
        }
    }
    if ((pot_q[0] != pot_sent[0] || pot_q[1] != pot_sent[1]) && now - t_pot_tx >= ANALOG_PERIOD_MS) {
        t_pot_tx = now;
        pot_sent[0] = pot_q[0];
        pot_sent[1] = pot_q[1];
        uint8_t d[4], n;
        if (POT_BITS > 8) {
            d[0] = (uint8_t)pot_q[0]; d[1] = (uint8_t)(pot_q[0] >> 8);
            d[2] = (uint8_t)pot_q[1]; d[3] = (uint8_t)(pot_q[1] >> 8);
            n = 4;
        } else {
            d[0] = (uint8_t)pot_q[0]; d[1] = (uint8_t)pot_q[1];
            n = 2;
        }
        can_tx(ID_POTS, d, n);
        DIAG_COUNT(DC_POT_TX);
    }
    uint16_t c = enc_count;
    if ((!enc_sent_valid || c != enc_sent) && now - t_enc_tx >= ANALOG_PERIOD_MS) {
        t_enc_tx = now;
        enc_sent = c;
        enc_sent_valid = true;
        send_analog(ANALOG_CRESC_CNT, c);
        DIAG_COUNT(DC_ENC_TX);
    }
}

// --- setup / loop --------------------------------------------------------

void setup_LOGIC()
{
    DIAG_BEGIN('L');
    DIAG_EVENT(F("ADDR"), read_jumper_address(), 0);

    Wire.begin();
    Wire.setClock(I2C_CLOCK);
    Wire.setWireTimeout(3000, true);   // I2C nie może zawiesić pętli
    mcp_write16(MCP_IODIRA, (uint16_t)~OUT_MASK);   // 1 = wejście
    write_outs(0);                                   // LED zgaszone do OUT_SET mastera
    DIAG_EVENT(F("START"), TEST_MCP_I2C_ADDR, i2c_err);

    pinMode(4, INPUT_PULLUP);
    pinMode(5, INPUT_PULLUP);
    enc_prev = (PIND >> 4) & 0x03;

    // Losowy start seq: pierwsza zmiana po restarcie nie jest brana za duplikat
    in_seq = (uint8_t)(micros() ^ analogRead(A2) ^ (analogRead(A3) << 3));

    while (!can_begin(0x7FF, ID_IN_ACK, ID_OUT_SET,
                      0x7FF, ID_IN_ACK, ID_OUT_SET, ID_IN_ACK, ID_OUT_SET)) {
        DIAG_EVENT(F("CAN_INIT_FAIL"), 0, 0);
        delay(1000);
    }
    DIAG_EVENT(F("CAN_OK"), 0, 0);
}

void loop_LOGIC()
{
    uint32_t now = millis();
    DIAG_LOOP(now);

    enc_poll();
    DIAG_SEC(DS_CAN, handle_rx());
    enc_poll();
    DIAG_SEC(DS_BUS, poll_inputs(now));
    enc_poll();
    DIAG_SEC(DS_CAN, retry_inputs(now));
    DIAG_SEC(DS_AN, poll_analog(now));
    enc_poll();
    DIAG_SEC(DS_CAN, can_check_overflow(); can_heartbeat(now, 'L'));
}

#endif
