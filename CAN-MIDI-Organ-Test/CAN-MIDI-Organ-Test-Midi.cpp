#include "CAN-MIDI-Organ-Test-Midi.h"

#if MIDI_TRANSPORT == MIDI_TR_SERIAL

// Domyślnie Serial1 (Leonardo, Mega); na Nano jest tylko Serial, który zajmuje też diagnostyka
// (SERIAL_DEBUG) - wtedy MIDI po UART wymaga MCU z drugim portem albo SoftwareSerial.
#ifndef MIDI_SERIAL
 #if defined(HAVE_HWSERIAL1)
  #define MIDI_SERIAL Serial1
 #else
  #define MIDI_SERIAL Serial
 #endif
#endif

void midi_begin() { MIDI_SERIAL.begin(MIDI_BAUD); }
void midi_flush() {}

static bool tx3(uint8_t type, uint8_t ch, uint8_t d1, uint8_t d2)
{
    if (MIDI_SERIAL.availableForWrite() < 3) return false;   // nigdy nie czekamy
    MIDI_SERIAL.write((uint8_t)(type | (ch & 0x0F)));
    MIDI_SERIAL.write((uint8_t)(d1 & 0x7F));
    MIDI_SERIAL.write((uint8_t)(d2 & 0x7F));
    return true;
}

bool midi_receive(midi_msg_t *m)
{
    static uint8_t run, need, got, buf[2];   // running status, oczekiwane i odebrane bajty danych

    while (MIDI_SERIAL.available() > 0) {
        uint8_t b = (uint8_t)MIDI_SERIAL.read();
        if (b >= 0xF8) continue;                     // real-time: może wejść w środek komunikatu, nie zmienia stanu
        if (b & 0x80) {
            if (b >= 0xF0) { run = 0; got = 0; continue; }   // SysEx / system common: koniec running status
            run = b;
            got = 0;
            uint8_t t = b & 0xF0;
            need = (t == 0xC0 || t == 0xD0) ? 1 : 2;
            continue;
        }
        if (!run) continue;                          // dane bez statusu
        buf[got++] = b;
        if (got < need) continue;
        got = 0;                                     // running status: następny komunikat bez bajtu statusu
        uint8_t t = run & 0xF0;
        if (t != MIDI_NOTE_OFF && t != MIDI_NOTE_ON && t != MIDI_CC) continue;
        m->type = t;
        m->channel = run & 0x0F;
        m->d1 = buf[0];
        m->d2 = buf[1];
        if (t == MIDI_NOTE_ON && buf[1] == 0) m->type = MIDI_NOTE_OFF;
        return true;
    }
    return false;
}

#elif MIDI_TRANSPORT == MIDI_TR_USB

#include <MIDIUSB.h>

void midi_begin() {}
void midi_flush() { MidiUSB.flush(); }

static bool tx3(uint8_t type, uint8_t ch, uint8_t d1, uint8_t d2)
{
    // Pakiet USB-MIDI: [cable 0 | CIN, status, d1, d2]; CIN dla 0x8n/0x9n/0xBn = górny nibble statusu
    midiEventPacket_t p = { (uint8_t)(type >> 4), (uint8_t)(type | (ch & 0x0F)), (uint8_t)(d1 & 0x7F), (uint8_t)(d2 & 0x7F) };
    MidiUSB.sendMIDI(p);
    return true;
}

bool midi_receive(midi_msg_t *m)
{
    for (;;) {
        midiEventPacket_t p = MidiUSB.read();
        if (p.header == 0) return false;
        uint8_t cin = p.header & 0x0F;
        if (cin != 0x8 && cin != 0x9 && cin != 0xB) continue;
        m->type = (uint8_t)(cin << 4);
        m->channel = p.byte1 & 0x0F;
        m->d1 = p.byte2 & 0x7F;
        m->d2 = p.byte3 & 0x7F;
        if (m->type == MIDI_NOTE_ON && m->d2 == 0) m->type = MIDI_NOTE_OFF;
        return true;
    }
}

#else   // MIDI_TR_NONE

void midi_begin() {}
void midi_flush() {}
static bool tx3(uint8_t, uint8_t, uint8_t, uint8_t) { return false; }
bool midi_receive(midi_msg_t *) { return false; }

#endif

bool midi_send_note_off(uint8_t channel, uint8_t note, uint8_t velocity) { return tx3(MIDI_NOTE_OFF, channel, note, velocity); }
bool midi_send_note_on(uint8_t channel, uint8_t note, uint8_t velocity)  { return tx3(MIDI_NOTE_ON, channel, note, velocity); }
bool midi_send_cc(uint8_t channel, uint8_t controller, uint8_t value)    { return tx3(MIDI_CC, channel, controller, value); }
