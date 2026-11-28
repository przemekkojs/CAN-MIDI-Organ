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

#define SERIAL_BAUD              115200UL

// Urządzenia I2C
#define TEST_MCP_I2C_ADDR        0x20   // MCP23017, A0-A2 do GND
#define TEST_LCD_I2C_ADDR        0x27   // typowo 0x27 lub 0x3F

// Piny
#define PIN_CAN_CS               10
#define PIN_ADDR0                6      // D6-D9: zworki (tylko odczyt i wypis)

// Ramki CAN (standardowe 11-bit)
#define ID_BTN_EVT               0x100  // LOGIC -> M   [dev, seq]        ponawiane do BTN_ACK
#define ID_BTN_ACK               0x101  // M -> LOGIC   [dev, seq, on]    potwierdzenie + stan rejestru
#define ID_REG_SET               0x102  // M -> LOGIC   [dev, seq, on]    ponawiane do REG_ACK
#define ID_REG_ACK               0x103  // LOGIC -> M   [dev, seq, on]
#define ID_ANALOG                0x110  // LOGIC -> M   [kind, lo, hi]    bez potwierdzeń
#define ID_DISPLAY               0x200  // M -> PRES    [swell lo, hi, cresc, regs]
#define ID_HEARTBEAT_BASE        0x700  // + adres ze zworek, [rola]

#define ANALOG_SWELL             1      // 0-1023
#define ANALOG_CRESC             2      // 0-127

#define DEV_LOGIC_REG_COUNT      2      // przyciski GPA0..1 / LED GPB0..1
#define ADDR_LOGIC               1
#define ADDR_PRES                2

// Czasy [ms]
#define RETRY_MS                 25     // ponawianie do potwierdzenia
#define RETRY_MAX                20     // potem TIMEOUT
#define ANALOG_PERIOD_MS         20     // min. odstęp ANALOG na rodzaj
#define DISPLAY_MS               100
#define HEARTBEAT_MS             1000
#define LOST_MS                  3000
#define SUMMARY_MS               1000   // podsumowanie na Serial
#define DEBOUNCE_MS              20
#define POT_THRESHOLD            3
