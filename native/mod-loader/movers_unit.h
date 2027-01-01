/* A mover's definition as the loader keeps it, and everything it keeps of one unit. Included by movers.c. */
#ifndef MOVERS_UNIT_H
#define MOVERS_UNIT_H

typedef struct MvDef { HfMod* mod; MvConf def; int ai; float arrive, slopeTan; uint32_t axles, asked, seats; int gone; struct MvDef* next; } MvDef; /* axles: HF_AXLE_ bits; asked: its mode;
 * gone: its mod was taken out; next, and next's closed seats: movers_live.c */

/* A mover's pose as the machine that moves it sends it to the others (movers_sync.c). */
typedef struct MvWire
{
    uint64_t resource;
    uint32_t entity, network; /* the sender's entity (its key) and network id (WC_NO_NETWORK: none) */
    uint8_t status, driver, driven, boosting;
    float pos[3], start[3], yaw, pitch, roll, speed, turning, grade, pad;
} MvWire;

/* How a mod set a unit down (SDK 96 entity_set_down). on: it still stands so. */
typedef struct MvSet { uint32_t on; float pose[16], balance[3], inertia[3]; } MvSet;

typedef struct MvUnit
{
    uint32_t entity, unit, def, started, status, driver;
    float pos[3], yaw, speed, turning, throttle, steer, par[4][3], parYaw, put[4];
    uint32_t written, reframed, undone, physics; /* physics: driven through its body, which undid HellForge's moves */
    double age, inputAge, sinceSolid, sinceTrace;
    uint32_t mobile[32], mobileCount, blockedLogged;
    uint32_t inside[4], insideCount; /* units it started inside (its hellpod): never a wall or ground to it */
    uint32_t podState, pod; float podWait; /* leaving that hellpod (movers_pod.c) */
    int feet;                             /* a walker whose feet find the ground (LgFeel): they pass whatever moves (LgMoves) */ 
    uint32_t lastHit; float lastHitZ; /* the last solid unit a ray stopped on (the blocked log names it) */
    float height, waterDepth, grade, climb, pitch, roll, side, strafe, lift, boost, boostLeft, targetHeight;
    uint32_t driven, boosting, wasMoving, wasBlocked, sounded;
    float engPower; uint64_t engAt; /* SDK 69: hf_engine_power as last set, and when (sound_keys.c) */
    float engEmpty; uint8_t engOurs, engTold, engAsked; /* seat empty s; HellForge started its engine; logged it; asked once this seating */
    /* hover (movers_hover.c) */
    uint32_t body, engaged, told, flParked; /* flParked: a heli on its gear, not driven since: blades stay flat */
    float lost, lastSurface, seatThrottle, seatSteer, seatLift;
    float climbWant;      /* a hover on land: the vertical speed its path ahead asks for now, m/s (HvPlan; -1e9 none) */
    float climbPush;      /* and the up push, m/s2, it counts on to keep to that path (0: none needed) */
    float planSeen[24][4]; /* raised ground HvPlan saw on its path (x, y, z, 1 while kept), until it is behind it */
    uint32_t planNext;
    float flWant, flIdle; /* a flier: the height it climbs toward, and how long nobody has flown it (movers_fly.c) */
    float flDatum;        /* a flier: the ground under it when it first sat down, where its altitude is 0 */
    float flAoa;          /* a plane: its wing's angle of attack, radians: the nose over the flight path (movers_fly.c) */
    float flPitch;        /* a helicopter: its blades' share of their pitch, 0 flat on its gear to 1 flying */
    float flThrustCut;    /* SDK 85 mover_thrust: the share of its def's thrust_max this craft has lost (0: all of it left) */
    float turnPushed;     /* rad/s its last push left it turning with (MvHeld; 0: none) */
    float flSpot[2];      /* the spot a helicopter on its gear, a hover set down or a parked walker keeps */
    float flLow;          /* a helicopter: seconds with its collective down within FL_REST of its gear */
    float pitchRate, rollRate; /* SDK 62: a walker's or driver's body tilt, settling to the ground (MvAlign) */
    uint32_t loggedDriver;
    double seatAge, sinceLog, logUntil;
    /* co-op (movers_sync.c): remote, another machine moves it and this is its copy; start, where it was first read */
    uint32_t remote, synced, peerEntity;
    uint64_t peerFrom;
    float start[3];
    double syncAge;
    MvWire sync;
    /* SDK 47 (movers_kit.c): its fixed guns and damage zones, by their slot on its mover */
    uint32_t seatsShut, seatsSeen; /* movers_seats.c: the free seats it closed, and every seat seen free */
    uint32_t kitInit, kitSeen, gunRounds[MV_KIT_SLOTS], gunBurst[MV_KIT_SLOTS], gunFiring[MV_KIT_SLOTS], gunSeated[MV_KIT_SLOTS];
    float gunWait[MV_KIT_SLOTS], znSink, znSpin, znSweep, znQuiet, znContact[MV_ZONE_SLOTS]; /* znSink, znSpin: m/s, rad/s a broken zone forces */
    uint8_t gunHeld[MV_KIT_SLOTS], gunLock[MV_KIT_SLOTS], hold; /* SDK 66: fixed_gun_lock, mover_hold */
    float gunRate[MV_KIT_SLOTS], gunSpread[MV_KIT_SLOTS]; /* gunSpread: fixed_gun_spread + 1 (0: its own) */                            /* SDK 66: fixed_gun_rate (0: the gun's own) */
    uint32_t gunRound[MV_KIT_SLOTS], gunShotSound[MV_KIT_SLOTS]; /* SDK 124 fixed_gun_set: its projectile and shot sound (0: the gun's own) */
    uint32_t gunMag[MV_KIT_SLOTS]; float gunReload[MV_KIT_SLOTS]; uint8_t gunSounding[MV_KIT_SLOTS]; /* SDK 80 */
    /* co-op (movers_kit.c "@hellforge.guns"): a joiner's trigger on the host (seconds it holds), and what a joiner last sent */
    float gunRemote[MV_KIT_SLOTS][MV_GUN_SEATS], gunSent[MV_KIT_SLOTS]; /* gunRemote: seconds a joiner's seat stays taken */
    uint8_t gunRemoteHeld[MV_KIT_SLOTS][MV_GUN_SEATS], gunSentSeat[MV_KIT_SLOTS], gunSentHeld[MV_KIT_SLOTS], gunSeat[MV_KIT_SLOTS];
    uint32_t znTold, znEver; float znToldAge; /* movers_zone_sync.c: the broken zones last told the other machines, whether any were, and when */
    int32_t znHealth[MV_ZONE_SLOTS], znHalf[MV_ZONE_SLOTS]; /* znHalf: a leg zone's damage to its shin less that to its thigh */
    /* SDK 48 (movers_view.c): mouse_steer's throttle lever, whether this machine's Helldiver drives it, and A/D */
    float seatLever, seatKeys, viewSteer, viewLift; /* viewSteer, viewLift: the view's asks, eased in */
    float seatStrafe, viewPitch; /* SDK 67: mouse_steer KEYS's A/D, and hover.nose_follow's nose-up ask, radians */
    float viewLogAge; /* SDK 61: seconds since the view's last log line */
    float viewBear, viewBearRate; /* SDK 64: the aimed point's bearing, radians, and how fast it moves (eased) */
    uint32_t viewBearOk;
    uint32_t viewAimUnit; /* the unit the crosshair's ray stopped on (0: the ground, a static object or none) */
    float flCyclic;       /* SDK 64, heli.mouse_pitch NOSE: the nose-down angle the view asks, radians (- nose up) */
    uint32_t flCyclicOn;  /* 1 while the seated driver's view sets flCyclic this update */
    float viewRest, viewFree; /* NOSE: the view's pitch the nose doesn't answer yet, radians, and how far it does, 0 .. 1 (ViewFree) */
    uint32_t seatLocal;
    /* SDK 56: a flier's thrust over its weight and vertical speed (movers_fly.c; a copy's from its climb), and its guns'
     * barrel spin and turret aim (movers_kit.c): this machine's, a joiner's wanted aim on the host, what a joiner sent */
    float flThrust, vz, vzSeen, zSeen;
    float gunSpin[MV_KIT_SLOTS], gunYaw[MV_KIT_SLOTS], gunPitch[MV_KIT_SLOTS];
    float gunRemoteYaw[MV_KIT_SLOTS][MV_GUN_SEATS], gunRemotePitch[MV_KIT_SLOTS][MV_GUN_SEATS], gunSentYaw[MV_KIT_SLOTS], gunSentPitch[MV_KIT_SLOTS];
    uint32_t zSeenOk, flAskOn; float flAsk; /* flAsk: the altitude over flDatum mover_height asked of a craft in the air */
    /* SDK 59 (movers_hover.c): a skirted hover vents past vent_tilt; holding, its brake held it still this update */
    uint32_t vented, holding;
    /* SDK 92 (movers_rest.c): how far its lift fan has run down, 0 hovering .. 1 off, and whether that was read yet;
     * empty: nobody can drive it */
    float down;
    uint32_t downRead, downTold, empty;
    /* SDK 60, wheels (movers_wheels.c): the seat's raw steer and the steer written over it, and its own counters */
    float whRaw, whOut;
    uint32_t whOutOk, whSeen, whTold, whTyreLogs, whSlipTries;
    float whSlip; double whSlipAge;  /* the front tyres' slip angle, degrees (0 unread) */
    double whTyreAge;
    float landAt[3], landAge, landWait; /* where its root was at the last landing sample, and since when (MvLanded) */
    MvSprings springs; MvSet set; MvStand stand; /* entity_set_down: the pose it keeps until it is driven (movers_rest.c RsSetDown) */
    uint32_t landOk, landTold, placed; /* placed: a mod set it down with entity_spawn (MvPlaced) */
    /* SDK 72 ride (MvRide): its root's height over pos (the ground it travels on), and the height mover_height asked
     * (negative: its def's) */
    float rideOff, rideWant;
    MvJet jet;
    MvGunLock gunLockOn[MV_KIT_SLOTS]; /* SDK 87, with what a joiner's seat locked and what a joiner last sent */
    uint32_t gunRemoteLock[MV_KIT_SLOTS][MV_GUN_SEATS], gunSentLock[MV_KIT_SLOTS];
    float znSlow, znBurn, znBurnAge; uint32_t znGunsOut; /* SDK 87: broken zones' lost speed share, fire and guns */
    MvCrash crash;                                       /* SDK 87 (movers_crash.c) */
    MvArrive arrive;                                     /* SDK 90 (movers_arrive.c) */
    MvSlung slung;                                       /* SDK 91 (movers_sling.c) */
    MvDrop drop;                                         /* SDK 93 (movers_drop.c) */
    MvDeck deck;                                         /* SDK 107 (movers_deck.c) */
    MvThrow thrown;                                      /* SDK 128 (movers_catapult.c) */
    uint32_t ownSet; float own[MV_OWN];                  /* SDK 125: what mover_set changed of its def (movers_own.c) */
} MvUnit;

#endif
