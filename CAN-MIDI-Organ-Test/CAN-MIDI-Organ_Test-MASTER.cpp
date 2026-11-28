#include "CAN-MIDI-Organ-Test-CONFIG.h"

#if MODE == 'M'

#include "CAN-MIDI-Organ-Test-MASTER.h"
#include "CAN-MIDI-Organ-Test-CAN.h"

/*
 * Master: jedyne źródło prawdy.
 *  - in_bits / out_bits: 128 wejść i 128 wyjść (słowo 16-bit = jeden MCP23017)
 *  - IN_STATE -> in_bits, IN_ACK; test: zbocze wejścia b przełącza wyjście b+8
 *  - OUT_SET ponawiany do OUT_ACK; out_bits zmienia się dopiero po ACK
 *  - crescendo: licznik z LOGIC -> różnica -> dzielnik prędkości -> cresc_midi
 *  - D4 cresc aktywne, D5 cresc odwrócone, D6/D7 swell1/2 odwrócone (do GND = tak)
 *  - A0: prędkość crescendo 1-10
 *  - DISP_A / DISP_B co DISPLAY_MS
 */

#define ENC_MAX_STEP 200   // większy skok = restart LOGIC -> tylko nowa baza

static uint16_t in_bits[IO_WORDS];
static uint16_t out_bits[IO_WORDS];
static uint8_t  in_seq_last[IO_WORDS];
static uint16_t in_seq_valid;            // bit = słowo

// Oczekujące OUT_SET
static uint16_t set_val[IO_WORDS];
static uint8_t  set_seq[IO_WORDS];
static uint8_t  set_tries[IO_WORDS];
static uint32_t set_t[IO_WORDS];
static uint16_t n_timeout;

// Dane ciągłe i stan dla prezentacji
static uint16_t swell[2];                // surowe 0-1023
static uint8_t  cresc_midi;              // 0-127
static uint16_t enc_last;
static bool     enc_valid;
static int16_t  cresc_acc;
static uint8_t  speed = 10;              // 1-10
static uint8_t  bank;                    // 0-99
static uint16_t combo_cur, combo_next;   // 0-9999
static bool     cr_act, cr_inv, sw_inv[2];

// Heartbeat
struct node_t { uint8_t addr; char name; bool alive; uint32_t t_seen; };
static node_t nodes[2] = { { ADDR_LOGIC, 'L', false, 0 }, { ADDR_PRES, 'P', false, 0 } };

static uint32_t t_display, t_summary, t_local;

// --- wyjścia -------------------------------------------------------------

static void send_out(uint8_t w)
{
    uint8_t d[4] = { w, (uint8_t)set_val[w], (uint8_t)(set_val[w] >> 8), set_seq[w] };
    can_tx(ID_OUT_SET, d, 4);
    set_t[w] = millis();
}

// Żądanie nowego stanu słowa wyjść (zmiana w out_bits dopiero po OUT_ACK)
static void out_request(uint8_t w, uint16_t v)
{
    set_val[w] = v;
    set_seq[w]++;
    set_tries[w] = 1;
    send_out(w);
}

// Stan docelowy słowa: oczekujący, jeśli jest, inaczej potwierdzony
static uint16_t out_target(uint8_t w) { return set_tries[w] ? set_val[w] : out_bits[w]; }

static void retry_out(uint32_t now)
{
    for (uint8_t w = 0; w < LOGIC_WORDS; w++) {
        if (!set_tries[w] || now - set_t[w] < RETRY_MS) continue;
        if (set_tries[w] >= RETRY_MAX) {
            set_tries[w] = 0;
            n_timeout++;
            DBG_PRINT(F("M TIMEOUT OUT ")); DBG_PRINTLN(w);
            continue;
        }
        set_tries[w]++;
        send_out(w);
    }
}

// --- odbiór --------------------------------------------------------------

static void on_in_state(const can_frame_t *f)
{
    if (f->len < 4 || f->data[0] >= LOGIC_WORDS) return;
    uint8_t w = f->data[0], s = f->data[3];
    uint16_t v = (uint16_t)((f->data[1] | ((uint16_t)f->data[2] << 8)) & IN_MASK);
    uint8_t d[2] = { w, s };

    if (!(in_seq_valid & (1 << w)) || s != in_seq_last[w]) {
        in_seq_last[w] = s;
        in_seq_valid |= (uint16_t)(1 << w);
        uint16_t pressed = (uint16_t)(v & ~in_bits[w]);
        in_bits[w] = v;
        DBG_PRINT(F("M IN ")); DBG_PRINT(w); DBG_PRINT(F(" 0x")); DBG_PRINTLN(v, HEX);
        if (pressed) {   // mapowanie testowe: wejście b -> wyjście b + TEST_OUT_SHIFT
            uint16_t t = (uint16_t)((out_target(w) ^ (uint16_t)(pressed << TEST_OUT_SHIFT)) & OUT_MASK);
            out_request(w, t);
        }
    }
    can_tx(ID_IN_ACK, d, 2);   // także na duplikat
}

static void on_out_ack(const can_frame_t *f)
{
    if (f->len < 4 || f->data[0] >= LOGIC_WORDS) return;
    uint8_t w = f->data[0];
    if (!set_tries[w] || f->data[1] != set_seq[w]) return;   // stare / obce ACK
    set_tries[w] = 0;
    out_bits[w] = (uint16_t)(f->data[2] | ((uint16_t)f->data[3] << 8));
    DBG_PRINT(F("M OUT ")); DBG_PRINT(w); DBG_PRINT(F(" 0x")); DBG_PRINTLN(out_bits[w], HEX);
}

static void on_cresc_count(uint16_t c)
{
    int16_t d = (int16_t)(c - enc_last);
    bool rebase = !enc_valid || d > ENC_MAX_STEP || d < -ENC_MAX_STEP;
    enc_last = c;
    enc_valid = true;
    if (rebase) { cresc_acc = 0; return; }   // flaga aktywności - w przyszłości
    if (cr_inv) d = (int16_t)-d;             // odwrócenie: zmiana kierunku

    int16_t div = (int16_t)(CRESC_STEPS_PER_SPEED * (11 - speed));
    cresc_acc = (int16_t)(cresc_acc + d);
    while (cresc_acc >= div) {
        cresc_acc = (int16_t)(cresc_acc - div);
        if (cresc_midi < 127) cresc_midi++; else { cresc_acc = 0; break; }
    }
    while (cresc_acc <= -div) {
        cresc_acc = (int16_t)(cresc_acc + div);
        if (cresc_midi > 0) cresc_midi--; else { cresc_acc = 0; break; }
    }
}

static void on_analog(const can_frame_t *f)
{
    if (f->len < 3) return;
    uint16_t v = (uint16_t)(f->data[1] | ((uint16_t)f->data[2] << 8));
    switch (f->data[0]) {
    case ANALOG_SWELL1: if (v <= 1023) swell[0] = v; break;
    case ANALOG_SWELL2: if (v <= 1023) swell[1] = v; break;
    case ANALOG_CRESC_CNT: on_cresc_count(v); break;
    default: break;
    }
}

static void on_heartbeat(uint8_t addr, uint32_t now)
{
    for (uint8_t i = 0; i < 2; i++) {
        if (nodes[i].addr != addr) continue;
        nodes[i].t_seen = now;
        if (nodes[i].alive) return;
        nodes[i].alive = true;
        DBG_PRINT(F("M BACK ")); DBG_PRINTLN(nodes[i].name);
        if (addr == ADDR_LOGIC) {   // LOGIC (po restarcie): nowa baza enkodera, resync wyjść
            enc_valid = false;
            for (uint8_t w = 0; w < LOGIC_WORDS; w++) out_request(w, out_target(w));
        }
    }
}

static void check_nodes(uint32_t now)
{
    for (uint8_t i = 0; i < 2; i++) {
        if (!nodes[i].alive || now - nodes[i].t_seen < LOST_MS) continue;
        nodes[i].alive = false;
        DBG_PRINT(F("M LOST ")); DBG_PRINTLN(nodes[i].name);
    }
}

// --- lokalne wejścia mastera ---------------------------------------------

static void poll_local(uint32_t now)
{
    if (now - t_local < 10) return;
    t_local = now;
    cr_act    = digitalRead(4) == LOW;
    cr_inv    = digitalRead(5) == LOW;
    sw_inv[0] = digitalRead(6) == LOW;
    sw_inv[1] = digitalRead(7) == LOW;
    speed = (uint8_t)(1 + ((uint32_t)analogRead(A0) * 10UL) / 1024UL);   // 1-10
}

// --- prezentacja ---------------------------------------------------------

static uint8_t bar(uint16_t v, uint16_t max) { return (uint8_t)(((uint32_t)v * BAR_MAX + max / 2) / max); }

static void send_display()
{
    // Odwrócenie żaluzji: 1024 - analogRead()
    uint16_t s1 = sw_inv[0] ? (uint16_t)(1024 - swell[0]) : swell[0];
    uint16_t s2 = sw_inv[1] ? (uint16_t)(1024 - swell[1]) : swell[1];
    uint8_t fl = FL_S1_ACT | FL_S2_ACT;
    if (sw_inv[0]) fl |= FL_S1_INV;
    if (sw_inv[1]) fl |= FL_S2_INV;
    if (cr_act)    fl |= FL_CR_ACT;
    if (cr_inv)    fl |= FL_CR_INV;
    uint8_t a[6] = { bar(s1, 1024), bar(s2, 1024), bar(cresc_midi, 127), fl, speed, bank };
    can_tx(ID_DISP_A, a, 6);
    uint8_t b[4] = { (uint8_t)combo_cur, (uint8_t)(combo_cur >> 8), (uint8_t)combo_next, (uint8_t)(combo_next >> 8) };
    can_tx(ID_DISP_B, b, 4);
}

// --- setup / loop --------------------------------------------------------

void setup_MASTER()
{
    DBG_BEGIN(SERIAL_BAUD);
    DBG_PRINTLN(F("MASTER start"));
    for (uint8_t p = 4; p <= 7; p++) pinMode(p, INPUT_PULLUP);   // zworek nie czytamy - adres 0
    // RXB0: 0x100-0x103 i 0x110-0x113; RXB1: heartbeaty 0x700-0x70F
    while (!can_begin(0x7FC, ID_IN_STATE, ID_ANALOG,
                      0x7F0, ID_HEARTBEAT_BASE, ID_HEARTBEAT_BASE, ID_HEARTBEAT_BASE, ID_HEARTBEAT_BASE)) {
        DBG_PRINTLN(F("M CAN INIT FAIL, retry"));
        delay(1000);
    }
    DBG_PRINTLN(F("M CAN OK"));
}

void loop_MASTER()
{
    uint32_t now = millis();
    can_frame_t f;
    uint8_t n = 0;

    poll_local(now);
    while (n < 8 && can_rx(&f)) {
        n++;
        if (f.id == ID_IN_STATE) on_in_state(&f);
        else if (f.id == ID_OUT_ACK) on_out_ack(&f);
        else if (f.id == ID_ANALOG) on_analog(&f);
        else if ((f.id & 0x7F0) == ID_HEARTBEAT_BASE) on_heartbeat((uint8_t)(f.id & 0x0F), now);
    }

    can_check_overflow();
    retry_out(now);
    check_nodes(now);
    can_heartbeat(now, 'M');

    if (now - t_display >= DISPLAY_MS) {
        t_display = now;
        send_display();
    }

    if (now - t_summary >= SUMMARY_MS) {
        t_summary = now;
        DBG_PRINT(F("M in=0x")); DBG_PRINT(in_bits[0], HEX);
        DBG_PRINT(F(" out=0x")); DBG_PRINT(out_bits[0], HEX);
        DBG_PRINT(F(" sw1=")); DBG_PRINT(swell[0]);
        DBG_PRINT(F(" sw2=")); DBG_PRINT(swell[1]);
        DBG_PRINT(F(" cr=")); DBG_PRINT(cresc_midi);
        DBG_PRINT(F(" spd=")); DBG_PRINT(speed);
        DBG_PRINT(F(" fl=")); DBG_PRINT(cr_act); DBG_PRINT(cr_inv); DBG_PRINT(sw_inv[0]); DBG_PRINT(sw_inv[1]);
        DBG_PRINT(F(" L=")); DBG_PRINT(nodes[0].alive ? 1 : 0);
        DBG_PRINT(F(" P=")); DBG_PRINT(nodes[1].alive ? 1 : 0);
        DBG_PRINT(F(" tx=")); DBG_PRINT(can_tx_count);
        DBG_PRINT(F(" busy=")); DBG_PRINT(can_tx_busy);
        DBG_PRINT(F(" rx=")); DBG_PRINT(can_rx_count);
        DBG_PRINT(F(" ovr=")); DBG_PRINT(can_rx_ovr);
        DBG_PRINT(F(" tmo=")); DBG_PRINTLN(n_timeout);
    }
}

#endif
