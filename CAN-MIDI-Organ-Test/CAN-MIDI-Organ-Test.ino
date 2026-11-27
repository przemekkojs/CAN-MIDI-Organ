/*
 * Projekt testowy (README 2.2): trzy Arduino Nano połączone CAN (MCP2515).
 * Rolę wybiera MODE w CAN-MIDI-Organ-Test-CONFIG.h.
 */

#include "CAN-MIDI-Organ-Test-CONFIG.h"
#include "CAN-MIDI-Organ-Test-MASTER.h"
#include "CAN-MIDI-ORGAN-Test-PRESENTATION.h"
#include "CAN-MIDI-Organ-Test-LOGIC.h"

#define PIN 1

void setup() {
    pinMode(PIN, OUTPUT);

    #if MODE == 'M'
        setup_MASTER();
    #elif MODE == 'P'
        setup_PRESENTATION();
    #elif MODE == 'L'
        setup_LOGIC();
    #endif
}

void loop() {
    digitalWrite(PIN, HIGH);

    #if MODE == 'M'
        loop_MASTER();
    #elif MODE == 'P'
        loop_PRESENTATION();
    #elif MODE == 'L'
        loop_LOGIC();
    #endif

    digitalWrite(PIN, LOW);
}
