#include "CAN-MIDI-Organ-Test-CONFIG.h"

#if MODE == 'L'

#include "CAN-MIDI-Organ-Test-LOGIC.h"
#include "CAN-MIDI-Organ-Test-CAN.h"
#include <Wire.h>

/*
 * Warstwa logiki (lite): przyciski MCP23017 GPA0-1 (wciśnięty = 0), LED GPB0-1
 * (katoda do GPB, świeci przy 0), potencjometr A0, enkoder D4/D5 (PCINT2).
 * Wysyła ID_LOGIC_STATE przy zmianie i pełny stan co REFRESH_MS.
 * Odbiera ID_LED_SET.
 */

#define MCP_IODIRA 0x00
#define MCP_IODIRB 0x01
#define MCP_GPIOA  0x12
#define MCP_OLATB  0x15

static uint8_t leds;                 // bit = LED świeci
static uint8_t raw_last, stable;     // przyciski, 1 = wciśnięty
static uint8_t sent_btn;             // ostatnio wysłany stan przycisków
static int16_t pot_sent = -100;
static uint16_t enc_sent;
static uint8_t i2c_err;
static bool analog_due;
static uint8_t btn_burst;           // ile razy jeszcze powtórzyć stan po zmianie
static uint32_t t_burst;
static uint32_t t_change, t_btn, t_pot, t_enc, t_refresh, t_summary;

// --- enkoder (polling, bez przerwań: D4 = CLK, D5 = DT) -----------------
// enc_poll() jest wołane kilka razy w każdym obiegu pętli.

static uint16_t enc_count;
static int8_t enc_acc;
static uint8_t enc_prev;

static void enc_poll()
{
    static const int8_t tbl[16] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};
    uint8_t cur = (PIND >> 4) & 0x03;
    if (cur == enc_prev) return;
    enc_acc += tbl[(enc_prev << 2) | cur];
    enc_prev = cur;
    if (enc_acc >= 4) { enc_acc = 0; enc_count++; }
    else if (enc_acc <= -4) { enc_acc = 0; enc_count--; }
}

static uint16_t enc_read() { return enc_count; }

// --- MCP23017 ------------------------------------------------------------

static void mcp_write(uint8_t reg, uint8_t v)
{
    Wire.beginTransmission(TEST_MCP_I2C_ADDR);
    Wire.write(reg);
    Wire.write(v);
    i2c_err = Wire.endTransmission();
}

// 0xFF (nic nie wciśnięte) przy błędzie I2C
static uint8_t mcp_read(uint8_t reg)
{
    Wire.beginTransmission(TEST_MCP_I2C_ADDR);
    Wire.write(reg);
    i2c_err = Wire.endTransmission();
    if (i2c_err) return 0xFF;
    if (Wire.requestFrom((uint8_t)TEST_MCP_I2C_ADDR, (uint8_t)1) != 1) { i2c_err = 9; return 0xFF; }
    return (uint8_t)Wire.read();
}

static void leds_apply() { mcp_write(MCP_OLATB, (uint8_t)~leds); }   // active-low

// --- CAN -----------------------------------------------------------------

static bool send_state(uint8_t kind, uint8_t dev, uint16_t v)
{
    uint8_t d[4] = { kind, dev, (uint8_t)v, (uint8_t)(v >> 8) };
    return can_tx(ID_LOGIC_STATE, d, 4);
}

static void send_buttons(uint8_t mask)
{
    for (uint8_t i = 0; i < DEV_LOGIC_REG_COUNT; i++) {
        uint8_t bit = (uint8_t)(1 << i);
        if (!(mask & bit)) continue;
        if (send_state(KIND_BUTTON, i, (stable & bit) ? 1 : 0)) {
            bool changed = (sent_btn ^ stable) & bit;
            sent_btn = (uint8_t)((sent_btn & ~bit) | (stable & bit));
            if (!changed) continue;   // odświeżenie - bez logu
            Serial.print(F("L TX BTN ")); Serial.print(i); Serial.print(' '); Serial.println((stable & bit) ? 1 : 0);
        }
    }
}

static void handle_rx()
{
    can_frame_t f;
    uint8_t n = 0;
    while (n < 4 && can_rx(&f)) {
        n++;
        if (f.id != ID_LED_SET || f.len < 2 || f.data[0] >= DEV_LOGIC_REG_COUNT) continue;
        uint8_t bit = (uint8_t)(1 << f.data[0]);
        uint8_t nl = f.data[1] ? (uint8_t)(leds | bit) : (uint8_t)(leds & ~bit);
        if (nl != leds) {
            leds = nl;
            leds_apply();
            Serial.print(F("L RX LED ")); Serial.print(f.data[0]); Serial.print(' '); Serial.println(f.data[1] ? 1 : 0);
        }
    }
}

static void poll_buttons(uint32_t now)
{
    if (now - t_btn < 2) return;
    t_btn = now;
    uint8_t raw = (uint8_t)(~mcp_read(MCP_GPIOA) & ((1 << DEV_LOGIC_REG_COUNT) - 1));
    if (raw != raw_last) { raw_last = raw; t_change = now; }
    if (now - t_change >= DEBOUNCE_MS) stable = raw_last;
    uint8_t diff = stable ^ sent_btn;
    if (diff) { send_buttons(diff); btn_burst = BURST_COUNT; t_burst = now; }
}

static void poll_pot(uint32_t now, bool force)
{
    if (!force && now - t_pot < SEND_PERIOD_MS) return;
    t_pot = now;
    int16_t v = (int16_t)analogRead(A0);
    int16_t d = v - pot_sent;
    if (d < 0) d = -d;
    if (!force && d < POT_THRESHOLD) return;
    if (send_state(KIND_POT, 0, (uint16_t)v)) pot_sent = v;
}

static void poll_encoder(uint32_t now, bool force)
{
    if (!force && now - t_enc < SEND_PERIOD_MS) return;
    uint16_t c = enc_read();
    if (!force && c == enc_sent) return;
    t_enc = now;
    if (send_state(KIND_ENCODER, 0, c)) enc_sent = c;
}

// --- setup / loop --------------------------------------------------------

void setup_LOGIC()
{
    Serial.begin(SERIAL_BAUD);
    Serial.println(F("LOGIC lite start"));
    Serial.print(F("L zworki D6-D9 = ")); Serial.println(read_jumper_address());

    Wire.begin();
    Wire.setClock(100000);
    Wire.setWireTimeout(3000, true);   // I2C nie może zawiesić pętli
    mcp_write(MCP_IODIRA, 0xFF);
    mcp_write(MCP_IODIRB, 0x00);
    leds_apply();
    Serial.print(F("L MCP23017 0x")); Serial.print(TEST_MCP_I2C_ADDR, HEX);
    Serial.println(i2c_err ? F(" I2C ERR") : F(" OK"));

    pinMode(4, INPUT_PULLUP);
    pinMode(5, INPUT_PULLUP);
    enc_prev = (PIND >> 4) & 0x03;

    while (!can_begin()) {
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
    poll_buttons(now);
    enc_poll();
    can_check_overflow();

    // Zmiana przycisku idzie kilka razy (zamiast ACK) - zgubiona ramka nie czeka 500 ms
    if (btn_burst && now - t_burst >= BURST_GAP_MS) {
        t_burst = now;
        btn_burst--;
        send_buttons((1 << DEV_LOGIC_REG_COUNT) - 1);
    }

    // Pełny stan co REFRESH_MS, rozłożony w czasie (MCP2515 ma 3 bufory TX):
    // przyciski od razu, potencjometr i enkoder po połowie okresu.
    bool analog_refresh = false;
    if (now - t_refresh >= REFRESH_MS) {
        t_refresh = now;
        send_buttons((1 << DEV_LOGIC_REG_COUNT) - 1);
        analog_due = true;
    } else if (analog_due && now - t_refresh >= REFRESH_MS / 2) {
        analog_due = false;
        analog_refresh = true;
    }
    poll_pot(now, analog_refresh);
    enc_poll();
    poll_encoder(now, analog_refresh);

    if (now - t_summary >= SUMMARY_MS) {
        t_summary = now;
        Serial.print(F("L btn=0x")); Serial.print(stable, HEX);
        Serial.print(F(" led=0x")); Serial.print(leds, HEX);
        Serial.print(F(" pot=")); Serial.print(pot_sent);
        Serial.print(F(" enc=")); Serial.print(enc_sent);
        Serial.print(F(" tx=")); Serial.print(can_tx_count);
        Serial.print(F(" busy=")); Serial.print(can_tx_busy);
        Serial.print(F(" rx=")); Serial.print(can_rx_count);
        Serial.print(F(" ovr=")); Serial.print(can_rx_ovr);
        Serial.print(F(" i2c_err=")); Serial.println(i2c_err);
    }
}

#endif
