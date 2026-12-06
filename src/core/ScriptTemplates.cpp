#include "ScriptTemplates.h"
#include "SmartMetadata.h"
#include <algorithm>
#include <unordered_map>

namespace flux {

namespace {

SmartScriptRow MakeRow(
    uint8_t src_type,
    uint16_t id,
    uint16_t link,
    int ui_ev,
    uint8_t ev_type,
    uint32_t ep1,
    uint32_t ep2,
    uint32_t ep3,
    uint32_t ep4,
    uint16_t act_type,
    int32_t ap1,
    int32_t ap2,
    int32_t ap3,
    uint8_t tgt_type,
    const char* comment,
    uint16_t phase_mask = 0,
    uint32_t ev_flags = 0) {
    SmartScriptRow r = CreateEmptyScriptRow(0, src_type);
    r.id = id;
    r.link = link;
    r.ui_event_id = ui_ev;
    r.event_type = ev_type;
    r.event_phase_mask = phase_mask;
    r.event_chance = 100;
    r.event_flags = ev_flags;
    r.event_param1 = ep1;
    r.event_param2 = ep2;
    r.event_param3 = ep3;
    r.event_param4 = ep4;
    r.action_type = act_type;
    r.action_param1 = ap1;
    r.action_param2 = ap2;
    r.action_param3 = ap3;
    r.target_type = tgt_type;
    r.comment = comment;
    return r;
}

} // namespace

const std::vector<ScriptTemplate>& GetBuiltinTemplates() {
    static const std::vector<ScriptTemplate> templates = []() {
        std::vector<ScriptTemplate> v;

        // #1: 1,131 scripts in bfa_world
        {
            ScriptTemplate t;
            t.id = "tpl_combat_single_spell";
            t.name_en = "Combat Spell Caster (Single Spell)";
            t.name_hu = "Harci varazslo (1 Spell)";
            t.description_en = "Most common bfa_world pattern: periodically casts a spell on current victim in combat.";
            t.description_hu = "Leggyakoribb bfa_world minta: harc kozben idokozonkent varazslatot lo a celpontra.";
            t.category = "Combat";
            t.source_type = 0;
            t.usage_count = 1131;
            t.rows = {
                MakeRow(0, 0, 0, 0, 0, 2500, 5000, 9000, 14000, 11, 12345, 0, 0, 2, "On Update IC - Cast Spell on Victim")
            };
            v.push_back(std::move(t));
        }

        // #2: 442 scripts in bfa_world
        {
            ScriptTemplate t;
            t.id = "tpl_combat_dual_spell";
            t.name_en = "Dual-Spell Combat Caster";
            t.name_hu = "Ket-spelles harci NPC";
            t.description_en = "Casts two alternating combat abilities on different cooldowns against the primary victim.";
            t.description_hu = "Ket kulonbozo tamado kepesseget hasznal eltero idozitessel a celpontra.";
            t.category = "Combat";
            t.source_type = 0;
            t.usage_count = 442;
            t.rows = {
                MakeRow(0, 0, 0, 0, 0, 2000, 4000, 7000, 10000, 11, 12345, 0, 0, 2, "On Update IC - Cast Primary Spell"),
                MakeRow(0, 1, 0, 1, 0, 5000, 8000, 12000, 16000, 11, 23456, 0, 0, 2, "On Update IC - Cast Secondary Spell")
            };
            v.push_back(std::move(t));
        }

        // #3: 299 scripts in bfa_world
        {
            ScriptTemplate t;
            t.id = "tpl_combat_self_buff";
            t.name_en = "Combat Self-Buff / Defensive";
            t.name_hu = "Harci on-buff / vedekezo";
            t.description_en = "Applies a defensive shield, heal, or self-aura periodically during combat.";
            t.description_hu = "Harc kozben idokozonkent vedopajzsot vagy gyogyitast tesz magara.";
            t.category = "Combat";
            t.source_type = 0;
            t.usage_count = 299;
            t.rows = {
                MakeRow(0, 0, 0, 0, 0, 3000, 6000, 15000, 20000, 11, 12345, 0, 0, 1, "On Update IC - Cast Self Buff")
            };
            v.push_back(std::move(t));
        }

        // #4: 280 scripts in bfa_world
        {
            ScriptTemplate t;
            t.id = "tpl_go_quest_offer";
            t.name_en = "GameObject Quest Offer";
            t.name_hu = "GameObject kuldetes-ado";
            t.description_en = "Offers a quest to the interacting player when a GameObject changes state.";
            t.description_hu = "Kuldetest ajanl fel a jatekosnak, amikor a GameObject allapota megvaltozik.";
            t.category = "GameObject";
            t.source_type = 1;
            t.usage_count = 280;
            t.rows = {
                MakeRow(1, 0, 0, 0, 70, 2, 0, 0, 0, 7, 50000, 0, 0, 7, "On GO State Changed - Offer Quest to Invoker")
            };
            v.push_back(std::move(t));
        }

        // #5: 224 scripts in bfa_world
        {
            ScriptTemplate t;
            t.id = "tpl_spellhit_quest_credit";
            t.name_en = "Spellhit Quest Credit";
            t.name_hu = "Spellhit kuldetes kredit";
            t.description_en = "Grants quest kill credit to the caster when hit by a specific quest item or spell.";
            t.description_hu = "Kuldetes kreditet ad a jatekosnak, ha eltalalja egy adott quest spell.";
            t.category = "Quest";
            t.source_type = 0;
            t.usage_count = 224;
            t.rows = {
                MakeRow(0, 0, 0, 0, 8, 12345, 0, 0, 0, 33, 99999, 0, 0, 7, "On Spellhit - Give Quest Credit to Invoker")
            };
            v.push_back(std::move(t));
        }

        // #6: 190 scripts in bfa_world
        {
            ScriptTemplate t;
            t.id = "tpl_respawn_self_aura";
            t.name_en = "On Respawn Self-Aura / Buff";
            t.name_hu = "Ujraszuleteskor on-buff";
            t.description_en = "Immediately casts a permanent visual or passive aura on self upon spawn/respawn.";
            t.description_hu = "Spawnolaskor azonnal feltesz egy vizualis vagy passziv aurat magara.";
            t.category = "Combat";
            t.source_type = 0;
            t.usage_count = 190;
            t.rows = {
                MakeRow(0, 0, 0, 0, 11, 0, 0, 0, 0, 11, 12345, 2, 0, 1, "On Respawn - Cast Self Aura (Triggered)")
            };
            v.push_back(std::move(t));
        }

        // #7: 180 scripts in bfa_world
        {
            ScriptTemplate t;
            t.id = "tpl_actionlist_summon";
            t.name_en = "Timed Actionlist Summon at Pos";
            t.name_hu = "Actionlist idezes poziciora";
            t.description_en = "Timed Actionlist (source_type=9) that summons a creature at target XYZ coordinates.";
            t.description_hu = "Idozitett Actionlist (source_type=9), amely egy lenyt idez meg megadott koordinatakra.";
            t.category = "Actionlist";
            t.source_type = 9;
            t.usage_count = 180;
            {
                auto r = MakeRow(9, 0, 0, 0, 0, 1000, 1000, 0, 0, 12, 99999, 1, 30000, 8, "Actionlist - Summon Creature at Position");
                r.target_x = 0.0f;
                r.target_y = 0.0f;
                r.target_z = 0.0f;
                r.target_o = 0.0f;
                t.rows.push_back(std::move(r));
            }
            v.push_back(std::move(t));
        }

        // #8: 163 scripts in bfa_world
        {
            ScriptTemplate t;
            t.id = "tpl_idle_random_emote";
            t.name_en = "Idle Random Emote NPC";
            t.name_hu = "Nyugalmi random emote NPC";
            t.description_en = "Ambient NPC that periodically performs random emotes both in and out of combat.";
            t.description_hu = "Hangulati NPC, amely idokozonkent veletlenszeru emote-okat jatszik le.";
            t.category = "RP & Emote";
            t.source_type = 0;
            t.usage_count = 163;
            t.rows = {
                MakeRow(0, 0, 0, 0, 60, 4000, 9000, 12000, 22000, 10, 1, 5, 11, 1, "On Update - Play Random Emote")
            };
            v.push_back(std::move(t));
        }

        // #9: 140 scripts (3,275 range-stop rows in bfa_world)
        {
            ScriptTemplate t;
            t.id = "tpl_ranged_caster_mana";
            t.name_en = "Ranged Caster (Hold + Cast + Mana Phase)";
            t.name_hu = "Tavolsagi varazslo (Tavolsag + Mana fazis)";
            t.description_en = "Stops movement in ranged band, casts ranged spell, and switches to melee phase on low mana.";
            t.description_hu = "Megallitja a mozgast tavolsagon belul, varazsol, es alacsony mananal kozelharci fazisra valt.";
            t.category = "Combat";
            t.source_type = 0;
            t.usage_count = 140;
            t.rows = {
                MakeRow(0, 0, 0, 0, 4, 0, 0, 0, 0, 22, 1, 0, 0, 1, "On Aggro - Set Phase 1 (Ranged)", 0, 0),
                MakeRow(0, 1, 0, 1, 9, 0, 30, 0, 0, 21, 0, 0, 0, 1, "In Range 0-30y - Disable Combat Movement", 1, 0),
                MakeRow(0, 2, 0, 2, 9, 0, 30, 2500, 4000, 11, 12345, 0, 0, 2, "In Range 0-30y - Cast Ranged Spell", 1, 0),
                MakeRow(0, 3, 4, 3, 3, 0, 15, 1000, 1000, 22, 2, 0, 0, 1, "Mana < 15% - Set Phase 2 (Melee)", 1, 0),
                MakeRow(0, 4, 0, 3, 61, 0, 0, 0, 0, 21, 1, 0, 0, 1, "Link - Enable Combat Movement", 1, 0)
            };
            v.push_back(std::move(t));
        }

        // #10: 135 scripts (2,996 actionlist talk rows in bfa_world)
        {
            ScriptTemplate t;
            t.id = "tpl_actionlist_dialogue";
            t.name_en = "Timed Actionlist Dialogue Sequence";
            t.name_hu = "Idozitett Actionlist parbeszed";
            t.description_en = "Scripted NPC dialogue sequence using Timed Actionlist (source_type=9) with Talk lines.";
            t.description_hu = "Idozitett szovegsorozat Actionlist (source_type=9) segitsegevel.";
            t.category = "Actionlist";
            t.source_type = 9;
            t.usage_count = 135;
            t.rows = {
                MakeRow(9, 0, 0, 0, 0, 500, 500, 0, 0, 1, 0, 0, 0, 1, "Actionlist - Say Line 0"),
                MakeRow(9, 1, 0, 1, 0, 3500, 3500, 0, 0, 1, 1, 0, 0, 1, "Actionlist - Say Line 1"),
                MakeRow(9, 2, 0, 2, 0, 4000, 4000, 0, 0, 5, 1, 0, 0, 1, "Actionlist - Play Emote")
            };
            v.push_back(std::move(t));
        }

        // #11: 130 scripts (2,256 receive_emote rows in bfa_world)
        {
            ScriptTemplate t;
            t.id = "tpl_receive_emote";
            t.name_en = "Emote-Reactive NPC";
            t.name_hu = "Emote-ra reagalo NPC";
            t.description_en = "Responds with an emote when a player targets the NPC and performs a matching emote.";
            t.description_hu = "Vissza-emote-ol, amikor egy jatekos ra-emote-ol.";
            t.category = "RP & Emote";
            t.source_type = 0;
            t.usage_count = 130;
            t.rows = {
                MakeRow(0, 0, 0, 0, 22, 68, 5000, 5000, 0, 5, 68, 0, 0, 1, "On Receive Emote Cheer - Play Emote")
            };
            v.push_back(std::move(t));
        }

        // #12: 128 scripts (2,123 waypoint_reached rows in bfa_world)
        {
            ScriptTemplate t;
            t.id = "tpl_waypoint_actionlist";
            t.name_en = "Waypoint Patrol + Actionlist";
            t.name_hu = "Waypoint jaror + Actionlist";
            t.description_en = "Triggers a Timed Actionlist when reaching a specific waypoint ID along its patrol path.";
            t.description_hu = "Egy adott waypoint pont eleresekor elindit egy Timed Actionlist-et.";
            t.category = "Waypoint";
            t.source_type = 0;
            t.usage_count = 128;
            t.rows = {
                MakeRow(0, 0, 0, 0, 40, 1, 0, 0, 0, 80, 9999900, 2, 0, 1, "On Waypoint 1 Reached - Call Actionlist")
            };
            v.push_back(std::move(t));
        }

        // #13: 117 scripts in bfa_world
        {
            ScriptTemplate t;
            t.id = "tpl_random_target_caster";
            t.name_en = "Random Hostile Target Caster";
            t.name_hu = "Veletlen ellenfelre varazslo";
            t.description_en = "Casts an AoE or targeted spell against a random enemy on the threat list.";
            t.description_hu = "A threat listabol veletlenszeruen valasztott ellenfelre lo varazslatot.";
            t.category = "Combat";
            t.source_type = 0;
            t.usage_count = 117;
            t.rows = {
                MakeRow(0, 0, 0, 0, 0, 4000, 7000, 10000, 14000, 11, 12345, 0, 0, 5, "On Update IC - Cast on Random Hostile")
            };
            v.push_back(std::move(t));
        }

        // #14: 117 scripts in bfa_world
        {
            ScriptTemplate t;
            t.id = "tpl_hybrid_caster_buff";
            t.name_en = "Hybrid Caster (Attack + Self-Buff)";
            t.name_hu = "Hibrid harcos (Tamadas + On-buff)";
            t.description_en = "Combines an offensive spell on the victim with a periodic self-buff or heal.";
            t.description_hu = "Tamado varazslatot kombinal egy idoszakos on-buffal vagy gyogyitassal.";
            t.category = "Combat";
            t.source_type = 0;
            t.usage_count = 117;
            t.rows = {
                MakeRow(0, 0, 0, 0, 0, 2000, 4000, 8000, 12000, 11, 12345, 0, 0, 2, "On Update IC - Cast Attack Spell on Victim"),
                MakeRow(0, 1, 0, 1, 0, 6000, 9000, 18000, 24000, 11, 23456, 0, 0, 1, "On Update IC - Cast Self Buff")
            };
            v.push_back(std::move(t));
        }

        // #15: 115 scripts in bfa_world
        {
            ScriptTemplate t;
            t.id = "tpl_gossip_quest_credit";
            t.name_en = "Gossip Hello Quest Credit";
            t.name_hu = "Gossip beszelgetes quest kredit";
            t.description_en = "Grants quest credit immediately when a player talks to the NPC (Gossip Hello).";
            t.description_hu = "Azonnal kuldetes kreditet ad, amikor a jatekos megszolija az NPC-t.";
            t.category = "Quest";
            t.source_type = 0;
            t.usage_count = 115;
            t.rows = {
                MakeRow(0, 0, 0, 0, 64, 0, 0, 0, 0, 33, 99999, 0, 0, 7, "On Gossip Hello - Give Quest Credit to Invoker")
            };
            v.push_back(std::move(t));
        }

        // #16: 105 scripts in bfa_world
        {
            ScriptTemplate t;
            t.id = "tpl_ooc_channel";
            t.name_en = "Out-of-Combat Channel / Buff";
            t.name_hu = "Harcon kivuli csatornazas / buff";
            t.description_en = "Periodically casts a cosmetic channel or buff while out of combat.";
            t.description_hu = "Harcon kivul idokozonkent latvany-varazslatot vagy buffot hasznal.";
            t.category = "RP & Emote";
            t.source_type = 0;
            t.usage_count = 105;
            t.rows = {
                MakeRow(0, 0, 0, 0, 1, 2000, 4000, 12000, 18000, 11, 12345, 0, 0, 1, "On Update OOC - Cast Self Visual")
            };
            v.push_back(std::move(t));
        }

        // #17: 103 scripts in bfa_world
        {
            ScriptTemplate t;
            t.id = "tpl_spellhit_actionlist";
            t.name_en = "Spellhit -> Timed Actionlist";
            t.name_hu = "Spellhit -> Idozitett Actionlist";
            t.description_en = "Launches a Timed Actionlist sequence when hit by a specific spell.";
            t.description_hu = "Idozitett Actionlist szekvenciat indit, ha egy adott spell eltalalja.";
            t.category = "Quest";
            t.source_type = 0;
            t.usage_count = 103;
            t.rows = {
                MakeRow(0, 0, 0, 0, 8, 12345, 0, 0, 0, 80, 9999900, 2, 0, 1, "On Spellhit - Call Timed Actionlist")
            };
            v.push_back(std::move(t));
        }

        // #18: 99 scripts in bfa_world
        {
            ScriptTemplate t;
            t.id = "tpl_aggro_summon_talk";
            t.name_en = "Aggro Summon Adds + Talk (Linked)";
            t.name_hu = "Aggro-ra tarsak idezese + szoveg";
            t.description_en = "On Aggro, spawns companion adds and shouts a battlecry using linked rows.";
            t.description_hu = "Harc kezdetekor tarsakat idez es harci kialtast mond linkelt sorokkal.";
            t.category = "Combat";
            t.source_type = 0;
            t.usage_count = 99;
            t.rows = {
                MakeRow(0, 0, 1, 0, 4, 0, 0, 0, 0, 12, 99998, 1, 60000, 1, "On Aggro - Summon Add 1"),
                MakeRow(0, 1, 2, 0, 61, 0, 0, 0, 0, 12, 99999, 1, 60000, 1, "Link - Summon Add 2"),
                MakeRow(0, 2, 0, 0, 61, 0, 0, 0, 0, 1, 0, 0, 0, 1, "Link - Talk Line 0")
            };
            v.push_back(std::move(t));
        }

        // #19: 92 scripts in bfa_world
        {
            ScriptTemplate t;
            t.id = "tpl_triple_spell_boss";
            t.name_en = "Triple-Spell Elite / Boss Caster";
            t.name_hu = "Harom-spelles Elite / Boss";
            t.description_en = "Elite or mini-boss rotation with three staggered combat spells.";
            t.description_hu = "Elit vagy mini-boss rotacio harom eltolt idozitesu harci varazslattal.";
            t.category = "Combat";
            t.source_type = 0;
            t.usage_count = 92;
            t.rows = {
                MakeRow(0, 0, 0, 0, 0, 2000, 3500, 7000, 9500, 11, 12345, 0, 0, 2, "On Update IC - Cast Spell 1 on Victim"),
                MakeRow(0, 1, 0, 1, 0, 5000, 7500, 12000, 15000, 11, 23456, 0, 0, 5, "On Update IC - Cast Spell 2 on Random"),
                MakeRow(0, 2, 0, 2, 0, 9000, 12000, 18000, 24000, 11, 34567, 0, 0, 1, "On Update IC - Cast Self Buff / AoE")
            };
            v.push_back(std::move(t));
        }

        // #20: 85 (1,061 health_pct rows in bfa_world)
        {
            ScriptTemplate t;
            t.id = "tpl_low_hp_enrage";
            t.name_en = "Low-HP Enrage + Warning Talk";
            t.name_hu = "Alacsony HP Enrage + Figyelmeztetes";
            t.description_en = "Triggers once below 30% HP to cast an enrage/heal spell and shout a warning.";
            t.description_hu = "30% HP alatt egyszer aktivizalodik: enrage/gyogyitas + figyelmezteto szoveg.";
            t.category = "Combat";
            t.source_type = 0;
            t.usage_count = 85;
            t.rows = {
                MakeRow(0, 0, 1, 0, 2, 0, 30, 0, 0, 11, 8599, 0, 0, 1, "Health < 30% - Cast Enrage", 0, 1),
                MakeRow(0, 1, 0, 0, 61, 0, 0, 0, 0, 1, 0, 0, 0, 1, "Link - Talk Warning Line", 0, 1)
            };
            v.push_back(std::move(t));
        }

        // #21: HeronCore Phasing Action (235)
        {
            ScriptTemplate t;
            t.id = "tpl_heroncore_phase_quest";
            t.name_en = "HeronCore Phase Switch on Quest";
            t.name_hu = "HeronCore fazisvaltas kuldetesre";
            t.description_en = "Uses HeronCore Action 235 (SET_INGAME_PHASE_ID) to add a phase on Quest Reward.";
            t.description_hu = "HeronCore 235-os Actionnel (SET_INGAME_PHASE_ID) fazist kapcsol kuldetes leadasakor.";
            t.category = "Phasing";
            t.source_type = 0;
            t.usage_count = 50;
            t.rows = {
                MakeRow(0, 0, 0, 0, 20, 50000, 0, 0, 0, 235, 1000, 1, 0, 7, "On Reward Quest - Add Phase ID to Invoker")
            };
            v.push_back(std::move(t));
        }

        return v;
    }();
    return templates;
}

std::vector<ScriptTemplate> GetAllTemplatesSorted(const std::vector<ScriptTemplate>& custom_templates) {
    std::vector<ScriptTemplate> all = GetBuiltinTemplates();
    for (const auto& ct : custom_templates) {
        all.push_back(ct);
    }
    std::stable_sort(all.begin(), all.end(), [](const ScriptTemplate& a, const ScriptTemplate& b) {
        if (a.is_custom != b.is_custom) return !a.is_custom; // built-ins ranked first by usage, custom after (or high usage)
        return a.usage_count > b.usage_count;
    });
    return all;
}

void InstantiateTemplate(
    const ScriptTemplate& tmpl,
    CoreProfile profile,
    int64_t entryorguid,
    std::vector<SmartScriptRow>& out_rows,
    std::vector<ConditionRow>& out_conditions) {
    out_rows.clear();
    out_conditions.clear();

    for (size_t i = 0; i < tmpl.rows.size(); ++i) {
        SmartScriptRow r = tmpl.rows[i];
        r.entryorguid = entryorguid;
        if (r.comment.empty()) {
            r.comment = GenerateScriptComment(profile, r);
        }
        out_rows.push_back(std::move(r));
    }
    for (const auto& c : tmpl.conditions) {
        ConditionRow copy = c;
        copy.source_entry = static_cast<int32_t>(entryorguid);
        copy.source_id = tmpl.source_type;
        out_conditions.push_back(std::move(copy));
    }
}

void AppendTemplateToScript(
    const ScriptTemplate& tmpl,
    CoreProfile profile,
    int64_t entryorguid,
    uint8_t target_source_type,
    std::vector<SmartScriptRow>& io_rows,
    std::vector<ConditionRow>& io_conditions) {
    uint16_t max_id = 0;
    bool has_rows = !io_rows.empty();
    int max_ui = -1;
    for (const auto& r : io_rows) {
        if (r.id >= max_id) max_id = r.id;
        if (r.ui_event_id > max_ui) max_ui = r.ui_event_id;
    }
    uint16_t base_id = has_rows ? static_cast<uint16_t>(max_id + 1) : 0;
    int base_ui = max_ui + 1;

    std::unordered_map<uint16_t, uint16_t> id_map;
    for (size_t i = 0; i < tmpl.rows.size(); ++i) {
        id_map[tmpl.rows[i].id] = static_cast<uint16_t>(base_id + i);
    }

    int last_ui = -1;
    int ui_offset = -1;
    for (size_t i = 0; i < tmpl.rows.size(); ++i) {
        SmartScriptRow r = tmpl.rows[i];
        r.entryorguid = entryorguid;
        r.source_type = target_source_type;
        uint16_t old_id = r.id;
        r.id = id_map[old_id];
        if (r.link > 0 && id_map.count(r.link)) {
            r.link = id_map[r.link];
        } else if (r.link > 0) {
            r.link = static_cast<uint16_t>(base_id + r.link);
        }
        if (r.ui_event_id != last_ui) {
            last_ui = r.ui_event_id;
            ++ui_offset;
        }
        r.ui_event_id = base_ui + std::max(0, ui_offset);
        if (r.comment.empty()) {
            r.comment = GenerateScriptComment(profile, r);
        }
        io_rows.push_back(std::move(r));
    }

    for (const auto& c : tmpl.conditions) {
        ConditionRow copy = c;
        copy.source_entry = static_cast<int32_t>(entryorguid);
        copy.source_id = target_source_type;
        if (c.source_group > 0) {
            uint16_t old_id = static_cast<uint16_t>(c.source_group - 1);
            if (id_map.count(old_id)) {
                copy.source_group = static_cast<uint32_t>(id_map[old_id]) + 1;
            }
        }
        io_conditions.push_back(std::move(copy));
    }
}

} // namespace flux
