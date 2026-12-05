/* Comms wheel items other than Follow me and Hold position. Their ids are hashes of names nobody has matched yet,
 * so the first pick of each is logged with its id: a run that picks "need supplies" names that line's id. */

#define AI_COMMS_SEEN 16

static uint32_t g_aiCommsSeen[AI_COMMS_SEEN]; /* the game thread only: the wheel's pick runs there */

static void AiCommsNote(uint32_t item, uint32_t id)
{
    for (int i = 0; i < AI_COMMS_SEEN; i++)
    {
        if (g_aiCommsSeen[i] == id) return;
        if (g_aiCommsSeen[i]) continue;
        g_aiCommsSeen[i] = id;
        Note("ai: comms wheel item %u picked, id 0x%08X (no order for it)", item, id);
        return;
    }
}
