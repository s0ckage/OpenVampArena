#ifndef OVA_AWARD_CATALOG_H
#define OVA_AWARD_CATALOG_H
/* One GAME/CGAME/UI vocabulary. Values are server-owned; kind1 is a maximum,
 * kind0 a sum. Appending preserves wire/storage identities. No ELO fields. */
#define OVA_HOLY_ROCKET_DISTANCE 1200.0f /* provisional OVA product parameter */
#define OVA_AWARD_STATS(X) \
 X(AIR_HITS,"Airrocket hits","Valid direct airborne rocket hits",0) \
 X(AIR_1,"Air Rocket","First hit in same-enemy uninterrupted flight",0) \
 X(AIR_RAT,"Rat","Second hit in same-enemy uninterrupted flight",0) \
 X(AIR_REAPER,"Reaper","Third hit in same-enemy uninterrupted flight",0) \
 X(AIR_SLAYER,"Slayer","Fourth hit in same-enemy uninterrupted flight",0) \
 X(AIR_BEST,"Best airrocket chain","Longest same-enemy uninterrupted flight chain",1) \
 X(HOLY_SHIT,"Holy Shit","Lethal direct midair rocket at least1200 units",0) \
 X(HOLY_DISTANCE,"Holy Shit distance","Longest qualifying direct impact distance",1) \
 X(MULTI_2,"Double Kill","Second frag in first-kill window; !awardsystem for deadlines",0) \
 X(MULTI_3,"Triple Kill","Third frag with one additional second",0) \
 X(MULTI_4,"Multi Kill","Fourth frag with two additional seconds",0) \
 X(MULTI_5,"Mega Kill","Fifth frag with three additional seconds",0) \
 X(MULTI_6,"Monster Kill","Sixth frag with four additional seconds",0) \
 X(MULTI_BEST,"Best multikill","Actual maximum frags in anchored progressive window",1) \
 X(SHOT_2,"Two kills one shot","A single identified shot kills two",0) \
 X(SHOT_3,"Three kills one shot","A single identified shot kills three",0) \
 X(SHOT_4,"Four or more one shot","A single identified shot kills at least four",0) \
 X(SHOT_BEST,"Best single shot","Actual maximum kills by one shot",1) \
 X(MULTIRAIL_2,"Two-target rail","One rail damages two distinct enemies",0) \
 X(MULTIRAIL_3,"Three-target rail","One rail damages three distinct enemies",0) \
 X(MULTIRAIL_4,"Four-plus-target rail","One rail damages at least four enemies",0) \
 X(MULTIRAIL_TOTAL,"Multirail total","Rail shots damaging at least two enemies",0) \
 X(MULTIRAIL_BEST,"Best multirail","Maximum distinct valid enemies in one rail",1) \
 X(IMPRESSIVE,"Impressive","Existing two successful rail shots rule",0) \
 X(AIMBOT,"Aimbot","First ten consecutive successful rail shots",0) \
 X(RAIL_BEST,"Best rail streak","Actual successful shots without miss",1) \
 X(COMBO,"Combo Kill","Existing RatMod Rocket-Rail or LG-Rail combo",0) \
 X(AIRNADE,"Airnade","Valid grenade damage against airborne enemy",0) \
 X(DIRECT_NADE,"Direct Nade Kill","Lethal direct grenade contact",0) \
 X(MIDAIR_NADE,"Midair Nade Kill","Grenade kills an airborne enemy",0) \
 X(DIRECT_MIDAIR_NADE,"Direct Nade Midair Kill","Direct grenade kills airborne enemy",0) \
 X(MIDAIR_ROCKET,"Midair Rocket Kill","Rocket kills an airborne enemy",0) \
 X(MIDAIR_ROCKET_DISTANCE,"Midair rocket distance","Maximum valid midair rocket kill distance",1) \
 X(ROCKET_DISTANCE,"Longest Rocket Kill","Maximum launch-to-impact rocket kill distance",1) \
 X(BUTCHER,"Butcher","Shotgun kill with immediate actual gib",0) \
 X(BERSERKER,"Berserker","Confirmed gauntlet kill",0) \
 X(TELEFRAG,"Telefrag","Actual telefrag kill",0) \
 X(HERO,"Hero","Win alone against two or three enemies",0) \
 X(CLUTCH_BEST,"Best clutch","Largest valid won one-versus-many",1) \
 X(IMMORTAL,"Immortal","Win alone against four to eight enemies",0) \
 X(INTERDIMENSIONAL,"Interdimensional","Every scored team-round MVP and match MVP",0) \
 X(SPREE_5,"Killing Spree","Five frags without death",0) \
 X(SPREE_10,"Rampage","Ten frags without death",0) \
 X(SPREE_15,"Dominating","Fifteen frags without death",0) \
 X(SPREE_20,"Unstoppable","Twenty frags without death",0) \
 X(SPREE_25,"Godlike","Twenty-five frags without death",0) \
 X(SPREE_30,"Legendary","Thirty, then each additional five frags",0) \
 X(SPREE_BEST,"Best killing spree","Actual frags without death",1) \
 X(GAMES,"Games played","Completed Elimination matches with actual participation",0) \
 X(WINS,"Match wins","Completed matches won without changing teams or leaving",0) \
 X(LOSSES,"Match losses","Completed matches lost without changing teams or leaving",0) \
 X(DRAWS,"Match draws","Completed tied matches without changing teams or leaving",0) \
 X(RAGEQUITS,"Ragequits","Midgame disconnects not followed by a return before match end; not intent",0) \
 X(ROUND_MVPS,"Round MVPs","The canonical global round MVP, counted once per round",0) \
 X(MATCH_MVPS,"Match MVPs","The canonical eligible match MVP, counted once per match",0)
#define OVA_STAT_ENUM(id,name,description,kind) OVA_STAT_##id,
typedef enum { OVA_AWARD_STATS(OVA_STAT_ENUM) OVA_STAT_COUNT } ovaAwardStat_t;
#undef OVA_STAT_ENUM
extern const int ovaAwardStatKind[OVA_STAT_COUNT];
extern const char *ovaAwardStatName[OVA_STAT_COUNT];
extern const char *ovaAwardStatDescription[OVA_STAT_COUNT];
#define OVA_VOICE_REVENGE OVA_STAT_COUNT
#define OVA_VOICE_LAST_MAN (OVA_STAT_COUNT+1)
/* Compact presentation of authoritative counters, not another award ledger. */
typedef enum {
    OVA_HUD_AIR,OVA_HUD_MULTI,OVA_HUD_IMPRESSIVE,OVA_HUD_COMBO,OVA_HUD_SPREE,
    OVA_HUD_HOLY,OVA_HUD_AIMBOT,OVA_HUD_AIRNADE,OVA_HUD_BUTCHER,OVA_HUD_BERSERKER,
    OVA_HUD_TELEFRAG,OVA_HUD_HERO,OVA_HUD_IMMORTAL,OVA_HUD_INTERDIMENSIONAL,OVA_HUD_COUNT
} ovaAwardHudCounter_t;
#endif
