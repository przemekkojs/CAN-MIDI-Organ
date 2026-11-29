#pragma once
/*
 * Minimalny sterownik MCP2515 (jak w CAN-Ping-Test): 8 MHz, 500 kbit/s,
 * polling, filtry sprzętowe ustawiane przez rolę w can_begin().
 */
#include "CAN-MIDI-Organ-Test-CONFIG.h"

struct can_frame_t {
    uint16_t id;
    uint8_t  len;
    uint8_t  data[8];
};

// true = MCP2515 odpowiada i jest w trybie normalnym.
// RXB0: maska m0, filtry f0-f1; RXB1: maska m1, filtry f2-f5 (ID standardowe).
bool can_begin(uint16_t m0, uint16_t f0, uint16_t f1,
               uint16_t m1, uint16_t f2, uint16_t f3, uint16_t f4, uint16_t f5);
// Losowy identyfikator startu węzła (stały do restartu), wysyłany w heartbeacie
uint16_t can_boot_id();
// Ramka ID_HEARTBEAT_BASE + adres co HEARTBEAT_MS: [rola, boot_lo, boot_hi]
void can_heartbeat(uint32_t now, uint8_t role);
// false = wszystkie 3 bufory TX zajęte (zwiększa can_tx_busy)
bool can_tx(uint16_t id, const uint8_t *data, uint8_t len);
// true = odebrano ramkę standardową
bool can_rx(can_frame_t *f);
// Zworki D6-D9 (zwarte do GND = 1)
uint8_t read_jumper_address();

// Sprawdza EFLG (RX0OVR/RX1OVR): zliczenie i skasowanie przepełnień odbioru
void can_check_overflow();

extern uint16_t can_tx_count, can_tx_busy, can_rx_count, can_rx_ovr;

#if SERIAL_DEBUG
// Okno diagnostyczne 1 s (zwracane i zerowane przez can_diag_window)
struct can_diag_t {
    uint8_t  tec, rec, eflg;          // tec/rec = maksimum z okna, eflg = OR z okna
    uint16_t err_ev, txerr, mloa;     // ERRIF/MERRF, TXERR, MLOA
    uint16_t tx_stuck_ms;             // najdłuższe ciągłe TXREQ
    uint8_t  rxq;                     // max ramek odebranych pod rząd
};
void can_diag_window(can_diag_t *out);
void can_diag_tick(uint32_t now);     // próbkowanie rejestrów, co ~10 ms z diag_loop
#endif
