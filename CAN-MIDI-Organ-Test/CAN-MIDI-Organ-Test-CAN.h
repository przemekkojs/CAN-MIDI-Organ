#pragma once
/*
 * Minimalny sterownik MCP2515 (jak w CAN-Ping-Test): 8 MHz, 500 kbit/s,
 * polling, bez filtrów sprzętowych - filtrowanie po ID w kodzie ról.
 */
#include "CAN-MIDI-Organ-Test-CONFIG.h"

struct can_frame_t {
    uint16_t id;
    uint8_t  len;
    uint8_t  data[8];
};

// true = MCP2515 odpowiada i jest w trybie normalnym
bool can_begin();
// false = wszystkie 3 bufory TX zajęte (zwiększa can_tx_busy)
bool can_tx(uint16_t id, const uint8_t *data, uint8_t len);
// true = odebrano ramkę standardową
bool can_rx(can_frame_t *f);
// Zworki D6-D9 (zwarte do GND = 1)
uint8_t read_jumper_address();

// Sprawdza EFLG (RX0OVR/RX1OVR): zliczenie i skasowanie przepełnień odbioru
void can_check_overflow();

extern uint16_t can_tx_count, can_tx_busy, can_rx_count, can_rx_ovr;
