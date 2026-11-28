#include "CAN-MIDI-Organ-Test-CONFIG.h"

#if MODE == 'L'

#include "CAN-MIDI-Organ-Test-LOGIC.h"
#include "CAN-MIDI-Organ-Test-CAN.h"
#include <Wire.h>

/*
 * Warstwa logiki: 8 przycisków (MCP23017 GPA0-7, wciśnięty = 0) + 8 LED
 * (GPB0-7 -> bramki MOSFET), potencjometr na A0, enkoder KY-040 na D4/D5 (PCINT).
 * Wysyła STATE (z ACK), ABSOLUTE potencjometru i licznika enkodera (bez ACK).
 * Wejścia nie znają funkcji - przypisanie do rejestrów/żaluzji/crescendo robi master.
 */

#define MCP_IODIRA 0x00
#define MCP_IODIRB 0x01
#define MCP_GPIOA  0x12
#define MCP_OLATB  0x15

#define DEBOUNCE_MS   20
#define POT_THRESHOLD 3
#define SEND_PERIOD   20   // min. odstęp wysyłania ciągłych danych [ms]

static can_t can;
static bool addr_ok;
static bool can_ok;

static uint8_t leds;            // stan LED z mastera
static uint8_t raw_last;        // ostatni odczyt przycisków (1 = wciśnięty)
static uint8_t stable;          // ustabilizowany stan przycisków
static uint8_t reported;        // stan znany masterowi
static uint32_t t_change, t_poll, t_pot, t_enc;
static int16_t pot_sent = -100; // -100 = wymuś wysłanie
static bool enc_force = true;
static uint16_t enc_sent;

// --- enkoder (PCINT2: D4 = CLK, D5 = DT) -----------------------------------

static volatile uint16_t enc_count;   // zawijany licznik w "zatrzaskach"
static volatile int8_t enc_acc;
static volatile uint8_t enc_prev;
static volatile uint16_t isr_count;   // diagnostyka: liczba przerwań enkodera

ISR(PCINT2_vect)
{
    static const int8_t tbl[16] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};
    isr_count++;
    uint8_t cur = (PIND >> 4) & 0x03;
    enc_acc += tbl[(enc_prev << 2) | cur];
    enc_prev = cur;
    if (enc_acc >= 4) { enc_acc = 0; enc_count++; }
    else if (enc_acc <= -4) { enc_acc = 0; enc_count--; }
}

static uint16_t enc_read()
{
    noInterrupts();
    uint16_t c = enc_count;
    interrupts();
    return c;
}

// --- MCP23017 --------------------------------------------------------------

static void mcp_write(uint8_t reg, uint8_t v)
{
    Wire.beginTransmission(TEST_MCP_I2C_ADDR);
    Wire.write(reg);
    Wire.write(v);
    Wire.endTransmission();
}

static uint8_t i2c_err;         // ostatni kod Wire.endTransmission() przy odczycie (0 = OK)
static uint32_t loop_count;     // diagnostyka: liczba obiegów loop()

static uint8_t mcp_read(uint8_t reg)
{
    Wire.beginTransmission(TEST_MCP_I2C_ADDR);
    Wire.write(reg);
    i2c_err = Wire.endTransmission();
    if (i2c_err != 0) return 0xFF;   // brak układu = nic nie wciśnięte
    if (Wire.requestFrom((uint8_t)TEST_MCP_I2C_ADDR, (uint8_t)1) != 1) return 0xFF;
    return (uint8_t)Wire.read();
}

static bool mcp_present()
{
    Wire.beginTransmission(TEST_MCP_I2C_ADDR);
    return Wire.endTransmission() == 0;
}

static void leds_apply() { mcp_write(MCP_OLATB, TEST_LED_ACTIVE_LOW ? (uint8_t)~leds : leds); }

// --- CAN -------------------------------------------------------------------

static uint8_t on_message(const can_msg_t *m, void *user)
{
    (void)user;
    if (m->type != CAN_MSG_STATE_SET) return CAN_ST_UNKNOWN_TYPE;
    if (m->device_id >= DEV_LOGIC_REG_COUNT) return CAN_ST_UNKNOWN_DEVICE;
    if (m->payload[0] > 1) return CAN_ST_INVALID_PAYLOAD;
    if (m->payload[0]) leds |= (uint8_t)(1 << m->device_id);
    else leds &= (uint8_t)~(1 << m->device_id);
    leds_apply();
    return CAN_ST_OK;
}

static void on_event(const can_event_t *e, void *user)
{
    (void)user;
    switch (e->type) {
    case CAN_EVT_NEED_FULL_STATE:   // wyślij aktualny stan wszystkich wejść
        reported = (uint8_t)~stable;
        pot_sent = -100;
        enc_force = true;
        break;
    case CAN_EVT_MASTER_LOST:       // wyjścia wygaszone
        leds = 0;
        leds_apply();
        break;
    default:
        break;
    }
}

static void poll_buttons(uint32_t now)
{
    uint8_t raw = (uint8_t)~mcp_read(MCP_GPIOA);
#if TEST_CAN_DEBUG
    static uint8_t dbg_raw = 0xA5;
    if (raw != dbg_raw) {
        dbg_raw = raw;
        Serial.print(F("LOGIC: GPIOA raw(1=wcisniety)=0x")); Serial.print(raw, HEX);
        Serial.print(F(" i2c_err=")); Serial.println(i2c_err);
    }
#endif
    if (raw != raw_last) { raw_last = raw; t_change = now; }
    if ((uint16_t)(now - t_change) >= DEBOUNCE_MS) stable = raw_last;

    uint8_t diff = stable ^ reported;
    for (uint8_t i = 0; diff && i < DEV_LOGIC_REG_COUNT; i++) {
        uint8_t bit = (uint8_t)(1 << i);
        if (!(diff & bit)) continue;
        // sukces = ramka przyjęta do wysłania (ACK obsługuje biblioteka);
        // przed SYSTEM_READY ramka nie jest przyjmowana, więc stan trafi do mastera później
        int r = can_send_state(&can, CAN_ADDR_MASTER, i, (stable & bit) ? 1 : 0);
        if (r == CAN_OK) reported ^= bit;
#if TEST_CAN_DEBUG
        else {
            static uint32_t t_err;
            if ((uint16_t)(millis() - t_err) >= 1000) {
                t_err = millis();
                Serial.print(F("LOGIC: can_send_state(dev ")); Serial.print(i);
                Serial.print(F(") = ")); Serial.println(r);
            }
        }
#endif
    }
}

static void poll_analog(uint32_t now)
{
    if ((uint16_t)(now - t_pot) < SEND_PERIOD) return;
    t_pot = now;
    int16_t v = (int16_t)analogRead(A0);
    int16_t d = v - pot_sent;
    if (d < 0) d = -d;
    if (d < POT_THRESHOLD) return;
    uint16_t scaled = (uint16_t)((uint16_t)v * 64u + ((uint16_t)v >> 4));   // 0-1023 -> 0-65535
    if (can_send_absolute(&can, CAN_ADDR_MASTER, DEV_LOGIC_POT, scaled) == CAN_OK) pot_sent = v;
}

static void poll_encoder(uint32_t now)
{
    if ((uint16_t)(now - t_enc) < SEND_PERIOD) return;
    uint16_t c = enc_read();
    if (c == enc_sent && !enc_force) return;
    t_enc = now;
    if (can_send_absolute(&can, CAN_ADDR_MASTER, DEV_LOGIC_ENCODER, c) == CAN_OK) {
        enc_sent = c;
        enc_force = false;
    }
}

void setup_LOGIC()
{
    can_hooks_t h = { tcan_send, tcan_now, on_message, on_event, 0 };

    Serial.begin(TEST_MIDI_BAUD);
    Serial.println(F("LOGIC start"));

    Wire.begin();
    Wire.setClock(400000);
#if TEST_CAN_DEBUG
    Serial.print(F("LOGIC: I2C MCP23017 0x")); Serial.print(TEST_MCP_I2C_ADDR, HEX);
    Serial.println(mcp_present() ? F(" OK") : F(" BRAK ODPOWIEDZI"));
#endif
    mcp_write(MCP_IODIRA, 0xFF);   // przyciski
    mcp_write(MCP_IODIRB, 0x00);   // bramki MOSFET (LED)
    leds_apply();

    pinMode(4, INPUT_PULLUP);      // + zewnętrzne pull-upy 10 kΩ; bez nich niepodłączone piny pływają i zalewają CPU przerwaniami
    pinMode(5, INPUT_PULLUP);
    enc_prev = (PIND >> 4) & 0x03;
    PCICR |= _BV(PCIE2);
    PCMSK2 |= _BV(PCINT20) | _BV(PCINT21);

    uint8_t addr = tcan_read_module_address();
    can_ok = tcan_begin(addr);
    int r = can_init(&can, addr, CAN_MODULE_EXTRA, DEV_LOGIC_COUNT, &h);
    addr_ok = r == CAN_OK;
#if TEST_CAN_DEBUG
    can_diag_set_sink(&can.diag, tcan_diag_print, 0);
    Serial.print(F("LOGIC: adres ze zworek = ")); Serial.print(addr);
    Serial.print(F(" (oczekiwany ")); Serial.print(TEST_ADDR_LOGIC); Serial.println(')');
    if (addr == CAN_ADDR_MASTER) Serial.println(F("LOGIC: UWAGA adres 0 = adres MASTERA (brak zworek?)"));
    else if (addr != TEST_ADDR_LOGIC) Serial.println(F("LOGIC: UWAGA master akceptuje tylko adres LOGIC"));
    Serial.println(can_ok ? F("LOGIC: MCP2515 OK") : F("LOGIC: MCP2515 BRAK ODPOWIEDZI"));
    Serial.print(F("LOGIC: can_init = ")); Serial.println(r);
#endif
}

void loop_LOGIC()
{
    uint32_t now = millis();
    loop_count++;

#if TEST_CAN_DEBUG
    static uint32_t t_dbg;
    if ((uint16_t)(now - t_dbg) >= 2000) {   // co 2 s: stan modułu
        t_dbg = now;
        Serial.print(F("LOGIC: addr_ok=")); Serial.print(addr_ok);
        Serial.print(F(" can_ok=")); Serial.print(can_ok);
        Serial.print(F(" running=")); Serial.print(addr_ok && can_is_running(&can));
        Serial.print(F(" state=")); Serial.print(can.state);
        Serial.print(F(" flags=0x")); Serial.print(can.flags, HEX);
        Serial.print(F(" loops=")); Serial.print(loop_count); loop_count = 0;
        noInterrupts(); uint16_t isr = isr_count; isr_count = 0; interrupts();
        Serial.print(F(" isr=")); Serial.print(isr);
        Serial.print(F(" i2c_err=")); Serial.print(i2c_err);
        Serial.print(F(" btn=0x")); Serial.print(stable, HEX);
        Serial.print(F(" rep=0x")); Serial.print(reported, HEX);
        Serial.print(F(" tx=")); Serial.print(tcan_tx_count);
        Serial.print(F(" busy=")); Serial.print(tcan_tx_busy);
        Serial.print(F(" lastRxId=0x")); Serial.println(tcan_last_rx_id, HEX);
    }
#endif

    if (!addr_ok || !can_ok) {   // zły adres: LED migają wolno (250 ms), brak MCP2515: szybko (100 ms)
        if ((uint16_t)(now - t_poll) >= (addr_ok ? 100 : 250)) { t_poll = now; leds = (uint8_t)~leds; leds_apply(); }
        return;
    }

#if TEST_CAN_DEBUG
    // Znaczniki etapów w pierwszych obiegach: pokazują, gdzie pętla się zatrzymuje.
    static uint8_t dbg_pass;
    bool dbg = dbg_pass < 12;
    if (dbg) { dbg_pass++; Serial.print(F("LOGIC: pass ")); Serial.print(dbg_pass); Serial.print(F(" t=")); Serial.println(now); }
    #define DBG(txt) do { if (dbg) Serial.println(F(txt)); } while (0)
#else
    #define DBG(txt) do {} while (0)
#endif

    can_frame_t f;
    uint8_t nrx = 0;
    DBG("  recv");
    while (nrx < 8 && tcan_receive(&f)) { nrx++; can_on_frame(&can, &f); }   // limit: pętla nie może wisieć w odbiorze
    DBG("  tick");
    can_tick(&can, now);

    if ((uint16_t)(now - t_poll) >= 2) {
        t_poll = now;
        DBG("  buttons");
        poll_buttons(now);
    }
    DBG("  analog");
    poll_analog(now);
    DBG("  encoder");
    poll_encoder(now);
    DBG("  done");
}

#endif
