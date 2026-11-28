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
 *  - żaluzje: ramka POTS (POT_BITS), odwrócenie = max - v
 *  - D4 cresc aktywne, D5 cresc odwrócone, D6/D7 swell1/2 odwrócone (do GND = tak)
 *  - A0: prędkość crescendo 1-10
 *  - DISP_A / DISP_B przy zmianie (DISP_ON_CHANGE) + keepalive, albo co DISPLAY_MS
 *  - restart węzła (inny boot_id w heartbeacie) = to samo co powrót po utracie
 */

#define ENC_MAX_STEP 200   // większy skok = restart LOGIC -> tylko nowa baza
#define POT_MAX      pot_max(POT_BITS)

static uint16_t in_bits[IO_WORDS];
static uint16_t out_bits[IO_WORDS];
static uint8_t  in_seq_last[IO_WORDS];
static uint16_t in_seq_valid;            // bit = słowo

// Oczekujące OUT_SET
static uint16_t set_val[IO_WORDS];
static uint8_t  set_seq[IO_WORDS];
static uint8_t  set_tries[IO_WORDS];
static uint32_t set_t[IO_WORDS];
static uint32_t set_t0[IO_WORDS];        // pierwsze wysłanie (opóźnienie ACK)

// Dane ciągłe i stan dla prezentacji
static uint16_t swell[2];                // w skali POT_MAX
static uint8_t  cresc_midi;              // 0-127
static uint16_t enc_last;
static bool     enc_valid;
static int16_t  cresc_acc;
static uint8_t  speed = 10;              // 1-10
static bool     speed_seen;
static uint8_t  bank;                    // 0-99
static uint16_t combo_cur, combo_next;   // 0-9999
static bool     cr_act, cr_inv, sw_inv[2];

// Heartbeat
struct node_t { uint8_t addr; char name; bool alive; uint32_t t_seen; uint16_t boot; bool boot_valid; };
static node_t nodes[2] = { { ADDR_LOGIC, 'L', false, 0, 0, false }, { ADDR_PRES, 'P', false, 0, 0, false } };

static uint32_t t_local;

// Wyświetlacz
static uint32_t t_disp_tx, t_disp_tick;
#if DISP_ON_CHANGE
static uint8_t  last_a[6], last_b[4];
static bool     disp_valid;
#endif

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
    set_t0[w] = millis();
    DIAG_COUNT(DC_OUT_TX);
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
            DIAG_COUNT(DC_OUT_TMO);
            DIAG_EVENT(F("TIMEOUT_OUT"), w, 0);
            continue;
        }
        set_tries[w]++;
        DIAG_COUNT(DC_OUT_RETRY);
        send_out(w);
    }
}

// Po powrocie / restarcie LOGIC: nowa baza enkodera, wyzerowane wejścia, resync diod
static void logic_resync()
{
    enc_valid = false;
    for (uint8_t w = 0; w < LOGIC_WORDS; w++) {
        in_bits[w] = 0;
        in_seq_valid &= (uint16_t)~(1u << w);
        out_request(w, out_target(w));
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
        DIAG_COUNT(DC_IN_NEW);
        if (pressed) {   // mapowanie testowe: wejście b -> wyjście b + TEST_OUT_SHIFT
            uint16_t t = (uint16_t)((out_target(w) ^ (uint16_t)(pressed << TEST_OUT_SHIFT)) & OUT_MASK);
            out_request(w, t);
        }
    } else {
        DIAG_COUNT(DC_IN_DUP);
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
    DIAG_AVG(DA_ACK, millis() - set_t0[w]);
    DIAG_MAX(DM_ACK_MS, millis() - set_t0[w]);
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
        if (cresc_midi < 127) { cresc_midi++; DIAG_COUNT(DC_CR_STEPS); } else { cresc_acc = 0; break; }
    }
    while (cresc_acc <= -div) {
        cresc_acc = (int16_t)(cresc_acc + div);
        if (cresc_midi > 0) { cresc_midi--; DIAG_COUNT(DC_CR_STEPS); } else { cresc_acc = 0; break; }
    }
}

static void on_analog(const can_frame_t *f)
{
    if (f->len < 3) return;
    uint16_t v = (uint16_t)(f->data[1] | ((uint16_t)f->data[2] << 8));
    if (f->data[0] == ANALOG_CRESC_CNT) on_cresc_count(v);
}

// POTS: [sw1, sw2] po 1 bajcie (POT_BITS <= 8) lub po 2 (lo, hi)
static void on_pots(const can_frame_t *f)
{
    uint16_t a, b;
    if (POT_BITS > 8) {
        if (f->len < 4) return;
        a = (uint16_t)(f->data[0] | ((uint16_t)f->data[1] << 8));
        b = (uint16_t)(f->data[2] | ((uint16_t)f->data[3] << 8));
    } else {
        if (f->len < 2) return;
        a = f->data[0];
        b = f->data[1];
    }
    if (a <= POT_MAX) swell[0] = a;
    if (b <= POT_MAX) swell[1] = b;
}

static void on_heartbeat(const can_frame_t *f, uint32_t now)
{
    uint8_t addr = (uint8_t)(f->id & 0x0F);
    for (uint8_t i = 0; i < 2; i++) {
        node_t &n = nodes[i];
        if (n.addr != addr) continue;
        if (n.alive) DIAG_MAX(i == 0 ? DM_HB_GAP_L : DM_HB_GAP_P, now - n.t_seen);
        n.t_seen = now;

        bool restart = false;
        if (f->len >= 3) {   // starszy firmware (len 1) bez boot_id: bez wykrywania restartu
            uint16_t boot = (uint16_t)(f->data[1] | ((uint16_t)f->data[2] << 8));
            restart = n.boot_valid && n.boot != boot;
            n.boot = boot;
            n.boot_valid = true;
        }
        if (n.alive && !restart) return;

        if (restart) {
            DIAG_COUNT(DC_RESTART);
            DIAG_EVENT(F("RESTART"), n.name, n.boot);
        } else {
            DIAG_COUNT(DC_BACK);
            DIAG_EVENT(F("BACK"), n.name, 0);
        }
        n.alive = true;
        if (addr == ADDR_LOGIC) logic_resync();
    }
}

static void check_nodes(uint32_t now)
{
    for (uint8_t i = 0; i < 2; i++) {
        if (!nodes[i].alive || now - nodes[i].t_seen < LOST_MS) continue;
        nodes[i].alive = false;
        DIAG_COUNT(DC_LOST);
        DIAG_EVENT(F("LOST"), nodes[i].name, 0);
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
    speed = speed_quant((int16_t)analogRead(A0), speed_seen ? speed : 0, POT_THRESHOLD);   // 1-10 z histerezą
    speed_seen = true;
}

// --- prezentacja ---------------------------------------------------------

static void build_display(uint8_t *a, uint8_t *b)
{
    uint16_t s1 = sw_inv[0] ? pot_invert(swell[0], POT_MAX) : swell[0];
    uint16_t s2 = sw_inv[1] ? pot_invert(swell[1], POT_MAX) : swell[1];
    uint8_t fl = FL_S1_ACT | FL_S2_ACT;
    if (sw_inv[0]) fl |= FL_S1_INV;
    if (sw_inv[1]) fl |= FL_S2_INV;
    if (cr_act)    fl |= FL_CR_ACT;
    if (cr_inv)    fl |= FL_CR_INV;
    a[0] = bar_scale(s1, POT_MAX);
    a[1] = bar_scale(s2, POT_MAX);
    a[2] = bar_scale(cresc_midi, 127);
    a[3] = fl;
    a[4] = speed;
    a[5] = bank;
    b[0] = (uint8_t)combo_cur;  b[1] = (uint8_t)(combo_cur >> 8);
    b[2] = (uint8_t)combo_next; b[3] = (uint8_t)(combo_next >> 8);
}

// DISP_ON_CHANGE 1: obie ramki przy zmianie (min. co DISPLAY_MIN_MS) i jako keepalive co DISP_KEEPALIVE_MS;
// 0: co DISPLAY_MS jak dotąd. DC_DISP_SKIP = takty DISPLAY_MS, w których nic nie wysłano.
static void maybe_send_display(uint32_t now)
{
    uint8_t a[6], b[4];
    bool tick = (now - t_disp_tick >= DISPLAY_MS);
    if (tick) t_disp_tick = now;
    build_display(a, b);
#if DISP_ON_CHANGE
    bool changed = !disp_valid || memcmp(a, last_a, sizeof(a)) != 0 || memcmp(b, last_b, sizeof(b)) != 0;
    bool send = (changed && now - t_disp_tx >= DISPLAY_MIN_MS) || now - t_disp_tx >= DISP_KEEPALIVE_MS;
    if (!send) { if (tick) DIAG_COUNT(DC_DISP_SKIP); return; }
#else
    if (!tick) return;
#endif
    // Stan "wysłane" zapisujemy dopiero po udanej wysyłce obu ramek (bufory TX mogą być zajęte)
    if (!can_tx(ID_DISP_A, a, 6) || !can_tx(ID_DISP_B, b, 4)) return;
#if DISP_ON_CHANGE
    memcpy(last_a, a, sizeof(a));
    memcpy(last_b, b, sizeof(b));
    disp_valid = true;
#endif
    t_disp_tx = now;
    DIAG_COUNT(DC_DISP_TX);
}

// --- setup / loop --------------------------------------------------------

void setup_MASTER()
{
    DIAG_BEGIN('M');
    for (uint8_t p = 4; p <= 7; p++) pinMode(p, INPUT_PULLUP);   // zworek nie czytamy - adres 0
    // RXB0: 0x100-0x103 i 0x110-0x113; RXB1: heartbeaty 0x700-0x70F
    while (!can_begin(0x7FC, ID_IN_STATE, ID_ANALOG,
                      0x7F0, ID_HEARTBEAT_BASE, ID_HEARTBEAT_BASE, ID_HEARTBEAT_BASE, ID_HEARTBEAT_BASE)) {
        DIAG_EVENT(F("CAN_INIT_FAIL"), 0, 0);
        delay(1000);
    }
    DIAG_EVENT(F("CAN_OK"), 0, 0);
}

void loop_MASTER()
{
    uint32_t now = millis();
    can_frame_t f;
    uint8_t n = 0;

    DIAG_LOOP(now);
    DIAG_SEC(DS_AN, poll_local(now));
    DIAG_SEC(DS_CAN,
        while (n < 8 && can_rx(&f)) {
            n++;
            if (f.id == ID_IN_STATE) on_in_state(&f);
            else if (f.id == ID_OUT_ACK) on_out_ack(&f);
            else if (f.id == ID_ANALOG) on_analog(&f);
            else if (f.id == ID_POTS) on_pots(&f);
            else if ((f.id & 0x7F0) == ID_HEARTBEAT_BASE) on_heartbeat(&f, now);
        }
        can_check_overflow();
        retry_out(now);
        check_nodes(now);
        can_heartbeat(now, 'M');
        maybe_send_display(now)
    );
}

#endif
