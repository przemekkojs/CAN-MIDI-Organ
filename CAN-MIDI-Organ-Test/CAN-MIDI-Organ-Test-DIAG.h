#pragma once
/*
 * Diagnostyka (tylko SERIAL_DEBUG 1): bufor kołowy + nieblokujący Serial, liczniki okna 1 s.
 * Linie: "D,..." (wspólne), "R,..." (rola), "E,..." (zdarzenia). Nagłówki "# D:" / "# R:" na starcie.
 * Przy SERIAL_DEBUG 0 wszystkie makra są puste (DIAG_SEC wykonuje tylko instrukcję).
 */
#include <Arduino.h>

#if SERIAL_DEBUG

enum diag_s_t { DS_CAN, DS_BUS, DS_AN, DS_COUNT };
enum diag_a_t { DA_ACK, DA_COUNT };
enum diag_m_t { DM_ACK_MS, DM_I2C_US, DM_HB_GAP_L, DM_HB_GAP_P, DM_DISP_GAP, DM_REND_US, DM_COUNT };
enum diag_c_t {
    DC_IN_RAW, DC_IN_ACC, DC_IN_TX, DC_IN_RETRY, DC_IN_TMO, DC_POT_EV, DC_POT_TX,
    DC_ENC_STEPS, DC_ENC_BAD, DC_ENC_TX, DC_I2C_ERR, DC_WIRE_TO,
    DC_IN_NEW, DC_IN_DUP, DC_OUT_TX, DC_OUT_RETRY, DC_OUT_TMO, DC_CR_STEPS,
    DC_DISP_TX, DC_DISP_SKIP, DC_LOST, DC_BACK, DC_RESTART,
    DC_DISP_RX, DC_REND, DC_CHARS, DC_COUNT
};

void diag_begin(char role);
void diag_loop(uint32_t now);
void diag_event(const __FlashStringHelper *code, int32_t a, int32_t b);
void diag_count(diag_c_t c, uint16_t n = 1);
void diag_max(diag_m_t m, uint32_t v);
void diag_avg(diag_a_t a, uint32_t v);
void diag_sec_add(diag_s_t s, uint32_t us);
void diag_frame(uint16_t can_id);
#if DIAG_UNK_FRAMES
void diag_unknown(uint16_t can_id, uint8_t len, const uint8_t *data, uint8_t st, uint8_t nb, uint8_t sidh, uint8_t sidl);
#define DIAG_UNK(id, len, d, st, nb, sh, sl)  diag_unknown(id, len, d, st, nb, sh, sl)
#else
#define DIAG_UNK(id, len, d, st, nb, sh, sl)  do {} while (0)
#endif
#define DIAG_BEGIN(role)        diag_begin(role)
#define DIAG_LOOP(now)          diag_loop(now)
#define DIAG_EVENT(code, a, b)  diag_event(code, (int32_t)(a), (int32_t)(b))
#define DIAG_COUNT(c)           diag_count(c)
#define DIAG_MAX(m, v)          diag_max(m, (uint32_t)(v))
#define DIAG_AVG(a, v)          diag_avg(a, (uint32_t)(v))
#define DIAG_FRAME(id)          diag_frame(id)
#define DIAG_SEC(s, ...)        do { uint32_t dg_t0_ = micros(); __VA_ARGS__; diag_sec_add(s, micros() - dg_t0_); } while (0)

#else

#define DIAG_UNK(id, len, d, st, nb, sh, sl)  do {} while (0)
#define DIAG_BEGIN(role)        do {} while (0)
#define DIAG_LOOP(now)          do {} while (0)
#define DIAG_EVENT(code, a, b)  do {} while (0)
#define DIAG_COUNT(c)           do {} while (0)
#define DIAG_MAX(m, v)          do {} while (0)
#define DIAG_AVG(a, v)          do {} while (0)
#define DIAG_FRAME(id)          do {} while (0)
#define DIAG_SEC(s, ...)        do { __VA_ARGS__; } while (0)

#endif
