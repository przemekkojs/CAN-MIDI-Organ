#include "CAN-MIDI-Organ-Test-CONFIG.h"

#if MODE == 'L'

#include "CAN-MIDI-Organ-Test-LOGIC.h"
#include "CAN-MIDI-Organ-Test-CAN.h"
#include <Wire.h>

/*
 * Warstwa logiki: bez własnego stanu - czyta i zapisuje MCP23017 słowem 16-bit.
 *  - wejścia (IN_MASK) po debounce -> IN_STATE [słowo, lo, hi, seq], ponawiane do IN_ACK
 *  - OUT_SET -> zapis wyjść (OUT_MASK, active-low) i OUT_ACK
 *  - żaluzje A0/A1 bezwzględnie, enkoder D4/D5 jako zawijany licznik - ANALOG bez ACK
 */

#define MCP_IODIRA 0x00
#define MCP_GPIOA  0x12
#define MCP_OLATA  0x14

static uint8_t i2c_err;
static uint32_t t_summary;

// Wejścia (słowo 0)
static uint16_t in_raw_last, in_stable, in_sent;
static uint32_t t_in_change, t_in_rd;
static uint8_t  in_seq, in_tries;
static uint32_t t_in_try;
static uint16_t outs;            // ostatnio zapisane wyjścia (logicznie: 1 = świeci)
static uint16_t n_timeout;

// Dane ciągłe
static int16_t  sw_val[2] = { -100, -100 }, sw_sent[2] = { -1, -1 };
static uint32_t t_sw_tx[2], t_sw_rd;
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
    enc_acc += tbl[(enc_prev << 2) | cur];
    enc_prev = cur;
    if (enc_acc >= 4)       { enc_acc = 0; enc_count++; }
    else if (enc_acc <= -4) { enc_acc = 0; enc_count--; }
}

// --- MCP23017 (IOCON.BANK = 0: rejestry A/B parami) ----------------------

static void mcp_write16(uint8_t reg, uint16_t v)
{
    Wire.beginTransmission(TEST_MCP_I2C_ADDR);
    Wire.write(reg);
    Wire.write((uint8_t)v);          // A
    Wire.write((uint8_t)(v >> 8));   // B
    i2c_err = Wire.endTransmission();
}

// Odczyt GPIOAB; false przy błędzie I2C
static bool mcp_read16(uint8_t reg, uint16_t *v)
{
    Wire.beginTransmission(TEST_MCP_I2C_ADDR);
    Wire.write(reg);
    i2c_err = Wire.endTransmission();
    if (i2c_err) return false;
    if (Wire.requestFrom((uint8_t)TEST_MCP_I2C_ADDR, (uint8_t)2) != 2) { i2c_err = 9; return false; }
    uint8_t a = (uint8_t)Wire.read();
    uint8_t b = (uint8_t)Wire.read();
    *v = (uint16_t)(a | ((uint16_t)b << 8));
    return true;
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
}

static void handle_rx()
{
    can_frame_t f;
    uint8_t n = 0;
    while (n < 4 && can_rx(&f)) {
        n++;
        if (f.data[0] >= LOGIC_WORDS) continue;
        if (f.id == ID_IN_ACK && f.len >= 2) {
            if (in_tries && f.data[1] == in_seq) in_tries = 0;
        } else if (f.id == ID_OUT_SET && f.len >= 4) {
            uint16_t v = (uint16_t)(f.data[1] | ((uint16_t)f.data[2] << 8));
            if ((v & OUT_MASK) != outs) {
                write_outs(v);
                Serial.print(F("L OUT 0x")); Serial.println(outs, HEX);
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
    if (raw != in_raw_last) { in_raw_last = raw; t_in_change = now; }
    if (now - t_in_change < DEBOUNCE_MS || in_raw_last == in_stable) return;
    in_stable = in_raw_last;
    in_sent = in_stable;
    in_seq++;
    in_tries = 1;            // nowy stan zastępuje oczekujący
    send_in();
    Serial.print(F("L IN 0x")); Serial.print(in_sent, HEX); Serial.print(F(" seq ")); Serial.println(in_seq);
}

static void retry_inputs(uint32_t now)
{
    if (!in_tries || now - t_in_try < RETRY_MS) return;
    if (in_tries >= RETRY_MAX) {
        in_tries = 0;
        n_timeout++;
        Serial.println(F("L TIMEOUT IN"));
        return;
    }
    in_tries++;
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
    if (now - t_sw_rd >= 5) {
        t_sw_rd = now;
        for (uint8_t i = 0; i < 2; i++) {
            int16_t v = (int16_t)analogRead(pins[i]);
            int16_t d = v - sw_val[i];
            if (d < 0) d = -d;
            if (d >= POT_THRESHOLD || ((v == 0 || v == 1023) && v != sw_val[i])) sw_val[i] = v;
        }
    }
    for (uint8_t i = 0; i < 2; i++) {
        if (sw_val[i] == sw_sent[i] || now - t_sw_tx[i] < ANALOG_PERIOD_MS) continue;
        t_sw_tx[i] = now;
        sw_sent[i] = sw_val[i];
        send_analog((uint8_t)(ANALOG_SWELL1 + i), (uint16_t)sw_val[i]);
    }
    uint16_t c = enc_count;
    if ((!enc_sent_valid || c != enc_sent) && now - t_enc_tx >= ANALOG_PERIOD_MS) {
        t_enc_tx = now;
        enc_sent = c;
        enc_sent_valid = true;
        send_analog(ANALOG_CRESC_CNT, c);
    }
}

// --- setup / loop --------------------------------------------------------

void setup_LOGIC()
{
    Serial.begin(SERIAL_BAUD);
    Serial.println(F("LOGIC start"));
    Serial.print(F("L zworki D6-D9 = ")); Serial.println(read_jumper_address());

    Wire.begin();
    Wire.setClock(I2C_CLOCK);
    Wire.setWireTimeout(3000, true);   // I2C nie może zawiesić pętli
    mcp_write16(MCP_IODIRA, (uint16_t)~OUT_MASK);   // 1 = wejście
    write_outs(0);                                   // LED zgaszone do OUT_SET mastera
    Serial.print(F("L MCP23017 0x")); Serial.print(TEST_MCP_I2C_ADDR, HEX);
    Serial.print(i2c_err ? F(" I2C ERR ") : F(" OK ")); Serial.println(i2c_err);

    pinMode(4, INPUT_PULLUP);
    pinMode(5, INPUT_PULLUP);
    enc_prev = (PIND >> 4) & 0x03;

    // Losowy start seq: pierwsza zmiana po restarcie nie jest brana za duplikat
    in_seq = (uint8_t)(micros() ^ analogRead(A2) ^ (analogRead(A3) << 3));

    while (!can_begin(0x7FF, ID_IN_ACK, ID_OUT_SET,
                      0x7FF, ID_IN_ACK, ID_OUT_SET, ID_IN_ACK, ID_OUT_SET)) {
        Serial.println(F("L CAN INIT FAIL, retry"));
        delay(1000);
    }
    Serial.println(F("L CAN OK"));
}

void loop_LOGIC()
{
    uint32_t now = millis();

    enc_poll();
    handle_rx();
    enc_poll();
    poll_inputs(now);
    enc_poll();
    retry_inputs(now);
    poll_analog(now);
    enc_poll();
    can_check_overflow();
    can_heartbeat(now, 'L');

    if (now - t_summary >= SUMMARY_MS) {
        t_summary = now;
        Serial.print(F("L in=0x")); Serial.print(in_stable, HEX);
        Serial.print(F(" out=0x")); Serial.print(outs, HEX);
        Serial.print(F(" sw1=")); Serial.print(sw_sent[0]);
        Serial.print(F(" sw2=")); Serial.print(sw_sent[1]);
        Serial.print(F(" enc=")); Serial.print(enc_count);
        Serial.print(F(" tx=")); Serial.print(can_tx_count);
        Serial.print(F(" busy=")); Serial.print(can_tx_busy);
        Serial.print(F(" rx=")); Serial.print(can_rx_count);
        Serial.print(F(" ovr=")); Serial.print(can_rx_ovr);
        Serial.print(F(" tmo=")); Serial.print(n_timeout);
        Serial.print(F(" i2c_err=")); Serial.println(i2c_err);
    }
}

#endif
