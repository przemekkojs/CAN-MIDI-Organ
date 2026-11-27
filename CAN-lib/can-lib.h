/*
 * can-lib.h - protokół CAN projektu CAN MIDI Board (README, rozdz. 4-6)
 *
 * Czysty C (C99, kompatybilny z C++), header-only, bez zależności od Arduino.
 * Bez malloc, bez printf/Serial/SPI/millis(): wysłanie ramki, odczyt czasu,
 * odbiór komunikatów i zdarzeń oraz diagnostyka są przekazywane wskaźnikami
 * na funkcje.
 *
 * Ta sama biblioteka obsługuje mastera (adres 0x0) i moduły (0x1-0xE).
 *
 * Wybór diagnostyki - podmiana #include PRZED can-lib.h:
 *     #include "can-diag-lite.h"    // domyślnie, dwie maski
 *     #include "can-diag-debug.h"   // pełne zdarzenia
 *
 * Użycie (szkic):
 *     static can_t can;
 *     can_hooks_t h = { send_fn, now_fn, on_message_fn, on_event_fn, 0 };
 *     can_init(&can, moduleId, CAN_MODULE_REGISTERS, deviceCount, &h);
 *     // w loop():  można podawać odebrane ramki ...
 *     can_on_frame(&can, &frame);
 *     can_tick(&can, millis());
 *     // ... a zdarzenia wysyłać:
 *     can_send_state(&can, CAN_ADDR_MASTER, deviceId, 1);
 *
 * Czas: wszystkie liczniki są 16-bitowe (modulo 65536 ms), więc timeouty
 * muszą być krótsze niż ok. 65 s. Aplikacja musi wywoływać can_tick() częściej
 * niż co ok. 5 ms (ważne dla okna ACK 15 ms).
 */
#ifndef CAN_LIB_H
#define CAN_LIB_H

#ifndef CAN_DIAG_H
#include "can-diag-lite.h"
#endif

#include <stdint.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* Konfiguracja czasu kompilacji (można nadpisać przed #include)       */
/* ------------------------------------------------------------------ */

/* Liczba ramek czekających na ACK (master może ustawić więcej) */
#ifndef CAN_TX_PENDING
#define CAN_TX_PENDING 8
#endif
/* Okno oczekiwania na ACK [ms] (README: 10-20 ms) */
#ifndef CAN_ACK_TIMEOUT_MS
#define CAN_ACK_TIMEOUT_MS 15
#endif
/* Liczba ponowień po pierwszym wysłaniu (README: 3-5) */
#ifndef CAN_MAX_RETRIES
#define CAN_MAX_RETRIES 4
#endif
#ifndef CAN_HEARTBEAT_PERIOD_MS
#define CAN_HEARTBEAT_PERIOD_MS 1000
#endif
/* Brak aktywności modułu dłużej niż to = utrata (3 kolejne HEARTBEAT + margines) */
#ifndef CAN_PEER_TIMEOUT_MS
#define CAN_PEER_TIMEOUT_MS 3500
#endif
/* Brak aktywności mastera dłużej niż to = master niedostępny */
#ifndef CAN_MASTER_TIMEOUT_MS
#define CAN_MASTER_TIMEOUT_MS 4000
#endif
#ifndef CAN_MASTER_READY_PERIOD_MS
#define CAN_MASTER_READY_PERIOD_MS 1000
#endif
#ifndef CAN_SLAVE_READY_PERIOD_MS
#define CAN_SLAVE_READY_PERIOD_MS 3000
#endif
/* Czas oczekiwania mastera na moduły przed SYSTEM_READY */
#ifndef CAN_INIT_WAIT_MS
#define CAN_INIT_WAIT_MS 3000
#endif
/* Jak długo pamiętany jest numer SEQUENCE do wykrywania duplikatów */
#ifndef CAN_DUP_WINDOW_MS
#define CAN_DUP_WINDOW_MS 500
#endif

#define CAN_PROTOCOL_VERSION 1

/* ------------------------------------------------------------------ */
/* Stałe protokołu                                                     */
/* ------------------------------------------------------------------ */

#define CAN_ADDR_MASTER     0x0
#define CAN_ADDR_BROADCAST  0xF
#define CAN_ADDR_MAX        0xE
#define CAN_PEER_COUNT      16

/* MESSAGE_TYPE (bity 6-0); bit 7 = ACK_REQUEST */
#define CAN_ACK_REQUEST     0x80
#define CAN_MSG_PULSE          0x01
#define CAN_MSG_STATE          0x02
#define CAN_MSG_ABSOLUTE       0x03
#define CAN_MSG_RELATIVE       0x04
#define CAN_MSG_MIDI           0x05
#define CAN_MSG_STATE_SET      0x10
#define CAN_MSG_VALUE_SET      0x11
#define CAN_MSG_PULSE_COMMAND  0x12
#define CAN_MSG_ACK            0x20
#define CAN_MSG_NACK           0x21
#define CAN_MSG_MODULE_STATUS  0x30
#define CAN_MSG_HEARTBEAT      0x31
#define CAN_MSG_MASTER_READY   0x32
#define CAN_MSG_SLAVE_READY    0x33
#define CAN_MSG_SYSTEM_READY   0x34

/* STATUS w ACK / NACK */
#define CAN_ST_OK               0x00
#define CAN_ST_DUPLICATE        0x01
#define CAN_ST_UNKNOWN_TYPE     0x10
#define CAN_ST_UNKNOWN_DEVICE   0x11
#define CAN_ST_INVALID_PAYLOAD  0x12
#define CAN_ST_BUSY             0x13
#define CAN_ST_NOT_READY        0x14
#define CAN_ST_UNSPECIFIED      0xFF

/* MODULE_TYPE */
#define CAN_MODULE_REGISTERS  0x01
#define CAN_MODULE_KEYBOARD   0x02
#define CAN_MODULE_PISTONS    0x03
#define CAN_MODULE_AIDS       0x04
#define CAN_MODULE_SWELL      0x05
#define CAN_MODULE_PRESENTER  0x06
#define CAN_MODULE_EXTRA      0x0F

/* MODULE_STATE (HEARTBEAT) */
#define CAN_STATE_INIT     0   /* inicjalizacja (master przed SYSTEM_READY) */
#define CAN_STATE_WAITING  1   /* oczekiwanie na mastera                    */
#define CAN_STATE_RUNNING  2   /* praca                                     */
#define CAN_STATE_ERROR    3   /* błąd (np. zły adres)                      */

/* Kody zwrotne funkcji bibliotecznych */
#define CAN_OK               0
#define CAN_ERR_ARG         (-1)  /* zły argument                           */
#define CAN_ERR_ADDR        (-2)  /* niedozwolony adres                     */
#define CAN_ERR_NOT_READY   (-3)  /* przed SYSTEM_READY / brak mastera      */
#define CAN_ERR_UNAVAILABLE (-4)  /* adresat niedostępny                    */
#define CAN_ERR_OVERFLOW    (-5)  /* bufor ramek oczekujących pełny         */
#define CAN_ERR_TX          (-6)  /* sterownik CAN odrzucił ramkę           */

/* Tryb potwierdzania w can_send() */
#define CAN_ACK_AUTO 0   /* wg polityki z README 5.1 */
#define CAN_ACK_YES  1
#define CAN_ACK_NO   2

/* ------------------------------------------------------------------ */
/* Typy                                                                */
/* ------------------------------------------------------------------ */

/* Ramka CAN 2.0A: 11-bitowy identyfikator, do 8 B danych */
typedef struct {
    uint16_t id;
    uint8_t  len;
    uint8_t  data[8];
} can_frame_t;

/* Odebrany komunikat aplikacyjny */
typedef struct {
    uint8_t source;
    uint8_t target;
    uint8_t priority;
    uint8_t type;           /* CAN_MSG_* bez bitu ACK_REQUEST */
    uint8_t device_id;
    uint8_t sequence;
    uint8_t ack_requested;
    uint8_t payload[5];
} can_msg_t;

/* Zdarzenia cyklu życia */
enum {
    CAN_EVT_SYSTEM_READY = 1, /* master: wysłano SYSTEM_READY; moduł: start pracy      */
    CAN_EVT_NEED_FULL_STATE,  /* master: wyślij modułowi 'addr' cały stan;
                                 moduł: wyślij aktualny stan wszystkich wejść          */
    CAN_EVT_MODULE_ONLINE,    /* master: moduł 'addr' zarejestrowany (module_type,
                                 device_count) - zapisz w pamięci nieulotnej           */
    CAN_EVT_MODULE_OFFLINE,   /* master: moduł 'addr' niedostępny (np. Note Off)       */
    CAN_EVT_MODULE_MISSING,   /* master: moduł z listy nie zgłosił się przed SYSTEM_READY */
    CAN_EVT_ADDR_CONFLICT,    /* master: dwa moduły z adresem 'addr' - wyłączony       */
    CAN_EVT_TYPE_CONFLICT,    /* master: typ modułu 'addr' różni się od zapisanego     */
    CAN_EVT_VERSION_MISMATCH, /* master: moduł 'addr' ma inną wersję protokołu         */
    CAN_EVT_MASTER_FOUND,     /* moduł: master potwierdził SLAVE_READY                 */
    CAN_EVT_MASTER_LOST,      /* moduł: master niedostępny, oczekiwanie                */
    CAN_EVT_SEND_FAILED,      /* trwały NACK (status) na ramkę msg_type/device_id      */
    CAN_EVT_FATAL             /* moduł: trwały błąd, moduł wstrzymany (status)         */
};

typedef struct {
    uint8_t type;           /* CAN_EVT_*                          */
    uint8_t addr;           /* adres modułu, którego dotyczy      */
    uint8_t module_type;    /* CAN_MODULE_*  (MODULE_ONLINE)      */
    uint8_t device_count;   /* MODULE_ONLINE                      */
    uint8_t status;         /* CAN_ST_* (SEND_FAILED, FATAL)      */
    uint8_t msg_type;       /* SEND_FAILED                        */
    uint8_t device_id;      /* SEND_FAILED                        */
} can_event_t;

/* Wskaźniki na funkcje dostarczane przez aplikację */
/* Wysyła ramkę do sterownika CAN. Zwraca 0 gdy przyjęta, !=0 gdy sterownik zajęty. */
typedef int      (*can_send_fn)(const can_frame_t *f, void *user);
/* Czas w ms */
typedef uint32_t (*can_now_fn)(void *user);
/* Komunikat aplikacyjny (STATE, PULSE, ABSOLUTE, RELATIVE, MIDI, *_SET,
 * *_COMMAND, MODULE_STATUS). Zwraca CAN_ST_OK albo kod NACK (np.
 * CAN_ST_UNKNOWN_DEVICE, CAN_ST_BUSY). Może być NULL. */
typedef uint8_t  (*can_message_fn)(const can_msg_t *m, void *user);
/* Zdarzenia cyklu życia. Może być NULL. */
typedef void     (*can_event_fn)(const can_event_t *e, void *user);

typedef struct {
    can_send_fn    send;
    can_now_fn     now;
    can_message_fn on_message;
    can_event_fn   on_event;
    void          *user;
} can_hooks_t;

/* Ramka oczekująca na ACK (14 B) */
typedef struct {
    uint16_t id;
    uint16_t sent_at;
    uint8_t  state;         /* 0 wolna, 1 w kolejce, 2 czeka na ACK */
    uint8_t  tries;
    uint8_t  data[8];
} can_pending_t;

/* Stan jednego adresu (ok. 11 B). Pola aux* są współdzielone: dla modułu
 * ONLINE trzymają okno duplikatów, dla modułu LOST - harmonogram sond. */
typedef struct {
    uint8_t  flags;         /* bity 0-1 stan, bit 2 znany, bit 3 HB widziany */
    uint8_t  type;          /* MODULE_TYPE, 0 = nieznany                      */
    uint8_t  mstate;        /* ostatni MODULE_STATE z HEARTBEAT               */
    uint8_t  hb16;          /* czas ostatniego HEARTBEAT w jednostkach 16 ms  */
    uint8_t  dup_seq[3];
    uint8_t  aux8;          /* dup: maska ważności (bity 0-2) + slot (3-4)    */
                            /* lost: liczba wysłanych sond                    */
    uint16_t last_seen;     /* czas ostatniej ramki od tego adresu            */
    uint16_t aux16;         /* dup: czas ostatniego zapisu; lost: termin sondy */
} can_peer_t;

typedef struct {
    can_hooks_t   hooks;
    can_diag_t    diag;
    can_pending_t tx[CAN_TX_PENDING];
    can_peer_t    peers[CAN_PEER_COUNT];
    uint16_t      t_hb;     /* ostatni HEARTBEAT                */
    uint16_t      t_ready;  /* ostatni MASTER_READY / SLAVE_READY */
    uint16_t      t_start;  /* start inicjalizacji mastera       */
    uint8_t       addr;
    uint8_t       module_type;
    uint8_t       device_count;
    uint8_t       state;    /* CAN_STATE_* */
    uint8_t       flags;    /* bit 0 zarejestrowany (moduł), bit 1 SLAVE_READY do wysłania */
    uint8_t       seq;
    uint8_t       err_flags;
} can_t;

/* Filtry sprzętowe MCP2515: maska 0x00F porównuje tylko pole TARGET. */
typedef struct {
    uint16_t mask;
    uint16_t id[2];         /* własny adres i broadcast */
} can_hw_filter_t;

/* ------------------------------------------------------------------ */
/* Identyfikator                                                       */
/* ------------------------------------------------------------------ */

#define CAN_ID(prio, src, tgt) \
    ((uint16_t)((((uint16_t)(prio) & 0x7u) << 8) | (((uint16_t)(src) & 0xFu) << 4) | ((uint16_t)(tgt) & 0xFu)))

static inline uint8_t can_id_priority(uint16_t id) { return (uint8_t)((id >> 8) & 0x7u); }
static inline uint8_t can_id_source(uint16_t id)   { return (uint8_t)((id >> 4) & 0xFu); }
static inline uint8_t can_id_target(uint16_t id)   { return (uint8_t)(id & 0xFu); }

static inline void can_hw_filter(uint8_t addr, can_hw_filter_t *f)
{
    f->mask = 0x00F;
    f->id[0] = (uint16_t)(addr & 0xFu);
    f->id[1] = CAN_ADDR_BROADCAST;
}

/* Priorytet przypisany do typu komunikatu (README 4.3) */
static inline uint8_t can_priority_for(uint8_t type, uint8_t module_type)
{
    switch (type) {
    case CAN_MSG_MASTER_READY:
    case CAN_MSG_SYSTEM_READY:
    case CAN_MSG_NACK:          return 0;
    case CAN_MSG_ACK:           return 1;
    case CAN_MSG_STATE:
    case CAN_MSG_PULSE:         return (module_type == CAN_MODULE_KEYBOARD) ? 2 : 3;
    case CAN_MSG_STATE_SET:
    case CAN_MSG_VALUE_SET:
    case CAN_MSG_PULSE_COMMAND:
    case CAN_MSG_MIDI:          return 3;
    case CAN_MSG_ABSOLUTE:      return 4;
    case CAN_MSG_RELATIVE:
    case CAN_MSG_MODULE_STATUS: return 5;
    case CAN_MSG_SLAVE_READY:   return 6;
    case CAN_MSG_HEARTBEAT:     return 7;
    default:                    return 5;
    }
}

/* Dekodery PAYLOAD (little-endian) */
static inline uint16_t can_msg_u16(const can_msg_t *m)
{
    return (uint16_t)((uint16_t)m->payload[0] | ((uint16_t)m->payload[1] << 8));
}
static inline int16_t can_msg_i16(const can_msg_t *m) { return (int16_t)can_msg_u16(m); }

/* ------------------------------------------------------------------ */
/* Wnętrze (prefiks can_i_)                                            */
/* ------------------------------------------------------------------ */

#define CAN_PEND_FREE   0
#define CAN_PEND_QUEUED 1
#define CAN_PEND_WAIT   2

#define CAN_PEER_ABSENT   0
#define CAN_PEER_ONLINE   1
#define CAN_PEER_LOST     2
#define CAN_PEER_DISABLED 3

#define CAN_PF_STATE 0x03
#define CAN_PF_KNOWN 0x04
#define CAN_PF_HB    0x08

#define CAN_F_REGISTERED 0x01
#define CAN_F_READY_DUE  0x02

static inline uint16_t can_i_since(uint16_t now16, uint16_t ts) { return (uint16_t)(now16 - ts); }
static inline uint8_t  can_i_pstate(const can_peer_t *p) { return (uint8_t)(p->flags & CAN_PF_STATE); }
static inline void     can_i_set_pstate(can_peer_t *p, uint8_t s)
{
    p->flags = (uint8_t)((p->flags & ~CAN_PF_STATE) | s);
}

static inline uint8_t can_i_is_app_type(uint8_t t)
{
    return (uint8_t)((t >= CAN_MSG_PULSE && t <= CAN_MSG_MIDI) ||
                     (t >= CAN_MSG_STATE_SET && t <= CAN_MSG_PULSE_COMMAND) ||
                     t == CAN_MSG_MODULE_STATUS);
}

/* Polityka potwierdzeń z README 5.1 */
static inline uint8_t can_i_default_ack(uint8_t t)
{
    switch (t) {
    case CAN_MSG_PULSE:
    case CAN_MSG_STATE:
    case CAN_MSG_STATE_SET:
    case CAN_MSG_VALUE_SET:
    case CAN_MSG_PULSE_COMMAND:
    case CAN_MSG_SLAVE_READY:
    case CAN_MSG_MODULE_STATUS:
        return 1;
    default:
        return 0;
    }
}

static inline void can_i_event(can_t *c, uint8_t type, uint8_t addr, uint8_t status,
                               uint8_t msg_type, uint8_t dev, uint8_t module_type,
                               uint8_t device_count)
{
    can_event_t e;
    if (!c->hooks.on_event) return;
    e.type = type;
    e.addr = addr;
    e.module_type = module_type;
    e.device_count = device_count;
    e.status = status;
    e.msg_type = msg_type;
    e.device_id = dev;
    c->hooks.on_event(&e, c->hooks.user);
}

static inline void can_i_simple_event(can_t *c, uint8_t type, uint8_t addr)
{
    can_i_event(c, type, addr, 0, 0, 0, c->peers[addr & 0xFu].type, 0);
}

static inline void can_i_build(can_frame_t *f, uint8_t prio, uint8_t src, uint8_t tgt,
                               uint8_t mt, uint8_t dev, uint8_t seq, const uint8_t *pl)
{
    uint8_t i;
    f->id = CAN_ID(prio, src, tgt);
    f->len = 8;
    f->data[0] = mt;
    f->data[1] = dev;
    f->data[2] = seq;
    for (i = 0; i < 5; i++) f->data[3 + i] = pl ? pl[i] : 0;
}

/* Wysyłka surowej ramki + zdarzenie diagnostyczne. 0 = przyjęta. */
static inline int can_i_raw(can_t *c, const can_frame_t *f, uint8_t status)
{
    int r = c->hooks.send(f, c->hooks.user);
    if (!r) {
        can_diag_emit(&c->diag, CAN_DIAG_TX, can_id_source(f->id), can_id_target(f->id),
                      (uint8_t)(f->data[0] & 0x7Fu), status);
    }
    return r;
}

/* ACK / NACK do nadawcy: SOURCE i TARGET zamienione, DEVICE_ID i SEQUENCE skopiowane */
static inline void can_i_reply(can_t *c, uint8_t to, uint8_t acked_type, uint8_t dev,
                               uint8_t seq, uint8_t status)
{
    can_frame_t f;
    uint8_t pl[5];
    uint8_t nack = (uint8_t)(status >= 0x10);
    pl[0] = acked_type;
    pl[1] = status;
    pl[2] = pl[3] = pl[4] = 0;
    can_i_build(&f, nack ? 0 : 1, c->addr, to, nack ? CAN_MSG_NACK : CAN_MSG_ACK, dev, seq, pl);
    /* Zgubiony ACK nie jest problemem: nadawca ponowi, a my odpowiemy DUPLICATE. */
    (void)can_i_raw(c, &f, status);
}

/* --- okno duplikatów ------------------------------------------------ */

static inline void can_i_dup_clear(can_peer_t *p, uint16_t now16)
{
    p->aux8 = 0;
    p->aux16 = now16;
}

static inline uint8_t can_i_dup_check(can_peer_t *p, uint8_t seq, uint16_t now16)
{
    uint8_t i;
    if ((p->aux8 & 7u) && can_i_since(now16, p->aux16) > CAN_DUP_WINDOW_MS) p->aux8 = 0;
    for (i = 0; i < 3; i++) {
        if ((p->aux8 & (1u << i)) && p->dup_seq[i] == seq) return 1;
    }
    return 0;
}

static inline void can_i_dup_record(can_peer_t *p, uint8_t seq, uint16_t now16)
{
    uint8_t slot = (uint8_t)((p->aux8 >> 3) & 3u);
    uint8_t next;
    if (slot >= 3) slot = 0;
    p->dup_seq[slot] = seq;
    next = (uint8_t)((slot + 1u) % 3u);
    p->aux8 = (uint8_t)((p->aux8 & 7u) | (1u << slot));
    p->aux8 = (uint8_t)((p->aux8 & 7u) | (next << 3));
    p->aux16 = now16;
}

/* --- kolejka ramek oczekujących na ACK ------------------------------ */

static inline void can_i_drop_target(can_t *c, uint8_t addr)
{
    uint8_t i;
    for (i = 0; i < CAN_TX_PENDING; i++) {
        if (c->tx[i].state != CAN_PEND_FREE && can_id_target(c->tx[i].id) == addr)
            c->tx[i].state = CAN_PEND_FREE;
    }
}

static inline uint8_t can_i_has_pending(const can_t *c, uint8_t addr, uint8_t type)
{
    uint8_t i;
    for (i = 0; i < CAN_TX_PENDING; i++) {
        if (c->tx[i].state != CAN_PEND_FREE && can_id_target(c->tx[i].id) == addr &&
            (c->tx[i].data[0] & 0x7Fu) == type)
            return 1;
    }
    return 0;
}

/* Ramka czeka, jeśli to samo urządzenie (adresat + DEVICE_ID) ma wcześniejszą,
 * niepotwierdzoną ramkę - zdarzenia z jednego urządzenia nie mogą się wyprzedzać. */
static inline uint8_t can_i_blocked(const can_t *c, uint8_t idx)
{
    const can_pending_t *e = &c->tx[idx];
    uint8_t j;
    for (j = 0; j < CAN_TX_PENDING; j++) {
        const can_pending_t *o = &c->tx[j];
        if (j == idx || o->state == CAN_PEND_FREE) continue;
        if (can_id_target(o->id) != can_id_target(e->id) || o->data[1] != e->data[1]) continue;
        if (o->state == CAN_PEND_WAIT) return 1;
        if ((uint8_t)(e->data[2] - o->data[2]) < 128u) return 1; /* o jest starsza */
    }
    return 0;
}

static inline void can_i_pump(can_t *c, uint8_t idx, uint32_t now)
{
    can_pending_t *e = &c->tx[idx];
    can_frame_t f;
    if (e->state != CAN_PEND_QUEUED || can_i_blocked(c, idx)) return;
    f.id = e->id;
    f.len = 8;
    memcpy(f.data, e->data, 8);
    if (can_i_raw(c, &f, 0) == 0) {
        e->state = CAN_PEND_WAIT;
        e->tries = 0;
        e->sent_at = (uint16_t)now;
    }
}

/* Nowa ramka: bez ACK idzie od razu, z ACK trafia do bufora (README 5.2). */
static inline int can_i_submit(can_t *c, uint8_t target, uint8_t mtype, uint8_t dev,
                               const uint8_t *payload, uint8_t want_ack, uint32_t now)
{
    can_frame_t f;
    uint8_t i;
    uint8_t mt = (uint8_t)(mtype | (want_ack ? CAN_ACK_REQUEST : 0));

    can_i_build(&f, can_priority_for(mtype, c->module_type), c->addr, target, mt, dev, c->seq, payload);

    if (!want_ack) {
        if (can_i_raw(c, &f, 0) != 0) return CAN_ERR_TX;
        c->seq++;
        return CAN_OK;
    }
    for (i = 0; i < CAN_TX_PENDING; i++) {
        if (c->tx[i].state == CAN_PEND_FREE) break;
    }
    if (i == CAN_TX_PENDING) {
        can_diag_emit(&c->diag, CAN_DIAG_OVERFLOW, c->addr, target, mtype, 0);
        return CAN_ERR_OVERFLOW;
    }
    c->tx[i].id = f.id;
    memcpy(c->tx[i].data, f.data, 8);
    c->tx[i].state = CAN_PEND_QUEUED;
    c->tx[i].tries = 0;
    c->tx[i].sent_at = (uint16_t)now;
    c->seq++;
    can_i_pump(c, i, now);
    return CAN_OK;
}

/* --- utrata modułu / mastera ---------------------------------------- */

static inline void can_i_sched_probe(can_peer_t *p, uint16_t now16)
{
    static const uint16_t delay_ms[3] = { 1000, 2000, 5000 }; /* 1 s, 2 s, 5 s, dalej co 5 s */
    uint8_t n = p->aux8;
    p->aux16 = (uint16_t)(now16 + delay_ms[n < 2 ? n : 2]);
    if (n < 255) p->aux8 = (uint8_t)(n + 1);
}

static inline void can_i_peer_lost(can_t *c, uint8_t addr, uint32_t now)
{
    can_peer_t *p = &c->peers[addr & 0xFu];
    uint8_t was;

    can_i_drop_target(c, addr); /* ramki czekające na niedostępny moduł są porzucane */
    can_diag_emit(&c->diag, CAN_DIAG_MODULE_LOST, addr, c->addr, 0, 0);

    if (c->addr == CAN_ADDR_MASTER) {
        if (can_i_pstate(p) != CAN_PEER_ONLINE) return;
        can_i_set_pstate(p, CAN_PEER_LOST);
        p->aux8 = 0;
        can_i_sched_probe(p, (uint16_t)now);
        can_i_simple_event(c, CAN_EVT_MODULE_OFFLINE, addr);
    } else if (addr == CAN_ADDR_MASTER) {
        was = (uint8_t)(c->flags & CAN_F_REGISTERED);
        c->flags &= (uint8_t)~CAN_F_REGISTERED;
        if (was) c->flags |= CAN_F_READY_DUE;     /* niezarejestrowany: obowiązuje okres 3 s */
        if (c->state == CAN_STATE_RUNNING) c->state = CAN_STATE_WAITING;
        c->t_ready = (uint16_t)now;
        if (was) can_i_simple_event(c, CAN_EVT_MASTER_LOST, CAN_ADDR_MASTER);
    }
}

/* --- odbiór ACK / NACK ---------------------------------------------- */

static inline void can_i_slave_registered(can_t *c, uint32_t now)
{
    c->flags |= CAN_F_REGISTERED;
    c->flags &= (uint8_t)~CAN_F_READY_DUE;
    c->peers[CAN_ADDR_MASTER].last_seen = (uint16_t)now;
    can_i_dup_clear(&c->peers[CAN_ADDR_MASTER], (uint16_t)now);
    can_diag_emit(&c->diag, CAN_DIAG_MODULE_UP, CAN_ADDR_MASTER, c->addr, CAN_MSG_SLAVE_READY, 0);
    can_i_simple_event(c, CAN_EVT_MASTER_FOUND, CAN_ADDR_MASTER);
}

static inline void can_i_on_ack(can_t *c, uint8_t src, uint8_t is_nack,
                                const can_frame_t *f, uint32_t now)
{
    uint8_t dev = f->data[1];
    uint8_t seq = f->data[2];
    uint8_t acked = (uint8_t)(f->data[3] & 0x7Fu);
    uint8_t status = f->data[4];
    uint8_t i;

    can_diag_emit(&c->diag, is_nack ? CAN_DIAG_NACK : CAN_DIAG_ACK, src, c->addr, acked, status);

    for (i = 0; i < CAN_TX_PENDING; i++) {
        can_pending_t *e = &c->tx[i];
        uint8_t mtype;
        if (e->state != CAN_PEND_WAIT || can_id_target(e->id) != src ||
            e->data[2] != seq || e->data[1] != dev)
            continue;
        mtype = (uint8_t)(e->data[0] & 0x7Fu);

        if (!is_nack || status < 0x10) {            /* ACK (OK / DUPLICATE) */
            e->state = CAN_PEND_FREE;
            if (mtype == CAN_MSG_SLAVE_READY && c->addr != CAN_ADDR_MASTER) {
                if (!(c->flags & CAN_F_REGISTERED)) can_i_slave_registered(c, now);
            }
        } else if (status == CAN_ST_BUSY || status == CAN_ST_NOT_READY) {
            e->sent_at = (uint16_t)now;             /* błąd przejściowy: ponów po oknie ACK */
        } else {                                     /* błąd trwały: porzuć i zgłoś */
            e->state = CAN_PEND_FREE;
            can_i_event(c, CAN_EVT_SEND_FAILED, src, status, mtype, dev, 0, 0);
            if (mtype == CAN_MSG_SLAVE_READY && c->addr != CAN_ADDR_MASTER) {
                c->state = CAN_STATE_ERROR;
                can_i_event(c, CAN_EVT_FATAL, src, status, mtype, dev, 0, 0);
            }
        }
        return;
    }
}

/* --- dostarczenie komunikatu aplikacji ------------------------------ */

static inline void can_i_deliver(can_t *c, const can_msg_t *m, uint32_t now)
{
    can_peer_t *p = &c->peers[m->source & 0xFu];
    uint8_t acked = (uint8_t)(m->ack_requested && m->target == c->addr); /* broadcast bez ACK */
    uint8_t status;

    if (!can_i_is_app_type(m->type)) {
        if (acked) can_i_reply(c, m->source, m->type, m->device_id, m->sequence, CAN_ST_UNKNOWN_TYPE);
        return;
    }
    if (acked && can_i_dup_check(p, m->sequence, (uint16_t)now)) {
        can_i_reply(c, m->source, m->type, m->device_id, m->sequence, CAN_ST_DUPLICATE);
        return;
    }
    status = c->hooks.on_message ? c->hooks.on_message(m, c->hooks.user) : CAN_ST_UNKNOWN_TYPE;
    if (acked) {
        if (status == CAN_ST_OK) can_i_dup_record(p, m->sequence, (uint16_t)now);
        can_i_reply(c, m->source, m->type, m->device_id, m->sequence, status);
    }
}

/* --- master: odbiór -------------------------------------------------- */

static inline void can_i_master_slave_ready(can_t *c, const can_msg_t *m, uint32_t now)
{
    uint8_t addr = m->source;
    can_peer_t *p = &c->peers[addr];
    uint8_t mtype = m->payload[0];
    uint16_t n16 = (uint16_t)now;

    if (addr < 1 || addr > CAN_ADDR_MAX) return;

    if (m->payload[1] != CAN_PROTOCOL_VERSION) {
        if (m->ack_requested) can_i_reply(c, addr, m->type, m->device_id, m->sequence, CAN_ST_UNSPECIFIED);
        can_i_event(c, CAN_EVT_VERSION_MISMATCH, addr, 0, 0, 0, mtype, m->payload[2]);
        return;
    }
    if ((p->flags & CAN_PF_KNOWN) && p->type != mtype) {
        can_i_drop_target(c, addr);
        can_i_set_pstate(p, CAN_PEER_DISABLED);
        can_diag_emit(&c->diag, CAN_DIAG_TYPE_CONFLICT, addr, c->addr, m->type, mtype);
        if (m->ack_requested) can_i_reply(c, addr, m->type, m->device_id, m->sequence, CAN_ST_UNSPECIFIED);
        can_i_event(c, CAN_EVT_TYPE_CONFLICT, addr, 0, 0, 0, mtype, m->payload[2]);
        return;
    }
    if (m->ack_requested) {
        if (can_i_pstate(p) == CAN_PEER_ONLINE && can_i_dup_check(p, m->sequence, n16)) {
            /* retransmisja już obsłużonego SLAVE_READY */
            can_i_reply(c, addr, m->type, m->device_id, m->sequence, CAN_ST_DUPLICATE);
            return;
        }
        can_i_reply(c, addr, m->type, m->device_id, m->sequence, CAN_ST_OK);
    }

    p->flags |= CAN_PF_KNOWN;
    p->type = mtype;
    p->flags &= (uint8_t)~CAN_PF_HB;
    p->mstate = CAN_STATE_WAITING;
    p->last_seen = n16;
    can_i_drop_target(c, addr);               /* stare ramki z poprzedniej sesji modułu */
    can_i_dup_clear(p, n16);
    if (m->ack_requested) can_i_dup_record(p, m->sequence, n16);
    can_i_set_pstate(p, CAN_PEER_ONLINE);

    can_diag_emit(&c->diag, CAN_DIAG_MODULE_UP, addr, c->addr, m->type, 0);
    can_i_event(c, CAN_EVT_MODULE_ONLINE, addr, 0, 0, 0, mtype, m->payload[2]);
    can_i_event(c, CAN_EVT_NEED_FULL_STATE, addr, 0, 0, 0, mtype, 0);

    if (c->state == CAN_STATE_RUNNING) {      /* stan i SYSTEM_READY jednym ciągiem */
        uint8_t pl[5];
        pl[0] = CAN_PROTOCOL_VERSION; pl[1] = pl[2] = pl[3] = pl[4] = 0;
        (void)can_i_submit(c, addr, CAN_MSG_SYSTEM_READY, 0, pl, 1, now);
    }
}

static inline void can_i_master_rx(can_t *c, const can_msg_t *m, uint32_t now)
{
    can_peer_t *p = &c->peers[m->source & 0xFu];
    uint8_t st = can_i_pstate(p);

    if (m->source < 1 || m->source > CAN_ADDR_MAX) return;
    if (st == CAN_PEER_DISABLED) return;      /* konflikt: moduł pozostaje wyłączony */

    switch (m->type) {
    case CAN_MSG_SLAVE_READY:
        can_i_master_slave_ready(c, m, now);
        return;
    case CAN_MSG_HEARTBEAT: {
        uint8_t h = (uint8_t)((uint16_t)now >> 4);
        if (st != CAN_PEER_ONLINE) return;    /* moduł sam się zarejestruje */
        /* Dwa moduły o tym samym adresie dają HEARTBEAT-y gęściej niż co okres. */
        if ((p->flags & CAN_PF_HB) && (uint8_t)(h - p->hb16) < (CAN_HEARTBEAT_PERIOD_MS / 4 / 16)) {
            can_i_drop_target(c, m->source);
            can_i_set_pstate(p, CAN_PEER_DISABLED);
            can_diag_emit(&c->diag, CAN_DIAG_ADDR_CONFLICT, m->source, c->addr, m->type, 0);
            can_i_simple_event(c, CAN_EVT_ADDR_CONFLICT, m->source);
            return;
        }
        p->flags |= CAN_PF_HB;
        p->hb16 = h;
        p->mstate = m->payload[0];
        if (p->mstate == CAN_STATE_WAITING && c->state == CAN_STATE_RUNNING &&
            !can_i_has_pending(c, m->source, CAN_MSG_SYSTEM_READY)) {
            uint8_t pl[5];                    /* moduł zgubił SYSTEM_READY */
            pl[0] = CAN_PROTOCOL_VERSION; pl[1] = pl[2] = pl[3] = pl[4] = 0;
            (void)can_i_submit(c, m->source, CAN_MSG_SYSTEM_READY, 0, pl, 1, now);
        }
        return;
    }
    case CAN_MSG_MASTER_READY:
    case CAN_MSG_SYSTEM_READY:
        return;
    default:
        break;
    }
    if (st != CAN_PEER_ONLINE || c->state != CAN_STATE_RUNNING) {
        if (m->ack_requested && m->target == c->addr)
            can_i_reply(c, m->source, m->type, m->device_id, m->sequence, CAN_ST_NOT_READY);
        return;
    }
    can_i_deliver(c, m, now);
}

/* --- moduł: odbiór --------------------------------------------------- */

static inline void can_i_slave_rx(can_t *c, const can_msg_t *m, uint32_t now)
{
    switch (m->type) {
    case CAN_MSG_MASTER_READY:
        if (m->source != CAN_ADDR_MASTER) return;
        if (c->state == CAN_STATE_RUNNING) {  /* master wystartował od nowa: zarejestruj się ponownie */
            c->state = CAN_STATE_WAITING;
            c->flags &= (uint8_t)~CAN_F_REGISTERED;
            can_i_drop_target(c, CAN_ADDR_MASTER);
        }
        if (!(c->flags & CAN_F_REGISTERED)) c->flags |= CAN_F_READY_DUE;
        return;
    case CAN_MSG_SYSTEM_READY:
        if (m->source != CAN_ADDR_MASTER) return;
        if (!(c->flags & CAN_F_REGISTERED)) {
            if (m->ack_requested && m->target == c->addr)
                can_i_reply(c, m->source, m->type, m->device_id, m->sequence, CAN_ST_NOT_READY);
            return;
        }
        if (m->ack_requested && m->target == c->addr)
            can_i_reply(c, m->source, m->type, m->device_id, m->sequence, CAN_ST_OK);
        if (c->state == CAN_STATE_WAITING) {
            c->state = CAN_STATE_RUNNING;
            c->t_hb = (uint16_t)(now - CAN_HEARTBEAT_PERIOD_MS); /* HEARTBEAT od razu */
            can_i_simple_event(c, CAN_EVT_SYSTEM_READY, c->addr);
            can_i_simple_event(c, CAN_EVT_NEED_FULL_STATE, c->addr);
        }
        return;
    case CAN_MSG_HEARTBEAT:
    case CAN_MSG_SLAVE_READY:
        return;
    default:
        break;
    }
    if (!(c->flags & CAN_F_REGISTERED)) {
        if (m->ack_requested && m->target == c->addr)
            can_i_reply(c, m->source, m->type, m->device_id, m->sequence, CAN_ST_NOT_READY);
        return;
    }
    can_i_deliver(c, m, now);
}

/* ------------------------------------------------------------------ */
/* API publiczne                                                       */
/* ------------------------------------------------------------------ */

/*
 * Inicjalizacja. addr: 0x0 = master, 0x1-0xE = moduł. Adresy 0xF (broadcast)
 * i >0xF są niedozwolone: zwracane jest CAN_ERR_ADDR, a moduł pozostaje w stanie
 * CAN_STATE_ERROR (can_tick/can_on_frame/can_send nic nie robią). Wywołaj
 * can_diag_set_sink() po can_init(). Funkcja zeruje cały can_t.
 */
static inline int can_init(can_t *c, uint8_t addr, uint8_t module_type,
                           uint8_t device_count, const can_hooks_t *hooks)
{
    uint32_t now;
    if (!c || !hooks || !hooks->send || !hooks->now) return CAN_ERR_ARG;
    memset(c, 0, sizeof(*c));
    c->hooks = *hooks;
    can_diag_init(&c->diag);
    if (addr >= CAN_ADDR_BROADCAST) {
        c->state = CAN_STATE_ERROR;
        return CAN_ERR_ADDR;
    }
    c->addr = addr;
    c->module_type = (addr == CAN_ADDR_MASTER) ? 0 : module_type;
    c->device_count = device_count;
    now = c->hooks.now(c->hooks.user);
    c->seq = (uint8_t)now;                 /* inny punkt startu po każdym resecie */
    c->t_start = (uint16_t)now;
    c->t_ready = (uint16_t)now;
    c->t_hb = (uint16_t)now;
    c->flags = CAN_F_READY_DUE;            /* pierwszy MASTER_READY / SLAVE_READY od razu */
    c->state = (addr == CAN_ADDR_MASTER) ? CAN_STATE_INIT : CAN_STATE_WAITING;
    return CAN_OK;
}

/* Master: wczytaj zapisaną listę modułów (adres -> typ) przed pierwszym can_tick(). */
static inline int can_master_set_known(can_t *c, uint8_t addr, uint8_t module_type)
{
    if (!c || c->addr != CAN_ADDR_MASTER || c->state == CAN_STATE_ERROR) return CAN_ERR_ARG;
    if (addr < 1 || addr > CAN_ADDR_MAX) return CAN_ERR_ADDR;
    c->peers[addr].flags |= CAN_PF_KNOWN;
    c->peers[addr].type = module_type;
    return CAN_OK;
}

/* Master: zdejmij blokadę konfliktu adresu/typu (po wyjaśnieniu przyczyny).
 * Przy konflikcie typu skasuj też zapisany typ, jeśli moduł został wymieniony. */
static inline int can_master_release(can_t *c, uint8_t addr, uint8_t forget_type)
{
    can_peer_t *p;
    if (!c || c->addr != CAN_ADDR_MASTER) return CAN_ERR_ARG;
    if (addr < 1 || addr > CAN_ADDR_MAX) return CAN_ERR_ADDR;
    p = &c->peers[addr];
    if (can_i_pstate(p) == CAN_PEER_DISABLED) {
        can_i_set_pstate(p, CAN_PEER_ABSENT);
        if (forget_type) { p->flags &= (uint8_t)~CAN_PF_KNOWN; p->type = 0; }
    }
    return CAN_OK;
}

/* Master: czy moduł jest zarejestrowany i odpowiada */
static inline uint8_t can_peer_online(const can_t *c, uint8_t addr)
{
    return (uint8_t)(addr < CAN_PEER_COUNT && can_i_pstate(&c->peers[addr]) == CAN_PEER_ONLINE);
}

static inline uint8_t can_state(const can_t *c) { return c->state; }
static inline uint8_t can_is_running(const can_t *c) { return (uint8_t)(c->state == CAN_STATE_RUNNING); }

/* Flagi błędów wysyłane w HEARTBEAT (ERROR_FLAGS) */
static inline void can_set_error_flags(can_t *c, uint8_t flags) { c->err_flags = flags; }

/*
 * Odbiór ramki - wywołaj dla każdej ramki z MCP2515 (po filtrach sprzętowych,
 * ale biblioteka sama też odrzuca ramki obce).
 */
static inline void can_on_frame(can_t *c, const can_frame_t *f)
{
    uint32_t now;
    can_msg_t m;
    can_peer_t *p;
    uint8_t src, tgt, i;

    if (!c || !f || c->state == CAN_STATE_ERROR || f->len < 3) return;
    src = can_id_source(f->id);
    tgt = can_id_target(f->id);
    if (src == c->addr || src == CAN_ADDR_BROADCAST) return;
    if (tgt != c->addr && tgt != CAN_ADDR_BROADCAST) return;

    now = c->hooks.now(c->hooks.user);
    can_diag_emit(&c->diag, CAN_DIAG_RX, src, tgt, (uint8_t)(f->data[0] & 0x7Fu), 0);
    p = &c->peers[src];
    p->last_seen = (uint16_t)now;

    if ((f->data[0] & 0x7Fu) == CAN_MSG_ACK || (f->data[0] & 0x7Fu) == CAN_MSG_NACK) {
        if (f->len >= 5 && tgt == c->addr)
            can_i_on_ack(c, src, (uint8_t)((f->data[0] & 0x7Fu) == CAN_MSG_NACK), f, now);
        return;
    }

    m.source = src;
    m.target = tgt;
    m.priority = can_id_priority(f->id);
    m.type = (uint8_t)(f->data[0] & 0x7Fu);
    m.ack_requested = (uint8_t)((f->data[0] & CAN_ACK_REQUEST) ? 1 : 0);
    m.device_id = f->data[1];
    m.sequence = f->data[2];
    for (i = 0; i < 5; i++) m.payload[i] = ((uint8_t)(3 + i) < f->len) ? f->data[3 + i] : 0;

    if (c->addr == CAN_ADDR_MASTER) can_i_master_rx(c, &m, now);
    else                            can_i_slave_rx(c, &m, now);
}

/* Główna pętla: wywołuj regularnie z aktualnym czasem [ms]. */
static inline void can_tick(can_t *c, uint32_t now)
{
    uint16_t n16 = (uint16_t)now;
    uint8_t i;
    uint8_t pl[5];

    if (!c || c->state == CAN_STATE_ERROR) return;

    /* Retransmisje, wyczerpanie ponowień, ramki czekające na wolne urządzenie */
    for (i = 0; i < CAN_TX_PENDING; i++) {
        can_pending_t *e = &c->tx[i];
        if (e->state == CAN_PEND_WAIT && can_i_since(n16, e->sent_at) >= CAN_ACK_TIMEOUT_MS) {
            if (e->tries >= CAN_MAX_RETRIES) {
                can_i_peer_lost(c, can_id_target(e->id), now); /* szybka ścieżka wykrywania awarii */
            } else {
                can_frame_t f;
                f.id = e->id;
                f.len = 8;
                memcpy(f.data, e->data, 8);
                if (can_i_raw(c, &f, 0) == 0) {
                    e->tries++;
                    e->sent_at = n16;
                    can_diag_emit(&c->diag, CAN_DIAG_RETRY, c->addr, can_id_target(e->id),
                                  (uint8_t)(e->data[0] & 0x7Fu), e->tries);
                }
            }
        } else if (e->state == CAN_PEND_QUEUED) {
            can_i_pump(c, i, now);
        }
    }

    pl[0] = CAN_PROTOCOL_VERSION; pl[1] = pl[2] = pl[3] = pl[4] = 0;

    if (c->addr == CAN_ADDR_MASTER) {
        if (c->state == CAN_STATE_INIT) {
            if ((c->flags & CAN_F_READY_DUE) || can_i_since(n16, c->t_ready) >= CAN_MASTER_READY_PERIOD_MS) {
                if (can_i_submit(c, CAN_ADDR_BROADCAST, CAN_MSG_MASTER_READY, 0, pl, 0, now) == CAN_OK) {
                    c->t_ready = n16;
                    c->flags &= (uint8_t)~CAN_F_READY_DUE;
                }
            }
            if (can_i_since(n16, c->t_start) >= CAN_INIT_WAIT_MS) {
                if (can_i_submit(c, CAN_ADDR_BROADCAST, CAN_MSG_SYSTEM_READY, 0, pl, 0, now) == CAN_OK) {
                    c->state = CAN_STATE_RUNNING;
                    c->t_hb = (uint16_t)(n16 - CAN_HEARTBEAT_PERIOD_MS);
                    for (i = 1; i <= CAN_ADDR_MAX; i++) {
                        can_peer_t *p = &c->peers[i];
                        if ((p->flags & CAN_PF_KNOWN) && can_i_pstate(p) == CAN_PEER_ABSENT) {
                            can_i_set_pstate(p, CAN_PEER_LOST);   /* brakujący moduł: sondy w tle */
                            p->aux8 = 0;
                            can_i_sched_probe(p, n16);
                            can_i_simple_event(c, CAN_EVT_MODULE_MISSING, i);
                        }
                    }
                    can_i_simple_event(c, CAN_EVT_SYSTEM_READY, CAN_ADDR_MASTER);
                }
            }
        } else if (can_i_since(n16, c->t_hb) >= CAN_HEARTBEAT_PERIOD_MS) {
            pl[0] = c->state;
            pl[1] = c->err_flags;
            if (can_i_submit(c, CAN_ADDR_BROADCAST, CAN_MSG_HEARTBEAT, 0, pl, 0, now) == CAN_OK)
                c->t_hb = n16;
        }

        for (i = 1; i <= CAN_ADDR_MAX; i++) {
            can_peer_t *p = &c->peers[i];
            uint8_t st = can_i_pstate(p);
            if (st == CAN_PEER_ONLINE) {
                if (can_i_since(n16, p->last_seen) > CAN_PEER_TIMEOUT_MS)  /* wolna ścieżka */
                    can_i_peer_lost(c, i, now);
            } else if (st == CAN_PEER_LOST && c->state == CAN_STATE_RUNNING &&
                       (int16_t)(n16 - p->aux16) >= 0) {
                /* MASTER_READY adresowany: moduł oczekujący odpowie SLAVE_READY */
                (void)can_i_submit(c, i, CAN_MSG_MASTER_READY, 0, pl, 0, now);
                can_i_sched_probe(p, n16);
            }
        }
    } else {
        if (!(c->flags & CAN_F_REGISTERED)) {
            if (((c->flags & CAN_F_READY_DUE) || can_i_since(n16, c->t_ready) >= CAN_SLAVE_READY_PERIOD_MS) &&
                !can_i_has_pending(c, CAN_ADDR_MASTER, CAN_MSG_SLAVE_READY)) {
                pl[0] = c->module_type;
                pl[1] = CAN_PROTOCOL_VERSION;
                pl[2] = c->device_count;
                pl[3] = 0;
                pl[4] = 0;
                if (can_i_submit(c, CAN_ADDR_MASTER, CAN_MSG_SLAVE_READY, 0, pl, 1, now) == CAN_OK) {
                    c->t_ready = n16;
                    c->flags &= (uint8_t)~CAN_F_READY_DUE;
                }
            }
        } else {
            if (can_i_since(n16, c->peers[CAN_ADDR_MASTER].last_seen) > CAN_MASTER_TIMEOUT_MS) {
                can_i_peer_lost(c, CAN_ADDR_MASTER, now);
            } else if (can_i_since(n16, c->t_hb) >= CAN_HEARTBEAT_PERIOD_MS) {
                pl[0] = c->state;
                pl[1] = c->err_flags;
                if (can_i_submit(c, CAN_ADDR_MASTER, CAN_MSG_HEARTBEAT, 0, pl, 0, now) == CAN_OK)
                    c->t_hb = n16;
            }
        }
    }
}

/*
 * Wysłanie komunikatu aplikacyjnego (typy: PULSE, STATE, ABSOLUTE, RELATIVE,
 * MIDI, STATE_SET, VALUE_SET, PULSE_COMMAND, MODULE_STATUS).
 * payload: 5 bajtów (lub NULL = zera). Moduł może pisać tylko do mastera
 * (adres 0) i dopiero po SYSTEM_READY; master do zarejestrowanych modułów
 * (także przed SYSTEM_READY - pełny stan) oraz broadcastem po SYSTEM_READY.
 * Zwraca CAN_OK albo CAN_ERR_*. Przy CAN_ERR_OVERFLOW ramka NIE została
 * zakolejkowana (aplikacja może ponowić lub zgłosić błąd).
 */
static inline int can_send(can_t *c, uint8_t target, uint8_t type, uint8_t device_id,
                           const uint8_t *payload, uint8_t ack_mode)
{
    uint8_t want;
    if (!c) return CAN_ERR_ARG;
    if (c->state == CAN_STATE_ERROR) return CAN_ERR_NOT_READY;
    if (!can_i_is_app_type(type)) return CAN_ERR_ARG;
    if (target == c->addr || target > CAN_ADDR_BROADCAST) return CAN_ERR_ADDR;

    if (c->addr == CAN_ADDR_MASTER) {
        if (target == CAN_ADDR_BROADCAST) {
            if (c->state != CAN_STATE_RUNNING) return CAN_ERR_NOT_READY;
        } else if (can_i_pstate(&c->peers[target]) != CAN_PEER_ONLINE) {
            return CAN_ERR_UNAVAILABLE;
        }
    } else {
        if (target != CAN_ADDR_MASTER && target != CAN_ADDR_BROADCAST) return CAN_ERR_ADDR;
        if (c->state != CAN_STATE_RUNNING) return CAN_ERR_NOT_READY;
    }

    if (target == CAN_ADDR_BROADCAST) want = 0;
    else if (ack_mode == CAN_ACK_YES) want = 1;
    else if (ack_mode == CAN_ACK_NO) want = 0;
    else want = can_i_default_ack(type);

    return can_i_submit(c, target, type, device_id, payload, want, c->hooks.now(c->hooks.user));
}

/* --- wygodne wrappery (README 4.4) ---------------------------------- */

/* STATE (zmiana stanu logicznego): 0 = wyłączone, 1 = włączone */
static inline int can_send_state(can_t *c, uint8_t target, uint8_t dev, uint8_t on)
{
    uint8_t p[5];
    p[0] = on ? 1 : 0; p[1] = p[2] = p[3] = p[4] = 0;
    return can_send(c, target, CAN_MSG_STATE, dev, p, CAN_ACK_AUTO);
}

/* STATE_SET: polecenie ustawienia stanu (np. LED rejestru) */
static inline int can_send_state_set(can_t *c, uint8_t target, uint8_t dev, uint8_t on)
{
    uint8_t p[5];
    p[0] = on ? 1 : 0; p[1] = p[2] = p[3] = p[4] = 0;
    return can_send(c, target, CAN_MSG_STATE_SET, dev, p, CAN_ACK_AUTO);
}

static inline int can_i_send_event(can_t *c, uint8_t target, uint8_t type, uint8_t dev,
                                   uint8_t event_id, uint32_t param)
{
    uint8_t p[5];
    p[0] = event_id;
    p[1] = (uint8_t)param;
    p[2] = (uint8_t)(param >> 8);
    p[3] = (uint8_t)(param >> 16);
    p[4] = (uint8_t)(param >> 24);
    return can_send(c, target, type, dev, p, CAN_ACK_AUTO);
}

/* PULSE: EVENT_ID + 32-bitowy PARAMETER (little-endian) */
static inline int can_send_pulse(can_t *c, uint8_t target, uint8_t dev, uint8_t event_id, uint32_t param)
{
    return can_i_send_event(c, target, CAN_MSG_PULSE, dev, event_id, param);
}

/* PULSE_COMMAND: polecenie jednorazowej operacji */
static inline int can_send_pulse_command(can_t *c, uint8_t target, uint8_t dev, uint8_t event_id, uint32_t param)
{
    return can_i_send_event(c, target, CAN_MSG_PULSE_COMMAND, dev, event_id, param);
}

static inline int can_i_send_u16(can_t *c, uint8_t target, uint8_t type, uint8_t dev,
                                 uint16_t v, uint8_t ack_mode)
{
    uint8_t p[5];
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = p[3] = p[4] = 0;
    return can_send(c, target, type, dev, p, ack_mode);
}

/* ABSOLUTE: wartość 0-65535 (bez ACK) */
static inline int can_send_absolute(can_t *c, uint8_t target, uint8_t dev, uint16_t value)
{
    return can_i_send_u16(c, target, CAN_MSG_ABSOLUTE, dev, value, CAN_ACK_AUTO);
}

/* RELATIVE: zmiana ze znakiem (bez ACK) */
static inline int can_send_relative(can_t *c, uint8_t target, uint8_t dev, int16_t delta)
{
    return can_i_send_u16(c, target, CAN_MSG_RELATIVE, dev, (uint16_t)delta, CAN_ACK_AUTO);
}

/* VALUE_SET: polecenie ustawienia wartości (z ACK; np. numer kombinacji) */
static inline int can_send_value_set(can_t *c, uint8_t target, uint8_t dev, uint16_t value)
{
    return can_i_send_u16(c, target, CAN_MSG_VALUE_SET, dev, value, CAN_ACK_AUTO);
}

/* MIDI: gotowy komunikat 1-3 bajty (master -> moduły) */
static inline int can_send_midi(can_t *c, uint8_t target, uint8_t status, uint8_t d1, uint8_t d2, uint8_t length)
{
    uint8_t p[5];
    if (length < 1 || length > 3) return CAN_ERR_ARG;
    p[0] = status; p[1] = d1; p[2] = d2; p[3] = length; p[4] = 0;
    return can_send(c, target, CAN_MSG_MIDI, 0, p, CAN_ACK_AUTO);
}

/* MODULE_STATUS: kod błędu + szczegół (do mastera) */
static inline int can_send_status(can_t *c, uint8_t target, uint8_t error_code, uint8_t detail)
{
    uint8_t p[5];
    p[0] = error_code; p[1] = detail; p[2] = p[3] = p[4] = 0;
    return can_send(c, target, CAN_MSG_MODULE_STATUS, 0, p, CAN_ACK_AUTO);
}

#endif /* CAN_LIB_H */
