#include "CAN-MIDI-Organ-Test-CONFIG.h"

#if MODE == 'P'

#include "CAN-MIDI-ORGAN-Test-PRESENTATION.h"
#include "CAN-MIDI-Organ-Test-CAN.h"
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

/*
 * Prezentacja: LCD 20x4 pokazuje dane z ID_DISPLAY (master co DISPLAY_MS).
 * Niczego nie potwierdza, rysuje tylko po odebraniu ramki.
 *   r0: SWELL[########] 100%
 *   r1: CRESC 127  REG 0:1 1:0
 *   r2: RX:nnnnn AGO:nnnnnms
 *   r3: CAN OK / NO DATA / CAN INIT FAIL
 */

#define ROW_SWELL 0x01
#define ROW_CRESC 0x02
#define BAR_LEN   8
#define DRAW_MS   100
#define NO_DATA_MS 2000
#define DIAG_MS   500

static LiquidCrystal_I2C lcd(TEST_LCD_I2C_ADDR, 20, 4);

static uint16_t swell;
static uint8_t cresc, regs;
static uint8_t dirty = ROW_SWELL | ROW_CRESC;
static uint16_t rx_pres;
static uint32_t t_last_rx, t_draw, t_diag, t_summary;
static int8_t shown_ok = -1;

static void print_pad(uint32_t v, uint8_t width)
{
    uint8_t digits = 1;
    for (uint32_t t = v; t >= 10; t /= 10) digits++;
    for (; digits < width; digits++) lcd.print(' ');
    lcd.print(v);
}

static void draw(uint32_t now)
{
    if (dirty & ROW_SWELL) {
        uint8_t pct = (uint8_t)(((uint32_t)swell * 100UL + 511UL) / 1023UL);
        uint8_t fill = (uint8_t)(((uint32_t)swell * BAR_LEN + 511UL) / 1023UL);
        lcd.setCursor(0, 0);
        lcd.print(F("SWELL["));   // 6+8+2+3+1 = 20 kolumn
        for (uint8_t i = 0; i < BAR_LEN; i++) lcd.print(i < fill ? '#' : ' ');
        lcd.print(F("] "));
        print_pad(pct, 3);
        lcd.print('%');
    }
    if (dirty & ROW_CRESC) {
        lcd.setCursor(0, 1);
        lcd.print(F("CRESC "));
        print_pad(cresc, 3);
        lcd.print(F("  REG 0:")); lcd.print(regs & 1);
        lcd.print(F(" 1:")); lcd.print((regs >> 1) & 1);
    }
    dirty = 0;

    // Wiersze diagnostyczne rzadziej: zapis LCD blokuje pętlę, a MCP2515 ma tylko 2 bufory RX
    if (now - t_diag < DIAG_MS) return;
    t_diag = now;
    uint32_t ago = now - t_last_rx;
    lcd.setCursor(0, 2);
    lcd.print(F("RX:")); print_pad(rx_pres, 5);
    lcd.print(F(" AGO:")); print_pad(ago > 99999UL ? 99999UL : ago, 5);
    lcd.print(F("ms"));

    int8_t ok = (rx_pres && ago < NO_DATA_MS) ? 1 : 0;
    if (ok != shown_ok) {
        shown_ok = ok;
        lcd.setCursor(0, 3);
        lcd.print(ok ? F("CAN OK        ") : F("NO DATA       "));
    }
}

void setup_PRESENTATION()
{
    Serial.begin(SERIAL_BAUD);
    Serial.println(F("PRESENTATION start"));
    Serial.print(F("P zworki D6-D9 = ")); Serial.println(read_jumper_address());

    Wire.begin();
    Wire.setWireTimeout(3000, true);   // I2C nie może zawiesić pętli (przed lcd.init)
    lcd.init();
    lcd.backlight();
    lcd.clear();
    lcd.setCursor(0, 3);
    lcd.print(F("STARTING"));

    while (!can_begin(0x7FF, ID_DISPLAY, ID_DISPLAY,
                      0x7FF, ID_DISPLAY, ID_DISPLAY, ID_DISPLAY, ID_DISPLAY)) {
        Serial.println(F("P CAN INIT FAIL, retry"));
        lcd.setCursor(0, 3);
        lcd.print(F("CAN INIT FAIL "));
        delay(1000);
    }
    Serial.println(F("P CAN OK"));
    t_last_rx = millis() - NO_DATA_MS;
}

void loop_PRESENTATION()
{
    uint32_t now = millis();
    can_frame_t f;
    uint8_t n = 0;

    can_check_overflow();
    while (n < 8 && can_rx(&f)) {
        n++;
        if (f.id != ID_DISPLAY || f.len < 4) continue;
        uint16_t v = (uint16_t)(f.data[0] | ((uint16_t)f.data[1] << 8));
        rx_pres++;
        t_last_rx = now;
        if (v <= 1023 && v != swell) { swell = v; dirty |= ROW_SWELL; }
        if (f.data[2] <= 127 && f.data[2] != cresc) { cresc = f.data[2]; dirty |= ROW_CRESC; }
        if (f.data[3] != regs) { regs = f.data[3]; dirty |= ROW_CRESC; }
    }

    can_heartbeat(now, 'P');

    if (now - t_draw >= DRAW_MS) {
        t_draw = now;
        draw(now);
    }

    if (now - t_summary >= SUMMARY_MS) {
        t_summary = now;
        Serial.print(F("P swell=")); Serial.print(swell);
        Serial.print(F(" cresc=")); Serial.print(cresc);
        Serial.print(F(" regs=0x")); Serial.print(regs, HEX);
        Serial.print(F(" rx_pres=")); Serial.print(rx_pres);
        Serial.print(F(" rx=")); Serial.print(can_rx_count);
        Serial.print(F(" ovr=")); Serial.print(can_rx_ovr);
        Serial.print(F(" tx=")); Serial.print(can_tx_count);
        Serial.print(F(" busy=")); Serial.println(can_tx_busy);
    }
}

#endif
