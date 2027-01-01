/* The parts of the movers that MvTick and its like call before they are included (movers.c). Included by movers.c after
 * MvUnit and MvDef. */
static void KitTick(MvUnit* m, float dt); /* movers_kit.c */
static void StTick(MvUnit* m, float dt); /* movers_struts.c */
static int StTravel(const MvUnit* m, uint32_t part, float* value);
static void KitTake(void);               /* movers_kit.c */
static void ZsTake(void);                /* movers_zone_sync.c */
static void ZsSend(float dt);            /* movers_zone_sync.c */
static void ZnBlasts(void);              /* movers_kit.c */
static void CrTick(MvUnit* m, float dt); /* movers_crash.c */
static void CrHits(void);                /* movers_crash.c */
static void EjTick(float dt);            /* movers_eject.c */
static int DrFalls(MvUnit* m, const MvDef* def, float dt); /* movers_drop.c */
static void DrSpawned(MvUnit* m, uint64_t resource, int authority);
static void DrBlasts(void);
static void SlTick(float dt);            /* movers_sling_api.c */
static void SlSweep(void);
static void SlTake(void);
static void SlSpawned(const HfSpawnEvent* e);
static void SlForget(const HfMod* mod);
