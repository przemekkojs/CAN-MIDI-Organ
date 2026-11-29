#pragma once
/*
 * Konfiguracja testu (bez can-lib, MIDI, EEPROM; rejestry z ACK).
 * Ten sam szkic wgrywa się na trzy Arduino Nano - rolę wybiera MODE.
 */
#include <Arduino.h>

// M (Master) or P (Presentation) or L (Logic)
#ifndef MODE
#define MODE 'M'
#endif

// 1 = diagnostyka na Serial (moduł DIAG: linie D/R/E co 1 s), 0 = cisza i brak kodu diagnostyki
#ifndef SERIAL_DEBUG
#define SERIAL_DEBUG             0
#endif

#define SERIAL_BAUD              115200UL

// Diagnostyka śledcza magistrali CAN (działa tylko przy SERIAL_DEBUG 1; domyślnie wyłączona = brak kodu i RAM):
//  DIAG_CAN_REGS   1 = po starcie zrzut rejestrów MCP2515 (filtry, maski, CNF, RXBnCTRL): E,...,REG,adres,wartość
//  DIAG_UNK_FRAMES 1 = log pierwszych ramek o nieznanym ID: E,...,UNK,id,dlc,dane,status,bufor,SIDH,SIDL
#ifndef DIAG_CAN_REGS
#define DIAG_CAN_REGS            0
#endif
#ifndef DIAG_UNK_FRAMES
#define DIAG_UNK_FRAMES          0
#endif

// Transport MIDI (moduł Midi): 0 = brak (atrapy funkcji), 1 = UART DIN 31250 bd (bez biblioteki),
// 2 = USB-MIDI przez bibliotekę MIDIUSB (tylko MCU z natywnym USB, np. Leonardo/Pro Micro)
#define MIDI_TR_NONE             0
#define MIDI_TR_SERIAL           1
#define MIDI_TR_USB              2
#ifndef MIDI_TRANSPORT
#define MIDI_TRANSPORT           MIDI_TR_NONE
#endif
#define MIDI_BAUD                31250UL

// Urządzenia I2C
#define TEST_MCP_I2C_ADDR        0x20   // MCP23017, A0-A2 do GND
#define TEST_LCD_I2C_ADDR        0x27   // typowo 0x27 lub 0x3F

// Piny
#define PIN_CAN_CS               10
#define PIN_ADDR0                6      // D6-D9: zworki (tylko odczyt i wypis)

// Ramki CAN (standardowe 11-bit)
#define ID_IN_STATE              0x100  // L -> M  [słowo, lo, hi, seq]  ponawiane do IN_ACK
#define ID_IN_ACK                0x101  // M -> L  [słowo, seq]
#define ID_OUT_SET               0x102  // M -> L  [słowo, lo, hi, seq]  ponawiane do OUT_ACK
#define ID_OUT_ACK               0x103  // L -> M  [słowo, seq, lo, hi]
#define ID_ANALOG                0x110  // L -> M  [kind, lo, hi]        bez potwierdzeń
#define ID_DISP_A                0x200  // M -> P  [s1, s2, cr (0-120), flagi, prędkość, bank]
#define ID_DISP_B                0x201  // M -> P  [C lo, C hi, I lo, I hi]
#define ID_HEARTBEAT_BASE        0x700  // + adres, [rola]

#define ANALOG_CRESC_CNT         3      // licznik kroków u16, zawijany

// Flagi DISP_A
#define FL_S1_ACT 0x01
#define FL_S1_INV 0x02
#define FL_S2_ACT 0x04
#define FL_S2_INV 0x08
#define FL_CR_ACT 0x10
#define FL_CR_INV 0x20

// Wejścia / wyjścia: słowa 16-bit (słowo = jeden MCP23017, GPA = bity 0-7, GPB = 8-15)
#define IO_BITS                  128    // stan w masterze: 128 wejść + 128 wyjść
#define IO_WORDS                 (IO_BITS / 16)
#define LOGIC_WORDS              1      // obecnie podłączone słowa (MCP 0x20)
#define IN_MASK                  0x00FF // GPA = przyciski
#define OUT_MASK                 0xFF00 // GPB = LED (active-low w sprzęcie)
#define TEST_OUT_SHIFT           8      // test: wejście b przełącza wyjście b+8

#define ADDR_LOGIC               1
#define ADDR_PRES                2

// Crescendo
#define CRESC_STEPS_PER_SPEED    1      // kroki enkodera na 1 stopień prędkości
#define BAR_MAX                  120    // 12 bloków x 5

#define I2C_CLOCK                400000UL   // MCP23017 i LCD (PCF8574 formalnie 100 kHz)

// Czasy [ms]
#define RETRY_MS                 25     // ponawianie do potwierdzenia
#define RETRY_MAX                20     // potem TIMEOUT
#define ANALOG_PERIOD_MS         20     // min. odstęp ANALOG na rodzaj
#define DISPLAY_MS               100
#define HEARTBEAT_MS             1000
#define LOST_MS                  3000
#define DEBOUNCE_MS              20
#define POT_THRESHOLD            3

// Cięcia ruchu (0/inne = zachowanie sprzed optymalizacji, do porównań)
#ifndef DISP_ON_CHANGE
#define DISP_ON_CHANGE           1      // 1 = DISP tylko przy zmianie + keepalive; 0 = co DISPLAY_MS
#endif
#define DISPLAY_MIN_MS           50     // min. odstęp DISP przy zmianie
#define DISP_KEEPALIVE_MS        1000   // keepalive DISP (odtwarza ekran PRES po restarcie)
#ifndef POT_BITS
#define POT_BITS                 7      // rozdzielczość żaluzji w ramce POTS (10 = pełna)
#endif
#define ID_POTS                  0x111  // L -> M  [sw1, sw2]: po 1 bajcie (POT_BITS<=8) lub 2 (lo, hi)

#define DIAG_BUF_SIZE            320    // bufor logowania (tylko SERIAL_DEBUG 1)

#include "CAN-MIDI-Organ-Test-UTIL.h"
#include "CAN-MIDI-Organ-Test-DIAG.h"
