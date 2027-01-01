/* The loader's features, in the order their steps run (features.h). Included last: every feature is above it.
 *
 * The order is part of the behaviour. Watch: two hooks on one function chain in it, and a check of reviewed code must come
 * before the feature that hooks that code (heap trim before span rescue). Tick: the attachments before the difficulty,
 * which both replace the entity delta table. A feature whose steps need different places has a row for each. */

static float g_featureDt;
static float FeatureDt(void) { return g_featureDt; }

static uintptr_t FeatureGame(void) { return ApiModuleBase("game.dll", NULL); }
static void FeatureBoosters(void) { InstallBoosters(); }
static void FeatureChannel(void) { ChannelInstall(FeatureGame()); }
static void FeatureAbilities(void) { if (g_abilityState == 0) InstallAbilities(FeatureGame()); }
static void FeatureDifficulty(void) { if (g_difficultyState == 1 && g_game != 0) DifficultyDelta(g_game); }
static void FeatureCountdown(void) { if (g_game != 0) ScopedCountdownTick(g_game); }

static const Feature kFeatures[] = {
    /* the game update's own work first */
    {"events", .tick = EventsTick},
    {"mod packages", .tick = ModPackagesTick},
    {"packages", .tick = PackagesTick},
    {"sound banks", .tick = SoundBanksTick},
    {"attachments", .tick = AttachmentsTick},
    {"difficulty", .tick = FeatureDifficulty},
    {"mission countdown", .tick = FeatureCountdown},

    {"boosters", .loaded = 1, .watch = FeatureBoosters},
    {"booster stats", .loaded = 1, .watch = StatsBoostersReady},
    {"melee stats", .loaded = 1, .watch = StatsMeleeReady},
    {"enemy rosters", .loaded = 1, .watch = WatchEnemyRosters},
    {"director stats", .loaded = 1, .watch = StatsDirectorReady},
    {"enemy summons", .loaded = 1, .watch = SummonsTick},
    {"enemy limits", .loaded = 1, .watch = EnemyLimitsTick},
    {"death explosions", .loaded = 1, .watch = DeathExplosionsTick},
    {"spawn guards", .loaded = 1, .watch = SpawnGuardsWatch},
    {"vehicle box", .loaded = 1, .watch = VehicleBoxWatch},
    {"edge batch", .loaded = 1, .watch = EdgeBatchWatch},
    {"motion grid", .loaded = 1, .watch = MotionGridWatch},
    {"ai query chunks", .loaded = 1, .watch = AiQueryChunksWatch},
    {"late edge joins", .loaded = 1, .watch = EdgeJoinLateWatch},
    {"steer lod", .loaded = 1, .watch = SteerLodWatch},
    {"shots", .loaded = 1, .watch = ShotsTick},
    {"rounds", .loaded = 1, .watch = RoundsTick},
    {"deploys", .loaded = 1, .watch = DeploysTick},
    {"game thread", .loaded = 1, .watch = TickInstall},
    {"corpse freeze", .loaded = 1, .watch = PerfCorpseFreezeWatch},
    {"heap trim", .watch = HeapTrimInstall},
    {"armory hold", .watch = ArmoryHoldInstall},
    {"loadout preview", .loaded = 1, .watch = InstallLoadoutPreview},
    {"preview fit", .loaded = 1, .watch = InstallPreviewFit, .forget = PreviewFitForget},

    {"action timers", .forget = ActTimerForget},
    {"visibility", .forget = VisForget},
    {"list filter", .forget = LfForget},
    {"menu tabs", .forget = AtForget},
    {"loading tips", .loaded = 1, .watch = InstallTips, .forget = TipsForget},
    {"lobby browser", .forget = BrowseForget},
    {"screens", .tick = UiTick, .forget = UiForget},
    {"provider", .tick = ProviderTick}, /* ProviderRetire: CodeRemove's first step */
    {"armory diagnostics", .tick = ArmoryDiagTick},
    {"forge credits colour", .loaded = 1, .watch = InstallForgeCreditsColour},
    {"forge credits roll", .loaded = 1, .watch = InstallForgeCreditsRoll},
    {"locked warbonds", .loaded = 1, .watch = InstallLockedWarbonds},
    {"mod warbonds", .loaded = 1, .watch = InstallModWarbonds},
    {"customize list", .loaded = 1, .watch = CustomizeListInstall},
    {"customize guards", .loaded = 1, .watch = CustomizeGuardsWatch},
    {"contact guard", .loaded = 1, .watch = ContactGuardWatch},
    {"terminal", .loaded = 1, .watch = InstallTerminal},
    {"terminal camera", .loaded = 1, .watch = InstallTerminalCamera},
    {"joint poses", .loaded = 1, .watch = JointPosesInstall, .forget = JpForget},
    {"joint pose handover", .loaded = 1, .watch = JpHandOverInstall},
    {"span rescue", .tick = SpanRescueTick},
    {"shield block", .loaded = 1, .watch = ShieldBlockInstall, .tick = ShieldBlockTick},
    {"event sources", .loaded = 1, .watch = EventsInstall},
    {"stratagem codes", .tick = CodesTick},
    {"stratagem rearm", .loaded = 1, .watch = RearmInstall, .tick = RearmTick},
    {"explosion cover", .loaded = 1, .watch = ExplosionCoverInstall},
    {"explosion cover report", .watch = ExplosionCoverReport},
    {"stratagem packages", .tick = StratagemPackagesTick},
    {"weapon packages", .tick = WeaponPackagesTick},
    {"ai path budget", .watch = AiPathBudgetWatch, .tick = AiPathBudgetTick},
    {"spread sort", .loaded = 1, .watch = PerfSpreadSortInstall},
    {"early stamp packages", .watch = EarlyStampPackagesInstall},
    {"render guards", .watch = RenderGuardsWatch}, /* from the start: the shader build runs before the game has loaded */
    {"window hang", .watch = WindowHangWatch},     /* from the start too: a hang before the first game update */
    {"overlap grid", .loaded = 1, .watch = OverlapGridWatch},
    {"speedtree cells", .watch = PerfSpeedTreeWatch},
    {"render job copies", .watch = RenderJobCopiesWatch}, /* from the start too: the render jobs run from the first frame */
    {"render version rehash", .watch = RenderVersionRehashWatch},
    {"scatter cameras", .watch = PerfScatterCamerasWatch},
    {"tree limits", .watch = TreeLimitsWatch},
    {"span rescue", .watch = SpanRescueInstall},
    {"mod channel", .loaded = 1, .watch = FeatureChannel},
    {"hooks by name", .watch = FnHooksTick},
    {"abilities", .loaded = 1, .watch = FeatureAbilities},

    {"corpse freeze", .tick = PerfCorpseFreezeTick},
    {"heap trim", .tick = HeapTrimTick},
    {"armory hold", .tick = ArmoryHoldTick},
    {"enemy density", .tick = EnemyDensityTick}, /* HELLFORGE_PERF_DENSITY only */
    {"copied unit names", .tick = CopyUnitNamesTick},

    {"worn parts", .forget = WnForget},
    {"movers", .forget = MvForget},
    {"turrets", .forget = TrForget},
    {"status effects", .forget = SeModForget},
    {"loadout boxes", .forget = LbForget},
    {"item traits", .forget = ItForget},
    {"level shape", .forget = LsForget},
    {"supply rack", .forget = SrForget},
    {"ai orders", .forget = AiModForget},
    {"world calls", .forget = WcForget},
    {"boss missions", .tick = BossMissionsTick, .forget = BossForget},
    {"mod options", .forget = OptionsForget},
    {"game-thread callbacks", .forget = TicksForget},
    {"listeners", .forget = ListenersForget},
    {"actions", .forget = ActionsForget},
    {"shot rules", .forget = ActRulesForget},
    {"rpc listeners", .forget = RpcForget},

    {"load callbacks", .stop = CallbacksForget},
    {"overlay", .stop = OverlayForget},
    {"hooks by name", .stop = FnHooksForget},

    {"field edits", .leave = EditsForget},
    {"definitions", .leave = DefinitionsForget},
    {"row copies", .leave = RowCopiesForget},
    {"live extras", .leave = ExtrasForget},
    {"enemy rosters", .leave = EnemyRostersForget},
    {"network types", .leave = NetForget},
    {"passives", .leave = PassivesForget},
};
#define FEATURES (sizeof kFeatures / sizeof kFeatures[0])

static void FeaturesWatch(void)
{
    const int loaded = g_fired[HF_EVENT_GAME_LOADED] != 0;
    for (size_t i = 0; i < FEATURES; i++) if (kFeatures[i].watch != NULL && (loaded || !kFeatures[i].loaded)) kFeatures[i].watch();
}

static void FeaturesTick(float dt)
{
    g_featureDt = dt;
    for (size_t i = 0; i < FEATURES; i++) if (kFeatures[i].tick != NULL) kFeatures[i].tick();
}

static void FeaturesForget(const HfMod* mod) { for (size_t i = 0; i < FEATURES; i++) if (kFeatures[i].forget != NULL) kFeatures[i].forget(mod); }
static void FeaturesStop(const HfMod* mod) { for (size_t i = 0; i < FEATURES; i++) if (kFeatures[i].stop != NULL) kFeatures[i].stop(mod); }
static void FeaturesLeave(const HfMod* mod) { for (size_t i = 0; i < FEATURES; i++) if (kFeatures[i].leave != NULL) kFeatures[i].leave(mod); }
