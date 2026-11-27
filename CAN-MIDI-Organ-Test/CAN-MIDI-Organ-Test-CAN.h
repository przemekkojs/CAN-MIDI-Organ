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

#include <can-lib.h>   // biblioteka CAN-lib/ (patrz library.properties)

// Inicjalizacja MCP2515 dla danego adresu (filtry). false = brak odpowiedzi układu.
bool tcan_begin(uint8_t addr);
// Pobiera jedną ramkę, jeśli jest dostępna.
bool tcan_receive(can_frame_t *f);
// Hooki can-lib
int tcan_send(const can_frame_t *f, void *user);
uint32_t tcan_now(void *user);
// Adres modułu ze zworek D6-D9 (zwarte do GND = 1), odczyt jednorazowy.
uint8_t tcan_read_module_address();
