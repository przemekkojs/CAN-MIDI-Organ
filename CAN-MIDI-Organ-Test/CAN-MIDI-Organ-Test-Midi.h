#pragma once
/*
 * Moduł MIDI: wysyłanie i odbiór tylko trzech komunikatów kanałowych (Note Off, Note On, Control Change).
 * Inne komunikaty (Pitch Bend, Program Change, SysEx, zegar itd.) są przy odbiorze po cichu pomijane.
 *
 * Transport wybiera MIDI_TRANSPORT w CONFIG:
 *   MIDI_TR_NONE   - atrapy: wysyłanie zwraca false, odbiór zwraca false (zero kodu i RAM)
 *   MIDI_TR_SERIAL - UART 31250 bd (złącze DIN), własny kod bez biblioteki: nadawanie nie blokuje pętli
 *                    (brak miejsca w buforze = false), odbiór z running status i pomijaniem realtime/SysEx
 *   MIDI_TR_USB    - USB-MIDI przez bibliotekę MIDIUSB (MCU z natywnym USB: Leonardo, Pro Micro, SAMD)
 *
 * Kanały 0-15 (kanał MIDI 1 = 0), numer nuty/kontrolera i wartości 0-127 (starsze bity są maskowane).
 * Odbiór: Note On z velocity 0 jest zwracany jako Note Off (zgodnie z konwencją MIDI).
 */
#include "CAN-MIDI-Organ-Test-CONFIG.h"

#define MIDI_NOTE_OFF   0x80
#define MIDI_NOTE_ON    0x90
#define MIDI_CC         0xB0

struct midi_msg_t {
    uint8_t type;      // MIDI_NOTE_OFF / MIDI_NOTE_ON / MIDI_CC
    uint8_t channel;   // 0-15
    uint8_t d1;        // nuta albo numer kontrolera
    uint8_t d2;        // velocity albo wartość
};

void midi_begin();

// true = komunikat przyjęty do wysłania, false = brak miejsca (albo brak transportu)
bool midi_send_note_off(uint8_t channel, uint8_t note, uint8_t velocity);
bool midi_send_note_on(uint8_t channel, uint8_t note, uint8_t velocity);
bool midi_send_cc(uint8_t channel, uint8_t controller, uint8_t value);

// Wypycha zakolejkowane dane (USB wysyła pakiety dopiero po flush; dla UART nic nie robi)
void midi_flush();

// true = *m wypełnione następnym obsługiwanym komunikatem; wołać w pętli do skutku
bool midi_receive(midi_msg_t *m);
