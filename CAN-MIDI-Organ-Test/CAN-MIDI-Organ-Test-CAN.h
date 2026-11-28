#pragma once
/*
 * Warstwa sprzętowa CAN dla szkiców testowych: natywny, minimalny sterownik
 * MCP2515 (SPI, odczyt w pollingu) + hooki dla can-lib.
 * MCP2515: kwarc 8 MHz, 500 kbit/s, ramki standardowe, filtry sprzętowe
 * (TARGET == własny adres lub broadcast).
 */
#include "CAN-MIDI-Organ-Test-CONFIG.h"

#if MODE == 'M'
#define CAN_TX_PENDING 12   // master obsługuje więcej ramek oczekujących
#endif

#if TEST_CAN_DEBUG
#include <can-diag-debug.h>   // pełna diagnostyka - PRZED can-lib.h
#endif
#include <can-lib.h>   // biblioteka CAN-lib/ (patrz library.properties)

// Inicjalizacja MCP2515 dla danego adresu (filtry). false = brak odpowiedzi układu.
bool tcan_begin(uint8_t addr);
// Pobiera jedną ramkę, jeśli jest dostępna.
bool tcan_receive(can_frame_t *f);
// Hooki can-lib
int tcan_send(const can_frame_t *f, void *user);
uint32_t tcan_now(void *user);
// Diagnostyka: liczniki błędów TEC/REC, flagi EFLG, CANSTAT oraz liczniki ramek.
void tcan_diag(uint8_t *tec, uint8_t *rec, uint8_t *eflg, uint8_t *canstat);
extern uint16_t tcan_tx_count;      // ramki przyjęte do bufora nadawczego
extern uint16_t tcan_tx_busy;       // odmowy: wszystkie bufory zajęte
extern uint16_t tcan_last_rx_id;    // identyfikator ostatniej odebranej ramki

#if TEST_CAN_DEBUG
// Odbiornik zdarzeń diagnostycznych can-lib: wypisuje na Serial.
void tcan_diag_print(const can_diag_event_t *e, void *user);
#endif

// Adres modułu ze zworek D6-D9 (zwarte do GND = 1), odczyt jednorazowy.
uint8_t tcan_read_module_address();
