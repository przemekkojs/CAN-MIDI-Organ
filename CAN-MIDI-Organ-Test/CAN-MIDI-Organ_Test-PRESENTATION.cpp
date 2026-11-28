#include "CAN-MIDI-Organ-Test-CONFIG.h"

#if MODE == 'P'

#include "CAN-MIDI-ORGAN-Test-PRESENTATION.h"
#include "CAN-MIDI-Organ-Test-CAN.h"
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

/*
 * Warstwa prezentacji (README 4.6): LCD 20x4 pokazuje surowe dane z mastera.
 *   r0: ACT:xxxxx PRP:xxxxx   (aktywna / przygotowana kombinacja)
 *   r1: CRESCENDO: + / -      (kierunek ostatniej zmiany)
 *   r2: SW1 [####    ] 100%   (żaluzja 1)
 *   r3: SW2 [####    ] 100%   (żaluzja 2)
 */

#define ROW_COMBO 0x01
#define ROW_CRESC 0x02
#define ROW_SW1   0x04
#define ROW_SW2   0x08
#define ROW_ALL   0x0F
#define BAR_LEN   8

static can_t can;
static LiquidCrystal_I2C lcd(TEST_LCD_I2C_ADDR, 20, 4);

static uint16_t act, prp, swell[2];
static int8_t cresc_dir;
static uint8_t dirty = ROW_ALL;
static bool addr_ok;
static bool can_ok;
static uint16_t rx_count;
static uint32_t t_rx;
static int8_t shown_mode = -1;   // 0 = oczekiwanie na mastera, 1 = praca
static uint32_t t_draw;

static void print_pad(uint16_t v, uint8_t width)
{
    uint8_t digits = 1;
    for (uint16_t t = v; t >= 10; t /= 10) digits++;
    for (; digits < width; digits++) lcd.print(' ');
    lcd.print(v);
}

static void draw_swell(uint8_t row, uint8_t n)
{
    uint8_t pct = (uint8_t)(((uint32_t)swell[n] * 100UL + 32767UL) / 65535UL);
    uint8_t fill = (uint8_t)(((uint32_t)swell[n] * BAR_LEN + 32767UL) / 65535UL);
    lcd.setCursor(0, row);
    lcd.print(n ? F("SW2 [") : F("SW1 ["));
    for (uint8_t i = 0; i < BAR_LEN; i++) lcd.print(i < fill ? '#' : ' ');
    lcd.print(F("] "));
    print_pad(pct, 3);
    lcd.print('%');
}

static void draw_waiting()
{
    lcd.clear();
    lcd.setCursor(0, 3);
    lcd.print(F("WAIT MASTER"));
}

static void draw(uint8_t rows)
{
    if (rows & ROW_COMBO) {
        lcd.setCursor(0, 0);
        lcd.print(F("ACT:")); print_pad(act, 5);
        lcd.print(F(" PRP:")); print_pad(prp, 5);
    }
    if (rows & ROW_CRESC) {
        lcd.setCursor(0, 1);
        lcd.print(F("CRESCENDO: "));
        lcd.print(cresc_dir > 0 ? '+' : (cresc_dir < 0 ? '-' : ' '));
    }
    if (rows & ROW_SW1) draw_swell(2, 0);
    if (rows & ROW_SW2) draw_swell(3, 1);
}

static uint8_t on_message(const can_msg_t *m, void *user)
{
    (void)user;
    switch (m->device_id) {
    case DEV_PRES_ACTIVE:
    case DEV_PRES_PREPARED:
        if (m->type != CAN_MSG_VALUE_SET) return CAN_ST_UNKNOWN_TYPE;
        if (m->device_id == DEV_PRES_ACTIVE) act = can_msg_u16(m); else prp = can_msg_u16(m);
        dirty |= ROW_COMBO;
        return CAN_ST_OK;
    case DEV_PRES_CRESCENDO:
        if (m->type != CAN_MSG_RELATIVE) return CAN_ST_UNKNOWN_TYPE;
        {
            int16_t d = can_msg_i16(m);
            if (d != 0) cresc_dir = d > 0 ? 1 : -1;
        }
        dirty |= ROW_CRESC;
        return CAN_ST_OK;
    case DEV_PRES_SWELL1:
    case DEV_PRES_SWELL2:
        if (m->type != CAN_MSG_ABSOLUTE) return CAN_ST_UNKNOWN_TYPE;
        swell[m->device_id - DEV_PRES_SWELL1] = can_msg_u16(m);
        dirty |= (m->device_id == DEV_PRES_SWELL1) ? ROW_SW1 : ROW_SW2;
        return CAN_ST_OK;
    default:
        return CAN_ST_UNKNOWN_DEVICE;
    }
}

static void on_event(const can_event_t *e, void *user)
{
    (void)user;
    if (e->type == CAN_EVT_MASTER_LOST) { act = prp = 0; swell[0] = swell[1] = 0; cresc_dir = 0; }
}

void setup_PRESENTATION()
{
    can_hooks_t h = { tcan_send, tcan_now, on_message, on_event, 0 };
    uint8_t addr = tcan_read_module_address();

    Serial.begin(TEST_MIDI_BAUD);
    Serial.println(F("PRESENTATION start"));

    lcd.init();
    lcd.backlight();
    lcd.setCursor(0, 1);
    lcd.print(F("STARTING"));

#if TEST_CAN_DEBUG
    Wire.beginTransmission(TEST_LCD_I2C_ADDR);
    Serial.print(F("PRESENTATION: I2C LCD 0x")); Serial.print(TEST_LCD_I2C_ADDR, HEX);
    Serial.println(Wire.endTransmission() == 0 ? F(" OK") : F(" BRAK ODPOWIEDZI"));
#endif

    can_ok = tcan_begin(addr);
    int r = can_init(&can, addr, CAN_MODULE_PRESENTER, DEV_PRES_COUNT, &h);
    addr_ok = r == CAN_OK;
#if TEST_CAN_DEBUG
    can_diag_set_sink(&can.diag, tcan_diag_print, 0);
    Serial.print(F("PRESENTATION: adres ze zworek = ")); Serial.print(addr);
    Serial.print(F(" (oczekiwany ")); Serial.print(TEST_ADDR_PRESENTATION); Serial.println(')');
    if (addr == CAN_ADDR_MASTER) Serial.println(F("PRESENTATION: UWAGA adres 0 = adres MASTERA (brak zworek?)"));
    else if (addr != TEST_ADDR_PRESENTATION) Serial.println(F("PRESENTATION: UWAGA master akceptuje tylko adres PRESENTATION"));
    Serial.println(can_ok ? F("PRESENTATION: MCP2515 OK") : F("PRESENTATION: MCP2515 BRAK ODPOWIEDZI"));
    Serial.print(F("PRESENTATION: can_init = ")); Serial.println(r);
#endif
    if (!can_ok) {
        lcd.clear();
        lcd.setCursor(0, 1);
        lcd.print(F("CAN INIT FAIL"));
        addr_ok = false;
    } else if (!addr_ok) {
        lcd.clear();
        lcd.setCursor(0, 1);
        lcd.print(F("BAD MODULE ADDRESS"));
    }
}

void loop_PRESENTATION()
{
#if TEST_CAN_DEBUG
    static uint32_t t_dbg;
    uint32_t t_now = millis();
    if ((uint16_t)(t_now - t_dbg) >= 2000) {   // co 2 s: stan modułu
        t_dbg = t_now;
        Serial.print(F("PRESENTATION: addr_ok=")); Serial.print(addr_ok);
        Serial.print(F(" can_ok=")); Serial.print(can_ok);
        Serial.print(F(" running=")); Serial.print(addr_ok && can_is_running(&can));
        Serial.print(F(" rx=")); Serial.print(rx_count);
        Serial.print(F(" tx=")); Serial.print(tcan_tx_count);
        Serial.print(F(" busy=")); Serial.print(tcan_tx_busy);
        Serial.print(F(" lastRxId=0x")); Serial.println(tcan_last_rx_id, HEX);
    }
#endif
    if (!addr_ok) return;

    can_frame_t f;
    while (tcan_receive(&f)) { rx_count++; can_on_frame(&can, &f); }
    uint32_t now = millis();
    can_tick(&can, now);

    int8_t mode = can_is_running(&can) ? 1 : 0;
    if (mode != shown_mode) {
        shown_mode = mode;
        if (mode) { lcd.clear(); dirty = ROW_ALL; } else draw_waiting();
    }
    if (!mode && (uint16_t)(now - t_rx) >= 500) {   // diagnostyka: liczba odebranych ramek
        t_rx = now;
        uint8_t tec, rec, ef, cs;
        tcan_diag(&tec, &rec, &ef, &cs);
        lcd.setCursor(0, 0);
        lcd.print(F("RX:")); print_pad(rx_count, 5);
        lcd.print(F(" TX:")); print_pad(tcan_tx_count, 5);
        lcd.setCursor(0, 1);
        lcd.print(F("BUSY:")); print_pad(tcan_tx_busy, 5);
        lcd.print(F(" ID:")); lcd.print(tcan_last_rx_id, HEX); lcd.print(F("  "));
        lcd.setCursor(0, 2);
        lcd.print(F("TEC:")); print_pad(tec, 3);
        lcd.print(F(" REC:")); print_pad(rec, 3);
        lcd.print(F(" E:")); lcd.print(ef, HEX); lcd.print(F(" "));
        lcd.setCursor(0, 3);
        lcd.print(F("WAIT MASTER S:")); lcd.print(cs, HEX); lcd.print(F(" "));
    }
    if (mode && dirty && (uint16_t)(now - t_draw) >= 40) {
        t_draw = now;
        uint8_t rows = dirty;
        dirty = 0;
        draw(rows);
    }
}

#endif
