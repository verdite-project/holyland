/* The EE's DMA controller, played by a host thread (port/include/port/platform.h).

   The game starts a channel by storing STR into its CHCR, in about fifty places, and waits in a loop for the
   hardware to clear it. In the port's copy of the game (patches/game) those stores and loops are calls,
   port_dma_start and port_dma_wait (port/include/port/host.h): a start hands the transfer to this thread,
   which finishes it and clears its STR, as the hardware does alongside the CPU.

   Channels 1 (VIF1) and 2 (GIF) carry the graphics: their packets, in normal mode or as a source
   chain of DMA tags, are read here before STR is cleared, so the game cannot reuse a packet the GS
   has not taken. Channel 1 feeds VIF1 (port/platform/vif1.c), which runs VU1 and hands GIF packets
   on; channel 2 is the GIF's PATH3. Both end at the GS (port/platform/gs.c), which this thread alone
   talks to: it also scans out the vblanks the kernel queues, and runs what port_dmac_call asks for.
   Channel 4, the movie stream to the IPU, is left to the IPU (port/platform/ipu.c), which reads it
   as the decoder takes it. The other channels finish at once: the disc and sound are done by their
   libraries.

   A transfer takes no EE time: it is done at its start. So the GS gets the transfers whole, one after
   another, in the order the game started them (the work queue below), and how fast this thread runs
   never changes what is drawn. The GIF's arbitration is what is left of the hardware's: PATH3 waits
   while it is masked (MSKPATH3, GIF_MODE's M3R), and then goes between other paths' packets. With
   no time between them, a PATH1 or PATH2 packet never waits for PATH3, and GIF_STAT's APATH reads 0
   (idle) whenever the game looks.

   The game's EE time does not move while it waits for a channel (port/platform/kernel.c), so how soon
   this thread clears STR never changes what the game does, only how long the host takes. The end
   interrupts are the kernel's to time (port_dmac_ends).

   With nothing to do the thread sleeps until it is handed work, and a wait sleeps until the work is done.
   Both look for a few microseconds first (SPINS_BEFORE_SLEEP): the menus send each glyph and wait for it,
   and two thread switches a glyph would cost more than the glyph. */
#ifdef _WIN32
#include <windows.h>
#else
#include <pthread.h>
#include <sched.h>
#endif
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "port/host.h"
#include "port/platform.h"
#include "port/play_priority.h"
#include "port/thread_name.h"
#include "port/profile.h"
#include "port/savestate.h"
#include "port/zones.h"

#define CHCR_DIR 0x1 /* from memory */
#define CHCR_MOD_SHIFT 2
#define CHCR_ASP_SHIFT 4
#define CHCR_TTE 0x40
#define CHCR_TIE 0x80
#define CHCR_STR 0x100
/* a channel's registers, from its CHCR */
#define D_MADR 0x10
#define D_QWC 0x20
#define D_TADR 0x30
#define D_ASR0 0x40
#define D_ASR1 0x50
/* the source chain's tag IDs */
#define TAG_REFE 0
#define TAG_CNT 1
#define TAG_NEXT 2
#define TAG_REF 3
#define TAG_REFS 4
#define TAG_CALL 5
#define TAG_RET 6
#define TAG_END 7
/* looks at the queue, or at a channel waited for, before the thread sleeps: some 10 to 40 microseconds */
#define SPINS_BEFORE_SLEEP 1000

static const uint32_t chcr_address[10] = {
    0x10008000, /* 0 VIF0 */
    0x10009000, /* 1 VIF1 */
    0x1000A000, /* 2 GIF */
    0x1000B000, /* 3 from IPU */
    0x1000B400, /* 4 to IPU */
    0x1000C000, /* 5 SIF0 */
    0x1000C400, /* 6 SIF1 */
    0x1000C800, /* 7 SIF2 */
    0x1000D000, /* 8 from scratchpad */
    0x1000D400, /* 9 to scratchpad */
};

static volatile int *chcr[10];
static volatile uint64_t transfers[10];

#ifdef _WIN32
static CRITICAL_SECTION queue_lock;
static CONDITION_VARIABLE work_queued; /* (the controller waits) */
static CONDITION_VARIABLE work_done;   /* (the game's thread waits) */
#else
static pthread_mutex_t queue_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t work_queued = PTHREAD_COND_INITIALIZER; /* (the controller waits) */
static pthread_cond_t work_done = PTHREAD_COND_INITIALIZER;   /* (the game's thread waits) */
#endif

static void cpu_relax(void) {
#if defined(__x86_64__) || defined(_M_X64)
    __builtin_ia32_pause();
#endif
}

static void lock_queue(void) {
#ifdef _WIN32
    EnterCriticalSection(&queue_lock);
#else
    pthread_mutex_lock(&queue_lock);
#endif
}

static void unlock_queue(void) {
#ifdef _WIN32
    LeaveCriticalSection(&queue_lock);
#else
    pthread_mutex_unlock(&queue_lock);
#endif
}

/* (queue_lock held; let go of while asleep) */
#ifdef _WIN32
#define SLEEP_UNTIL(signal) SleepConditionVariableCS(&(signal), &queue_lock, INFINITE)
#define SIGNAL(signal) WakeAllConditionVariable(&(signal))
#else
#define SLEEP_UNTIL(signal) pthread_cond_wait(&(signal), &queue_lock)
#define SIGNAL(signal) pthread_cond_broadcast(&(signal))
#endif

/* ---- Reading a channel's packets --------------------------------------------------------------- */
#define CHANNEL_REG(channel, offset) EE_HW(volatile uint32_t *, chcr_address[channel] + (offset))
/* more tags than any frame has: a chain that loops */
#define MAX_TAGS 4000000

/* What a MADR, TADR or tag address names. Bit 31 is the scratchpad (its low 14 bits); the game
   writes either the scratchpad's offset or its EE address, 0x70000000, under that bit. Otherwise it
   is an EE address in game RAM or the program (port/platform/ee_address.c). */
static const uint8_t *dma_ptr(uint32_t address) {
    if (address & 0x80000000u) {
        uint32_t rest = address & 0x7FFFFFFFu;

        if (rest < sizeof(ee_scratchpad) || rest - EE_SCRATCHPAD_ADDRESS < sizeof(ee_scratchpad)) {
            return ee_scratchpad + (rest & (sizeof(ee_scratchpad) - 16));
        }
        return ee_ptr_of(rest);
    }
    if (address < EE_RAM_SIZE) {
        return ee_ram + address;
    }
    return ee_ptr_of(address);
}

/* The memory side of a transfer of qwords. */
static void channel_send(int channel, uint32_t address, uint32_t qwords) {
    const uint8_t *data;

    if (qwords == 0) {
        return;
    }
    data = dma_ptr(address);
    if (channel == 1) {
        port_vif1_feed((const uint32_t *)data, (size_t)qwords * 4);
    } else {
        port_gs_gif(3, data, (size_t)qwords * 16);
    }
}

/* Channel 1 or 2 in normal mode: QWC qwords from MADR (to memory, for VIF1: the GS's FIFO). */
static void run_normal(int channel, int value) {
    uint32_t madr = *CHANNEL_REG(channel, D_MADR);
    uint32_t qwc = *CHANNEL_REG(channel, D_QWC) & 0xFFFF;

    if (channel == 1 && !(value & CHCR_DIR)) {
        port_gs_read_fifo((void *)dma_ptr(madr), qwc);
    } else {
        /* the GIF's channel only goes to the GS, whatever DIR says (ui/title.c leaves it 0) */
        channel_send(channel, madr, qwc);
    }
    *CHANNEL_REG(channel, D_MADR) = madr + qwc * 16;
    *CHANNEL_REG(channel, D_QWC) = 0;
}

/* Channel 1 or 2 in source chain mode; returns CHCR's TAG field, the last tag's upper 16 bits. */
static uint32_t run_chain(int channel, int value) {
    uint32_t tadr = *CHANNEL_REG(channel, D_TADR);
    uint32_t madr = *CHANNEL_REG(channel, D_MADR);
    uint32_t qwc = *CHANNEL_REG(channel, D_QWC) & 0xFFFF;
    uint32_t asr[2];
    int asp = (value >> CHCR_ASP_SHIFT) & 3;
    uint32_t tag_bits = (uint32_t)value >> 16;
    int tags;

    asr[0] = *CHANNEL_REG(channel, D_ASR0);
    asr[1] = *CHANNEL_REG(channel, D_ASR1);

    /* started with QWC set: those qwords at MADR go first, and the tag CHCR holds (the one they came
       from) says whether the chain goes on. The game starts some chains that way with TAG 0, a
       REFE: just the qwords. */
    if (qwc != 0) {
        uint32_t id = (tag_bits >> 12) & 7;

        channel_send(channel, madr, qwc);
        madr += qwc * 16;
        qwc = 0;
        if (id == TAG_REFE || id == TAG_END || ((tag_bits & 0x8000) && (value & CHCR_TIE))) {
            goto done;
        }
    }

    for (tags = 0; tags < MAX_TAGS; tags++) {
        const uint32_t *tag = (const uint32_t *)dma_ptr(tadr);
        uint32_t tag_qwc = tag[0] & 0xFFFF;
        uint32_t id = (tag[0] >> 28) & 7;
        int irq = (int)(tag[0] >> 31);
        /* all 32 bits: the program's sections have EE addresses from 0x40000000 (ee_address.c), and
           the menus' font (menu_heap_area) is one of them */
        uint32_t address = tag[1] & 0xFFFFFFF0u;
        int end = 0;

        if (channel == 1 && (value & CHCR_TTE)) {
            port_vif1_feed(tag + 2, 2); /* the tag's upper half is VIF codes */
        }
        tag_bits = tag[0] >> 16;
        switch (id) {
        case TAG_REFE:
            channel_send(channel, address, tag_qwc);
            madr = address + tag_qwc * 16;
            tadr += 16;
            end = 1;
            break;
        case TAG_CNT:
            channel_send(channel, tadr + 16, tag_qwc);
            madr = tadr + 16 + tag_qwc * 16;
            tadr = madr;
            break;
        case TAG_NEXT:
            channel_send(channel, tadr + 16, tag_qwc);
            madr = tadr + 16 + tag_qwc * 16;
            tadr = address;
            break;
        case TAG_REF:
        case TAG_REFS:
            channel_send(channel, address, tag_qwc);
            madr = address + tag_qwc * 16;
            tadr += 16;
            break;
        case TAG_CALL:
            channel_send(channel, tadr + 16, tag_qwc);
            madr = tadr + 16 + tag_qwc * 16;
            if (asp >= 2) {
                PORT_FATAL("DMA channel %d: a CALL tag three deep", channel);
            }
            asr[asp++] = madr;
            tadr = address;
            break;
        case TAG_RET:
            channel_send(channel, tadr + 16, tag_qwc);
            madr = tadr + 16 + tag_qwc * 16;
            if (asp > 0) {
                tadr = asr[--asp];
            } else {
                end = 1;
            }
            break;
        case TAG_END:
            channel_send(channel, tadr + 16, tag_qwc);
            madr = tadr + 16 + tag_qwc * 16;
            end = 1;
            break;
        }
        if (end || (irq && (value & CHCR_TIE))) {
            goto done;
        }
    }
    PORT_FATAL("DMA channel %d: a chain of more than %d tags (it loops?)", channel, MAX_TAGS);

done:
    *CHANNEL_REG(channel, D_TADR) = tadr;
    *CHANNEL_REG(channel, D_MADR) = madr;
    *CHANNEL_REG(channel, D_QWC) = 0;
    *CHANNEL_REG(channel, D_ASR0) = asr[0];
    *CHANNEL_REG(channel, D_ASR1) = asr[1];
    return tag_bits;
}

/* ---- PATH3 ------------------------------------------------------------------------------------- */
/* PATH3 is masked, by VIF1's MSKPATH3 (nothing in the game writes GIF_MODE's M3R) */
static int path3_masked(void) {
    return port_vif1_path3_masked();
}

static void run_transfer(int channel);

/* ---- The work queue ---------------------------------------------------------------------------
   What the controller does, in the order the game asked for it: the channels it started, the calls
   port_dmac_call makes, and the vblanks' scanouts. The game's thread queues, the controller takes. */
#define QUEUE_SIZE 1024

typedef enum { WORK_CHANNEL, WORK_CALL, WORK_VSYNC } WorkKind;

typedef struct {
    WorkKind kind;
    int channel;
    void (*fn)(void *);
    void *arg;
} Work;

static Work queue[QUEUE_SIZE];
static volatile uint64_t queue_head; /* written under queue_lock */
static volatile uint64_t queue_tail; /* written under queue_lock */
static volatile uint64_t works_done; /* written under queue_lock: the works the controller has finished */
static volatile uint64_t starts[10]; /* the game's thread: transfers started */
static volatile uint64_t ends[10];   /* written under queue_lock: transfers finished */
static uint64_t ends_reported[10];   /* the game's thread: the starts port_dmac_ends has gone past */
static int path3_parked;             /* this thread: channel 2 waits for PATH3 to be unmasked */

static uint64_t count_of(const volatile uint64_t *count) {
    return __atomic_load_n(count, __ATOMIC_ACQUIRE);
}

/* (the game's thread) Returns once *count is at least `wanted` */
static void wait_for_count(const volatile uint64_t *count, uint64_t wanted) {
    int i;

    for (i = 0; i < SPINS_BEFORE_SLEEP; i++) {
        if (count_of(count) >= wanted) {
            return;
        }
        cpu_relax();
    }
    lock_queue();
    while (count_of(count) < wanted) {
        SLEEP_UNTIL(work_done);
    }
    unlock_queue();
}

/* (the game's thread) Queues work, waiting for room, and returns its number: done when works_done reaches it */
static uint64_t queue_work(Work work) {
    uint64_t number;

    lock_queue();
    while (queue_head - queue_tail >= QUEUE_SIZE) {
        SLEEP_UNTIL(work_done);
    }
    queue[queue_head % QUEUE_SIZE] = work;
    number = queue_head + 1;
    __atomic_store_n(&queue_head, number, __ATOMIC_RELEASE);
    SIGNAL(work_queued);
    unlock_queue();
    return number;
}

/* (the controller) The next work, once there is some */
static Work take_work(void) {
    Work work;
    int i;

    for (i = 0; i < SPINS_BEFORE_SLEEP && count_of(&queue_head) == queue_tail; i++) {
        cpu_relax();
    }
    lock_queue();
    while (queue_head == queue_tail) {
        SLEEP_UNTIL(work_queued);
    }
    work = queue[queue_tail % QUEUE_SIZE];
    __atomic_store_n(&queue_tail, queue_tail + 1, __ATOMIC_RELEASE);
    unlock_queue();
    return work;
}

/* (the controller) The channel's transfer is done: STR clears (with the rest of CHCR as `value`). */
static void finish(int channel, int value) {
    lock_queue();
    __atomic_store_n(chcr[channel], value, __ATOMIC_RELEASE);
    __atomic_fetch_add(&transfers[channel], 1, __ATOMIC_RELAXED);
    __atomic_store_n(&ends[channel], ends[channel] + 1, __ATOMIC_RELEASE);
    SIGNAL(work_done);
    unlock_queue();
}

/* A started channel's transfer, all of it. Channel 2 waits while PATH3 is masked, as the GIF stops
   taking it: its STR stays set, and the rest of the queue goes on (port_gif_path3_poll). */
static void run_transfer(int channel) {
    int value = __atomic_load_n(chcr[channel], __ATOMIC_ACQUIRE);

    if (channel == 2 && path3_masked()) {
        path3_parked = 1;
        return;
    }
    if ((channel == 1 || channel == 2) && ((value >> CHCR_MOD_SHIFT) & 3) == 1) {
        uint32_t tag = run_chain(channel, value);

        /* STR and ASP clear, and TAG the last tag's upper half */
        value = (int)((value & 0xFFCF & ~CHCR_STR) | (tag << 16));
    } else {
        if (channel == 1 || channel == 2) {
            run_normal(channel, value);
        }
        value &= ~CHCR_STR;
    }
    finish(channel, value);
}

/* PATH3 goes on where the GIF would let it: once it is unmasked, and between PATH1's and PATH2's GIF
   packets (an IMAGE packet among them is never cut). VIF1 asks at MSKPATH3 0, the GS when a PATH1 or
   PATH2 packet ends. */
void port_gif_path3_poll(void) {
    if (path3_parked && !path3_masked() && port_gs_path_idle(1) && port_gs_path_idle(2)) {
        path3_parked = 0;
        run_transfer(2);
    }
}

static void run_work_kind(const Work *work);

/* (kf4-dma) The frame profiler's zone for a piece of work: a channel's transfer by its name, a call, the GS's vsync */
static ZoneId work_zone(const Work *work) {
    static const char *const channels[10] = {"VIF0", "VIF1 (VU1)", "GIF", "from IPU", "to IPU",
                                             "SIF0", "SIF1",       "SIF2", "from SPR", "to SPR"};
    static ZoneId ids[12];
    char name[48];
    int slot = work->kind == WORK_CHANNEL ? (work->channel >= 0 && work->channel < 10 ? work->channel : 0)
               : work->kind == WORK_CALL  ? 10
                                          : 11;

    if (ids[slot] == ZONE_NONE) {
        if (slot < 10) {
            snprintf(name, sizeof(name), "dma %s transfer", channels[slot]);
        } else {
            snprintf(name, sizeof(name), "%s", slot == 10 ? "dma call from the game" : "dma GS vsync");
        }
        ids[slot] = port_zone_id(name, ZONE_WORK);
    }
    return ids[slot];
}

static void run_work(const Work *work) {
    ZoneId zone = port_zones_recording() ? work_zone(work) : ZONE_NONE;
    int zoned = zone != ZONE_NONE && port_zone_begin(zone);

    run_work_kind(work);
    if (zoned) {
        port_zone_end(zone);
    }
}

static void run_work_kind(const Work *work) {
    switch (work->kind) {
    case WORK_CHANNEL:
        run_transfer(work->channel);
        break;
    case WORK_CALL:
        work->fn(work->arg);
        break;
    case WORK_VSYNC:
        port_gs_run_vsync();
        break;
    }
}

#ifdef _WIN32
static DWORD WINAPI dmac_thread(void *unused)
#else
static void *dmac_thread(void *unused)
#endif
{
    (void)unused;
    port_name_thread("kf4-dma");
    port_play_thread();
    for (;;) {
        Work work = take_work();

        run_work(&work);
        if (count_of(&queue_head) == queue_tail) {
            port_gs_send_packets();
        }
        lock_queue();
        __atomic_store_n(&works_done, works_done + 1, __ATOMIC_RELEASE);
        SIGNAL(work_done);
        unlock_queue();
    }
    return 0;
}

void port_dmac_start(void) {
    int channel;

    for (channel = 0; channel < 10; channel++) {
        chcr[channel] = EE_HW(volatile int *, chcr_address[channel]);
    }
    port_vif1_reset();
    port_vu1_reset();
#ifdef _WIN32
    InitializeCriticalSection(&queue_lock);
    InitializeConditionVariable(&work_queued);
    InitializeConditionVariable(&work_done);
    if (CreateThread(NULL, 0, dmac_thread, NULL, 0, NULL) == NULL) {
        PORT_FATAL("cannot start the DMA controller's thread");
    }
#else
    {
        pthread_t thread;

        if (pthread_create(&thread, NULL, dmac_thread, NULL) != 0) {
            PORT_FATAL("cannot start the DMA controller's thread");
        }
        pthread_detach(thread);
    }
#endif
}

/* ---- The game's thread ------------------------------------------------------------------------- */
void port_dma_start(int channel, int value) {
    port_dma_wait(channel);
    __atomic_store_n(chcr[channel], value, __ATOMIC_RELEASE);
    __atomic_store_n(&starts[channel], starts[channel] + 1, __ATOMIC_RELEASE);
    queue_work((Work){WORK_CHANNEL, channel, NULL, NULL});
}

void port_dma_wait(int channel) {
    wait_for_count(&ends[channel], starts[channel]);
}

/* A channel's transfer takes no EE time, so it has ended by the first kernel call after its start:
   that is where its handler runs, whenever this thread gets to it. */
uint32_t port_dmac_ends(uint32_t wanted) {
    uint32_t ended = 0;
    int channel;

    for (channel = 0; channel < 10; channel++) {
        if (starts[channel] == ends_reported[channel]) {
            continue;
        }
        ends_reported[channel] = starts[channel];
        if (wanted & (1u << channel)) {
            port_dma_wait(channel);
            ended |= 1u << channel;
        }
    }
    return ended;
}

uint64_t port_dmac_transfers(int channel) {
    return __atomic_load_n(&transfers[channel], __ATOMIC_RELAXED);
}

void port_dmac_call(void (*fn)(void *), void *arg) {
    wait_for_count(&works_done, queue_work((Work){WORK_CALL, 0, fn, arg}));
}

void port_dmac_post_vsync(void) {
    queue_work((Work){WORK_VSYNC, 0, NULL, NULL});
}

void port_dmac_wait_work(void) {
    uint64_t done = count_of(&works_done);

    if (done < queue_head) {
        wait_for_count(&works_done, done + 1);
    }
}

/* ---- Save states -------------------------------------------------------------------------------
   Taken on this thread (port_dmac_call), so the queue holds nothing: what the game started before is
   done, but for a channel 2 that waits for PATH3 (its STR still set). */
void port_dmac_state(PortStateIo *io) {
    if (queue_head != queue_tail) {
        PORT_FATAL("a save state with the DMA controller's queue not empty");
    }
    port_state_bytes(io, (void *)transfers, sizeof(transfers));
    port_state_bytes(io, (void *)starts, sizeof(starts));
    port_state_bytes(io, (void *)ends, sizeof(ends));
    PORT_STATE(io, ends_reported);
    PORT_STATE(io, path3_parked);
}
