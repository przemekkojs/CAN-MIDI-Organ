/*
 * Projekt testowy
 */

#include "CAN-MIDI-Organ-Test-MASTER.h"
#include "CAN-MIDI-Organ-Test-PRESENTATION.h"
#include "CAN-MIDI-Organ-Test-LOGIC.h"

// M (Master) or P (Presentation) or L (Logic)
#define MODE 'M'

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
