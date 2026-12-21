/* The functions whose arguments or results the decomp leaves to registers, as they are defined. Force-included in every
 * unit (tools/cflags.py), so that a call leaving one out is a compiler error. See docs/DEVELOPMENT.md. */
#ifndef COLO_PROTOS_H
#define COLO_PROTOS_H
/* An argument the decomp leaves to a register with no known value on the console: a reviewed list of what remains unknown. */
#define COLO_NO_VALUE 0
#ifdef __cplusplus
extern "C" {
#endif
unsigned short GSmemAlloc(unsigned long, unsigned short);
unsigned short GSmemGetHandleByPtr(void*);
void* GSmemLock(unsigned short);
void* GSmsgGetGSchar(unsigned long);
signed long _menuPop_80071398(signed long);
void cameraUpdate(unsigned long);
unsigned long charNameBiosGetHearFlag(unsigned long);
unsigned long charNameBiosSearchIndex(unsigned long);
void d2presentOpen(int);
unsigned long dbgMenuFightGetMsgSpeedToFrame(unsigned long);
void etctoolSetPokemonNakigoe(unsigned long);
void fieldCameraLoadList(unsigned long);
unsigned long fightActionCheckValid(void*);
unsigned long fightAiGetLevel(void*, unsigned long);
unsigned long fightAiGetSoubiItemOf(void*, unsigned long);
unsigned short fightAiGetUsedItem(void*, unsigned long);
unsigned long fightAiIsKaragenki(void*, void*);
void* fightFloorGetFightOutPokemonPtrRandom(unsigned long, unsigned long, unsigned long, unsigned long);
unsigned short fightGetFloorKind(void);
unsigned long fightOutPokemonCheckFightOut(void*);
void* fightOutPokemonGetNicknamePtr(void*);
void* fightOutPokemonGetPokemonPtr(void*);
unsigned long fightOutPokemonGetSoubiItemDataId(void*);
unsigned long fightOutPokemonGetSoubiItemSoubiDataId(void*);
unsigned short fightOutPokemonGetTokuseiDataId(void*);
unsigned short fightOutPokemonGetUseWazaDataId(void*);
void fightOutPokemonTokuseiCheckAppear(int);
unsigned long fightPokemonCheckValid(void*);
void* fightPokemonGetPokemonPtr(void*);
void* fightTargetGetPtrAsNowFightType(unsigned long, unsigned long);
unsigned long fightTargetGetRelativeHostSideFightTargetIdToTragetPtr(unsigned long, unsigned long);
unsigned long fightTargetGetTragetPtrToRelativeHostSideFightTargetId(unsigned long, unsigned long);
unsigned long fightTrainerAiCheckHorobinouta(void*, unsigned long, unsigned long);
signed long fightTrainerAiCheckJoutaiKieWazaHitWazaDataId(void*, unsigned long, unsigned long, unsigned long);
unsigned short fightTrainerAiCheckOumu(void*, unsigned long, unsigned long);
unsigned long fightTrainerAiCheckSawagu(void*, unsigned long, unsigned long);
unsigned long fightTrainerAiCheckSimerike(void*, unsigned long, unsigned long);
unsigned long fightTrainerAiCheckTextureZokusei(void*, unsigned long, unsigned long);
unsigned char fightTrainerAiGetAbicntPhyAtk(unsigned long, unsigned long);
signed long fightTrainerAiGetFightOutPokemonIrekaeJoutaiBadJoutaiAddsbuDataId(void*, unsigned long, unsigned long, unsigned long);
signed long fightTrainerAiGetFightPokemonIrekaeDasuTokuseiAddsubDataId(void*, unsigned long, unsigned long, unsigned long);
signed long fightTrainerAiGetFightPokemonIrekaeModosuValue(void*, unsigned long, unsigned long, unsigned long);
unsigned long fightTrainerAiIsJoutaiNormal(void*, unsigned long);
unsigned long fightTrainerAiSelectFightActionIrekae(void*, unsigned long, unsigned long, unsigned long);
signed long fightTrainerAiSelectFightActionItem(void*, unsigned long, unsigned long, unsigned long);
void* fightTrainerCheckTemotiPokemonFightEntry(void*, void*);
void* fightTrainerDataBiosGetPtr(unsigned short);
void* fightTrainerGetValidFightPokemonPtr(void*, unsigned long);
void* fightTrainerPokemonDataBiosGetPtr(unsigned short);
void fightWazaInitJoutai(void*);
void fightWazaInitLoop(void*);
unsigned long floorOpenModel(unsigned long, unsigned long);
unsigned long fn_80055E10(void);
unsigned short fn_8006A7D0(unsigned long);
signed long fn_8006AC6C(unsigned long);
unsigned long fn_8006B1D4(void);
unsigned long fn_80071344(void);
unsigned char fn_80077A5C(void*);
unsigned long fn_80089C84(signed long);
unsigned long fn_80089D74(signed long);
void fn_800D258C(void*);
float fn_800E0CA0(float);
signed long fn_800E24B0(unsigned short);
void fn_800F9210(unsigned long, unsigned long);
unsigned long fn_8010C4D4(unsigned short);
unsigned long fn_80113FB4(unsigned long);
unsigned long fn_80119F50(unsigned short);
signed long fn_80142984(unsigned short);
unsigned long fn_801656D8(unsigned long);
unsigned long fn_801662E8(unsigned long, unsigned long);
unsigned long fn_8017B1AC(void);
void fn_801B06D4(unsigned char);
unsigned long fn_801C5F6C(unsigned long, void*, float, float, float, float);
void* fn_801D1364(unsigned short, signed long);
void fn_801DA2C4(void*, float, float);
unsigned char fn_8022D084(void*);
unsigned char fn_80235714(unsigned long, unsigned long);
unsigned short fn_80237664(void*, unsigned long);
unsigned short fn_802376EC(void*, unsigned long);
unsigned long fsysEntryGetType(unsigned long);
unsigned long fsysFindLoadedArchive(unsigned long, unsigned long);
float heroCountPartyInList(void*, unsigned long, unsigned long);
unsigned long heroPokemonGetPrasle(unsigned long);
int mailAddMailbox(signed long);
void mailMainReceiveStart(signed long, signed long, signed long);
void mailMainSendAllMail(signed long, float, float);
unsigned long memcardAllocBuffer(void);
signed char menuFaceIsReady(unsigned short);
signed long menuFightPokemonSelectSub(unsigned long);
unsigned long menuGetOffScreenFlag(void);
unsigned long menuOpen(unsigned long, unsigned char);
unsigned long menuPokemonOpen(unsigned long, unsigned long, unsigned long);
unsigned long menuPokemonOpenFight(unsigned char, unsigned char, unsigned long, unsigned long);
unsigned long menuPokemonOpenItemGive(unsigned long, unsigned long, unsigned long, unsigned long);
unsigned long menuPokemonOpenItemUse(unsigned long, unsigned long, unsigned long, unsigned long);
void modelShadowRender__FP10GSgfxLayer(void*);
void* pokemonCreateSequence(void*);
void* pokemonDataBiosGetPtr(unsigned short);
unsigned short pokemonGetFaceSpriteId(void*);
void* pokemonSeikakuDataBiosGetPtr(unsigned char);
void* pokemonTokuseiDataBiosGetPtr(unsigned short);
void sndOutputMode(unsigned long);
unsigned long soundGetCurrentSubSound(void);
void soundResumeMusic(unsigned long);
unsigned long std092_getCurrentRoomID(void);
unsigned long std228_soundGetCurrentBackgroundMusic(void);
void toolentryCopyHero(void*, unsigned long, unsigned long);
unsigned long toolentryGetTrainerBicFaceResID(void*, unsigned long, unsigned long);
unsigned short toolentryTaisenGetEntryPokemonNum(void*, unsigned long, unsigned long);
unsigned long toolentryTaisenGetPokemonNum(void*, unsigned long, unsigned long);
float vecMag(void*);
void vecNormalize(void*, void*, float);
unsigned long wazaGetStatus(void*, unsigned short, unsigned short, unsigned long);
unsigned short wazaSequenceOwnerGetId(void*);
#ifdef __cplusplus
}
#endif
#endif
