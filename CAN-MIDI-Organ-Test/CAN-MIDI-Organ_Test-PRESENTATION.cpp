#include "CAN-MIDI-Organ-Test-CONFIG.h"

#if MODE == 'P'

#include "CAN-MIDI-ORGAN-Test-PRESENTATION.h"
#include "CAN-MIDI-Organ-Test-CAN.h"
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

/*
 * Prezentacja: pokazuje dokładnie to, co przyśle master (DISP_A, DISP_B).
 *   CCCC IIII    SS   BB
 *   S1 ############   AI
 *   S2 ############   AI
 *   CR ############   AI
 * Pasek: 12 bloków x 5 stopni = 120. A/I: pełny blok = tak, pusty = nie.
 * Kopia ekranu w RAM - do LCD idą tylko znaki różne od kopii (oszczędność I2C).
 * Ekran odświeża każda z ramek DISP_A / DISP_B (master wysyła je przy zmianie i jako keepalive).
 * Diagnostyka: LiquidCrystal_I2C nie zgłasza błędów transmisji, więc i2c_err zostaje 0;
 * widoczne są tylko timeouty Wire (wire_to) i czas renderu (rend_max).
 */

#define NO_DATA_MS 2000
#define BAR_BLOCKS 12
#define CH_EMPTY   0      // znaki CGRAM 0-5: 0 = pusty (linia), 1-4 kolumny, 5 = pełny
#define CH_FULL    5

static LiquidCrystal_I2C lcd(TEST_LCD_I2C_ADDR, 20, 4);

static char want[4][20];   // ekran docelowy
static char shown[4][20];  // co jest na LCD
static uint32_t t_last_rx, t_last_a;
static uint8_t state;      // 0 = INITIALISING, 1 = dane, 2 = DISCONNECTED

static uint8_t disp_a[6];      // ostatnie DISP_A
static bool    have_a;
static uint8_t combo_hdr[4];   // ostatnie DISP_B

// --- znaki własne --------------------------------------------------------

static void make_chars()
{
    // Wzór 5-wierszowy w dolnych wierszach znaku 5x8: 3 wiersze kolumn, linia, wiersz kolumn
    for (uint8_t k = 0; k <= 5; k++) {
        uint8_t cols = (uint8_t)((0x1F << (5 - k)) & 0x1F);
        uint8_t ch[8] = { 0, 0, 0, cols, cols, cols, 0x1F, cols };
        lcd.createChar(k, ch);
    }
}

// --- bufor ekranu --------------------------------------------------------

static void put_text(uint8_t r, uint8_t c, const char *s)
{
    while (*s && c < 20) want[r][c++] = *s++;
}

static void put_num(uint8_t r, uint8_t c, uint16_t v, uint8_t width)
{
    for (int8_t i = (int8_t)width - 1; i >= 0; i--) { want[r][c + i] = (char)('0' + v % 10); v /= 10; }
}

static void put_bar(uint8_t r, uint8_t level)
{
    if (level > BAR_MAX) level = BAR_MAX;
    for (uint8_t b = 0; b < BAR_BLOCKS; b++) {
        int16_t rest = (int16_t)level - (int16_t)b * 5;
        want[r][3 + b] = (char)(rest <= 0 ? CH_EMPTY : rest >= 5 ? CH_FULL : rest);
    }
}

static void clear_want() { memset(want, ' ', sizeof(want)); }

static void flush()
{
    for (uint8_t r = 0; r < 4; r++) {
        int8_t cur = -1;   // kolumna kursora LCD (-1 = nieznana)
        for (uint8_t c = 0; c < 20; c++) {
            if (want[r][c] == shown[r][c]) { cur = -1; continue; }
            if (cur != (int8_t)c) lcd.setCursor(c, r);
            lcd.write((uint8_t)want[r][c]);
            DIAG_COUNT(DC_CHARS);
            shown[r][c] = want[r][c];
            cur = (int8_t)(c + 1);
        }
    }
}

static void show_message(const char *msg)
{
    clear_want();
    put_text(1, 0, msg);
    flush();
}

static void render(const uint8_t *a)
{
    clear_want();
    put_num(0, 0, (uint16_t)(combo_hdr[0] | (combo_hdr[1] << 8)) % 10000, 4);
    put_num(0, 5, (uint16_t)(combo_hdr[2] | (combo_hdr[3] << 8)) % 10000, 4);
    put_num(0, 13, a[4] % 100, 2);
    put_num(0, 18, a[5] % 100, 2);

    static const char *const names[3] = { "S1", "S2", "CR" };
    for (uint8_t i = 0; i < 3; i++) {
        uint8_t r = (uint8_t)(i + 1);
        put_text(r, 0, names[i]);
        put_bar(r, a[i]);
        uint8_t fa = (uint8_t)(1 << (i * 2)), fi = (uint8_t)(1 << (i * 2 + 1));
        want[r][18] = (char)((a[3] & fa) ? CH_FULL : CH_EMPTY);
        want[r][19] = (char)((a[3] & fi) ? CH_FULL : CH_EMPTY);
    }
    flush();
}

// Render + pomiar czasu i timeoutów Wire
static void redraw()
{
#if SERIAL_DEBUG
    uint32_t t0 = micros();
#endif
    render(disp_a);
    DIAG_COUNT(DC_REND);
#if SERIAL_DEBUG
    DIAG_MAX(DM_REND_US, micros() - t0);
    if (Wire.getWireTimeoutFlag()) { DIAG_COUNT(DC_WIRE_TO); Wire.clearWireTimeoutFlag(); }
#endif
}

// --- setup / loop --------------------------------------------------------

void setup_PRESENTATION()
{
    DIAG_BEGIN('P');
    DIAG_EVENT(F("ADDR"), read_jumper_address(), 0);

    Wire.begin();
    Wire.setWireTimeout(3000, true);   // I2C nie może zawiesić pętli (przed lcd.init)
    lcd.init();
    Wire.setClock(I2C_CLOCK);          // po init: biblioteka mogła ustawić własny zegar
    lcd.backlight();
    lcd.clear();
    make_chars();
    memset(shown, ' ', sizeof(shown));
    show_message("INITIALISING ...");

    while (!can_begin(0x7FE, ID_DISP_A, ID_DISP_A,          // 0x200-0x201
                      0x7FE, ID_DISP_A, ID_DISP_A, ID_DISP_A, ID_DISP_A)) {
        DIAG_EVENT(F("CAN_INIT_FAIL"), 0, 0);
        show_message("CAN INIT FAIL");
        delay(1000);
    }
    DIAG_EVENT(F("CAN_OK"), 0, 0);
    show_message("INITIALISING ...");
}

void loop_PRESENTATION()
{
    uint32_t now = millis();
    can_frame_t f;
    uint8_t n = 0;
    bool dirty = false;

    DIAG_LOOP(now);
    DIAG_SEC(DS_CAN,
        can_check_overflow();
        while (n < 8 && can_rx(&f)) {
            n++;
            if (f.id == ID_DISP_B && f.len >= 4) {
                memcpy(combo_hdr, f.data, 4);
                t_last_rx = now;
                if (have_a) { state = 1; dirty = true; }
            } else if (f.id == ID_DISP_A && f.len >= 6) {
                memcpy(disp_a, f.data, 6);
                DIAG_COUNT(DC_DISP_RX);
                if (have_a) DIAG_MAX(DM_DISP_GAP, now - t_last_a);
                t_last_a = now;
                have_a = true;
                t_last_rx = now;
                state = 1;
                dirty = true;
            }
        }
    );

    if (dirty) DIAG_SEC(DS_BUS, redraw());   // jedno odświeżenie na całą porcję ramek

    if (state == 1 && now - t_last_rx >= NO_DATA_MS) {
        state = 2;
        DIAG_SEC(DS_BUS, show_message("DISCONNECTED ..."));
    }

    DIAG_SEC(DS_CAN, can_heartbeat(now, 'P'));
}

#endif
