#include "CAN-MIDI-Organ-Test-CONFIG.h"

#if MODE == 'M'

#include "CAN-MIDI-Organ-Test-MASTER.h"
#include "CAN-MIDI-Organ-Test-CAN.h"
#include <EEPROM.h>

/*
 * Master (adres 0x0): zamienia zdarzenia z CAN na MIDI (Serial) i odwrotnie.
 *  - przycisk (STATE)  -> przełącza rejestr -> CC 20+i, STATE_SET na LED
 *  - potencjometr      -> CC 11, ABSOLUTE do prezentacji (żaluzja 1)
 *  - enkoder (licznik) -> różnica -> stopień crescendo (CC 13), RELATIVE do prezentacji
 *  - MIDI IN: CC 20-27 steruje rejestrami, CC 3 = przygotowana, Program Change = aktywna
 * Lista modułów (adres -> typ) jest w EEPROM (bajt = adres).
 */

#define PD_ACTIVE   0x01
#define PD_PREPARED 0x02
#define PD_SWELL    0x04
#define PD_ALL      (PD_ACTIVE | PD_PREPARED | PD_SWELL)

static can_t can;

static uint8_t  regs;          // stan rejestrów (bit = rejestr)
static uint8_t  regs_dirty;    // rejestry do wysłania do logiki
static uint8_t  btn_last;      // ostatni stan przycisków (wykrywanie zbocza)
static uint8_t  pres_dirty;    // PD_* do wysłania do prezentacji
static int16_t  cresc_delta;   // narosła zmiana crescendo do wysłania
static uint8_t  cresc_stage;   // 0-127
static uint16_t enc_last;
static bool     enc_valid;
static uint16_t act_combo, prp_combo, swell;

// --- MIDI ---------------------------------------------------------------

static void midi_send(uint8_t status, uint8_t d1, uint8_t d2)
{
    Serial.write(status | TEST_MIDI_CHANNEL);
    Serial.write(d1);
    Serial.write(d2);
}

static void set_register(uint8_t i, bool on, bool send_midi)
{
    uint8_t bit = (uint8_t)(1 << i);
    if (((regs & bit) != 0) == on) return;
    if (on) regs |= bit; else regs &= (uint8_t)~bit;
    regs_dirty |= bit;
    if (send_midi) midi_send(0xB0, MIDI_CC_REGISTER_BASE + i, on ? 127 : 0);
}

static void midi_handle(uint8_t status, uint8_t d1, uint8_t d2)
{
    if ((status & 0x0F) != TEST_MIDI_CHANNEL) return;
    if ((status & 0xF0) == 0xB0) {
        if (d1 >= MIDI_CC_REGISTER_BASE && d1 < MIDI_CC_REGISTER_BASE + DEV_LOGIC_REG_COUNT) {
            set_register(d1 - MIDI_CC_REGISTER_BASE, d2 >= 64, false);
        } else if (d1 == MIDI_CC_PREPARED) {
            prp_combo = d2;
            pres_dirty |= PD_PREPARED;
        }
    } else if ((status & 0xF0) == 0xC0) {
        act_combo = d1;
        pres_dirty |= PD_ACTIVE;
    }
}

static void midi_poll()
{
    static uint8_t status, n, d[2];
    while (Serial.available()) {
        uint8_t b = (uint8_t)Serial.read();
        if (b >= 0xF8) continue;                 // realtime
        if (b >= 0xF0) { status = 0; continue; } // SysEx / system - poza zakresem
        if (b & 0x80) { status = b; n = 0; continue; }
        if (!status) continue;
        d[n++] = b;
        uint8_t need = ((status & 0xF0) == 0xC0 || (status & 0xF0) == 0xD0) ? 1 : 2;
        if (n >= need) {
            midi_handle(status, d[0], need == 2 ? d[1] : 0);
            n = 0;
        }
    }
}

// --- CAN ----------------------------------------------------------------

static uint8_t on_message(const can_msg_t *m, void *user)
{
    (void)user;
    if (m->source != TEST_ADDR_LOGIC) return CAN_ST_UNKNOWN_DEVICE;

    switch (m->type) {
    case CAN_MSG_STATE:
        if (m->device_id >= DEV_LOGIC_REG_COUNT) return CAN_ST_UNKNOWN_DEVICE;
        {
            uint8_t bit = (uint8_t)(1 << m->device_id);
            bool pressed = m->payload[0] != 0;
            if (pressed && !(btn_last & bit)) set_register(m->device_id, !(regs & bit), true);
            if (pressed) btn_last |= bit; else btn_last &= (uint8_t)~bit;
        }
        return CAN_ST_OK;

    case CAN_MSG_ABSOLUTE:
        if (m->device_id == DEV_LOGIC_POT) {
            swell = can_msg_u16(m);
            midi_send(0xB0, MIDI_CC_SWELL, (uint8_t)(swell >> 9));
            pres_dirty |= PD_SWELL;
            return CAN_ST_OK;
        }
        if (m->device_id == DEV_LOGIC_ENCODER) {
            uint16_t v = can_msg_u16(m);
            if (enc_valid) {
                int16_t delta = (int16_t)(v - enc_last);
                int16_t st = (int16_t)cresc_stage + delta;
                if (st < 0) st = 0;
                if (st > 127) st = 127;
                if (st != cresc_stage) {
                    cresc_stage = (uint8_t)st;
                    midi_send(0xB0, MIDI_CC_CRESCENDO, cresc_stage);
                }
                cresc_delta += delta;
            }
            enc_last = v;
            enc_valid = true;
            return CAN_ST_OK;
        }
        return CAN_ST_UNKNOWN_DEVICE;

    default:
        return CAN_ST_UNKNOWN_TYPE;
    }
}

static void on_event(const can_event_t *e, void *user)
{
    (void)user;
    switch (e->type) {
    case CAN_EVT_NEED_FULL_STATE:
        if (e->addr == TEST_ADDR_LOGIC) regs_dirty = 0xFF;
        if (e->addr == TEST_ADDR_PRESENTATION) pres_dirty = PD_ALL;
        break;
    case CAN_EVT_MODULE_ONLINE:
        EEPROM.update(e->addr, e->module_type);
        break;
    case CAN_EVT_MODULE_OFFLINE:
        if (e->addr == TEST_ADDR_LOGIC) {   // crescendo wraca do zera, rejestry zostają
            if (cresc_stage) { cresc_stage = 0; midi_send(0xB0, MIDI_CC_CRESCENDO, 0); }
            cresc_delta = 0;
            enc_valid = false;
            btn_last = 0;
        }
        break;
    case CAN_EVT_TYPE_CONFLICT:
        can_master_release(&can, e->addr, 1);   // test: zawsze akceptuj wymianę modułu
        break;
    default:
        break;
    }
}

static void push_registers()
{
    for (uint8_t i = 0; i < DEV_LOGIC_REG_COUNT; i++) {
        uint8_t bit = (uint8_t)(1 << i);
        if (!(regs_dirty & bit)) continue;
        // przy braku modułu stan zostanie wysłany w ramach pełnego stanu
        if (can_send_state_set(&can, TEST_ADDR_LOGIC, i, (regs & bit) ? 1 : 0) != CAN_ERR_OVERFLOW)
            regs_dirty &= (uint8_t)~bit;
    }
}

static void push_presentation()
{
    if ((pres_dirty & PD_ACTIVE) &&
        can_send_value_set(&can, TEST_ADDR_PRESENTATION, DEV_PRES_ACTIVE, act_combo) != CAN_ERR_OVERFLOW)
        pres_dirty &= (uint8_t)~PD_ACTIVE;
    if ((pres_dirty & PD_PREPARED) &&
        can_send_value_set(&can, TEST_ADDR_PRESENTATION, DEV_PRES_PREPARED, prp_combo) != CAN_ERR_OVERFLOW)
        pres_dirty &= (uint8_t)~PD_PREPARED;
    if ((pres_dirty & PD_SWELL) &&
        can_send_absolute(&can, TEST_ADDR_PRESENTATION, DEV_PRES_SWELL1, swell) != CAN_ERR_OVERFLOW)
        pres_dirty &= (uint8_t)~PD_SWELL;
    if (cresc_delta != 0) {
        int r = can_send_relative(&can, TEST_ADDR_PRESENTATION, DEV_PRES_CRESCENDO, cresc_delta);
        if (r != CAN_ERR_OVERFLOW) cresc_delta = 0;
    }
}

#if TEST_CAN_DEBUG
static void on_diag(const can_diag_event_t *e, void *user)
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

void setup_MASTER()
{
    can_hooks_t h = { tcan_send, tcan_now, on_message, on_event, 0 };

    Serial.begin(TEST_MIDI_BAUD);   // MIDI przez Hairless-MIDISerial
    Serial.println(F("MASTER start"));
    bool ok = tcan_begin(CAN_ADDR_MASTER);
    can_init(&can, CAN_ADDR_MASTER, 0, 0, &h);
#if TEST_CAN_DEBUG
    can_diag_set_sink(&can.diag, on_diag, 0);
    Serial.println(ok ? F("MASTER: MCP2515 OK") : F("MASTER: MCP2515 BRAK ODPOWIEDZI"));
#else
    (void)ok;
#endif

    for (uint8_t a = 1; a <= CAN_ADDR_MAX; a++) {
        uint8_t t = EEPROM.read(a);
        if (t != 0 && t != 0xFF) can_master_set_known(&can, a, t);
    }
}

void loop_MASTER()
{
    can_frame_t f;

    while (tcan_receive(&f)) {        
        can_on_frame(&can, &f);
    }

    midi_poll();
    can_tick(&can, millis());
    push_registers();
    push_presentation();
}

#endif
