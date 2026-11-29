#pragma once
/*
 * Czyste funkcje (constexpr, C++11) + testy static_assert sprawdzane przy każdej kompilacji.
 */
#include <stdint.h>

constexpr uint16_t pot_max(uint8_t bits) { return (uint16_t)((1u << bits) - 1u); }

// Kubełek q_prev w skali bits: [q<<s, (q<<s)+(1<<s)-1]; zmiana dopiero po wyjściu o h poza kubełek
constexpr int16_t pot_quant_k(int16_t raw, int16_t q, uint8_t s, uint8_t h)
{
    return (raw + h <= (q << s) || raw >= (q << s) + (1 << s) - 1 + h) ? (int16_t)(raw >> s) : q;
}

// raw 0-1023, q_prev -1 = brak; 0 i 1023 zawsze osiągalne
constexpr int16_t pot_quant(int16_t raw, int16_t q_prev, uint8_t bits, uint8_t h)
{
    return q_prev < 0 ? (int16_t)(raw >> (10 - bits))
         : raw <= 0 ? (int16_t)0
         : raw >= 1023 ? (int16_t)pot_max(bits)
         : pot_quant_k(raw, q_prev, (uint8_t)(10 - bits), h);
}

constexpr uint8_t bar_scale(uint16_t v, uint16_t max)
{
    return (uint8_t)(((uint32_t)v * BAR_MAX + max / 2) / max);
}

constexpr uint16_t pot_invert(uint16_t v, uint16_t max) { return (uint16_t)(max - v); }

// Prędkość 1-10 z ADC (raw 0-1023); prev 0 = brak. Zmiana kroku dopiero po wyjściu o h poza jego przedział,
// żeby szum na granicy kroku nie powodował ciągłych zmian (a przez to ciągłej wysyłki ekranu)
constexpr uint8_t speed_quant(int16_t raw, uint8_t prev, uint8_t h)
{
    return (prev == 0 || raw + h <= (int16_t)((prev - 1) * 1024 / 10) || raw >= (int16_t)(prev * 1024 / 10 - 1 + h))
        ? (uint8_t)(1 + raw * 10 / 1024) : prev;
}

// ---- testy ----
static_assert(pot_quant(100, 12, 7, 3) == 12, "w kubełku");
static_assert(pot_quant(93, 12, 7, 3) == 11, "w dół");
static_assert(pot_quant(106, 12, 7, 3) == 13, "w górę");
static_assert(pot_quant(105, 12, 7, 3) == 12, "histereza góra");
static_assert(pot_quant(0, 1, 7, 3) == 0, "dół osiągalny");
static_assert(pot_quant(1023, 126, 7, 3) == 127, "góra osiągalna");
static_assert(pot_quant(500, -1, 7, 3) == 62, "pierwsza próbka");
static_assert(pot_quant(96, 12, 7, 3) == 12, "jitter 96");
static_assert(pot_quant(95, 12, 7, 3) == 12, "jitter 95");
static_assert(pot_quant(94, 12, 7, 3) == 12, "jitter 94");
static_assert(pot_quant(498, 498, 10, 3) == 498, "10b równe");
static_assert(pot_quant(500, 498, 10, 3) == 498, "10b d=2");
static_assert(pot_quant(501, 498, 10, 3) == 501, "10b d=3 góra");
static_assert(pot_quant(495, 498, 10, 3) == 495, "10b d=3 dół");
static_assert(pot_quant(496, 498, 10, 3) == 498, "10b d=2 dół");
static_assert(pot_quant(0, 5, 10, 3) == 0, "10b dół");
static_assert(pot_quant(1023, 5, 10, 3) == 1023, "10b góra");
static_assert(bar_scale(0, 127) == 0, "bar 0");
static_assert(bar_scale(127, 127) == 120, "bar max");
static_assert(bar_scale(1023, 1023) == 120, "bar 10b max");
static_assert(bar_scale(512, 1023) == 60, "bar środek");
static_assert(pot_invert(0, 127) == 127, "inwersja");

// ---- testy speed_quant (potencjometr prędkości mastera 1-10, histereza przy granicach kroków) ----
static_assert(speed_quant(0, 0, 3) == 1, "start dół");
static_assert(speed_quant(1023, 0, 3) == 10, "start góra");
static_assert(speed_quant(410, 5, 3) == 5, "w kroku");
static_assert(speed_quant(409, 5, 3) == 5, "jitter granica dół");
static_assert(speed_quant(407, 5, 3) == 5, "jitter 407");
static_assert(speed_quant(406, 5, 3) == 4, "zmiana w dół");
static_assert(speed_quant(512, 5, 3) == 5, "jitter granica góra");
static_assert(speed_quant(513, 5, 3) == 5, "jitter 513");
static_assert(speed_quant(514, 5, 3) == 6, "zmiana w górę");
static_assert(speed_quant(1023, 10, 3) == 10, "krańce");
