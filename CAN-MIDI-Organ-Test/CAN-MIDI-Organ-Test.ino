/*
 * Projekt testowy - wersja lite: trzy Arduino Nano połączone CAN (MCP2515),
 * bez can-lib, MIDI, EEPROM i ACK. Pełny stan odświeżany co 500 ms.
 * Rolę wybiera MODE w CAN-MIDI-Organ-Test-CONFIG.h.
 */

#include "CAN-MIDI-Organ-Test-CONFIG.h"
#include "CAN-MIDI-Organ-Test-MASTER.h"
#include "CAN-MIDI-ORGAN-Test-PRESENTATION.h"
#include "CAN-MIDI-Organ-Test-LOGIC.h"

void setup() {
    #if MODE == 'M'
        setup_MASTER();
    #elif MODE == 'P'
        setup_PRESENTATION();
    #elif MODE == 'L'
        setup_LOGIC();
    #endif
}

void loop() {
    #if MODE == 'M'
        loop_MASTER();
    #elif MODE == 'P'
        loop_PRESENTATION();
    #elif MODE == 'L'
        loop_LOGIC();
    #endif
}
