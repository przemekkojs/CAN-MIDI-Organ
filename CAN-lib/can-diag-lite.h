/*
 * can-diag-lite.h - diagnostyka oszczędna (domyślna) dla can-lib.h
 *
 * Dwie 16-bitowe maski (bit = adres modułu 0x0-0xF):
 *   - alive    : moduł odpowiada,
 *   - retrying : trwa retransmisja do modułu.
 * MCU sam decyduje, jak je pokazać (np. 14 diod LED w masterze).
 *
 * Wersję pełną (can-diag-debug.h) wybiera się podmianą #include - API jest
 * identyczne. Plik należy dołączyć PRZED can-lib.h (jeśli go nie dołączono,
 * can-lib.h dołączy tę wersję sam).
 *
 * Wspólny kod obu wersji mieszka tutaj; can-diag-debug.h włącza go z flagą
 * CAN_DIAG_FULL, która dokłada odbiornik zdarzeń.
 */
#ifndef CAN_DIAG_H
#define CAN_DIAG_H

#include <stdint.h>

/* Kody zdarzeń diagnostycznych */
enum {
    CAN_DIAG_TX = 1,        /* wysłano ramkę                       */
    CAN_DIAG_RX,            /* odebrano ramkę                      */
    CAN_DIAG_ACK,           /* odebrano ACK (status w polu status) */
    CAN_DIAG_NACK,          /* odebrano NACK (kod w polu status)   */
    CAN_DIAG_RETRY,         /* ponowienie ramki                    */
    CAN_DIAG_MODULE_UP,     /* moduł zaczął odpowiadać             */
    CAN_DIAG_MODULE_LOST,   /* utrata modułu                       */
    CAN_DIAG_ADDR_CONFLICT, /* konflikt adresów                    */
    CAN_DIAG_TYPE_CONFLICT, /* niezgodność typu modułu             */
    CAN_DIAG_OVERFLOW       /* przepełnienie bufora nadawczego     */
};

/* Zdarzenie: kod, źródło, cel, typ komunikatu, status */
typedef struct {
    uint8_t code;
    uint8_t source;
    uint8_t target;
    uint8_t type;
    uint8_t status;
} can_diag_event_t;

typedef void (*can_diag_sink_fn)(const can_diag_event_t *ev, void *user);

typedef struct {
    uint16_t alive;
    uint16_t retrying;
#ifdef CAN_DIAG_FULL
    can_diag_sink_fn sink;
    void *sink_user;
#endif
} can_diag_t;

static inline void can_diag_init(can_diag_t *d)
{
    d->alive = 0;
    d->retrying = 0;
#ifdef CAN_DIAG_FULL
    d->sink = 0;
    d->sink_user = 0;
#endif
}

/* Maska "moduł odpowiada" */
static inline uint16_t can_diag_alive_mask(const can_diag_t *d) { return d->alive; }
/* Maska "trwa retransmisja" */
static inline uint16_t can_diag_retry_mask(const can_diag_t *d) { return d->retrying; }

/* Odbiornik zdarzeń; w wersji lite nic nie robi (to samo API). */
static inline void can_diag_set_sink(can_diag_t *d, can_diag_sink_fn fn, void *user)
{
#ifdef CAN_DIAG_FULL
    d->sink = fn;
    d->sink_user = user;
#else
    (void)d; (void)fn; (void)user;
#endif
}

/* Wywoływane przez can-lib.h. */
static inline void can_diag_emit(can_diag_t *d, uint8_t code, uint8_t source,
                                 uint8_t target, uint8_t type, uint8_t status)
{
    uint16_t sbit = (uint16_t)(1u << (source & 0xFu));
    uint16_t tbit = (uint16_t)(1u << (target & 0xFu));

    switch (code) {
    case CAN_DIAG_MODULE_UP:
        d->alive |= sbit;
        break;
    case CAN_DIAG_MODULE_LOST:
    case CAN_DIAG_ADDR_CONFLICT:
    case CAN_DIAG_TYPE_CONFLICT:
        d->alive &= (uint16_t)~sbit;
        d->retrying &= (uint16_t)~sbit;
        break;
    case CAN_DIAG_RETRY:
        d->retrying |= tbit;
        break;
    case CAN_DIAG_ACK:
        d->retrying &= (uint16_t)~sbit;
        break;
    default:
        break;
    }

#ifdef CAN_DIAG_FULL
    if (d->sink) {
        can_diag_event_t ev;
        ev.code = code;
        ev.source = source;
        ev.target = target;
        ev.type = type;
        ev.status = status;
        d->sink(&ev, d->sink_user);
    }
#else
    (void)type; (void)status;
#endif
}

#endif /* CAN_DIAG_H */
