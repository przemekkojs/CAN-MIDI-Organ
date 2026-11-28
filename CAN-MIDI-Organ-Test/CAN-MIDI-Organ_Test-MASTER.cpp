#include "CAN-MIDI-Organ-Test-CONFIG.h"

#if MODE == 'M'

#include "CAN-MIDI-Organ-Test-MASTER.h"
#include "CAN-MIDI-Organ-Test-CAN.h"

/*
 * Master: jedyne źródło prawdy o rejestrach.
 *  - BTN_EVT [dev, seq]: nowy seq -> przełącz rejestr; zawsze BTN_ACK ze stanem
 *  - REG_SET do LOGIC ponawiany do REG_ACK; regs zmienia się dopiero po ACK
 *    (używane do synchronizacji, gdy LOGIC pojawi się na magistrali)
 *  - ANALOG -> swell / cresc (wartości bezwzględne)
 *  - DISPLAY do PRESENTATION co DISPLAY_MS
 *  - heartbeat LOGIC / PRES: LOST po LOST_MS ciszy, BACK po powrocie
 */

static uint8_t  regs;                          // bit = rejestr włączony
static uint16_t swell;                         // 0-1023
static uint8_t  cresc;                         // 0-127

static uint8_t  last_seq[DEV_LOGIC_REG_COUNT];
static uint8_t  seq_valid;                     // bit = last_seq ważny

// Oczekujące REG_SET
static uint8_t  set_seq[DEV_LOGIC_REG_COUNT];
static uint8_t  set_on[DEV_LOGIC_REG_COUNT];
static uint8_t  set_tries[DEV_LOGIC_REG_COUNT];   // 0 = nic nie czeka
static uint32_t set_t[DEV_LOGIC_REG_COUNT];
static uint16_t n_timeout;

// Heartbeat
struct node_t { uint8_t addr; char name; bool alive; uint32_t t_seen; };
static node_t nodes[2] = { { ADDR_LOGIC, 'L', false, 0 }, { ADDR_PRES, 'P', false, 0 } };

static uint32_t t_display, t_summary;

static void send_reg_frame(uint16_t id, uint8_t dev, uint8_t s, uint8_t on)
{
    uint8_t d[3] = { dev, s, on };
    can_tx(id, d, 3);
}

static void reg_set(uint8_t dev, bool on)
{
    set_seq[dev]++;
    set_on[dev] = on ? 1 : 0;
    set_tries[dev] = 1;
    set_t[dev] = millis();
    send_reg_frame(ID_REG_SET, dev, set_seq[dev], set_on[dev]);
}

static void on_btn(const can_frame_t *f)
{
    if (f->len < 2 || f->data[0] >= DEV_LOGIC_REG_COUNT) return;
    uint8_t dev = f->data[0], s = f->data[1];
    uint8_t bit = (uint8_t)(1 << dev);
    if (!(seq_valid & bit) || s != last_seq[dev]) {
        last_seq[dev] = s;
        seq_valid |= bit;
        regs ^= bit;
        set_tries[dev] = 0;   // oczekujący REG_SET ma już nieaktualny stan
        Serial.print(F("M BTN ")); Serial.print(dev);
        Serial.println((regs & bit) ? F(" -> REG ON") : F(" -> REG OFF"));
    }
    send_reg_frame(ID_BTN_ACK, dev, s, (regs & bit) ? 1 : 0);   // także na duplikat
}

static void on_reg_ack(const can_frame_t *f)
{
    if (f->len < 3 || f->data[0] >= DEV_LOGIC_REG_COUNT) return;
    uint8_t dev = f->data[0];
    if (!set_tries[dev] || f->data[1] != set_seq[dev]) return;   // stare / obce ACK
    set_tries[dev] = 0;
    uint8_t bit = (uint8_t)(1 << dev);
    if (f->data[2]) regs |= bit; else regs &= (uint8_t)~bit;
}

static void on_analog(const can_frame_t *f)
{
    if (f->len < 3) return;
    uint16_t v = (uint16_t)(f->data[1] | ((uint16_t)f->data[2] << 8));
    if (f->data[0] == ANALOG_SWELL && v <= 1023) swell = v;
    else if (f->data[0] == ANALOG_CRESC && v <= 127) cresc = (uint8_t)v;
}

static void on_heartbeat(uint8_t addr, uint32_t now)
{
    for (uint8_t i = 0; i < 2; i++) {
        if (nodes[i].addr != addr) continue;
        nodes[i].t_seen = now;
        if (nodes[i].alive) return;
        nodes[i].alive = true;
        Serial.print(F("M BACK ")); Serial.println(nodes[i].name);
        if (addr == ADDR_LOGIC)   // LOGIC (po restarcie) dostaje stan wszystkich diod
            for (uint8_t d = 0; d < DEV_LOGIC_REG_COUNT; d++) reg_set(d, (regs >> d) & 1);
    }
}

static void check_nodes(uint32_t now)
{
    for (uint8_t i = 0; i < 2; i++) {
        if (!nodes[i].alive || now - nodes[i].t_seen < LOST_MS) continue;
        nodes[i].alive = false;
        Serial.print(F("M LOST ")); Serial.println(nodes[i].name);
    }
}

static void retry_reg_set(uint32_t now)
{
    for (uint8_t i = 0; i < DEV_LOGIC_REG_COUNT; i++) {
        if (!set_tries[i] || now - set_t[i] < RETRY_MS) continue;
        if (set_tries[i] >= RETRY_MAX) {
            set_tries[i] = 0;
            n_timeout++;
            Serial.print(F("M TIMEOUT REG ")); Serial.println(i);
            continue;
        }
        set_tries[i]++;
        set_t[i] = now;
        send_reg_frame(ID_REG_SET, i, set_seq[i], set_on[i]);
    }
}

void setup_MASTER()
{
    Serial.begin(SERIAL_BAUD);
    Serial.println(F("MASTER start"));
    Serial.print(F("M zworki D6-D9 = ")); Serial.println(read_jumper_address());
    // RXB0: 0x100-0x103 i 0x110-0x113; RXB1: heartbeaty 0x700-0x70F
    while (!can_begin(0x7FC, ID_BTN_EVT, ID_ANALOG,
                      0x7F0, ID_HEARTBEAT_BASE, ID_HEARTBEAT_BASE, ID_HEARTBEAT_BASE, ID_HEARTBEAT_BASE)) {
        Serial.println(F("M CAN INIT FAIL, retry"));
        delay(1000);
    }
    Serial.println(F("M CAN OK"));
}

void loop_MASTER()
{
    uint32_t now = millis();
    can_frame_t f;
    uint8_t n = 0;

    while (n < 8 && can_rx(&f)) {
        n++;
        if (f.id == ID_BTN_EVT) on_btn(&f);
        else if (f.id == ID_REG_ACK) on_reg_ack(&f);
        else if (f.id == ID_ANALOG) on_analog(&f);
        else if ((f.id & 0x7F0) == ID_HEARTBEAT_BASE) on_heartbeat((uint8_t)(f.id & 0x0F), now);
    }

    can_check_overflow();
    retry_reg_set(now);
    check_nodes(now);
    can_heartbeat(now, 'M');

    if (now - t_display >= DISPLAY_MS) {
        t_display = now;
        uint8_t d[4] = { (uint8_t)swell, (uint8_t)(swell >> 8), cresc, regs };
        can_tx(ID_DISPLAY, d, 4);
    }

    if (now - t_summary >= SUMMARY_MS) {
        t_summary = now;
        Serial.print(F("M regs=0x")); Serial.print(regs, HEX);
        Serial.print(F(" swell=")); Serial.print(swell);
        Serial.print(F(" cresc=")); Serial.print(cresc);
        Serial.print(F(" L=")); Serial.print(nodes[0].alive ? 1 : 0);
        Serial.print(F(" P=")); Serial.print(nodes[1].alive ? 1 : 0);
        Serial.print(F(" tx=")); Serial.print(can_tx_count);
        Serial.print(F(" busy=")); Serial.print(can_tx_busy);
        Serial.print(F(" rx=")); Serial.print(can_rx_count);
        Serial.print(F(" ovr=")); Serial.print(can_rx_ovr);
        Serial.print(F(" tmo=")); Serial.println(n_timeout);
    }
}

#endif
