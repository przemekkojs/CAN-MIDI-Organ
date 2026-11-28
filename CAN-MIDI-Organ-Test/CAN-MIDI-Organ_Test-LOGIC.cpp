#include "CAN-MIDI-Organ-Test-CONFIG.h"

#if MODE == 'L'

#include "CAN-MIDI-Organ-Test-LOGIC.h"
#include "CAN-MIDI-Organ-Test-CAN.h"
#include <Wire.h>

/*
 * Warstwa logiki: przyciski MCP23017 GPA0-1 (wciśnięty = 0), LED GPB0-1
 * (katoda do GPB, świeci przy 0), potencjometr A0, enkoder D4/D5 (polling).
 *  - wciśnięcie -> BTN_EVT [dev, seq], ponawiane co RETRY_MS do BTN_ACK
 *  - LED zmienia się WYŁĄCZNIE z ramek mastera (BTN_ACK, REG_SET)
 *  - REG_SET -> wykonaj i odeślij REG_ACK
 *  - żaluzja i crescendo (0-127, liczone tutaj) -> ANALOG przy zmianie, bez ACK
 */

#define MCP_IODIRA 0x00
#define MCP_IODIRB 0x01
#define MCP_GPIOA  0x12
#define MCP_OLATB  0x15

static uint8_t leds;                 // bit = LED świeci
static uint8_t raw_last, stable;     // przyciski, 1 = wciśnięty
static uint8_t i2c_err;
static uint32_t t_change, t_btn, t_summary;

// Oczekujące zgłoszenia przycisków
static uint8_t  seq[DEV_LOGIC_REG_COUNT];
static uint8_t  tries[DEV_LOGIC_REG_COUNT];   // 0 = nic nie czeka
static uint32_t t_try[DEV_LOGIC_REG_COUNT];
static uint16_t n_timeout;

// Dane ciągłe
static int16_t  pot_val = -100, pot_sent = -1;
static uint8_t  cresc, cresc_sent = 0xFF;
static uint32_t t_pot_tx, t_cresc_tx, t_pot_rd;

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
    if (enc_acc >= 4)       { enc_acc = 0; if (cresc < 127) cresc++; }
    else if (enc_acc <= -4) { enc_acc = 0; if (cresc > 0) cresc--; }
}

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

static void set_led(uint8_t dev, bool on)
{
    uint8_t bit = (uint8_t)(1 << dev);
    uint8_t nl = on ? (uint8_t)(leds | bit) : (uint8_t)(leds & ~bit);
    if (nl == leds) return;
    leds = nl;
    mcp_write(MCP_OLATB, (uint8_t)~leds);   // active-low
    Serial.print(F("L LED ")); Serial.print(dev); Serial.print(' '); Serial.println(on ? 1 : 0);
}

// --- CAN -----------------------------------------------------------------

static void send_btn(uint8_t dev)
{
    uint8_t d[2] = { dev, seq[dev] };
    can_tx(ID_BTN_EVT, d, 2);
    t_try[dev] = millis();
}

static void handle_rx()
{
    can_frame_t f;
    uint8_t n = 0;
    while (n < 4 && can_rx(&f)) {
        n++;
        if (f.len < 3 || f.data[0] >= DEV_LOGIC_REG_COUNT) continue;
        uint8_t dev = f.data[0], s = f.data[1];
        bool on = f.data[2] != 0;
        if (f.id == ID_BTN_ACK) {
            if (tries[dev] && s == seq[dev]) tries[dev] = 0;   // nasze zgłoszenie potwierdzone
            set_led(dev, on);                                  // stan mastera wygrywa zawsze
        } else if (f.id == ID_REG_SET) {
            set_led(dev, on);
            uint8_t d[3] = { dev, s, (uint8_t)(on ? 1 : 0) };
            can_tx(ID_REG_ACK, d, 3);                          // także na duplikat
        }
    }
}

static void poll_buttons(uint32_t now)
{
    if (now - t_btn < 2) return;
    t_btn = now;
    uint8_t raw = (uint8_t)(~mcp_read(MCP_GPIOA) & ((1 << DEV_LOGIC_REG_COUNT) - 1));
    if (raw != raw_last) { raw_last = raw; t_change = now; }
    if (now - t_change < DEBOUNCE_MS || raw_last == stable) return;

    uint8_t pressed = (uint8_t)(raw_last & ~stable);   // zbocza wciśnięcia
    stable = raw_last;
    for (uint8_t i = 0; i < DEV_LOGIC_REG_COUNT; i++) {
        if (!(pressed & (1 << i))) continue;
        seq[i]++;                    // nowe wciśnięcie zastępuje oczekujące
        tries[i] = 1;
        send_btn(i);
        Serial.print(F("L BTN ")); Serial.print(i); Serial.print(F(" seq ")); Serial.println(seq[i]);
    }
}

static void retry_buttons(uint32_t now)
{
    for (uint8_t i = 0; i < DEV_LOGIC_REG_COUNT; i++) {
        if (!tries[i] || now - t_try[i] < RETRY_MS) continue;
        if (tries[i] >= RETRY_MAX) {
            tries[i] = 0;
            n_timeout++;
            Serial.print(F("L TIMEOUT BTN ")); Serial.println(i);
            continue;
        }
        tries[i]++;
        send_btn(i);
    }
}

static void send_analog(uint8_t kind, uint16_t v)
{
    uint8_t d[3] = { kind, (uint8_t)v, (uint8_t)(v >> 8) };
    can_tx(ID_ANALOG, d, 3);
}

static void poll_analog(uint32_t now)
{
    if (now - t_pot_rd >= 5) {
        t_pot_rd = now;
        int16_t v = (int16_t)analogRead(A0);
        int16_t d = v - pot_val;
        if (d < 0) d = -d;
        if (d >= POT_THRESHOLD || ((v == 0 || v == 1023) && v != pot_val)) pot_val = v;   // krańce zawsze dochodzą
    }
    if (pot_val != pot_sent && now - t_pot_tx >= ANALOG_PERIOD_MS) {
        t_pot_tx = now;
        pot_sent = pot_val;
        send_analog(ANALOG_SWELL, (uint16_t)pot_val);
    }
    if (cresc != cresc_sent && now - t_cresc_tx >= ANALOG_PERIOD_MS) {
        t_cresc_tx = now;
        cresc_sent = cresc;
        send_analog(ANALOG_CRESC, cresc);
    }
}

// --- setup / loop --------------------------------------------------------

void setup_LOGIC()
{
    Serial.begin(SERIAL_BAUD);
    Serial.println(F("LOGIC start"));
    Serial.print(F("L zworki D6-D9 = ")); Serial.println(read_jumper_address());

    Wire.begin();
    Wire.setClock(100000);
    Wire.setWireTimeout(3000, true);   // I2C nie może zawiesić pętli
    mcp_write(MCP_IODIRA, 0xFF);
    mcp_write(MCP_IODIRB, 0x00);
    mcp_write(MCP_OLATB, 0xFF);        // LED zgaszone do pierwszej ramki mastera
    Serial.print(F("L MCP23017 0x")); Serial.print(TEST_MCP_I2C_ADDR, HEX);
    Serial.print(i2c_err ? F(" I2C ERR ") : F(" OK ")); Serial.println(i2c_err);

    pinMode(4, INPUT_PULLUP);
    pinMode(5, INPUT_PULLUP);
    enc_prev = (PIND >> 4) & 0x03;

    // Losowy start seq: pierwsze wciśnięcie po restarcie nie jest brane za duplikat
    uint8_t r = (uint8_t)(micros() ^ analogRead(A1) ^ (analogRead(A2) << 3));
    for (uint8_t i = 0; i < DEV_LOGIC_REG_COUNT; i++) seq[i] = (uint8_t)(r + i * 97);

    // Przyjmuj tylko BTN_ACK i REG_SET
    while (!can_begin(0x7FF, ID_BTN_ACK, ID_REG_SET,
                      0x7FF, ID_BTN_ACK, ID_REG_SET, ID_BTN_ACK, ID_REG_SET)) {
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
    retry_buttons(now);
    poll_analog(now);
    enc_poll();
    can_check_overflow();
    can_heartbeat(now, 'L');

    if (now - t_summary >= SUMMARY_MS) {
        t_summary = now;
        Serial.print(F("L btn=0x")); Serial.print(stable, HEX);
        Serial.print(F(" led=0x")); Serial.print(leds, HEX);
        Serial.print(F(" pot=")); Serial.print(pot_sent);
        Serial.print(F(" cresc=")); Serial.print(cresc);
        Serial.print(F(" tx=")); Serial.print(can_tx_count);
        Serial.print(F(" busy=")); Serial.print(can_tx_busy);
        Serial.print(F(" rx=")); Serial.print(can_rx_count);
        Serial.print(F(" ovr=")); Serial.print(can_rx_ovr);
        Serial.print(F(" tmo=")); Serial.print(n_timeout);
        Serial.print(F(" i2c_err=")); Serial.println(i2c_err);
    }
}

#endif
