#pragma once
/* Interface of features.c. One row per loader feature: when it installs itself, what it does each game update, and how it lets a
 * mod go. The loader walks the rows, so a feature is named there and nowhere else. */
typedef struct Feature
{
    const char* name;
    int loaded;                       /* watch: only once the game has loaded */
    void (*watch)(void);              /* each pass of the watch loop: installs itself, then its slow checks */
    void (*tick)(void);               /* each game update, on the game thread (FeatureDt: the update's seconds) */
    void (*forget)(const HfMod* mod); /* a mod is taken out: what it holds here. Game thread, before its unload */
    void (*stop)(const HfMod* mod);   /* the same, on the loader's thread: what may call into the mod from another one */
    void (*leave)(const HfMod* mod);  /* after its hooks are out and its unload ran: the game's data put back */
} Feature;

static void FeaturesWatch(void);
static void FeaturesTick(float dt);
static void FeaturesForget(const HfMod* mod);
static void FeaturesStop(const HfMod* mod);
static void FeaturesLeave(const HfMod* mod);
static float FeatureDt(void);
