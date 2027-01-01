/* Game events (SDK 7, subscribe): what happens in the game, delivered to mods on the game thread in priority order.
 * Included by hellforge_modloader.c after packages.c (the game thread's update delivers them).
 *
 *   listeners  per kind, highest priority first, then in subscription order. A listener sees the event's data during
 *              its call only.
 *   delivery   always on the game thread: events that sources raise there go out at once; others wait in a queue the
 *              next game update empties (EventsTick), in the order they were raised.
 *   sources    event_sources.c; each is installed only once its code or data reads as reviewed for build 25480438,
 *              and only when a mod listens to its kind (nothing is hooked for kinds no mod uses). */

#define EVT_COPY 64 /* listeners Dispatch copies on its stack; more are copied to the heap */
#define EVT_QUEUE 1024       /* events the queue first has room for; it grows when more wait */
#define EVT_QUEUE_MAX 16384  /* a lobby change drops every mod's shared rows at once, up to HF_SHARE_ROWS each */
#define EVT_KINDS 32
#define EVT_DATA sizeof(HfMessageEvent) /* the largest event's size (its data[HF_MESSAGE_MAX]) */

typedef struct Listener { HfMod* mod; uint32_t kind; HfListener listener; void* user; int32_t priority; uint32_t order; } Listener;
static Listener* g_listeners;                 /* grows with the mods' subscriptions, no limit */
static int g_listenerCount, g_listenerCapacity;
static uint32_t g_listenerOrder;
static uint64_t g_updates;                    /* game updates since the loader started (HfEventInfo.update) */
static DWORD g_gameThread;                    /* the game thread's id, once its update has run */
static SRWLOCK g_eventsLock = SRWLOCK_INIT;
typedef struct QueuedEvent { HfMod* only; uint8_t data[EVT_DATA]; } QueuedEvent;
typedef struct EventQueue { QueuedEvent* events; int capacity; } EventQueue;
static EventQueue g_queue;
static int g_queued;
static uint32_t g_queueDropped;
static volatile LONG g_listening;            /* bit k: a mod listens to kind k (read on the hooks' hot paths) */

static const char* EventName(uint32_t kind)
{
    static const char* names[] = {"?", "state", "mission start", "mission end", "player spawn", "player down", "damage", "stratagem",
        "kill", "spawn", "heal", "stat", "weapon", "explosion", "bug hole", "damage (before)", "message", "share", "animation",
        "order"};
    return kind < sizeof names / sizeof names[0] ? names[kind] : "?";
}

/* Every listener of the event's kind, in order (only == NULL), or one mod's listeners (the mod channel's messages and
 * rows are its own); on the game thread. */
static void DispatchTo(HfEventInfo* event, HfMod* only)
{
    event->update = g_updates;
    Listener stack[EVT_COPY], *copy = stack;
    int n = 0;
    AcquireSRWLockShared(&g_eventsLock);
    if (g_listenerCount > EVT_COPY) copy = malloc(sizeof *copy * g_listenerCount);
    if (copy != NULL)
        for (int i = 0; i < g_listenerCount; i++)
            if (g_listeners[i].kind == event->kind && g_listeners[i].mod->loaded && (only == NULL || g_listeners[i].mod == only)) copy[n++] = g_listeners[i];
    ReleaseSRWLockShared(&g_eventsLock);
    if (copy == NULL) { Note("events: out of memory, an event of kind %u not delivered", event->kind); return; }
    for (int i = 0; i < n; i++) copy[i].listener(copy[i].mod, event, copy[i].user);
    if (copy != stack) free(copy);
}
static void Dispatch(HfEventInfo* event) { DispatchTo(event, NULL); }

/* Room for one more queued event: 1 when there is. Under g_eventsLock. */
static int QueueRoom(void)
{
    if (g_queued < g_queue.capacity) return 1;
    const int capacity = g_queue.capacity ? g_queue.capacity * 2 : EVT_QUEUE;
    QueuedEvent* events = capacity <= EVT_QUEUE_MAX ? realloc(g_queue.events, sizeof *events * (size_t)capacity) : NULL;
    if (events == NULL) return 0;
    g_queue = (EventQueue){events, capacity};
    return 1;
}

/* Raises an event: delivered now on the game thread, else queued for its next update. `only` limits it to one mod. */
static void RaiseTo(HfEventInfo* event, HfMod* only)
{
    if (event->size > EVT_DATA) return;
    if (g_gameThread != 0 && GetCurrentThreadId() == g_gameThread) { DispatchTo(event, only); return; }
    AcquireSRWLockExclusive(&g_eventsLock);
    if (QueueRoom()) { g_queue.events[g_queued].only = only; memcpy(g_queue.events[g_queued++].data, event, event->size); }
    else g_queueDropped++;
    ReleaseSRWLockExclusive(&g_eventsLock);
}
static void Raise(HfEventInfo* event) { RaiseTo(event, NULL); }

static int AnyListener(uint32_t kind) { return (g_listening >> kind) & 1; }
static void AiStartWanted(void); /* ai_orders.c: HF_ON_ORDER's source is its update */
static void NavRoutesTick(void); /* nav_routes.c: a route's agent never outlives its mission */

static void EventSourcesTick(void); /* EVENT SOURCES */
static void ActionsTick(void);      /* actions.c */
static void PaidGuardTick(void);    /* paid_guard_step.c */
static void CurrencyTick(void);     /* currency.c */

/* The game thread's update (TickDetour): the queue, then the polled sources. */
static void EventsTick(void)
{
    g_gameThread = GetCurrentThreadId();
    g_updates++;
    if (g_queued)
    {
        static EventQueue spare; /* the two take turns: what a listener raises waits in the other */
        AcquireSRWLockExclusive(&g_eventsLock);
        int n = g_queued;
        const EventQueue pending = g_queue;
        g_queue = spare;
        spare = pending;
        g_queued = 0;
        uint32_t dropped = g_queueDropped;
        g_queueDropped = 0;
        ReleaseSRWLockExclusive(&g_eventsLock);
        if (dropped) Note("events: %u event(s) dropped (the queue was full)", dropped);
        for (int i = 0; i < n; i++) DispatchTo((HfEventInfo*)pending.events[i].data, pending.events[i].only);
    }
    EventSourcesTick();
    AiStartWanted();
    NavRoutesTick();
    ActionsTick();
    PaidGuardTick();
    CurrencyTick();
}

/* SDK 7: a listener for one kind of event. */
static int ApiSubscribe(HfMod* mod, uint32_t kind, HfListener listener, void* user, int32_t priority)
{
    if (mod == NULL || listener == NULL || ModGone(mod)) return 0;
    if (kind == 0 || kind >= EVT_KINDS || EventName(kind)[0] == '?') { ApiLog(mod, "subscribe: no event kind %u", kind); return 0; }
    if (g_tickState < 0) { ApiLog(mod, "subscribe(%s): the game thread's update is not hooked (modloader.log says why)", EventName(kind)); return 0; }
    AcquireSRWLockExclusive(&g_eventsLock);
    int ok = g_listenerCount < g_listenerCapacity;
    if (!ok)
    {
        int capacity = g_listenerCapacity ? g_listenerCapacity * 2 : 64;
        Listener* grown = realloc(g_listeners, sizeof *grown * capacity);
        if (grown) { g_listeners = grown; g_listenerCapacity = capacity; ok = 1; }
    }
    if (ok)
    {
        int at = g_listenerCount;
        while (at > 0 && g_listeners[at - 1].priority < priority) { g_listeners[at] = g_listeners[at - 1]; at--; }
        g_listeners[at] = (Listener){mod, kind, listener, user, priority, g_listenerOrder++};
        g_listenerCount++;
        InterlockedOr(&g_listening, 1L << kind);
    }
    ReleaseSRWLockExclusive(&g_eventsLock);
    if (!ok) ApiLog(mod, "subscribe(%s): out of memory", EventName(kind));
    else Note("events: %s listens to %s (priority %d)", mod->id, EventName(kind), priority);
    return ok;
}

/* A mod taken out: its listeners. */
static void ListenersForget(const HfMod* mod)
{
    AcquireSRWLockExclusive(&g_eventsLock);
    int listeners = 0;
    LONG listening = 0;
    for (int i = 0; i < g_listenerCount; i++)
        if (g_listeners[i].mod != mod) { g_listeners[listeners++] = g_listeners[i]; listening |= 1L << g_listeners[i].kind; }
    g_listenerCount = listeners;
    InterlockedExchange(&g_listening, listening);
    ReleaseSRWLockExclusive(&g_eventsLock);
}

#include "event_sources.c"
