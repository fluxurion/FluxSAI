#include "SmartMetadata.h"
#include <algorithm>
#include <cctype>
#include <sstream>
#include <unordered_map>

namespace flux {

namespace {

std::string Trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
        --end;
    }
    return s.substr(start, end - start);
}

std::string ToUpper(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return s;
}

bool StartsWith(const std::string& s, const std::string& prefix) {
    return s.size() >= prefix.size() && s.compare(0, prefix.size(), prefix) == 0;
}

std::vector<std::string> ParseParamLabels(const std::string& comment) {
    std::string trimmed = Trim(comment);
    if (trimmed.empty()) return {};
    std::string upper = ToUpper(trimmed);
    if (upper == "NONE" || StartsWith(trimmed, "WARNING") || StartsWith(trimmed, "LEGACY")) {
        return {};
    }
    if (StartsWith(trimmed, "Ashamane:") || StartsWith(trimmed, "BfaCore:")) {
        auto pos = trimmed.find(':');
        trimmed = Trim(trimmed.substr(pos + 1));
        if (trimmed.empty()) return {};
    }
    std::vector<std::string> out;
    std::stringstream ss(trimmed);
    std::string item;
    while (std::getline(ss, item, ',')) {
        item = Trim(item);
        if (!item.empty() && ToUpper(item) != "NONE") {
            out.push_back(item);
        }
    }
    return out;
}

std::string FindEnumLabel(const std::vector<EnumOption>& opts, int val) {
    for (const auto& o : opts) {
        if (o.value == val) return o.label;
    }
    return "#" + std::to_string(val);
}

const EnumOption* FindEnumOption(const std::vector<EnumOption>& opts, int val) {
    for (const auto& o : opts) {
        if (o.value == val) return &o;
    }
    return nullptr;
}

std::string FormatFloatCompact(float v) {
    std::ostringstream oss;
    oss << v;
    return oss.str();
}

} // namespace

const std::vector<EnumOption>& GetSourceTypes(CoreProfile profile) {
    static const std::vector<EnumOption> tc_types = {
        {0, "Creature", ""},
        {1, "GameObject", ""},
        {2, "AreaTrigger", ""},
        {3, "Event", ""},
        {4, "Gossip", ""},
        {5, "Quest", ""},
        {6, "Spell", ""},
        {7, "Transport", ""},
        {8, "Instance", ""},
        {9, "Timed Actionlist", ""},
        {10, "Scene", ""},
    };
    static const std::vector<EnumOption> hc_types = {
        {0, "Creature", ""},
        {1, "GameObject", ""},
        {2, "AreaTrigger", ""},
        {3, "Event", ""},
        {4, "Gossip", ""},
        {5, "Quest", ""},
        {6, "Spell", ""},
        {7, "Transport", ""},
        {8, "Instance", ""},
        {9, "Timed Actionlist", ""},
        {10, "Scene", ""},
        {11, "AreaTriggerEntity", ""},
        {12, "AreaTriggerEntityCustom", ""},
        {13, "EventObject", ""},
    };
    return profile == CoreProfile::HeronCore ? hc_types : tc_types;
}

const std::vector<EnumOption>& GetEvents(CoreProfile profile) {
    static const std::vector<EnumOption> tc_events = {
        {0, "UPDATE_IC", "InitialMin, InitialMax, RepeatMin, RepeatMax"},
        {1, "UPDATE_OOC", "InitialMin, InitialMax, RepeatMin, RepeatMax"},
        {2, "HEALT_PCT", "HPMin%, HPMax%, RepeatMin, RepeatMax"},
        {3, "MANA_PCT", "ManaMin%, ManaMax%, RepeatMin, RepeatMax"},
        {4, "AGGRO", "NONE"},
        {5, "KILL", "CooldownMin, CooldownMax, playerOnly, creatureEntry"},
        {6, "DEATH", "NONE"},
        {7, "EVADE", "NONE"},
        {8, "SPELLHIT", "SpellID, School, CooldownMin, CooldownMax"},
        {9, "RANGE", "MinDist, MaxDist, RepeatMin, RepeatMax"},
        {10, "OOC_LOS", "NoHostile, MaxDist, CooldownMin, CooldownMax"},
        {11, "RESPAWN", "type, MapId, ZoneId"},
        {12, "TARGET_HEALTH_PCT", "HPMin%, HPMax%, RepeatMin, RepeatMax"},
        {13, "VICTIM_CASTING", "RepeatMin, RepeatMax, spellid"},
        {14, "FRIENDLY_HEALTH", "HPDeficit, Radius, RepeatMin, RepeatMax"},
        {15, "FRIENDLY_IS_CC", "Radius, RepeatMin, RepeatMax"},
        {16, "FRIENDLY_MISSING_BUFF", "SpellId, Radius, RepeatMin, RepeatMax"},
        {17, "SUMMONED_UNIT", "CreatureId, CooldownMin, CooldownMax"},
        {18, "TARGET_MANA_PCT", "ManaMin%, ManaMax%, RepeatMin, RepeatMax"},
        {19, "ACCEPTED_QUEST", "QuestID"},
        {20, "REWARD_QUEST", "QuestID"},
        {21, "REACHED_HOME", "NONE"},
        {22, "RECEIVE_EMOTE", "EmoteId, CooldownMin, CooldownMax"},
        {23, "HAS_AURA", "SpellID, Stack, RepeatMin, RepeatMax"},
        {24, "TARGET_BUFFED", "SpellID, Stack, RepeatMin, RepeatMax"},
        {25, "RESET", "NONE"},
        {26, "IC_LOS", "NoHostile, MaxDist, CooldownMin, CooldownMax"},
        {27, "PASSENGER_BOARDED", "CooldownMin, CooldownMax"},
        {28, "PASSENGER_REMOVED", "CooldownMin, CooldownMax"},
        {29, "CHARMED", "onRemove (0=apply, 1=remove)"},
        {30, "CHARMED_TARGET", "NONE"},
        {31, "SPELLHIT_TARGET", "SpellID, School, CooldownMin, CooldownMax"},
        {32, "DAMAGED", "MinDmg, MaxDmg, CooldownMin, CooldownMax"},
        {33, "DAMAGED_TARGET", "MinDmg, MaxDmg, CooldownMin, CooldownMax"},
        {34, "MOVEMENTINFORM", "MovementType, PointID"},
        {35, "SUMMON_DESPAWNED", "Entry, CooldownMin, CooldownMax"},
        {36, "CORPSE_REMOVED", "NONE"},
        {37, "AI_INIT", "NONE"},
        {38, "DATA_SET", "Id, Value, CooldownMin, CooldownMax"},
        {39, "WAYPOINT_START", "PointId, pathID"},
        {40, "WAYPOINT_REACHED", "PointId, pathID"},
        {41, "TRANSPORT_ADDPLAYER", "NONE"},
        {42, "TRANSPORT_ADDCREATURE", "Entry"},
        {43, "TRANSPORT_REMOVE_PLAYER", "NONE"},
        {44, "TRANSPORT_RELOCATE", "PointId"},
        {45, "INSTANCE_PLAYER_ENTER", "Team, CooldownMin, CooldownMax"},
        {46, "AREATRIGGER_ONTRIGGER", "TriggerId"},
        {47, "QUEST_ACCEPTED", "NONE"},
        {48, "QUEST_OBJ_COPLETETION", "NONE"},
        {49, "QUEST_COMPLETION", "NONE"},
        {50, "QUEST_REWARDED", "NONE"},
        {51, "QUEST_FAIL", "NONE"},
        {52, "TEXT_OVER", "GroupId, creatureEntry"},
        {53, "RECEIVE_HEAL", "MinHeal, MaxHeal, CooldownMin, CooldownMax"},
        {54, "JUST_SUMMONED", "NONE"},
        {55, "WAYPOINT_PAUSED", "PointId, pathID"},
        {56, "WAYPOINT_RESUMED", "PointId, pathID"},
        {57, "WAYPOINT_STOPPED", "PointId, pathID"},
        {58, "WAYPOINT_ENDED", "PointId, pathID"},
        {59, "TIMED_EVENT_TRIGGERED", "id"},
        {60, "UPDATE", "InitialMin, InitialMax, RepeatMin, RepeatMax"},
        {61, "LINK", "NONE"},
        {62, "GOSSIP_SELECT", "menuID, actionID"},
        {63, "JUST_CREATED", "NONE"},
        {64, "GOSSIP_HELLO", "noReportUse (for GOs)"},
        {65, "FOLLOW_COMPLETED", "NONE"},
        {66, "DUMMY_EFFECT", "spellId, effectIndex"},
        {67, "IS_BEHIND_TARGET", "CooldownMin, CooldownMax"},
        {68, "GAME_EVENT_START", "game_event.Entry"},
        {69, "GAME_EVENT_END", "game_event.Entry"},
        {70, "GO_STATE_CHANGED", "go state"},
        {71, "GO_EVENT_INFORM", "eventId"},
        {72, "ACTION_DONE", "eventId"},
        {73, "ON_SPELLCLICK", "clicker"},
        {74, "FRIENDLY_HEALTH_PCT", "minHpPct, maxHpPct, RepeatMin, RepeatMax"},
        {75, "DISTANCE_CREATURE", "guid, entry, distance, repeat"},
        {76, "DISTANCE_GAMEOBJECT", "guid, entry, distance, repeat"},
        {77, "COUNTER_SET", "id, value, CooldownMin, CooldownMax"},
        {78, "SCENE_START", "NONE"},
        {79, "SCENE_TRIGGER", "NONE"},
        {80, "SCENE_CANCEL", "NONE"},
        {81, "SCENE_COMPLETE", "NONE"},
    };

    static const std::vector<EnumOption> hc_events = []() {
        std::vector<EnumOption> v = tc_events;
        v[2].label = "HEALTH_PCT";
        v[13].comment = "RepeatMin, RepeatMax";
        v[19].comment = "QuestID, CooldownMin, CooldownMax";
        v[46].comment = "TriggerId, CooldownMin, CooldownMax";
        v[48].label = "QUEST_OBJ_COMPLETION";
        v[62].comment = "menuID, actionID, CooldownMin, CooldownMax";
        v[64].comment = "NONE";
        v[73].comment = "CooldownMin, CooldownMax";
        v[74].comment = "minHpPct, maxHpPct, RepeatMin, RepeatMax, Radius";
        // HeronCore 82..92
        v.push_back({82, "SUMMONED_UNIT_DIES", "CreatureId, CooldownMin, CooldownMax"});
        v.push_back({83, "ON_SPELL_CAST", "SpellID, CooldownMin, CooldownMax"});
        v.push_back({84, "ON_SPELL_FAILED", "SpellID, CooldownMin, CooldownMax"});
        v.push_back({85, "ON_SPELL_START", "SpellID, CooldownMin, CooldownMax"});
        v.push_back({86, "ON_DESPAWN", "NONE"});
        v.push_back({87, "SEND_EVENT_TRIGGER", "NONE"});
        v.push_back({88, "CHECK_DIST_TO_HOME", "MaxDist, Param2, RepeatMin, RepeatMax"});
        v.push_back({89, "EVENTOBJECT_ONTRIGGER", "EventObject, CooldownMin, CooldownMax"});
        v.push_back({90, "ON_TAXIPATHTO", "TaxiPathId"});
        v.push_back({91, "EVENTOBJECT_OFFTRIGGER", "EventObject, CooldownMin, CooldownMax"});
        v.push_back({92, "ON_APPLY_OR_REMOVE_AURA", "SpellId, Mode, ApplyOrRemove(1/0), Cooldown"});
        return v;
    }();

    return profile == CoreProfile::HeronCore ? hc_events : tc_events;
}

const std::vector<EnumOption>& GetActions(CoreProfile profile) {
    static const std::vector<EnumOption> tc_actions = {
        {0, "NONE", ""},
        {1, "TALK", "groupID, duration, useTalkTarget"},
        {2, "SET_FACTION", "FactionId"},
        {3, "MORPH_TO_ENTRY_OR_MODEL", "CreatureEntry, ModelId"},
        {4, "SOUND", "SoundId, onlySelf"},
        {5, "PLAY_EMOTE", "EmoteId"},
        {6, "FAIL_QUEST", "QuestID"},
        {7, "OFFER_QUEST", "QuestID, directAdd"},
        {8, "SET_REACT_STATE", "state"},
        {9, "ACTIVATE_GOBJECT", ""},
        {10, "RANDOM_EMOTE", "EmoteId1, EmoteId2, EmoteId3, EmoteId4, EmoteId5, EmoteId6"},
        {11, "CAST", "SpellId, CastFlags, TriggeredFlags, targetsLimit"},
        {12, "SUMMON_CREATURE", "CreatureID, summonType, duration, attackInvoker, data"},
        {13, "THREAT_SINGLE_PCT", "Threat%"},
        {14, "THREAT_ALL_PCT", "Threat%"},
        {15, "CALL_AREAEXPLOREDOREVENTHAPPENS", "QuestID"},
        {16, "SET_INGAME_PHASE_GROUP", "phaseGroupId, apply"},
        {17, "SET_EMOTE_STATE", "emoteID"},
        {18, "SET_UNIT_FLAG", "Flags, Target"},
        {19, "REMOVE_UNIT_FLAG", "Flags, Target"},
        {20, "AUTO_ATTACK", "AllowAttackState"},
        {21, "ALLOW_COMBAT_MOVEMENT", "AllowCombatMovement"},
        {22, "SET_EVENT_PHASE", "Phase"},
        {23, "INC_EVENT_PHASE", "Value (negative to decrement)"},
        {24, "EVADE", ""},
        {25, "FLEE_FOR_ASSIST", "With Emote"},
        {26, "CALL_GROUPEVENTHAPPENS", "QuestID"},
        {27, "COMBAT_STOP", ""},
        {28, "REMOVEAURASFROMSPELL", "Spellid, charges"},
        {29, "FOLLOW", "Distance, Angle, EndCreatureEntry, credit, creditType"},
        {30, "RANDOM_PHASE", "PhaseId1, PhaseId2, PhaseId3, PhaseId4, PhaseId5, PhaseId6"},
        {31, "RANDOM_PHASE_RANGE", "PhaseMin, PhaseMax"},
        {32, "RESET_GOBJECT", ""},
        {33, "CALL_KILLEDMONSTER", "CreatureId"},
        {34, "SET_INST_DATA", "Field, Data, Type"},
        {35, "SET_INST_DATA64", "Field"},
        {36, "UPDATE_TEMPLATE", "Entry"},
        {37, "DIE", ""},
        {38, "SET_IN_COMBAT_WITH_ZONE", ""},
        {39, "CALL_FOR_HELP", "Radius, With Emote"},
        {40, "SET_SHEATH", "Sheath (0=unarmed, 1=melee, 2=ranged)"},
        {41, "FORCE_DESPAWN", "timer"},
        {42, "SET_INVINCIBILITY_HP_LEVEL", "MinHpValue"},
        {43, "MOUNT_TO_ENTRY_OR_MODEL", "CreatureEntry, ModelId"},
        {44, "SET_INGAME_PHASE_ID", "PhaseId, apply"},
        {45, "SET_DATA", "Field, Data"},
        {47, "SET_VISIBILITY", "on/off"},
        {48, "SET_ACTIVE", "on/off"},
        {49, "ATTACK_START", ""},
        {50, "SUMMON_GO", "GameObjectID, DespawnTime"},
        {51, "KILL_UNIT", ""},
        {52, "ACTIVATE_TAXI", "TaxiID"},
        {53, "WP_START", "run/walk, pathID, repeat, quest, despawntime, reactState"},
        {54, "WP_PAUSE", "time"},
        {55, "WP_STOP", "despawnTime, quest, fail"},
        {56, "ADD_ITEM", "itemID, count"},
        {57, "REMOVE_ITEM", "itemID, count"},
        {58, "INSTALL_AI_TEMPLATE", "AITemplateID"},
        {59, "SET_RUN", "0/1"},
        {60, "SET_DISABLE_GRAVITY", "0/1"},
        {61, "SET_SWIM", "0/1"},
        {62, "TELEPORT", "mapID"},
        {63, "SET_COUNTER", "id, value, reset"},
        {64, "STORE_TARGET_LIST", "varID"},
        {65, "WP_RESUME", ""},
        {66, "SET_ORIENTATION", ""},
        {67, "CREATE_TIMED_EVENT", "id, InitialMin, InitialMax, RepeatMin, RepeatMax, chance"},
        {68, "PLAYMOVIE", "entry"},
        {69, "MOVE_TO_POS", "PointId, transport, disablePathfinding, ContactDistance"},
        {70, "RESPAWN_TARGET", ""},
        {71, "EQUIP", "entry, slotmask, slot1, slot2, slot3"},
        {72, "CLOSE_GOSSIP", ""},
        {73, "TRIGGER_TIMED_EVENT", "id"},
        {74, "REMOVE_TIMED_EVENT", "id"},
        {75, "ADD_AURA", "spellid"},
        {76, "OVERRIDE_SCRIPT_BASE_OBJECT", "WARNING: CAN CRASH"},
        {77, "RESET_SCRIPT_BASE_OBJECT", ""},
        {78, "CALL_SCRIPT_RESET", ""},
        {79, "SET_RANGED_MOVEMENT", "Distance, angle"},
        {80, "CALL_TIMED_ACTIONLIST", "ID, stopAfterCombat, timerUpdateType"},
        {81, "SET_NPC_FLAG", "Flags"},
        {82, "ADD_NPC_FLAG", "Flags"},
        {83, "REMOVE_NPC_FLAG", "Flags"},
        {84, "SIMPLE_TALK", "groupID"},
        {85, "INVOKER_CAST", "spellID, castFlags"},
        {86, "CROSS_CAST", "spellID, castFlags, CasterTargetType, CasterParam1, CasterParam2, CasterParam3"},
        {87, "CALL_RANDOM_TIMED_ACTIONLIST", "id1, id2, id3, id4, id5, id6"},
        {88, "CALL_RANDOM_RANGE_TIMED_ACTIONLIST", "script9 id min, max"},
        {89, "RANDOM_MOVE", "maxDist"},
        {90, "SET_UNIT_FIELD_BYTES_1", "bytes, target"},
        {91, "REMOVE_UNIT_FIELD_BYTES_1", "bytes, target"},
        {92, "INTERRUPT_SPELL", ""},
        {93, "SEND_GO_CUSTOM_ANIM", "anim id"},
        {94, "SET_DYNAMIC_FLAG", "Flags"},
        {95, "ADD_DYNAMIC_FLAG", "Flags"},
        {96, "REMOVE_DYNAMIC_FLAG", "Flags"},
        {97, "JUMP_TO_POS", "speedXY, speedZ"},
        {98, "SEND_GOSSIP_MENU", "menuId, optionIndex"},
        {99, "GO_SET_LOOT_STATE", "state"},
        {100, "SEND_TARGET_TO_TARGET", "id"},
        {101, "SET_HOME_POS", ""},
        {102, "SET_HEALTH_REGEN", "0/1"},
        {103, "SET_ROOT", "off/on"},
        {104, "SET_GO_FLAG", "Flags"},
        {105, "ADD_GO_FLAG", "Flags"},
        {106, "REMOVE_GO_FLAG", "Flags"},
        {107, "SUMMON_CREATURE_GROUP", "Group, attackInvoker"},
        {108, "SET_POWER", "PowerType, newPower"},
        {109, "ADD_POWER", "PowerType, newPower"},
        {110, "REMOVE_POWER", "PowerType, newPower"},
        {111, "GAME_EVENT_STOP", "GameEventId"},
        {112, "GAME_EVENT_START", "GameEventId"},
        {113, "START_CLOSEST_WAYPOINT", "wp1, wp2, wp3, wp4, wp5, wp6"},
        {114, "MOVE_OFFSET", ""},
        {115, "RANDOM_SOUND", "soundId1, soundId2, soundId3, soundId4, soundId5, onlySelf"},
        {116, "SET_CORPSE_DELAY", "timer"},
        {117, "DISABLE_EVADE", "0/1"},
        {118, "GO_SET_GO_STATE", "state"},
        {119, "SET_CAN_FLY", "0/1"},
        {120, "REMOVE_AURAS_BY_TYPE", "type"},
        {121, "SET_SIGHT_DIST", "sightDistance"},
        {122, "FLEE", "fleeTime"},
        {123, "ADD_THREAT", "+threat, -threat"},
        {124, "LOAD_EQUIPMENT", "id"},
        {125, "TRIGGER_RANDOM_TIMED_EVENT", "id min range, id max range"},
        {126, "REMOVE_ALL_GAMEOBJECTS", ""},
        {127, "STOP_MOTION", "stopMoving, movementExpired"},
        {128, "PLAY_ANIMKIT", "id, type"},
        {129, "SCENE_PLAY", "sceneId"},
        {130, "SCENE_CANCEL", "sceneId"},
        {135, "PLAY_CINEMATIC", "reserved"},
        {136, "SET_MOVEMENT_SPEED", "movementType, speedInteger, speedFraction"},
        {137, "PLAY_SPELL_VISUAL_KIT", "spellVisualKitId, kitType, duration"},
        {138, "FORCE_COMPLETE_QUEST", "quest Id"},
        {139, "SAY", "type(0=Say, 1=Yell), broadcastTextId, duration, target"},
        {140, "GET_SCENARIO", "scenario Id"},
        {141, "COMPLETE_SCENARIO_STEP", "stepId"},
        {142, "COMPLETE_SCENARIO", "scenarioId"},
        {201, "PLAY_SPELL_VISUAL", "Ashamane: id, travelSpeed, target type variation"},
        {202, "PLAY_ORPHAN_SPELL_VISUAL", "Ashamane: id, travelSpeed, target type variation"},
        {203, "CANCEL_VISUAL", "Ashamane: VisualType, VisualId"},
        {204, "CIRCLE_PATH", "Ashamane: Radius, Clockwise, StepCount"},
        {205, "SET_OVERRIDE_ZONE_LIGHT", "Ashamane: zoneId, lightId, timer(ms)"},
        {206, "START_CONVERSATION", "Ashamane: conversationId"},
        {207, "MODIFY_THREAT", "Ashamane: increase, decrease"},
        {208, "SET_SPEED", "Ashamane: speedType, speed"},
        {209, "IGNORE_PATHFINDING", "Ashamane: 0/1"},
        {210, "SET_OVERRIDE_ZONE_MUSIC", "Ashamane: zoneId, musicId"},
        {211, "SET_POWER_TYPE", "Ashamane: Power Type"},
        {212, "SET_MAX_POWER", "Ashamane: Power Type, value"},
        {213, "ADD_FLYING_MOVEMENT_FLAG", "Ashamane: Variation"},
        {214, "REMOVE_FLYING_MOVEMENT_FLAG", "Ashamane: Variation"},
        {215, "CAST_SPELL_OFFSET", "Ashamane: SpellId, triggered(0/1)"},
        {1005, "ENTER_LFG_QUEUE", "BfaCore: DungeonID, RoleMask"},
    };

    static const std::vector<EnumOption> hc_actions = {
        {0, "NONE", ""},
        {1, "TALK", "groupID, duration, useTalkTarget"},
        {2, "SET_FACTION", "FactionId"},
        {3, "MORPH_TO_ENTRY_OR_MODEL", "CreatureEntry, ModelId"},
        {4, "SOUND", "SoundId, TextRange"},
        {5, "PLAY_EMOTE", "EmoteId"},
        {6, "FAIL_QUEST", "QuestID"},
        {7, "OFFER_QUEST", "QuestID, directAdd"},
        {8, "SET_REACT_STATE", "state, stopAttack, returnTimer"},
        {9, "ACTIVATE_GOBJECT", ""},
        {10, "RANDOM_EMOTE", "EmoteId1, EmoteId2, EmoteId3, EmoteId4, EmoteId5, EmoteId6"},
        {11, "CAST", "SpellId, CastFlags, TargetType, TargetParam1, TargetParam2, TargetParam3"},
        {12, "SUMMON_CREATURE", "CreatureID, summonType, duration, storageID, attackInvoker, phaseByTarget"},
        {13, "THREAT_SINGLE_PCT", "ThreatInc%, ThreatDec%"},
        {14, "THREAT_ALL_PCT", "ThreatInc%, ThreatDec%"},
        {15, "CALL_AREAEXPLOREDOREVENTHAPPENS", "QuestID"},
        {16, "SEND_CASTCREATUREORGO", "QuestID, SpellId"},
        {17, "SET_EMOTE_STATE", "emoteID"},
        {18, "SET_UNIT_FLAG", "Flags, Target"},
        {19, "REMOVE_UNIT_FLAG", "Flags, Target"},
        {20, "AUTO_ATTACK", "AllowAttackState"},
        {21, "ALLOW_COMBAT_MOVEMENT", "AllowCombatMovement"},
        {22, "SET_EVENT_PHASE", "Phase"},
        {23, "INC_EVENT_PHASE", "Inc, Dec"},
        {24, "EVADE", ""},
        {25, "FLEE_FOR_ASSIST", "With Emote"},
        {26, "CALL_GROUPEVENTHAPPENS", "QuestID"},
        {27, "COMBAT_STOP", ""},
        {28, "REMOVEAURASFROMSPELL", "Spellid, charges"},
        {29, "FOLLOW", "Distance, Angle, EndCreatureEntry, credit, creditType"},
        {30, "RANDOM_PHASE", "PhaseId1, PhaseId2, PhaseId3, PhaseId4, PhaseId5, PhaseId6"},
        {31, "RANDOM_PHASE_RANGE", "PhaseMin, PhaseMax"},
        {32, "RESET_GOBJECT", ""},
        {33, "CALL_KILLEDMONSTER", "CreatureId"},
        {34, "SET_INST_DATA", "Field, Data"},
        {35, "SET_INST_DATA64", "Field"},
        {36, "UPDATE_TEMPLATE", "Entry, Team"},
        {37, "DIE", ""},
        {38, "SET_IN_COMBAT_WITH_ZONE", ""},
        {39, "CALL_FOR_HELP", "Radius"},
        {40, "SET_SHEATH", "Sheath (0=unarmed, 1=melee, 2=ranged)"},
        {41, "FORCE_DESPAWN", "timer"},
        {42, "SET_INVINCIBILITY_HP_LEVEL", "MinHp, Percent"},
        {43, "MOUNT_TO_ENTRY_OR_MODEL", "CreatureEntry, ModelId"},
        {44, "SET_INGAME_PHASE_MASK", "Mask"},
        {45, "SET_DATA", "Field, Data"},
        {46, "MOVE_FORWARD", "Distance"},
        {47, "SET_VISIBILITY", "on/off"},
        {48, "SET_ACTIVE", ""},
        {49, "ATTACK_START", ""},
        {50, "SUMMON_GO", "GameObjectID, DespawnTime"},
        {51, "KILL_UNIT", ""},
        {52, "ACTIVATE_TAXI", "TaxiID"},
        {53, "WP_START", "run/walk, pathID, repeat, quest, despawntime, reactState"},
        {54, "WP_PAUSE", "time"},
        {55, "WP_STOP", "despawnTime, quest, fail"},
        {56, "ADD_ITEM", "itemID, count"},
        {57, "REMOVE_ITEM", "itemID, count"},
        {58, "INSTALL_AI_TEMPLATE", "AITemplateID, Param1, Param2, Param3, Param4, Param5"},
        {59, "SET_RUN", "0/1"},
        {60, "SET_FLY", "0/1"},
        {61, "SET_SWIM", "0/1"},
        {62, "TELEPORT", "mapID"},
        {63, "SET_COUNTER", "id, value, reset"},
        {64, "STORE_TARGET_LIST", "varID"},
        {65, "WP_RESUME", ""},
        {66, "SET_ORIENTATION", ""},
        {67, "CREATE_TIMED_EVENT", "id, InitialMin, InitialMax, RepeatMin, RepeatMax, chance"},
        {68, "PLAYMOVIE", "entry"},
        {69, "MOVE_TO_POS", "PointId"},
        {70, "RESPAWN_TARGET", "goRespawnTime"},
        {71, "EQUIP", "entry, slotmask, slot1, slot2, slot3"},
        {72, "CLOSE_GOSSIP", ""},
        {73, "TRIGGER_TIMED_EVENT", "id"},
        {74, "REMOVE_TIMED_EVENT", "id"},
        {75, "ADD_AURA", "spellid, stack"},
        {76, "OVERRIDE_SCRIPT_BASE_OBJECT", "WARNING: CAN CRASH"},
        {77, "RESET_SCRIPT_BASE_OBJECT", ""},
        {78, "CALL_SCRIPT_RESET", ""},
        {79, "SET_RANGED_MOVEMENT", "Distance, angle"},
        {80, "CALL_TIMED_ACTIONLIST", "ID, timerType"},
        {81, "SET_NPC_FLAG", "Flags"},
        {82, "ADD_NPC_FLAG", "Flags"},
        {83, "REMOVE_NPC_FLAG", "Flags"},
        {84, "SIMPLE_TALK", "groupID"},
        {85, "INVOKER_CAST", "spellID, castFlags"},
        {86, "CROSS_CAST", "spellID, castFlags, CasterTargetType, CasterParam1, CasterParam2, CasterParam3"},
        {87, "CALL_RANDOM_TIMED_ACTIONLIST", "id1, id2, id3, id4, id5, id6"},
        {88, "CALL_RANDOM_RANGE_TIMED_ACTIONLIST", "script9 id min, max"},
        {89, "RANDOM_MOVE", "maxDist"},
        {90, "SET_UNIT_FIELD_BYTES_1", "bytes, target"},
        {91, "REMOVE_UNIT_FIELD_BYTES_1", "bytes, target"},
        {92, "INTERRUPT_SPELL", "withDelayed, spellId, withInstant"},
        {93, "SEND_GO_CUSTOM_ANIM", "anim id"},
        {94, "SET_DYNAMIC_FLAG", "Flags"},
        {95, "ADD_DYNAMIC_FLAG", "Flags"},
        {96, "REMOVE_DYNAMIC_FLAG", "Flags"},
        {97, "JUMP_TO_POS", "speedXY, speedZ"},
        {98, "SEND_GOSSIP_MENU", "menuId, npcTextId"},
        {99, "GO_SET_LOOT_STATE", "state"},
        {100, "SEND_TARGET_TO_TARGET", "id"},
        {101, "SET_HOME_POS", ""},
        {102, "SET_HEALTH_REGEN", "0/1"},
        {103, "SET_ROOT", "off/on"},
        {104, "SET_GO_FLAG", "Flags"},
        {105, "ADD_GO_FLAG", "Flags"},
        {106, "REMOVE_GO_FLAG", "Flags"},
        {107, "SUMMON_CREATURE_GROUP", "Group, attackInvoker"},
        {108, "SET_POWER", "PowerType, newPower"},
        {109, "ADD_POWER", "PowerType, newPower"},
        {110, "REMOVE_POWER", "PowerType, newPower"},
        {111, "GAME_EVENT_STOP", "GameEventId"},
        {112, "GAME_EVENT_START", "GameEventId"},
        {113, "START_CLOSEST_WAYPOINT", "wp1, wp2, wp3, wp4, wp5, wp6"},
        {114, "RISE_UP", "Distance"},
        {116, "SET_CORPSE_DELAY", "timer"},
        {117, "DISABLE_EVADE", "0/1"},
        {118, "GO_SET_GO_STATE", "state"},
        {119, "SET_CAN_FLY", "0/1"},
        {120, "REMOVE_AURAS_BY_TYPE", "type"},
        {121, "SET_SIGHT_DIST", "sightDistance"},
        {122, "FLEE", "fleeTime"},
        {123, "ADD_THREAT", "+threat, -threat"},
        {124, "LOAD_EQUIPMENT", "id, force"},
        {125, "TRIGGER_RANDOM_TIMED_EVENT", "id min range, id max range"},
        {126, "REMOVE_ALL_GAMEOBJECTS", ""},
        {127, "STOP_MOTION", "stopMoving, movementExpired"},
        {128, "PLAY_ANIMKIT", "id, type"},
        // HeronCore Core Actions 200..236
        {200, "BOSS_EVADE", ""},
        {201, "BOSS_ANOUNCE", "TextId, Area, Local, IdSample"},
        {202, "MOVE_Z", "TargetX, TargetY, TargetZ, FlyMode"},
        {203, "SET_KD", "InstanceKD"},
        {204, "SET_SCENATIO_ID", "ScenarioId"},
        {205, "UPDATE_ACHIEVEMENT_CRITERIA", "Type, Misc1, Misc2, Misc3"},
        {206, "SUMMON_CONVERSATION", "ConversationId, TargetX, TargetY, TargetZ"},
        {207, "SUMMON_ADD_PLR_PERSONNAL_VISIBILE", "Visibility"},
        {208, "SUMMON_ARIATRIGGER", "AreaTriggerId, TargetX, TargetY, TargetZ, Duration"},
        {209, "JOIN_LFG", "LfgId"},
        {210, "CAST_CUSTOM", "SpellId, CastFlags, DamageMin, DamageMax, BP1, BP2"},
        {211, "CLEAR_QUEST", "QuestId1, QuestId2, QuestId3, QuestId4, QuestId5, QuestId6"},
        {212, "SUMMON_SCENE", "SceneId, Duration"},
        {213, "UNLEARN_SPELL", "SpellId1, SpellId2, SpellId3, SpellId4, SpellId5, SpellId6"},
        {214, "LEARN_SPELL", "SpellId1, SpellId2, SpellId3, SpellId4, SpellId5, SpellId6"},
        {215, "MOD_CURRENCY", "CurrencyId, Count"},
        {216, "CIRCLE_PATH", "Radius, Clockwise(0/1), StepCount"},
        {217, "SET_OVERRIDE_ZONE_LIGHT", "ZoneId, LightId, FadeTime(ms)"},
        {218, "SET_SPEED", "SpeedType, Speed"},
        {219, "IGNORE_PATHFINDING", "Ignore(0/1)"},
        {220, "SUMMON_CREATURE_IN_PERS_VISIBILITY", "CreatureId, SummonType, Duration, AttackInvoker, GetPhases, AtNpcPos"},
        {221, "START_TIMED_ACHIEVEMENT", "CriteriaId"},
        {222, "SEND_GO_VISUAL_ID", "VisualId"},
        {223, "COMPLETE_QUEST", "QuestId1, QuestId2, QuestId3, QuestId4, QuestId5, QuestId6"},
        {224, "SET_HEALTH_IN_PERCENT", "HP%"},
        {225, "MODIFY_THREAT", "Increase, Decrease"},
        {226, "SET_OVERRIDE_ZONE_MUSIC", "ZoneId, MusicId"},
        {227, "SET_POWER_TYPE", "PowerType"},
        {228, "SET_MAX_POWER", "PowerType, Value"},
        {229, "ADD_FLYING_MOVEMENT_FLAG", "Variation"},
        {230, "REMOVE_FLYING_MOVEMENT_FLAG", "Variation"},
        {231, "CAST_SPELL_OFFSET", "SpellId, Triggered(0/1)"},
        {232, "STORE_VARIABLE_DECIMAL", "VarId, Number"},
        {233, "PLAY_SPELL_VISUAL_KIT", "SpellVisualKitId, KitType, Duration"},
        {235, "SET_INGAME_PHASE_ID", "PhaseId, Apply (1=Add / 0=Remove)"},
        {236, "SET_INGAME_PHASE_GROUP", "PhaseGroupId, Apply (1=Add / 0=Remove)"},
    };

    return profile == CoreProfile::HeronCore ? hc_actions : tc_actions;
}

const std::vector<EnumOption>& GetTargets(CoreProfile profile) {
    static const std::vector<EnumOption> tc_targets = {
        {0, "NONE", "NONE"},
        {1, "SELF", "NONE"},
        {2, "VICTIM", "NONE"},
        {3, "HOSTILE_SECOND_AGGRO", "MaxDist, PlayerOnly, PowerType+1"},
        {4, "HOSTILE_LAST_AGGRO", "MaxDist, PlayerOnly, PowerType+1"},
        {5, "HOSTILE_RANDOM", "MaxDist, PlayerOnly, PowerType+1"},
        {6, "HOSTILE_RANDOM_NOT_TOP", "MaxDist, PlayerOnly, PowerType+1"},
        {7, "ACTION_INVOKER", "NONE"},
        {8, "POSITION", "NONE"},
        {9, "CREATURE_RANGE", "CreatureEntry, minDist, maxDist"},
        {10, "CREATURE_GUID", "guid, entry"},
        {11, "CREATURE_DISTANCE", "CreatureEntry, maxDist"},
        {12, "STORED", "id"},
        {13, "GAMEOBJECT_RANGE", "entry, minDist, maxDist"},
        {14, "GAMEOBJECT_GUID", "guid, entry"},
        {15, "GAMEOBJECT_DISTANCE", "entry, maxDist"},
        {16, "INVOKER_PARTY", "NONE"},
        {17, "PLAYER_RANGE", "minDist, maxDist"},
        {18, "PLAYER_DISTANCE", "maxDist"},
        {19, "CLOSEST_CREATURE", "CreatureEntry, maxDist, dead(0/1)"},
        {20, "CLOSEST_GAMEOBJECT", "entry, maxDist"},
        {21, "CLOSEST_PLAYER", "maxDist"},
        {22, "ACTION_INVOKER_VEHICLE", "NONE"},
        {23, "OWNER_OR_SUMMONER", "NONE"},
        {24, "THREAT_LIST", "maxDist"},
        {25, "CLOSEST_ENEMY", "maxDist, playerOnly"},
        {26, "CLOSEST_FRIENDLY", "maxDist, playerOnly"},
        {27, "LOOT_RECIPIENTS", "NONE"},
        {28, "FARTHEST", "maxDist, playerOnly, isInLos"},
        {29, "VEHICLE_ACCESSORY", "seat number"},
        {100, "INVOKER_SUMMON", "Ashamane: entry"},
    };

    static const std::vector<EnumOption> hc_targets = {
        {0, "NONE", "NONE"},
        {1, "SELF", "NONE"},
        {2, "VICTIM", "NONE"},
        {3, "HOSTILE_SECOND_AGGRO", "MaxDist"},
        {4, "HOSTILE_LAST_AGGRO", "MaxDist"},
        {5, "HOSTILE_RANDOM", "MaxDist"},
        {6, "HOSTILE_RANDOM_NOT_TOP", "MaxDist"},
        {7, "ACTION_INVOKER", "NONE"},
        {8, "POSITION", "MapId"},
        {9, "CREATURE_RANGE", "CreatureEntry, minDist, maxDist"},
        {10, "CREATURE_GUID", "guid, entry"},
        {11, "CREATURE_DISTANCE", "CreatureEntry, maxDist"},
        {12, "STORED", "id"},
        {13, "GAMEOBJECT_RANGE", "entry, minDist, maxDist"},
        {14, "GAMEOBJECT_GUID", "guid, entry"},
        {15, "GAMEOBJECT_DISTANCE", "entry, maxDist"},
        {16, "INVOKER_PARTY", "NONE"},
        {17, "PLAYER_RANGE", "minDist, maxDist"},
        {18, "PLAYER_DISTANCE", "maxDist, spell"},
        {19, "CLOSEST_CREATURE", "CreatureEntry, maxDist, dead(0/1)"},
        {20, "CLOSEST_GAMEOBJECT", "entry, maxDist"},
        {21, "CLOSEST_PLAYER", "maxDist"},
        {22, "ACTION_INVOKER_VEHICLE", "NONE"},
        {23, "OWNER_OR_SUMMONER", "NONE"},
        {24, "THREAT_LIST", "maxDist"},
        {25, "CLOSEST_ENEMY", "maxDist"},
        {26, "CLOSEST_FRIENDLY", "maxDist"},
        {125, "HOSTILE_RANDOM_PLAYER", "NONE"},
        {126, "HOSTILE_RANDOM_NOT_TOP_PLAYER", "NONE"},
        {127, "HOSTILE_RANDOM_AURA", "SpellId, MaxDist, TopOrNot"},
        {128, "RANDOM_POSITION", "Range, Angle(0-360), Distance"},
        {129, "TARGETUNIT", "NONE"},
    };

    return profile == CoreProfile::HeronCore ? hc_targets : tc_targets;
}

const std::vector<EnumOption>& GetEventFlags(CoreProfile profile) {
    static const std::vector<EnumOption> tc_flags = {
        {0x001, "NOT_REPEATABLE", "Event cannot repeat"},
        {0x002, "DIFFICULTY_0", "Normal"},
        {0x004, "DIFFICULTY_1", "Heroic"},
        {0x008, "DIFFICULTY_2", "Difficulty 2"},
        {0x010, "DIFFICULTY_3", "Difficulty 3"},
        {0x020, "RESERVED_5", "Reserved"},
        {0x040, "RESERVED_6", "Reserved"},
        {0x080, "DEBUG_ONLY", "Debug build only"},
        {0x100, "DONT_RESET", "No reset in OnReset()"},
        {0x200, "WHILE_CHARMED", "Occurs while charmed"},
        {0x400, "DIFFICULTY_4", "Mythic"},
        {0x800, "DIFFICULTY_5", "Mythic Keystone"},
    };
    static const std::vector<EnumOption> hc_flags = {
        {0x001, "NOT_REPEATABLE", "Event cannot repeat"},
        {0x002, "DIFFICULTY_0_DEPRECATED", "Deprecated difficulty 0"},
        {0x004, "DIFFICULTY_1_DEPRECATED", "Deprecated difficulty 1"},
        {0x008, "DIFFICULTY_2_DEPRECATED", "Deprecated difficulty 2"},
        {0x010, "DIFFICULTY_3_DEPRECATED", "Deprecated difficulty 3"},
        {0x020, "ALLOW_EVENT_IN_COMBAT", "Allow event in combat"},
        {0x040, "EVENT_NON_COMBAT", "Non-combat event"},
        {0x080, "DEBUG_ONLY", "Debug build only"},
        {0x100, "DONT_RESET", "No reset in OnReset()"},
        {0x200, "WHILE_CHARMED", "Occurs while charmed"},
    };
    return profile == CoreProfile::HeronCore ? hc_flags : tc_flags;
}

const std::vector<EnumOption>& GetConditionTypes(CoreProfile profile) {
    static const std::vector<EnumOption> tc_conds = {
        {0, "NONE", "always true"},
        {1, "AURA", "spell_id, effindex"},
        {2, "ITEM", "item_id, count, bank"},
        {3, "ITEM_EQUIPPED", "item_id"},
        {4, "ZONEID", "zone_id"},
        {5, "REPUTATION_RANK", "faction_id, rankMask"},
        {6, "TEAM", "player_team (469=Alliance, 67=Horde)"},
        {7, "SKILL", "skill_id, skill_value"},
        {8, "QUESTREWARDED", "quest_id"},
        {9, "QUESTTAKEN", "quest_id"},
        {10, "DRUNKENSTATE", "DrunkenState"},
        {11, "WORLD_STATE", "index, value"},
        {12, "ACTIVE_EVENT", "event_id"},
        {13, "INSTANCE_INFO", "entry, data, type"},
        {14, "QUEST_NONE", "quest_id"},
        {15, "CLASS", "class"},
        {16, "RACE", "race"},
        {17, "ACHIEVEMENT", "achievement_id"},
        {18, "TITLE", "title id"},
        {20, "GENDER", "gender"},
        {21, "UNIT_STATE", "unitState"},
        {22, "MAPID", "map_id"},
        {23, "AREAID", "area_id"},
        {24, "CREATURE_TYPE", "cinfo.type"},
        {25, "SPELL", "spell_id"},
        {26, "PHASEID", "phaseid"},
        {27, "LEVEL", "level, ComparisonType"},
        {28, "QUEST_COMPLETE", "quest_id"},
        {29, "NEAR_CREATURE", "creature entry, distance, dead"},
        {30, "NEAR_GAMEOBJECT", "gameobject entry, distance"},
        {31, "OBJECT_ENTRY_GUID_LEGACY", "LEGACY_TypeID, entry, guid"},
        {32, "TYPE_MASK_LEGACY", "LEGACY_TypeMask"},
        {33, "RELATION_TO", "ConditionTarget, RelationType"},
        {34, "REACTION_TO", "ConditionTarget, rankMask"},
        {35, "DISTANCE_TO", "ConditionTarget, distance, ComparisonType"},
        {36, "ALIVE", ""},
        {37, "HP_VAL", "hpVal, ComparisonType"},
        {38, "HP_PCT", "hpPct, ComparisonType"},
        {39, "REALM_ACHIEVEMENT", "achievement_id"},
        {40, "IN_WATER", ""},
        {41, "TERRAIN_SWAP", "terrainSwap"},
        {42, "STAND_STATE", "stateType, state"},
        {43, "DAILY_QUEST_DONE", "quest id"},
        {44, "CHARMED", ""},
        {45, "PET_TYPE", "mask"},
        {46, "TAXI", ""},
        {47, "QUESTSTATE", "quest_id, state_mask"},
        {48, "QUEST_OBJECTIVE_COMPLETE", "ID"},
        {49, "DIFFICULTY_ID", "Difficulty"},
        {51, "OBJECT_ENTRY_GUID", "TypeID, entry, guid"},
        {52, "TYPE_MASK", "TypeMask"},
    };

    static const std::vector<EnumOption> hc_conds = {
        {0, "NONE", "always true"},
        {1, "AURA", "spell_id, effindex, use target"},
        {2, "ITEM", "item_id, count, bank"},
        {3, "ITEM_EQUIPPED", "item_id"},
        {4, "ZONEID", "zone_id"},
        {5, "REPUTATION_RANK", "faction_id, rankMask"},
        {6, "TEAM", "player_team (469=Alliance, 67=Horde)"},
        {7, "SKILL", "skill_id, skill_value"},
        {8, "QUESTREWARDED", "quest_id"},
        {9, "QUESTTAKEN", "quest_id"},
        {10, "DRUNKENSTATE", "DrunkenState"},
        {11, "WORLD_STATE", "index, value"},
        {12, "ACTIVE_EVENT", "event_id"},
        {13, "INSTANCE_INFO", "entry, data"},
        {14, "QUEST_NONE", "quest_id"},
        {15, "CLASS", "class"},
        {16, "RACE", "race"},
        {17, "ACHIEVEMENT", "achievement_id"},
        {18, "TITLE", "title id"},
        {19, "SPAWNMASK", "spawnMask"},
        {20, "GENDER", "gender"},
        {21, "UNIT_STATE", "unitState"},
        {22, "MAPID", "map_id"},
        {23, "AREAID", "area_id"},
        {24, "CREATURE_TYPE", "cinfo.type"},
        {25, "SPELL", "spell_id"},
        {26, "PHASEID", "phaseid"},
        {27, "LEVEL", "level, ComparisonType"},
        {28, "QUEST_COMPLETE", "quest_id"},
        {29, "NEAR_CREATURE", "creature entry, distance"},
        {30, "NEAR_GAMEOBJECT", "gameobject entry, distance"},
        {31, "OBJECT_ENTRY_GUID", "TypeID, entry, guid"},
        {32, "TYPE_MASK", "TypeMask"},
        {33, "RELATION_TO", "ConditionTarget, RelationType"},
        {34, "REACTION_TO", "ConditionTarget, rankMask"},
        {35, "DISTANCE_TO", "ConditionTarget, distance, ComparisonType"},
        {36, "ALIVE", ""},
        {37, "HP_VAL", "hpVal, ComparisonType"},
        {38, "HP_PCT", "hpPct, ComparisonType"},
        {39, "AREA_EXPLORED", "AreaID"},
        {40, "SCENE_SEEN", "SceneID"},
        {41, "QUEST_OBJECTIVE_DONE", "QuestID, ObjectiveID, Count"},
        {42, "SCENE_TRIGER_EVENT", "SceneID"},
        {43, "GARRRISON_BUILDING", "BuildType, Lvl"},
        {44, "SCENARION_STEP", "ScenarioID, stepID"},
        {45, "REALM_ACHIEVEMENT", "achievement_id"},
        {46, "IN_WATER", ""},
        {47, "TERRAIN_SWAP", "terrainSwap"},
        {48, "STAND_STATE", "stateType, state"},
        {49, "CLASS_HALL_ADVANCEMENT", "talentID"},
        {50, "CURRENCY", "currency_id, countMin, countMax"},
        {51, "CRITERIA", "criteriatree_id"},
        {52, "CRITERIA_TREE", "criteriatree_id"},
        {53, "MODIFIER_TREE", "modifiertree_id"},
        {54, "ARTIFACT_LEVEL", "itemEntry, minLevel, maxLevel"},
        {55, "SPEC_ID", "specId"},
        {56, "ON_TRANSPORT", ""},
        {57, "ARTIFACT_POWER", "itemEntry, minPower, maxPower"},
        {58, "IN_RAID_OR_GROUP", "0=not in raid, isRaid, isGroup"},
        {59, "CURRENCY_ON_WEEK", "currency_id, countMin, countMax"},
        {60, "WORLD_QUEST", "QuestID"},
        {61, "HAS_POWER", "PowerType, > this, < this"},
        {62, "GAMEMASTER", ""},
        {63, "HAS_EMOTE_STATE", ""},
        {64, "IN_COMBAT", ""},
        {65, "GET_AMOUNT_STACK_AURA", "spell_id, stack"},
        {66, "TIMEWALKING", ""},
        {67, "ACOUNT_QUEST", "quest_id"},
        {68, "DAILY_QUEST_DONE", "quest_id"},
        {69, "CHARMED", ""},
        {70, "PET_TYPE", "mask"},
        {71, "TAXI", ""},
        {72, "QUESTSTATE", "quest_id, state_mask"},
        {73, "DIFFICULTY_ID", "Difficulty"},
        {74, "HAS_GROUP", ""},
        {75, "WEEKLY_QUEST_DONE", "quest"},
        {76, "REPUTATION_VALUE", "faction_id, rep_value"},
    };

    return profile == CoreProfile::HeronCore ? hc_conds : tc_conds;
}

const std::vector<EnumOption>& GetConditionSourceTypes(CoreProfile profile) {
    static const std::vector<EnumOption> tc_sources = {
        {0, "NONE", ""}, {1, "CREATURE_LOOT_TEMPLATE", ""}, {2, "DISENCHANT_LOOT_TEMPLATE", ""},
        {3, "FISHING_LOOT_TEMPLATE", ""}, {4, "GAMEOBJECT_LOOT_TEMPLATE", ""}, {5, "ITEM_LOOT_TEMPLATE", ""},
        {6, "MAIL_LOOT_TEMPLATE", ""}, {7, "MILLING_LOOT_TEMPLATE", ""}, {8, "PICKPOCKETING_LOOT_TEMPLATE", ""},
        {9, "PROSPECTING_LOOT_TEMPLATE", ""}, {10, "REFERENCE_LOOT_TEMPLATE", ""}, {11, "SKINNING_LOOT_TEMPLATE", ""},
        {12, "SPELL_LOOT_TEMPLATE", ""}, {13, "SPELL_IMPLICIT_TARGET", ""}, {14, "GOSSIP_MENU", ""},
        {15, "GOSSIP_MENU_OPTION", ""}, {16, "CREATURE_TEMPLATE_VEHICLE", ""}, {17, "SPELL", ""},
        {18, "SPELL_CLICK_EVENT", ""}, {19, "QUEST_AVAILABLE", ""}, {21, "VEHICLE_SPELL", ""},
        {22, "SMART_EVENT", ""}, {23, "NPC_VENDOR", ""}, {24, "SPELL_PROC", ""},
        {25, "TERRAIN_SWAP", ""}, {26, "PHASE", ""}, {27, "GRAVEYARD", ""}, {28, "SCRAPPING_LOOT_TEMPLATE", ""},
    };
    static const std::vector<EnumOption> hc_sources = {
        {0, "NONE", ""}, {1, "CREATURE_LOOT_TEMPLATE", ""}, {2, "DISENCHANT_LOOT_TEMPLATE", ""},
        {3, "FISHING_LOOT_TEMPLATE", ""}, {4, "GAMEOBJECT_LOOT_TEMPLATE", ""}, {5, "ITEM_LOOT_TEMPLATE", ""},
        {6, "MAIL_LOOT_TEMPLATE", ""}, {7, "MILLING_LOOT_TEMPLATE", ""}, {8, "PICKPOCKETING_LOOT_TEMPLATE", ""},
        {9, "PROSPECTING_LOOT_TEMPLATE", ""}, {10, "REFERENCE_LOOT_TEMPLATE", ""}, {11, "SKINNING_LOOT_TEMPLATE", ""},
        {12, "SPELL_LOOT_TEMPLATE", ""}, {13, "SPELL_IMPLICIT_TARGET", ""}, {14, "GOSSIP_MENU", ""},
        {15, "GOSSIP_MENU_OPTION", ""}, {16, "CREATURE_TEMPLATE_VEHICLE", ""}, {17, "SPELL", ""},
        {18, "SPELL_CLICK_EVENT", ""}, {19, "QUEST_ACCEPT", ""}, {20, "QUEST_SHOW_MARK", ""},
        {21, "VEHICLE_SPELL", ""}, {22, "SMART_EVENT", ""}, {23, "PHASE_DEFINITION", ""},
        {24, "SPELL_PROC", ""}, {25, "NPC_VENDOR", ""}, {26, "AREATRIGGER_ACTION", ""},
        {27, "BONUS_LOOT_TEMPLATE", ""}, {28, "VIGNETTE", ""}, {29, "SEAMLESS_TELEPORT", ""},
        {30, "LOOT_ITEM", ""}, {31, "WORLD_LOOT_TEMPLATE", ""}, {32, "PLAYER_CHOICE", ""},
        {33, "PLAYER_CHOICE_RESPONS", ""}, {34, "WORLD_STATE", ""}, {35, "TERRAIN_SWAP", ""},
    };
    return profile == CoreProfile::HeronCore ? hc_sources : tc_sources;
}

std::string GetEventTooltip(CoreProfile profile, int value) {
    static const std::unordered_map<int, std::string> base = {
        {0, "Triggers while in combat. InitialMin-InitialMax ms, then RepeatMin-RepeatMax ms."},
        {1, "Triggers while out of combat. InitialMin-InitialMax ms, then RepeatMin-RepeatMax ms."},
        {2, "Triggers when health is between HPMin% and HPMax%. Repeats every RepeatMin-RepeatMax ms."},
        {3, "Triggers when mana is between ManaMin% and ManaMax%. Repeats every RepeatMin-RepeatMax ms."},
        {4, "Triggers when the creature enters combat (acquires aggro). No parameters."},
        {5, "Triggers on kill. CooldownMin/Max, playerOnly (0/1), creatureEntry (0=any)."},
        {6, "Triggers when the creature dies. No parameters."},
        {7, "Triggers when the creature evades. No parameters."},
        {8, "Triggers when hit by a spell. SpellID (0=any), School mask, CooldownMin/Max."},
        {9, "Triggers when target is between MinDist and MaxDist. Repeats every RepeatMin-RepeatMax ms."},
        {10, "Triggers on Line of Sight out of combat. NoHostile (0/1/2), MaxDist, CooldownMin/Max."},
        {11, "Triggers on respawn. type (0=Any, 1=Map, 2=Area), MapId, ZoneId."},
        {12, "Triggers when target health is between HPMin% and HPMax%. RepeatMin/Max."},
        {13, "Triggers when victim is casting a spell. RepeatMin/Max."},
        {14, "Triggers when friendly unit in Radius has HP deficit >= HPDeficit."},
        {15, "Triggers when friendly unit in Radius is crowd-controlled."},
        {16, "Triggers when friendly unit in Radius is missing SpellId buff."},
        {17, "Triggers when a summoned unit appears. CreatureId (0=any), CooldownMin/Max."},
        {18, "Triggers when target mana is between ManaMin% and ManaMax%."},
        {19, "Triggers when player accepts quest QuestID (0=any)."},
        {20, "Triggers when player is rewarded for quest QuestID (0=any)."},
        {21, "Triggers when creature reaches home position."},
        {22, "Triggers when creature receives emote EmoteId."},
        {23, "Triggers when creature has aura SpellID (Stack count)."},
        {24, "Triggers when target has aura SpellID (Stack count)."},
        {25, "Triggers on reset (combat end, respawn, spawn)."},
        {26, "Triggers on Line of Sight in combat. NoHostile, MaxDist, CooldownMin/Max."},
        {27, "Triggers when a passenger boards vehicle."},
        {28, "Triggers when a passenger is removed from vehicle."},
        {29, "Triggers on charm."},
        {30, "Triggers when charmed target changes."},
        {31, "Triggers when target is hit by spell SpellID."},
        {32, "Triggers when creature takes damage between MinDmg and MaxDmg."},
        {33, "Triggers when target takes damage between MinDmg and MaxDmg."},
        {34, "Triggers on movement inform (MovementType, PointID)."},
        {35, "Triggers when summoned unit despawns."},
        {36, "Triggers when corpse is removed."},
        {37, "Triggers when AI is initialized (on spawn)."},
        {38, "Triggers when SET_DATA is called (Id, Value)."},
        {39, "Triggers when waypoint starts (PointId, pathID)."},
        {40, "Triggers when waypoint is reached (PointId, pathID)."},
        {41, "Triggers when player boards transport."},
        {42, "Triggers when creature is added to transport."},
        {43, "Triggers when player is removed from transport."},
        {44, "Triggers when transport relocates."},
        {45, "Triggers when player enters instance."},
        {46, "Triggers when AreaTrigger is activated."},
        {47, "Triggers when any quest is accepted."},
        {48, "Triggers when a quest objective is completed."},
        {49, "Triggers when a quest is completed."},
        {50, "Triggers when a quest is rewarded."},
        {51, "Triggers when a quest fails."},
        {52, "Triggers when creature_text finishes (GroupId, creatureEntry)."},
        {53, "Triggers when creature receives healing (MinHeal, MaxHeal)."},
        {54, "Triggers when creature is just summoned."},
        {55, "Triggers when waypoint pauses."},
        {56, "Triggers when waypoint resumes."},
        {57, "Triggers when waypoint stops."},
        {58, "Triggers when waypoint path ends."},
        {59, "Triggers when timed event id fires."},
        {60, "Triggers on update (IC and OOC)."},
        {61, "INTERNAL: Links events together."},
        {62, "Triggers when gossip option is selected (menuID, actionID)."},
        {63, "Triggers when creature/GO is just created."},
        {64, "Triggers on gossip hello."},
        {65, "Triggers when follow is completed."},
        {66, "Triggers on dummy spell effect (spellId, effectIndex)."},
        {67, "Triggers when creature is behind target."},
        {68, "Triggers when game event starts."},
        {69, "Triggers when game event ends."},
        {70, "Triggers when GO state changes."},
        {71, "Triggers when GO event inform fires."},
        {72, "Triggers when action is done (eventId)."},
        {73, "Triggers on spell click."},
        {74, "Triggers when friendly unit health % is in range."},
        {75, "Triggers on distance to creature (guid, entry, distance, repeat)."},
        {76, "Triggers on distance to gameobject (guid, entry, distance, repeat)."},
        {77, "Triggers when counter id reaches value."},
        {78, "Triggers when scene starts."},
        {79, "Triggers on scene trigger."},
        {80, "Triggers when scene is cancelled."},
        {81, "Triggers when scene completes."},
    };
    static const std::unordered_map<int, std::string> hc_extra = {
        {82, "HeronCore: Triggers when a summoned unit dies (CreatureId 0=any, CooldownMin/Max)."},
        {83, "HeronCore: Triggers when spell SpellID is cast (CooldownMin/Max)."},
        {84, "HeronCore: Triggers when spell SpellID fails (CooldownMin/Max)."},
        {85, "HeronCore: Triggers when spell SpellID starts casting (CooldownMin/Max)."},
        {86, "HeronCore: Triggers when the creature despawns. No parameters."},
        {87, "HeronCore: Triggers on send event trigger."},
        {88, "HeronCore: Checks distance to home position (MaxDist, Param2, RepeatMin/Max)."},
        {89, "HeronCore: Triggers when an EventObject is entered (EventObject 0=any, CooldownMin/Max)."},
        {90, "HeronCore: Triggers on taxi path to (TaxiPathId)."},
        {91, "HeronCore: Triggers when an EventObject is exited (EventObject 0=any, CooldownMin/Max)."},
        {92, "HeronCore: Triggers on aura apply or remove (SpellId, Mode, ApplyOrRemove 1/0, Cooldown)."},
    };
    if (profile == CoreProfile::HeronCore) {
        if (auto it = hc_extra.find(value); it != hc_extra.end()) return it->second;
    }
    if (auto it = base.find(value); it != base.end()) return it->second;
    return "";
}

std::string GetActionTooltip(CoreProfile profile, int value) {
    static const std::unordered_map<int, std::string> base = {
        {0, "No action. Does nothing."},
        {1, "Makes the creature say text from creature_text (groupID, duration, useTalkTarget)."},
        {2, "Sets creature faction (FactionId, or 0 for default)."},
        {3, "Morphs creature to entry (param1) or model (param2). 0 for both = demorph."},
        {4, "Plays sound (SoundId, TextRange/onlySelf)."},
        {5, "Plays emote (EmoteId)."},
        {6, "Fails quest (QuestID)."},
        {7, "Offers quest (QuestID, directAdd 0/1)."},
        {8, "Sets react state (0=Passive, 1=Defensive, 2=Aggressive, 3=Assist)."},
        {9, "Activates gameobject."},
        {10, "Plays random emote from up to 6 EmoteIds."},
        {11, "Casts a spell."},
        {12, "Summons a creature."},
        {13, "Modifies threat % on single target."},
        {14, "Modifies threat % on all targets."},
        {15, "Calls AreaExploredOrEventHappens for QuestID."},
        {17, "Sets persistent emote state (emoteID)."},
        {18, "Sets unit flags."},
        {19, "Removes unit flags."},
        {20, "Toggles auto attack (0/1)."},
        {21, "Toggles combat movement (0/1)."},
        {22, "Sets event phase."},
        {23, "Increments or decrements event phase."},
        {24, "Makes creature evade."},
        {25, "Flees for assist (With Emote 0/1)."},
        {26, "Calls GroupEventHappens for QuestID."},
        {27, "Stops combat."},
        {28, "Removes auras from Spellid (0=all)."},
        {29, "Follows target (Distance, Angle, EndCreatureEntry, credit, creditType)."},
        {30, "Picks random phase from up to 6 phase IDs."},
        {31, "Picks random phase in range (PhaseMin, PhaseMax)."},
        {32, "Resets gameobject."},
        {33, "Calls KilledMonsterCredit for CreatureId."},
        {34, "Sets instance data."},
        {35, "Sets instance data64."},
        {36, "Updates creature template."},
        {37, "Kills the creature."},
        {38, "Puts creature in combat with zone."},
        {39, "Calls for help in Radius."},
        {40, "Sets sheath state (0=unarmed, 1=melee, 2=ranged)."},
        {41, "Forces despawn after timer ms."},
        {42, "Sets invincibility HP level."},
        {43, "Mounts to creature entry or model ID."},
        {45, "Sets data (Field, Data)."},
        {47, "Sets visibility (0/1)."},
        {48, "Sets active state."},
        {49, "Starts attacking target."},
        {50, "Summons gameobject (GameObjectID, DespawnTime)."},
        {51, "Kills target unit."},
        {52, "Activates taxi path (TaxiID)."},
        {53, "Starts waypoint movement."},
        {54, "Pauses waypoint movement."},
        {55, "Stops waypoint movement."},
        {56, "Adds item to target (itemID, count)."},
        {57, "Removes item from target (itemID, count)."},
        {58, "Installs AI template."},
        {59, "Sets run mode (0/1)."},
        {61, "Sets swim mode (0/1)."},
        {62, "Teleports target to mapID using target_x/y/z/o."},
        {63, "Sets counter (id, value, reset)."},
        {64, "Stores target list (varID)."},
        {65, "Resumes waypoint movement."},
        {66, "Sets orientation to face target."},
        {67, "Creates timed event."},
        {68, "Plays movie (entry)."},
        {69, "Moves to position (PointId)."},
        {70, "Respawns target."},
        {71, "Equips creature."},
        {72, "Closes gossip menu."},
        {73, "Triggers timed event (id)."},
        {74, "Removes timed event (id)."},
        {75, "Adds aura (spellid)."},
        {76, "WARNING: CAN CRASH CORE. Overrides script base object."},
        {77, "Resets script base object."},
        {78, "Calls script reset."},
        {79, "Sets ranged movement distance and angle."},
        {80, "Calls timed actionlist (source_type=9)."},
        {81, "Sets NPC flags."},
        {82, "Adds NPC flags."},
        {83, "Removes NPC flags."},
        {84, "Simple talk (groupID, does not trigger TEXT_OVER)."},
        {85, "Invoker casts spell on target."},
        {86, "Cross cast."},
        {87, "Calls random timed actionlist."},
        {88, "Calls random range timed actionlist."},
        {89, "Random movement (maxDist)."},
        {90, "Sets unit field bytes 1."},
        {91, "Removes unit field bytes 1."},
        {92, "Interrupts spell casting."},
        {93, "Sends GO custom anim."},
        {94, "Sets dynamic flags."},
        {95, "Adds dynamic flags."},
        {96, "Removes dynamic flags."},
        {97, "Jumps to position (speedXY, speedZ)."},
        {98, "Sends gossip menu."},
        {99, "Sets gameobject loot state."},
        {100, "Sends target to target."},
        {101, "Sets home position."},
        {102, "Sets health regeneration (0/1)."},
        {103, "Roots or unroots creature (0/1)."},
        {104, "Sets GO flags."},
        {105, "Adds GO flags."},
        {106, "Removes GO flags."},
        {107, "Summons creature group."},
        {108, "Sets power."},
        {109, "Adds power."},
        {110, "Removes power."},
        {111, "Stops game event."},
        {112, "Starts game event."},
        {113, "Starts closest waypoint."},
        {115, "Plays random sound."},
        {116, "Sets corpse delay."},
        {117, "Disables evade (0/1)."},
        {118, "Sets GO state."},
        {119, "Sets can fly (0/1)."},
        {120, "Removes auras by type."},
        {121, "Sets sight distance."},
        {122, "Flees for fleeTime ms."},
        {123, "Adds/removes threat."},
        {124, "Loads equipment."},
        {125, "Triggers random timed event in range."},
        {126, "Removes all gameobjects."},
        {127, "Stops motion."},
        {128, "Plays animkit (id, type)."},
    };
    static const std::unordered_map<int, std::string> hc_extra = {
        {16, "HeronCore: Sends CastedCreatureOrGO credit (QuestID, SpellId)."},
        {44, "HeronCore: Sets legacy in-game phase mask (Mask). For PhasingHandler use action 235."},
        {46, "HeronCore: Moves forward by Distance."},
        {60, "HeronCore: Sets fly mode (0/1)."},
        {114, "HeronCore: Rises up by Distance."},
        {200, "HeronCore: Boss evade."},
        {201, "HeronCore: Boss announce (TextId, Area, Local, IdSample)."},
        {202, "HeronCore: Move Z (TargetX, TargetY, TargetZ, FlyMode)."},
        {203, "HeronCore: Set instance KD."},
        {204, "HeronCore: Set scenario ID."},
        {205, "HeronCore: Update achievement criteria (Type, Misc1, Misc2, Misc3)."},
        {206, "HeronCore: Summon conversation (ConversationId, TargetX, TargetY, TargetZ)."},
        {207, "HeronCore: Add player in personal visibility."},
        {208, "HeronCore: Summon AreaTrigger (Id, TargetX, TargetY, TargetZ, Duration)."},
        {209, "HeronCore: Join LFG (LfgId)."},
        {210, "HeronCore: Cast custom spell (SpellId, Flags, DmgMin, DmgMax, BP1, BP2)."},
        {211, "HeronCore: Clear rewarded quest(s) from player (up to 6 QuestIds)."},
        {212, "HeronCore: Summon scene (SceneId, Duration)."},
        {213, "HeronCore: Unlearn up to 6 spells from player."},
        {214, "HeronCore: Learn up to 6 spells to player."},
        {215, "HeronCore: Modify currency (CurrencyId, Count)."},
        {216, "HeronCore: Circle path movement (Radius, Clockwise 0/1, StepCount)."},
        {217, "HeronCore: Override zone light (ZoneId, LightId, FadeTime ms)."},
        {218, "HeronCore: Set movement speed (SpeedType, Speed)."},
        {219, "HeronCore: Ignore pathfinding (0/1)."},
        {220, "HeronCore: Summon creature in personal visibility."},
        {221, "HeronCore: Start timed achievement (CriteriaId)."},
        {222, "HeronCore: Send GO visual ID."},
        {223, "HeronCore: Complete up to 6 quests."},
        {224, "HeronCore: Set health in percent (HP%)."},
        {225, "HeronCore: Modify threat (Increase, Decrease)."},
        {226, "HeronCore: Override zone music (ZoneId, MusicId)."},
        {227, "HeronCore: Set power type (PowerType)."},
        {228, "HeronCore: Set max power (PowerType, Value)."},
        {229, "HeronCore: Add flying movement flag (Variation)."},
        {230, "HeronCore: Remove flying movement flag (Variation)."},
        {231, "HeronCore: Cast spell offset (SpellId, Triggered 0/1)."},
        {232, "HeronCore: Store decimal variable (VarId, Number)."},
        {233, "HeronCore: Play spell visual kit (SpellVisualKitId, KitType, Duration)."},
        {235, "HeronCore PhasingHandler: Set in-game phase ID (PhaseId, Apply 0=remove/1=add)."},
        {236, "HeronCore PhasingHandler: Set in-game phase group (PhaseGroupId, Apply 0=remove/1=add)."},
    };
    static const std::unordered_map<int, std::string> tc_extra = {
        {16, "Sets the in-game phase group (phaseGroupId, apply 0/1)."},
        {44, "Sets the in-game phase ID (PhaseId, apply 0/1)."},
        {60, "Disables gravity (0/1)."},
        {114, "Moves to an offset position."},
        {129, "Plays a scene (sceneId)."},
        {130, "Cancels a scene (sceneId)."},
        {135, "Plays a cinematic."},
        {136, "Sets movement speed (movementType, speedInteger, speedFraction)."},
        {137, "Plays a spell visual kit."},
        {138, "Forces completion of a quest."},
        {139, "Makes creature say/yell broadcastTextId."},
        {140, "Gets scenario."},
        {141, "Completes scenario step."},
        {142, "Completes full scenario."},
        {201, "Ashamane: Plays spell visual."},
        {202, "Ashamane: Plays orphan spell visual."},
        {203, "Ashamane: Cancels visual."},
        {204, "Ashamane: Circle path."},
        {205, "Ashamane: Override zone light."},
        {206, "Ashamane: Start conversation."},
        {207, "Ashamane: Modify threat."},
        {208, "Ashamane: Set speed."},
        {209, "Ashamane: Ignore pathfinding."},
        {210, "Ashamane: Override zone music."},
        {211, "Ashamane: Set power type."},
        {212, "Ashamane: Set max power."},
        {213, "Ashamane: Add flying movement flag."},
        {214, "Ashamane: Remove flying movement flag."},
        {215, "Ashamane: Cast spell offset."},
        {1005, "BfaCore: Enter LFG queue."},
    };

    const auto& extra = (profile == CoreProfile::HeronCore) ? hc_extra : tc_extra;
    if (auto it = extra.find(value); it != extra.end()) return it->second;
    if (auto it = base.find(value); it != base.end()) return it->second;
    return "";
}

std::string GetTargetTooltip(CoreProfile profile, int value) {
    static const std::unordered_map<int, std::string> base = {
        {0, "No target specified. Defaults to action invoker."},
        {1, "Targets the creature itself (self)."},
        {2, "Targets current victim (highest aggro)."},
        {3, "Targets second highest aggro unit."},
        {4, "Targets lowest aggro unit."},
        {5, "Targets random unit on threat list."},
        {6, "Targets random unit except top threat."},
        {7, "Targets unit who caused this event."},
        {8, "Targets a position using target_x/y/z/o."},
        {9, "Targets creatures in range (CreatureEntry 0=any, minDist, maxDist)."},
        {10, "Targets creature by GUID (guid, entry)."},
        {11, "Targets creatures within distance (CreatureEntry 0=any, maxDist)."},
        {12, "Targets pre-stored target list (varID)."},
        {13, "Targets gameobjects in range (entry 0=any, min, max)."},
        {14, "Targets gameobject by GUID (guid, entry)."},
        {15, "Targets gameobjects within distance (entry 0=any, maxDist)."},
        {16, "Targets invoker's party members."},
        {17, "Targets players in range (minDist, maxDist)."},
        {18, "Targets players within distance."},
        {19, "Targets closest creature (CreatureEntry 0=any, maxDist, dead 0/1)."},
        {20, "Targets closest gameobject (entry 0=any, maxDist)."},
        {21, "Targets closest player within maxDist."},
        {22, "Targets vehicle of action invoker."},
        {23, "Targets owner or summoner."},
        {24, "Targets all units on threat list within maxDist."},
        {25, "Targets closest enemy within maxDist."},
        {26, "Targets closest friendly unit within maxDist."},
        {27, "Targets loot recipients."},
        {28, "Targets farthest unit."},
        {29, "Targets vehicle accessory by seat number."},
        {100, "Ashamane: Targets invoker's summon."},
        {125, "HeronCore: Targets random player on threat list."},
        {126, "HeronCore: Targets random player except top threat."},
        {127, "HeronCore: Targets random unit with/without aura (SpellId, MaxDist, TopOrNot)."},
        {128, "HeronCore: Random position (Range, Angle 0-360, Distance)."},
        {129, "HeronCore: Target unit via GetTargetUnit()."},
    };
    (void)profile;
    if (auto it = base.find(value); it != base.end()) return it->second;
    return "";
}

std::string GetEventFlagTooltip(CoreProfile profile, int value) {
    for (const auto& f : GetEventFlags(profile)) {
        if (f.value == value) return f.comment;
    }
    return "";
}

std::string GetConditionTooltip(CoreProfile profile, int value) {
    const auto* opt = FindEnumOption(GetConditionTypes(profile), value);
    if (!opt) return "";
    if (opt->comment.empty()) return opt->label;
    return opt->label + ": " + opt->comment;
}

std::string GetSourceTypeLabel(CoreProfile profile, int source_type) {
    return FindEnumLabel(GetSourceTypes(profile), source_type);
}

std::string GetEventLabel(CoreProfile profile, int event_type) {
    return FindEnumLabel(GetEvents(profile), event_type);
}

std::string GetActionLabel(CoreProfile profile, int action_type) {
    return FindEnumLabel(GetActions(profile), action_type);
}

std::string GetTargetLabel(CoreProfile profile, int target_type) {
    return FindEnumLabel(GetTargets(profile), target_type);
}

std::string GetConditionLabel(CoreProfile profile, int cond_type) {
    return FindEnumLabel(GetConditionTypes(profile), cond_type);
}

std::vector<ParamDef> GetEventParams(CoreProfile profile, int event_type) {
    const auto* opt = FindEnumOption(GetEvents(profile), event_type);
    if (!opt) return {};
    auto labels = ParseParamLabels(opt->comment);
    std::vector<ParamDef> res;
    for (size_t i = 0; i < labels.size() && i < 5; ++i) {
        res.push_back({labels[i], static_cast<int>(i + 1)});
    }
    return res;
}

std::vector<ParamDef> GetActionParams(CoreProfile profile, int action_type) {
    const auto* opt = FindEnumOption(GetActions(profile), action_type);
    if (!opt) return {};
    auto labels = ParseParamLabels(opt->comment);
    std::vector<ParamDef> res;
    for (size_t i = 0; i < labels.size() && i < 6; ++i) {
        res.push_back({labels[i], static_cast<int>(i + 1)});
    }
    return res;
}

std::vector<ParamDef> GetTargetParams(CoreProfile profile, int target_type) {
    const auto* opt = FindEnumOption(GetTargets(profile), target_type);
    if (!opt) return {};
    auto labels = ParseParamLabels(opt->comment);
    size_t max_params = (profile == CoreProfile::HeronCore) ? 4 : 3;
    std::vector<ParamDef> res;
    for (size_t i = 0; i < labels.size() && i < max_params; ++i) {
        res.push_back({labels[i], static_cast<int>(i + 1)});
    }
    return res;
}

bool EventHasParamString(CoreProfile profile, int event_type) {
    return profile == CoreProfile::TrinityCore && event_type == 79;
}

bool TargetHasCoords(CoreProfile profile, int target_type) {
    if (target_type == 8) return true;
    if (profile == CoreProfile::HeronCore && target_type == 128) return true;
    return false;
}

ConditionTypeMeta GetConditionMeta(CoreProfile profile, int cond_type) {
    ConditionTypeMeta m;
    auto set1 = [&](const char* en, const char* hu) {
        m.has_value1 = true;
        m.value1 = {en, hu};
    };
    auto set2 = [&](const char* en, const char* hu) {
        m.has_value2 = true;
        m.value2 = {en, hu};
    };
    auto set3 = [&](const char* en, const char* hu) {
        m.has_value3 = true;
        m.value3 = {en, hu};
    };

    if (profile == CoreProfile::HeronCore) {
        switch (cond_type) {
            case 0: m.has_target = false; break;
            case 1: set1("Spell ID", "Spell ID"); set2("Effect Index", "Effekt Index"); set3("Use Target (0/1)", "Target hasznalata (0/1)"); break;
            case 2: set1("Item ID", "Targy ID"); set2("Count", "Mennyiseg"); set3("Bank (0/1)", "Bank (0/1)"); break;
            case 3: set1("Item ID", "Targy ID"); break;
            case 4: set1("Zone ID", "Zona ID"); break;
            case 5: set1("Faction ID", "Fakcio ID"); set2("Rank Mask", "Rang Maszk"); break;
            case 6: set1("Team (469=Ally, 67=Horde)", "Csapat (469=Szov, 67=Horda)"); break;
            case 7: set1("Skill ID", "Szakertelem ID"); set2("Skill Value", "Ertek"); break;
            case 8: case 9: case 14: case 28: case 60: case 67: case 68: case 75:
                set1("Quest ID", "Kuldetes ID"); break;
            case 10: set1("Drunken State", "Reszegseg"); break;
            case 11: set1("WorldState Index", "Index"); set2("Value", "Ertek"); break;
            case 12: set1("Game Event ID", "Esemeny ID"); break;
            case 13: set1("Entry", "Entry"); set2("Data", "Adat"); break;
            case 15: set1("Class Mask", "Kaszt Maszk"); break;
            case 16: set1("Race Mask", "Faj Maszk"); break;
            case 17: case 45: set1("Achievement ID", "Achievement ID"); break;
            case 18: set1("Title ID", "Cim ID"); break;
            case 19: set1("Spawn Mask", "Spawn Maszk"); break;
            case 20: set1("Gender (0=M, 1=F)", "Nem (0=F, 1=N)"); break;
            case 21: set1("Unit State", "Unit Allapot"); break;
            case 22: set1("Map ID", "Terkep ID"); break;
            case 23: set1("Area ID", "Terulet ID"); break;
            case 24: set1("Creature Type", "Creature Tipus"); break;
            case 25: set1("Spell ID", "Spell ID"); break;
            case 26: set1("Phase ID", "Fazis ID"); break;
            case 27: set1("Level", "Szint"); set2("Comparison (0-4)", "Osszehasonlitas (0-4)"); break;
            case 29: set1("Creature Entry", "Creature Entry"); set2("Distance", "Tavolsag"); break;
            case 30: set1("GameObject Entry", "GO Entry"); set2("Distance", "Tavolsag"); break;
            case 31: set1("TypeID", "TypeID"); set2("Entry", "Entry"); set3("GUID", "GUID"); break;
            case 32: set1("TypeMask", "TypeMaszk"); break;
            case 33: m.has_target = false; set1("Target (0-2)", "Target (0-2)"); set2("RelationType", "Kapcsolat"); break;
            case 34: m.has_target = false; set1("Target (0-2)", "Target (0-2)"); set2("RankMask", "Rang Maszk"); break;
            case 35: m.has_target = false; set1("Target (0-2)", "Target (0-2)"); set2("Distance", "Tavolsag"); set3("Comparison (0-4)", "Osszehasonlitas (0-4)"); break;
            case 36: case 46: case 56: case 62: case 63: case 64: case 66: case 69: case 71: case 74:
                break;
            case 37: set1("HP Value", "HP Ertek"); set2("Comparison (0-4)", "Osszehasonlitas (0-4)"); break;
            case 38: set1("HP %", "HP %"); set2("Comparison (0-4)", "Osszehasonlitas (0-4)"); break;
            case 39: set1("Area ID", "Terulet ID"); break;
            case 40: case 42: set1("Scene ID", "Scene ID"); break;
            case 41: set1("Quest ID", "Kuldetes ID"); set2("Objective ID", "Cel ID"); set3("Count", "Darab"); break;
            case 43: set1("Building Type", "Epulet Tipus"); set2("Level", "Szint"); break;
            case 44: set1("Scenario ID", "Scenario ID"); set2("Step ID", "Lepes ID"); break;
            case 47: set1("TerrainSwap", "TerrainSwap"); break;
            case 48: set1("StateType", "Allapot Tipus"); set2("State", "Allapot"); break;
            case 49: set1("Talent ID", "Talent ID"); break;
            case 50: case 59: set1("Currency ID", "Valuta ID"); set2("Min Count", "Min"); set3("Max Count", "Max"); break;
            case 51: case 52: set1("CriteriaTree ID", "CriteriaTree ID"); break;
            case 53: set1("ModifierTree ID", "ModifierTree ID"); break;
            case 54: set1("Item Entry", "Targy Entry"); set2("Min Level", "Min Szint"); set3("Max Level", "Max Szint"); break;
            case 55: set1("Spec ID", "Spec ID"); break;
            case 57: set1("Item Entry (0=any)", "Targy Entry"); set2("Min Power", "Min Power"); set3("Max Power", "Max Power"); break;
            case 58: set1("Invert (0/1)", "Invert (0/1)"); set2("IsRaid (0/1)", "Raid (0/1)"); set3("IsGroup (0/1)", "Group (0/1)"); break;
            case 61: set1("Power Type", "Power Tipus"); set2("Greater Than", "Nagyobb mint"); set3("Less Than", "Kisebb mint"); break;
            case 65: set1("Spell ID", "Spell ID"); set2("Stack Amount", "Stack"); break;
            case 70: set1("Pet Type Mask", "Pet Maszk"); break;
            case 72: set1("Quest ID", "Kuldetes ID"); set2("State Mask", "Allapot Maszk"); break;
            case 73: set1("Difficulty ID", "Nehezseg ID"); break;
            case 76: set1("Faction ID", "Fakcio ID"); set2("Reputation Value", "Hirnev Ertek"); break;
            default: set1("Value 1", "Ertek 1"); set2("Value 2", "Ertek 2"); set3("Value 3", "Ertek 3"); break;
        }
        return m;
    }

    // TrinityCore mode
    switch (cond_type) {
        case 0: m.has_target = false; break;
        case 1: set1("Spell ID", "Spell ID"); set2("Effect Index", "Effekt Index"); break;
        case 2: set1("Item ID", "Targy ID"); set2("Count", "Mennyiseg"); set3("Include Bank (0/1)", "Bank is (0/1)"); break;
        case 3: set1("Item ID", "Targy ID"); break;
        case 4: set1("Zone ID", "Zona ID"); break;
        case 5: set1("Faction ID", "Fakcio ID"); set2("Rank Mask", "Rang Maszk"); break;
        case 6: set1("Team (469=Alliance, 67=Horde)", "Csapat (469=Szov, 67=Horda)"); break;
        case 7: set1("Skill ID", "Szakertelem ID"); set2("Skill Value", "Ertek"); break;
        case 8: case 9: case 14: case 28: case 43: set1("Quest ID", "Kuldetes ID"); break;
        case 10: set1("Drunken State", "Reszegseg"); break;
        case 11: set1("Index", "Index"); set2("Value", "Ertek"); break;
        case 12: set1("Event ID", "Esemeny ID"); break;
        case 13: set1("Entry", "Entry"); set2("Data", "Adat"); set3("Type (0-3)", "Tipus (0-3)"); break;
        case 15: set1("Class", "Kaszt"); break;
        case 16: set1("Race", "Faj"); break;
        case 17: case 39: set1("Achievement ID", "Achievement ID"); break;
        case 18: set1("Title ID", "Cim ID"); break;
        case 20: set1("Gender (0=Male, 1=Female)", "Nem (0=Ferfi, 1=No)"); break;
        case 21: set1("Unit State", "Unit State"); break;
        case 22: set1("Map ID", "Terkep ID"); break;
        case 23: set1("Area ID", "Terulet ID"); break;
        case 24: set1("Creature Type", "Creature Tipus"); break;
        case 25: set1("Spell ID", "Spell ID"); break;
        case 26: set1("Phase ID", "Fazis ID"); break;
        case 27: set1("Level", "Szint"); set2("Comparison (0-4)", "Osszehasonlitas (0-4)"); break;
        case 29: set1("Creature Entry", "Creature Entry"); set2("Distance", "Tavolsag"); set3("Dead (0/1)", "Halott (0/1)"); break;
        case 30: set1("GameObject Entry", "GO Entry"); set2("Distance", "Tavolsag"); break;
        case 31: case 51: set1("Type ID", "Type ID"); set2("Entry", "Entry"); set3("GUID", "GUID"); break;
        case 32: case 52: set1("Type Mask", "Type Maszk"); break;
        case 33: m.has_target = false; set1("Condition Target (0-2)", "Target (0-2)"); set2("Relation Type", "Kapcsolat"); break;
        case 34: m.has_target = false; set1("Condition Target (0-2)", "Target (0-2)"); set2("Rank Mask", "Rang Maszk"); break;
        case 35: m.has_target = false; set1("Condition Target (0-2)", "Target (0-2)"); set2("Distance", "Tavolsag"); set3("Comparison (0-4)", "Osszehasonlitas (0-4)"); break;
        case 36: case 40: case 44: case 46: break;
        case 37: set1("HP Value", "HP Ertek"); set2("Comparison (0-4)", "Osszehasonlitas (0-4)"); break;
        case 38: set1("HP %", "HP %"); set2("Comparison (0-4)", "Osszehasonlitas (0-4)"); break;
        case 41: set1("Terrain Swap", "Terrain Swap"); break;
        case 42: set1("State Type", "Allapot Tipus"); set2("State", "Allapot"); break;
        case 45: set1("Pet Type Mask", "Pet Tipus Maszk"); break;
        case 47: set1("Quest ID", "Kuldetes ID"); set2("State Mask", "Allapot Maszk"); break;
        case 48: set1("Objective ID", "Cel ID"); break;
        case 49: set1("Difficulty ID", "Nehezseg ID"); break;
        default: set1("Value 1", "Ertek 1"); set2("Value 2", "Ertek 2"); set3("Value 3", "Ertek 3"); break;
    }
    return m;
}

std::vector<EventGroup> GroupByEvent(const std::vector<SmartScriptRow>& rows) {
    std::vector<EventGroup> groups;
    std::unordered_map<std::string, size_t> index_map;

    for (size_t i = 0; i < rows.size(); ++i) {
        const auto& r = rows[i];
        std::ostringstream key_ss;
        if (r.ui_event_id >= 0) {
            key_ss << r.ui_event_id << "-";
        }
        key_ss << static_cast<int>(r.event_type) << "-"
               << static_cast<int>(r.event_phase_mask) << "-"
               << static_cast<int>(r.event_chance) << "-"
               << r.event_flags << "-"
               << r.event_param1 << "-"
               << r.event_param2 << "-"
               << r.event_param3 << "-"
               << r.event_param4 << "-"
               << r.event_param5 << "-"
               << r.event_param_string << "-"
               << r.difficulties;
        std::string key = key_ss.str();

        auto it = index_map.find(key);
        if (it == index_map.end()) {
            EventGroup g;
            g.key = key;
            g.event_id = "ev-" + std::to_string(groups.size());
            g.event_type = r.event_type;
            g.event_phase_mask = r.event_phase_mask;
            g.event_chance = r.event_chance;
            g.event_flags = r.event_flags;
            g.event_param1 = r.event_param1;
            g.event_param2 = r.event_param2;
            g.event_param3 = r.event_param3;
            g.event_param4 = r.event_param4;
            g.event_param5 = r.event_param5;
            g.event_param_string = r.event_param_string;
            g.difficulties = r.difficulties;
            g.rows.push_back(i);
            index_map[key] = groups.size();
            groups.push_back(std::move(g));
        } else {
            groups[it->second].rows.push_back(i);
        }
    }
    return groups;
}

std::string GenerateScriptComment(CoreProfile profile, const SmartScriptRow& row) {
    std::ostringstream oss;
    oss << "When " << GetEventLabel(profile, row.event_type);

    auto ev_params = GetEventParams(profile, row.event_type);
    std::vector<std::string> ev_vals;
    for (const auto& p : ev_params) {
        uint32_t v = 0;
        if (p.index == 1) v = row.event_param1;
        else if (p.index == 2) v = row.event_param2;
        else if (p.index == 3) v = row.event_param3;
        else if (p.index == 4) v = row.event_param4;
        else if (p.index == 5) v = row.event_param5;
        if (v != 0) ev_vals.push_back(p.label + "=" + std::to_string(v));
    }
    if (!ev_vals.empty()) {
        oss << " (";
        for (size_t i = 0; i < ev_vals.size(); ++i) {
            if (i > 0) oss << ", ";
            oss << ev_vals[i];
        }
        oss << ")";
    }

    oss << " -> " << GetActionLabel(profile, row.action_type);

    auto act_params = GetActionParams(profile, row.action_type);
    std::vector<std::string> act_vals;
    for (const auto& p : act_params) {
        uint32_t v = 0;
        if (p.index == 1) v = row.action_param1;
        else if (p.index == 2) v = row.action_param2;
        else if (p.index == 3) v = row.action_param3;
        else if (p.index == 4) v = row.action_param4;
        else if (p.index == 5) v = row.action_param5;
        else if (p.index == 6) v = row.action_param6;
        if (v != 0) act_vals.push_back(p.label + "=" + std::to_string(v));
    }
    if (!act_vals.empty()) {
        oss << " (";
        for (size_t i = 0; i < act_vals.size(); ++i) {
            if (i > 0) oss << ", ";
            oss << act_vals[i];
        }
        oss << ")";
    }

    oss << " on/to " << GetTargetLabel(profile, row.target_type);
    auto tgt_params = GetTargetParams(profile, row.target_type);
    std::vector<std::string> tgt_vals;
    for (const auto& p : tgt_params) {
        uint32_t v = 0;
        if (p.index == 1) v = row.target_param1;
        else if (p.index == 2) v = row.target_param2;
        else if (p.index == 3) v = row.target_param3;
        else if (p.index == 4) v = row.target_param4;
        if (v != 0) tgt_vals.push_back(p.label + "=" + std::to_string(v));
    }
    if (!tgt_vals.empty()) {
        oss << " (";
        for (size_t i = 0; i < tgt_vals.size(); ++i) {
            if (i > 0) oss << ", ";
            oss << tgt_vals[i];
        }
        oss << ")";
    }

    if (row.target_x != 0.0f || row.target_y != 0.0f || row.target_z != 0.0f) {
        oss << " at (" << FormatFloatCompact(row.target_x) << ", "
            << FormatFloatCompact(row.target_y) << ", "
            << FormatFloatCompact(row.target_z) << ")";
    }
    if (row.event_chance != 100) {
        oss << " [" << static_cast<int>(row.event_chance) << "% chance]";
    }
    if (row.event_phase_mask > 0) {
        oss << " [phase " << static_cast<int>(row.event_phase_mask) << "]";
    }
    return oss.str();
}

std::string GenerateConditionDescription(CoreProfile profile, const ConditionRow& cond) {
    std::string neg = cond.negative_condition ? "NOT " : "";
    std::string label = GetConditionLabel(profile, cond.condition_type_or_reference);
    std::ostringstream oss;
    oss << neg << label << " (" << cond.condition_value1
        << ", " << cond.condition_value2
        << ", " << cond.condition_value3 << ")";
    if (cond.condition_target > 0) {
        oss << " (target " << static_cast<int>(cond.condition_target) << ")";
    }
    return oss.str();
}

} // namespace flux
