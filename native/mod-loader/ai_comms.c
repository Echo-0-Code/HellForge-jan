/* Comms wheel lines with no order (Mark, Yes, Thanks, Sorry, No): their ids are hashes of names nobody has matched,
 * so the first pick of each is logged with its id, which is how a new line gets mapped. */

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

/* This machine's player, 0 when it has no Helldiver. */
static uint32_t AiLocalAvatar(uint64_t* peer, uint32_t* network)
{
    EvpPlayer players[EVT_MAX_PLAYERS];
    int n = EvpPlayers(g_aiGame, players);
    for (int i = 0; i < n; i++)
        if (players[i].local && players[i].avatar)
        {
            uint32_t unit = 0;
            *peer = players[i].peer;
            if (!WcEntity(players[i].avatar, &unit, network)) *network = WC_NO_NETWORK;
            return players[i].avatar;
        }
    return 0;
}
