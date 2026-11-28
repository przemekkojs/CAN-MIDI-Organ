#pragma once
/*
 * Konfiguracja wersji lite testu (bez can-lib, MIDI, EEPROM, ACK).
 * Ten sam szkic wgrywa się na trzy Arduino Nano - rolę wybiera MODE.
 */
#include <Arduino.h>

// M (Master) or P (Presentation) or L (Logic)
#ifndef MODE
#define MODE 'M'
#endif

#define SERIAL_BAUD              115200UL

// Urządzenia I2C
#define TEST_MCP_I2C_ADDR        0x20   // MCP23017, A0-A2 do GND
#define TEST_LCD_I2C_ADDR        0x27   // typowo 0x27 lub 0x3F

// Piny
#define PIN_CAN_CS               10
#define PIN_ADDR0                6      // D6-D9: zworki (tylko odczyt i wypis)

// Ramki CAN (standardowe, DLC 4)
#define ID_LOGIC_STATE           0x110  // LOGIC -> MASTER  [kind, dev, lo, hi]
#define ID_LED_SET               0x201  // MASTER -> LOGIC  [dev, on, 0, 0]
#define ID_PRES_SET              0x202  // MASTER -> PRES   [dev, lo, hi, 0]

#define KIND_BUTTON              1      // 0/1
#define KIND_POT                 2      // 0-1023
#define KIND_ENCODER             3      // licznik u16 (zawijany)

#define PRES_SWELL               1      // 0-1023
#define PRES_CRESC               2      // 0-127

#define DEV_LOGIC_REG_COUNT      2      // przyciski GPA0..1 / LED GPB0..1

// Czasy [ms]
#define REFRESH_MS               500    // pełny stan (zamiast ACK)
#define SUMMARY_MS               1000   // podsumowanie na Serial
#define DEBOUNCE_MS              20
#define SEND_PERIOD_MS           20     // min. odstęp potencjometr / enkoder
#define POT_THRESHOLD            3
#define BURST_COUNT              3      // powtórzenia zmiany przycisku / LED
#define BURST_GAP_MS             5
