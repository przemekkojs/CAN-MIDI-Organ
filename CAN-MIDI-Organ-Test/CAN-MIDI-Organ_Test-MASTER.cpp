#include "CAN-MIDI-Organ-Test-CONFIG.h"

#if MODE == 'M'

#include "CAN-MIDI-Organ-Test-MASTER.h"
#include "CAN-MIDI-Organ-Test-CAN.h"

/*
 * Master (lite): odbiera ID_LOGIC_STATE z LOGIC.
 *  - wciśnięcie przycisku przełącza rejestr -> ID_LED_SET do LOGIC
 *  - potencjometr -> żaluzja -> ID_PRES_SET dev PRES_SWELL
 *  - licznik enkodera -> różnica -> crescendo 0-127 -> ID_PRES_SET dev PRES_CRESC
 * Co REFRESH_MS ponawia stan LED i prezentacji. Bez MIDI, bez EEPROM.
 */

#define ENC_MAX_STEP 64   // max zmiana licznika między ramkami (co 20 ms)

static uint8_t  regs;          // stan rejestrów (bit = rejestr / LED)
static uint8_t  btn_last;      // ostatni stan przycisków (wykrywanie zbocza)
static uint16_t swell;         // 0-1023
static uint8_t  cresc;         // 0-127
static uint16_t enc_last;
static bool     enc_valid;
static bool     cresc_due;
static uint8_t  led_burst;     // ile razy jeszcze powtórzyć LED po zmianie
static uint32_t t_burst;
static uint32_t t_refresh, t_summary;

static void send_led(uint8_t i)
{
    uint8_t d[4] = { i, (uint8_t)((regs >> i) & 1), 0, 0 };
    can_tx(ID_LED_SET, d, 4);
}

static void send_pres(uint8_t dev, uint16_t v)
{
    uint8_t d[4] = { dev, (uint8_t)v, (uint8_t)(v >> 8), 0 };
    can_tx(ID_PRES_SET, d, 4);
}

static void on_logic(const can_frame_t *f)
{
    if (f->len < 4) return;
    uint8_t kind = f->data[0], dev = f->data[1];
    uint16_t v = (uint16_t)(f->data[2] | ((uint16_t)f->data[3] << 8));

    switch (kind) {
    case KIND_BUTTON: {
        if (dev >= DEV_LOGIC_REG_COUNT) return;
        uint8_t bit = (uint8_t)(1 << dev);
        bool pressed = v != 0;
        if (pressed && !(btn_last & bit)) {
            regs ^= bit;
            send_led(dev);
            led_burst = BURST_COUNT;
            t_burst = millis();
            Serial.print(F("M BTN ")); Serial.print(dev);
            Serial.println((regs & bit) ? F(" -> REG ON") : F(" -> REG OFF"));
        }
        if (pressed) btn_last |= bit; else btn_last &= (uint8_t)~bit;
        break;
    }
    case KIND_POT:
        if (v > 1023) return;
        if (v != swell) {
            swell = v;
            send_pres(PRES_SWELL, swell);
            Serial.print(F("M POT ")); Serial.println(swell);
        }
        break;
    case KIND_ENCODER:
        // Skok > ENC_MAX_STEP = restart LOGIC (licznik od 0) - tylko nowa baza
        if (enc_valid && abs((int16_t)(v - enc_last)) <= ENC_MAX_STEP) {
            int16_t st = (int16_t)cresc + (int16_t)(v - enc_last);
            if (st < 0) st = 0;
            if (st > 127) st = 127;
            if (st != cresc) {
                cresc = (uint8_t)st;
                send_pres(PRES_CRESC, cresc);
                Serial.print(F("M CRESC ")); Serial.println(cresc);
            }
        }
        enc_last = v;
        enc_valid = true;
        break;
    default:
        break;
    }
}

void setup_MASTER()
{
    Serial.begin(SERIAL_BAUD);
    Serial.println(F("MASTER lite start"));
    Serial.print(F("M zworki D6-D9 = ")); Serial.println(read_jumper_address());
    while (!can_begin()) {
        Serial.println(F("M CAN INIT FAIL, retry"));
        delay(1000);
    }
    Serial.println(F("M CAN OK"));
}

void loop_MASTER()
{
    uint32_t now = millis();
    can_frame_t f;
    uint8_t n = 0;

    while (n < 8 && can_rx(&f)) {
        n++;
        if (f.id == ID_LOGIC_STATE) on_logic(&f);
    }

    can_check_overflow();
    if (led_burst && now - t_burst >= BURST_GAP_MS) {
        t_burst = now;
        led_burst--;
        for (uint8_t i = 0; i < DEV_LOGIC_REG_COUNT; i++) send_led(i);
    }

    if (now - t_refresh >= REFRESH_MS) {
        t_refresh = now;
        for (uint8_t i = 0; i < DEV_LOGIC_REG_COUNT; i++) send_led(i);
        send_pres(PRES_SWELL, swell);
        cresc_due = true;
    } else if (cresc_due && now - t_refresh >= REFRESH_MS / 2) {
        cresc_due = false;
        send_pres(PRES_CRESC, cresc);   // rozłożone w czasie: MCP2515 ma 3 bufory TX
    }

    if (now - t_summary >= SUMMARY_MS) {
        t_summary = now;
        Serial.print(F("M regs=0x")); Serial.print(regs, HEX);
        Serial.print(F(" swell=")); Serial.print(swell);
        Serial.print(F(" cresc=")); Serial.print(cresc);
        Serial.print(F(" tx=")); Serial.print(can_tx_count);
        Serial.print(F(" busy=")); Serial.print(can_tx_busy);
        Serial.print(F(" rx=")); Serial.print(can_rx_count);
        Serial.print(F(" ovr=")); Serial.println(can_rx_ovr);
    }
}

#endif
