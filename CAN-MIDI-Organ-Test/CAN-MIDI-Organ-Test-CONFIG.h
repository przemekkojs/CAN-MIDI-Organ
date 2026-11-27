#pragma once
/*
 * Konfiguracja wspólna dla architektury testowej (README 2.2 / 3.4).
 * Ten sam szkic wgrywa się na trzy Arduino Nano - rolę wybiera MODE.
 */
#include <Arduino.h>

// M (Master) or P (Presentation) or L (Logic)
#define MODE 'M'

// 1 = can-lib z pełną diagnostyką (can-diag-debug.h); master wypisuje zdarzenia CAN na Serial
// (UWAGA: tekst miesza się z MIDI - tylko do debugowania). 0 = wersja lite.
#define TEST_CAN_DEBUG 1

// Adresy modułów (zworki D6-D9 w modułach; master ma stały adres 0x0)
#define TEST_ADDR_LOGIC          0x1
#define TEST_ADDR_PRESENTATION   0x2

// LED: 0 = LED świeci przy stanie wysokim GPB (bramka MOSFET), 1 = LED podpięty bezpośrednio
// do GPB (katoda), świeci przy stanie niskim
#define TEST_LED_ACTIVE_LOW      1

// Urządzenia I2C
#define TEST_MCP_I2C_ADDR        0x20   // MCP23017, A0-A2 do GND
#define TEST_LCD_I2C_ADDR        0x27   // typowo 0x27 lub 0x3F

// MIDI przez Serial (Hairless-MIDISerial)
#define TEST_MIDI_BAUD           115200UL
#define TEST_MIDI_CHANNEL        0      // kanał 1

// DEVICE_ID modułu logiki: 0-7 = rejestr (przycisk + LED), 8 = potencjometr, 9 = enkoder
#define DEV_LOGIC_REG_COUNT      2      // liczba podłączonych przycisków/LED (GPA0..n-1, GPB0..n-1), max 8
#define DEV_LOGIC_POT            8
#define DEV_LOGIC_ENCODER        9
#define DEV_LOGIC_COUNT          10

// DEVICE_ID modułu prezentacji (README 4.6)
#define DEV_PRES_ACTIVE          1
#define DEV_PRES_PREPARED        2
#define DEV_PRES_CRESCENDO       3
#define DEV_PRES_SWELL1          4
#define DEV_PRES_SWELL2          5
#define DEV_PRES_COUNT           5

// Mapowanie MIDI (master)
#define MIDI_CC_REGISTER_BASE    20     // CC 20-27 = rejestry 0-7 (>=64 = włączony)
#define MIDI_CC_SWELL            11     // żaluzja 1 (potencjometr)
#define MIDI_CC_CRESCENDO        13     // stopień crescendo 0-127
#define MIDI_CC_PREPARED         3      // przygotowana kombinacja; Program Change = aktywna

// Piny wspólne (README 3.2)
#define PIN_CAN_CS               10
#define PIN_ADDR0                6      // D6-D9: adres modułu
