# CAN-MIDI-Organ-Test: optymalizacja - plan

**Spec:** docs/superpowers/specs/2026-11-28-can-test-optim-design.md
**Test:** kompilacja M/L/P (arduino-cli, `-DMODE=77|76|80`) + test na sprzęcie.

1. CONFIG + CAN: nowe ID (IN_STATE 0x100, IN_ACK 0x101, OUT_SET 0x102, OUT_ACK 0x103,
   ANALOG 0x110, DISP_A 0x200, DISP_B 0x201), maski IN 0x00FF / OUT 0xFF00,
   LOGIC_WORDS 1, CRESC_STEPS_PER_SPEED 1, I2C_CLOCK 400000; `can_heartbeat`
   przyjmuje adres (master bez zworek); `can_begin` bez zmian.
2. LOGIC: GPIOAB odczyt/zapis, IN_STATE z seq i ponawianiem, OUT_SET -> OUT_ACK,
   licznik enkodera u16, swell1 A0 / swell2 A1.
3. MASTER: in_bits/out_bits 128, mapowanie b -> b+8, OUT_SET z ponawianiem i resync,
   crescendo z licznika (D4/D5, A0 prędkość, dzielnik), D6/D7 odwrócenie żaluzji,
   DISP_A/DISP_B co 100 ms.
4. PRESENTATION: 6 znaków CGRAM, układ 20x4, kopia ekranu i wysyłka różnic,
   INITIALISING / DISCONNECTED, I2C 400 kHz.
5. Kompilacja trzech ról, commit.
