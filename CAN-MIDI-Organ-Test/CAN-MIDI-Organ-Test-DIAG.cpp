#include "CAN-MIDI-Organ-Test-CONFIG.h"

#if SERIAL_DEBUG

#include "CAN-MIDI-Organ-Test-CAN.h"
#include <avr/pgmspace.h>

/*
 * Bufor kołowy zapisywany liniami "w całości": linia, której zabrakło miejsca, jest cofnięta
 * i policzona w dg_drop. Serial dostaje bajty tylko do availableForWrite() - pętla nigdy nie czeka.
 */

uint16_t dg_drop;

static char     ring[DIAG_BUF_SIZE];
static uint16_t r_head, r_tail, r_cnt;
static uint16_t m_head, m_cnt;   // znacznik początku budowanej linii
static bool     ovf;
static char     role_c = '?';

// Okno 1 s
static uint16_t wc[DC_COUNT];
static uint32_t wm[DM_COUNT];
static uint32_t wa_sum[DA_COUNT];
static uint16_t wa_n[DA_COUNT];
static uint32_t ws_sum[DS_COUNT], ws_max[DS_COUNT];
static uint16_t wf[9];
static uint32_t lp_sum, lp_max, loops;
static uint32_t t_prev_us, t_win, t_tick;
static bool     started;
static bool     r_pending;                  // linia R idzie w następnej iteracji (koszt emisji rozłożony)
static uint32_t emit_cur, emit_prev;        // czas emisji (µs): max z poprzedniego okna
static int16_t  ram_min = 32767;

extern int __heap_start, *__brkval;

static void ram_sample()
{
    int v;
    int fr = (int)&v - (__brkval == 0 ? (int)&__heap_start : (int)__brkval);
    if (fr < ram_min) ram_min = (int16_t)fr;
}

// --- bufor ---------------------------------------------------------------

static void put(char ch)
{
    if (r_cnt >= DIAG_BUF_SIZE) { ovf = true; return; }
    ring[r_head] = ch;
    if (++r_head >= DIAG_BUF_SIZE) r_head = 0;
    r_cnt++;
}

static void put_u(uint32_t v)
{
    char b[10];
    uint8_t n = 0;
    do { b[n++] = (char)('0' + v % 10); v /= 10; } while (v);
    while (n) put(b[--n]);
}

static void put_s(int32_t v) { if (v < 0) { put('-'); v = -v; } put_u((uint32_t)v); }

static void put_hex(uint8_t v)
{
    static const char h[] = "0123456789ABCDEF";
    put(h[v >> 4]); put(h[v & 15]);
}

static void put_P(const __FlashStringHelper *s)
{
    const char *p = (const char *)s;
    char ch;
    while ((ch = (char)pgm_read_byte(p++))) put(ch);
}

static void line_begin(char type) { m_head = r_head; m_cnt = r_cnt; ovf = false; put(type); }
static void field_u(uint32_t v) { put(','); put_u(v); }
static void line_end()
{
    put('\n');
    if (ovf) { r_head = m_head; r_cnt = m_cnt; dg_drop++; }
}

static void pump()
{
    int n = Serial.availableForWrite();
    while (n-- > 0 && r_cnt) {
        Serial.write((uint8_t)ring[r_tail]);
        if (++r_tail >= DIAG_BUF_SIZE) r_tail = 0;
        r_cnt--;
    }
}

// --- API -----------------------------------------------------------------

void diag_count(diag_c_t c, uint16_t n) { wc[c] = (uint16_t)(wc[c] + n); }
void diag_max(diag_m_t m, uint32_t v)   { if (v > wm[m]) wm[m] = v; }
void diag_avg(diag_a_t a, uint32_t v)   { wa_sum[a] += v; wa_n[a]++; }

void diag_sec_add(diag_s_t s, uint32_t us)
{
    ws_sum[s] += us;
    if (us > ws_max[s]) ws_max[s] = us;
}

#if DIAG_UNK_FRAMES
// Pierwsze DIAG_UNK_MAX ramek o nieznanym ID: "E,ms,rola,UNK,id,dlc,dane-hex,status,bufor,SIDH,SIDL"
#define DIAG_UNK_MAX 4

void diag_unknown(uint16_t id, uint8_t len, const uint8_t *data, uint8_t st, uint8_t nb, uint8_t sidh, uint8_t sidl)
{
    static uint8_t n;
    if (n >= DIAG_UNK_MAX) return;
    switch (id) {
    case ID_IN_STATE: case ID_IN_ACK: case ID_OUT_SET: case ID_OUT_ACK: case ID_ANALOG:
    case ID_POTS: case ID_DISP_A: case ID_DISP_B:
        return;
    default:
        if ((id & 0x7F0) == ID_HEARTBEAT_BASE) return;
    }
    n++;
    line_begin('E');
    field_u(millis()); put(','); put(role_c); put(',');
    put_P(F("UNK"));
    field_u(id); field_u(len); put(',');
    for (uint8_t i = 0; i < len; i++) put_hex(data[i]);
    // st: status przed (wyższy nibble) i po odczycie; nb: bufor (bit 7 = flaga nie zgasła sama); SIDH, SIDL
    put(','); put_hex(st); put(','); put_hex(nb); put(','); put_hex(sidh); put(','); put_hex(sidl);
    line_end();
}
#endif

void diag_frame(uint16_t id)
{
    uint8_t i;
    switch (id) {
    case ID_IN_STATE: i = 0; break;
    case ID_IN_ACK:   i = 1; break;
    case ID_OUT_SET:  i = 2; break;
    case ID_OUT_ACK:  i = 3; break;
    case ID_ANALOG:   i = 4; break;
    case ID_POTS:     i = 5; break;
    case ID_DISP_A:   i = 6; break;
    case ID_DISP_B:   i = 7; break;
    default:
        if ((id & 0x7F0) == ID_HEARTBEAT_BASE) { i = 8; break; }
        return;
    }
    wf[i]++;
    ram_sample();
}

void diag_event(const __FlashStringHelper *code, int32_t a, int32_t b)
{
    line_begin('E');
    field_u(millis()); put(','); put(role_c); put(',');
    put_P(code);
    put(','); put_s(a); put(','); put_s(b);
    line_end();
}

void diag_begin(char role)
{
    role_c = role;
    Serial.begin(SERIAL_BAUD);
    Serial.println(F("# D: ms,role,loops,lp_avg,lp_max,ram_min,tec,rec,eflg,err_ev,txerr,mloa,tx_stuck,tx,busy,rx,ovr,rxq_max,cpu_can,cpu_bus,cpu_an,mx_can,mx_bus,mx_an,f_in,f_inack,f_outset,f_outack,f_an,f_pots,f_da,f_db,f_hb,drop,emit_us"));
    if (role == 'L')      Serial.println(F("# R: in_raw,in_acc,in_tx,in_retry,in_tmo,ack_avg,ack_max,pot_ev,pot_tx,enc_steps,enc_bad,enc_tx,i2c_err,wire_to,i2c_max"));
    else if (role == 'M') Serial.println(F("# R: in_new,in_dup,out_tx,out_retry,out_tmo,ack_avg,ack_max,cr_steps,disp_tx,disp_skip,lost,back,restart,hb_gap_l,hb_gap_p"));
    else                  Serial.println(F("# R: disp_rx,gap_max,rend,chars,rend_max,i2c_err,wire_to"));
    Serial.flush();
    uint8_t r = MCUSR;   // na bootloaderze, który kasuje MCUSR, wynik może być 0
    MCUSR = 0;
    diag_event(F("RST"), r, can_boot_id());   // boot_id: do oceny, jak często się powtarza
}

// --- emisja okna ---------------------------------------------------------

// Faza 1: linia D (wspólna); resetuje licznik pętli, sekcje, ramki i okno CAN
static void emit_d(uint32_t now)
{
    emit_prev = emit_cur;
    emit_cur = 0;
    can_diag_t cd;
    can_diag_window(&cd);

    line_begin('D');
    field_u(now); put(','); put(role_c);
    field_u(loops); field_u(loops ? lp_sum / loops : 0); field_u(lp_max);
    put(','); put_s(ram_min);
    field_u(cd.tec); field_u(cd.rec); put(','); put_hex(cd.eflg);
    field_u(cd.err_ev); field_u(cd.txerr); field_u(cd.mloa); field_u(cd.tx_stuck_ms);
    field_u(can_tx_count); field_u(can_tx_busy); field_u(can_rx_count); field_u(can_rx_ovr);
    field_u(cd.rxq);
    for (uint8_t i = 0; i < DS_COUNT; i++) field_u(ws_sum[i] / 1000);
    for (uint8_t i = 0; i < DS_COUNT; i++) field_u(ws_max[i]);
    for (uint8_t i = 0; i < 9; i++) field_u(wf[i]);
    field_u(dg_drop);
    field_u(emit_prev);
    line_end();

    loops = 0; lp_sum = 0; lp_max = 0;
    memset(ws_sum, 0, sizeof(ws_sum)); memset(ws_max, 0, sizeof(ws_max));
    memset(wf, 0, sizeof(wf));
    r_pending = true;
}

// Faza 2 (następna iteracja): linia R zależna od roli; resetuje liczniki zdarzeń. Okna D i R mogą się
// różnić o jedną iterację pętli.
static void emit_r()
{
    r_pending = false;
    const uint16_t ack_avg = wa_n[DA_ACK] ? (uint16_t)(wa_sum[DA_ACK] / wa_n[DA_ACK]) : 0;
    line_begin('R');
    if (role_c == 'L') {
        field_u(wc[DC_IN_RAW]); field_u(wc[DC_IN_ACC]); field_u(wc[DC_IN_TX]); field_u(wc[DC_IN_RETRY]);
        field_u(wc[DC_IN_TMO]); field_u(ack_avg); field_u(wm[DM_ACK_MS]);
        field_u(wc[DC_POT_EV]); field_u(wc[DC_POT_TX]);
        field_u(wc[DC_ENC_STEPS]); field_u(wc[DC_ENC_BAD]); field_u(wc[DC_ENC_TX]);
        field_u(wc[DC_I2C_ERR]); field_u(wc[DC_WIRE_TO]); field_u(wm[DM_I2C_US]);
    } else if (role_c == 'M') {
        field_u(wc[DC_IN_NEW]); field_u(wc[DC_IN_DUP]);
        field_u(wc[DC_OUT_TX]); field_u(wc[DC_OUT_RETRY]); field_u(wc[DC_OUT_TMO]);
        field_u(ack_avg); field_u(wm[DM_ACK_MS]);
        field_u(wc[DC_CR_STEPS]); field_u(wc[DC_DISP_TX]); field_u(wc[DC_DISP_SKIP]);
        field_u(wc[DC_LOST]); field_u(wc[DC_BACK]); field_u(wc[DC_RESTART]);
        field_u(wm[DM_HB_GAP_L]); field_u(wm[DM_HB_GAP_P]);
    } else {
        field_u(wc[DC_DISP_RX]); field_u(wm[DM_DISP_GAP]); field_u(wc[DC_REND]); field_u(wc[DC_CHARS]);
        field_u(wm[DM_REND_US]); field_u(wc[DC_I2C_ERR]); field_u(wc[DC_WIRE_TO]);
    }
    line_end();

    memset(wc, 0, sizeof(wc)); memset(wm, 0, sizeof(wm));
    memset(wa_sum, 0, sizeof(wa_sum)); memset(wa_n, 0, sizeof(wa_n));
}

void diag_loop(uint32_t now)
{
    uint32_t us = micros();
    if (!started) { started = true; t_win = now; t_tick = now; }
    else {
        uint32_t d = us - t_prev_us;
        lp_sum += d;
        if (d > lp_max) lp_max = d;
        loops++;
    }
    ram_sample();
    if (now - t_tick >= 10) { t_tick = now; can_diag_tick(now); }
    uint32_t te = micros();
    if (r_pending) emit_r();
    else if (now - t_win >= 1000) { t_win = now; emit_d(now); }
    if (micros() - te > emit_cur) emit_cur = micros() - te;
    pump();
    t_prev_us = micros();   // okres liczony bez kosztu samej diagnostyki
}

#endif
