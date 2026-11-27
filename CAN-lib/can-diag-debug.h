/*
 * can-diag-debug.h - diagnostyka pełna dla can-lib.h
 *
 * To samo API co can-diag-lite.h (maski alive/retry działają tak samo), a do
 * tego każde zdarzenie (wysłano, odebrano, ACK/NACK z kodem, ponowienie,
 * utrata modułu, konflikt adresów, przepełnienie) trafia do odbiornika
 * ustawionego przez can_diag_set_sink(). Formatowanie i wyświetlanie
 * (Serial, LCD...) należy do MCU - biblioteka przekazuje tylko strukturę
 * can_diag_event_t {code, source, target, type, status}.
 *
 * Użycie: zamiast can-diag-lite.h dołącz ten plik PRZED can-lib.h.
 * Koszt RAM: +1 wskaźnik funkcji i +1 wskaźnik na dane użytkownika.
 */
#ifndef CAN_DIAG_DEBUG_H
#define CAN_DIAG_DEBUG_H

#ifdef CAN_DIAG_H
#error "Dolacz can-diag-debug.h PRZED can-lib.h i nie lacz go z can-diag-lite.h"
#endif

#define CAN_DIAG_FULL 1
#include "can-diag-lite.h"

#endif /* CAN_DIAG_DEBUG_H */
