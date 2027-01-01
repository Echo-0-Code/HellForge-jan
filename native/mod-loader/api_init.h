/* The SDK's table of functions, handed to every mod. */
static void ApiInit(void)
{
    g_api = (HfApi){HF_MOD_SDK_VERSION, sizeof(HfApi), ApiLog, ApiBuildId, ApiModId, ApiModFolder, ApiOn, ApiModuleBase, ApiFindPatternLive, ApiMemoryRead, ApiModWrite, ApiModWriteU32If, ApiHook,
        ApiNetworkFieldType, ApiSetNetworkFieldBits, ApiComponentRecord, ApiAddWeapon, ApiWeaponEntity, ApiAddProjectile, ApiProjectileRow, ApiAddDamage, ApiDamageRow, ApiResourceHash,
        ApiAddStratagem, ApiStratagemRow, ApiAddEntity, ApiAddBehaviour, ApiAddDifficulty, ApiDifficultyRow, ApiRegisterEntity, ApiCopyField, ApiSetField, ApiSetTag, ApiMount, ApiRecord, ApiFind,
        ApiEditEntity, ApiSetLive, ApiGetLive, ApiSetPassives, ApiGetPassives, ApiOnGameThread, ApiLoadPackage, ApiLastLog, ApiLogsFolder, ApiGetStat, ApiSession, ApiSubscribe, ApiGameState,
        ApiContent, ApiAddAbility, ApiAddStratagemCategory, ApiSetStat, ApiCopyRow, ApiMods, ApiHeal, ApiHealLimb, ApiInjure, ActLimbState, ApiApplyStatus, ApiAddVelocity, ApiResupply,
        ApiSpawnExplosion, ApiSpawnProjectile, ApiCreditToPlayer, ApiFreezeTimer, ApiSpawnPelican, ApiModifyShots, ApiHoming, ApiStopShots, ApiNotice, ApiHookEx, ApiCodeMatches, ApiReadCode,
        ApiSyncState, ApiSyncMod, ApiSyncAnswer, ApiStatsSource, ApiBrowseState, ApiBrowseLobby, ApiBrowseAsk, ApiFunction, ApiHookFunction, ApiGlobal, ApiSetStatus, ApiIsAuthority,
        ApiEntityOfNetwork, ApiSend, ApiShareSet, ApiShareGet, ApiShareRow, ApiLoadPhase, ApiUnhook, ApiAddExplosion, ApiExplosionRow, ApiAddBeam, ApiBeamRow, ApiAddArc, ApiArcRow, ApiAddAttachment,
        ApiAddEnemy, ApiAddEnemySwap, ApiAddEnemySquad, ApiRpcListen, ApiRpcSend, ApiAddScreen, ApiScreenShow, ApiGenerationCapacity, ApiAddPattern, ApiUiOpen, ApiUiSet, ApiUiOn, ApiUiClose,
        ApiPlayEffect, ApiStopEffect, ApiFindEnemies, ApiArmoryWeapon, ApiAddText, ApiPlaceStratagem, ApiSetStratagemIcon, ApiPlaceModStratagem, ApiWeaponPick, ApiSetWeaponPick, ApiAddArmoryTab, ApiAddMenuTab,
        ApiLineOfSight, ApiFindProjectiles, ApiSetProjectile, ApiFactionOf, ApiSideOf, ApiFindEntities, ApiOnRender, ApiPoseJoint, ApiJointPose,
        ApiAddStatusEffect, ApiAddEffectLooks, ApiAddEffectBuildup, ApiEffectState, ApiAddOption, ApiGetOption, ApiSetOption, ApiAiObey, ApiAiOrder, ApiAiState, IT_API, MV_API, TR_API, LF_API, HG_API, LB_API, MV_RAIL_API, PF_API, MV_KIT_API, ApiViewPose, TIPS_API, OPTIONS_API, VIS_API, ApiItemPick, ApiSetItemPick, MV_HOLD_API, ApiFixedGunSetRounds, MV_LEGS_API, ApiSoundKeys, ApiMoverHeight, ApiSupplyRack, ApiEntityRemove, ApiDamagePenetration, ApiEntitySpawn, ApiShieldSet, SK_API, ApiMoverClosedSeats,
        ApiAddBooster, ApiBoosterActive, ApiMoverThrust,
        ApiMoverSpeed, ApiMoverNozzles, ApiMoverHoverThrust, ApiMoverNose, ApiFixedGunSpread, ApiAddMoverCrash,
        ApiMoverEject, ApiEjectState, ApiMoverBorder, ApiBorderState, ApiMoverSeatArc, ApiSeatArcState, ApiGetPing, ApiAddFlyIn, SL_API, DR_API, WN_API, JP_API,
        ApiProviderRegister, ApiProviderGroup, ApiProviderField, ApiProviderSubmit, ApiProviderPoll, ApiProviderReport, ApiProviderEnumChoice,
        ApiLegsPush, DK_API, ApiSetStratagemPackages, ApiSetWeaponPackage,
        ApiSpendCurrency, ApiGrantCurrency, ApiCurrencyBalance, ApiLegsTopple,
        ApiAddBossMission, ApiBossMissionTarget, ApiBossMissionTake,
        ApiLevelShape,
        ApiBossMissionGroup, ApiBossMissionCurrent, ApiBossMissionOffer, ApiBossMissionMarker,
        ApiBossMissionShape,
        ApiFixedGunSet, ApiTurretHold, ApiLegsState, ApiAiOrderEx, ApiDamageHit,
        ApiResetOptions, ApiSetEngineParameter, ApiSetWeaponPackages,
        ApiItemPickTemplate, ApiSetItemPickTemplate, ApiAddArmoryPage};
}
