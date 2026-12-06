#include "core/CoreProfile.h"
#include "core/I18n.h"
#include "core/ScriptTemplates.h"
#include "core/SmartMetadata.h"
#include "core/SmartTypes.h"
#include "core/SqlGenerator.h"
#include "core/SqlParser.h"
#include "platform/WinPlatform.h"
#include "ui/AppWindow.h"

#include <cassert>
#include <filesystem>
#include <iostream>
#include <string>

namespace {

int RunSelfTests() {
    using namespace flux;
    std::cout << "Running FluxSAI C++ self-tests..." << std::endl;

    // 1. Metadata checks
    if (GetSourceTypes(CoreProfile::HeronCore).size() != 14) return 10;
    if (GetSourceTypes(CoreProfile::TrinityCore).size() != 11) return 11;
    if (GetEvents(CoreProfile::HeronCore).size() != 93) return 12;
    if (GetEvents(CoreProfile::TrinityCore).size() != 82) return 13;
    if (GetActionLabel(CoreProfile::HeronCore, 235) != "SET_INGAME_PHASE_ID") return 14;
    if (GetActionLabel(CoreProfile::HeronCore, 16) != "SEND_CASTCREATUREORGO") return 15;
    if (GetActionLabel(CoreProfile::TrinityCore, 16) != "SET_INGAME_PHASE_GROUP") return 16;
    if (GetActionLabel(CoreProfile::TrinityCore, 1005) != "ENTER_LFG_QUEUE") return 17;
    if (GetTargetLabel(CoreProfile::HeronCore, 128) != "RANDOM_POSITION") return 18;
    if (GetConditionTypes(CoreProfile::HeronCore).size() != 77) return 19;

    // 2. HeronCore SQL round-trip
    SmartScriptRow hc_row = CreateEmptyScriptRow(113146, 0);
    hc_row.id = 0;
    hc_row.link = 1;
    hc_row.difficulties = "1,2";
    hc_row.event_type = 89; // EVENTOBJECT_ONTRIGGER
    hc_row.event_param1 = 555;
    hc_row.action_type = 235; // SET_INGAME_PHASE_ID
    hc_row.action_param1 = 7183;
    hc_row.action_param2 = 1;
    hc_row.target_type = 7;
    hc_row.target_param4 = 42;
    hc_row.target_x = 123.5f;
    hc_row.comment = "HeronCore test's comment";

    ConditionRow hc_cond = CreateEmptyConditionRow();
    hc_cond.source_group = 1;
    hc_cond.source_entry = 113146;
    hc_cond.condition_type_or_reference = 60; // CONDITION_WORLD_QUEST
    hc_cond.condition_value1 = 44556;
    hc_cond.negative_condition = true;
    hc_cond.script_name = "HC Cond";

    std::string hc_sql = GenerateFullExportSQL(CoreProfile::HeronCore, {hc_row}, {hc_cond}, true);
    auto hc_parsed = ParseSqlScript(hc_sql, CoreProfile::HeronCore);
    if (hc_parsed.scripts.size() != 1 || hc_parsed.conditions.size() != 1) return 20;
    if (hc_parsed.scripts[0].difficulties != "1,2") return 21;
    if (hc_parsed.scripts[0].target_param4 != 42) return 22;
    if (hc_parsed.scripts[0].action_type != 235) return 23;
    if (hc_parsed.scripts[0].comment != "HeronCore test's comment") return 24;
    if (!hc_parsed.conditions[0].negative_condition || hc_parsed.conditions[0].condition_value1 != 44556) return 25;

    // 3. TrinityCore SQL round-trip
    SmartScriptRow tc_row = CreateEmptyScriptRow(66254, 0);
    tc_row.event_type = 79;
    tc_row.event_param_string = "trigger_foo";
    tc_row.action_type = 1005;
    tc_row.action_param1 = 999;
    ConditionRow tc_cond = CreateEmptyConditionRow();
    tc_cond.source_entry = 66254;
    tc_cond.error_type = 7;
    tc_cond.error_text_id = 12;

    std::string tc_sql = GenerateFullExportSQL(CoreProfile::TrinityCore, {tc_row}, {tc_cond}, false);
    auto tc_parsed = ParseSqlScript(tc_sql, CoreProfile::TrinityCore);
    if (tc_parsed.scripts.size() != 1 || tc_parsed.conditions.size() != 1) return 30;
    if (tc_parsed.scripts[0].event_param_string != "trigger_foo") return 31;
    if (tc_parsed.scripts[0].action_type != 1005) return 32;
    if (tc_parsed.conditions[0].error_type != 7 || tc_parsed.conditions[0].error_text_id != 12) return 33;

    // 4. Sample SQL file parsing check (if available)
    std::string sample_path = "E:/FluxSAI/2022_01_18_00_world_Quest_25205_The_Wolf_and_The_Kodo.sql";
    if (std::filesystem::exists(sample_path)) {
        std::string content, err;
        if (!ReadTextFileUtf8(sample_path, content, err)) return 40;
        auto parsed = ParseSqlScript(content, CoreProfile::TrinityCore);
        if (parsed.scripts.empty()) return 41;
        std::cout << "Parsed sample SQL: " << parsed.scripts.size() << " script rows, "
                  << parsed.conditions.size() << " conditions." << std::endl;
    }

    // 5. I18n, Highlight & bfa_world Templates check
    if (Tr(Lang::Hu, "coreProfile").empty()) return 50;
    if (HighlightSqlToRml(hc_sql).find("sql-kw") == std::string::npos) return 51;
    if (hc_sql.find("`Comment`") == std::string::npos) return 52;
    const auto& builtins = GetBuiltinTemplates();
    if (builtins.size() != 21) return 53;
    if (builtins[0].usage_count < builtins[1].usage_count) return 54;
    std::vector<SmartScriptRow> tpl_rows;
    std::vector<ConditionRow> tpl_conds;
    InstantiateTemplate(builtins[8], CoreProfile::HeronCore, 90001, tpl_rows, tpl_conds);
    if (tpl_rows.empty() || tpl_rows[0].entryorguid != 90001) return 55;
    AppendTemplateToScript(builtins[17], CoreProfile::HeronCore, 90001, 0, tpl_rows, tpl_conds);
    if (tpl_rows.size() < 8) return 56;

    std::cout << "All self-tests PASSED!" << std::endl;
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    bool self_test = false;
    bool smoke_test = false;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--self-test") self_test = true;
        else if (arg == "--smoke-test") smoke_test = true;
    }

    if (self_test || smoke_test) {
        flux::AttachParentConsoleForCli();
    }

    if (self_test) {
        return RunSelfTests();
    }

    flux::AppWindow app;
    return app.Run(smoke_test);
}
