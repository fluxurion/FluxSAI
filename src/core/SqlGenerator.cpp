#include "SqlGenerator.h"
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace flux {

namespace {

std::string FormatCoord(float v) {
    std::ostringstream oss;
    oss << v;
    return oss.str();
}

} // namespace

std::string EscapeSqlString(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (char c : s) {
        if (c == '\'') {
            out += "''";
        } else {
            out += c;
        }
    }
    return out;
}

std::string EscapeXml(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 16);
    for (char c : s) {
        switch (c) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            default: out += c; break;
        }
    }
    return out;
}

std::string GenerateDeleteSQL(int64_t entryorguid, uint8_t source_type) {
    std::ostringstream oss;
    oss << "DELETE FROM `smart_scripts` WHERE `entryorguid` = " << entryorguid
        << " AND `source_type` = " << static_cast<int>(source_type) << ";";
    return oss.str();
}

std::string GenerateUpdateTemplateSQL(int64_t entryorguid, uint8_t source_type) {
    if (source_type == 0 && entryorguid > 0) {
        return "UPDATE `creature_template` SET `AIName` = 'SmartAI' WHERE `entry` = " + std::to_string(entryorguid) + ";";
    }
    if (source_type == 1 && entryorguid > 0) {
        return "UPDATE `gameobject_template` SET `AIName` = 'SmartGameObjectAI' WHERE `entry` = " + std::to_string(entryorguid) + ";";
    }
    return "";
}

std::string GenerateInsertSQL(CoreProfile profile, const SmartScriptRow& row) {
    std::ostringstream oss;
    if (profile == CoreProfile::HeronCore) {
        oss << "INSERT INTO `smart_scripts` (`entryorguid`, `source_type`, `id`, `link`, `Difficulties`, "
               "`event_type`, `event_phase_mask`, `event_chance`, `event_flags`, "
               "`event_param1`, `event_param2`, `event_param3`, `event_param4`, `event_param5`, "
               "`action_type`, `action_param1`, `action_param2`, `action_param3`, `action_param4`, `action_param5`, `action_param6`, "
               "`target_type`, `target_param1`, `target_param2`, `target_param3`, `target_param4`, "
               "`target_x`, `target_y`, `target_z`, `target_o`, `comment`) VALUES\n"
            << "(" << row.entryorguid
            << ", " << static_cast<int>(row.source_type)
            << ", " << row.id
            << ", " << row.link
            << ", '" << EscapeSqlString(row.difficulties) << "'"
            << ", " << static_cast<int>(row.event_type)
            << ", " << static_cast<int>(row.event_phase_mask)
            << ", " << static_cast<int>(row.event_chance)
            << ", " << row.event_flags
            << ", " << row.event_param1
            << ", " << row.event_param2
            << ", " << row.event_param3
            << ", " << row.event_param4
            << ", " << row.event_param5
            << ", " << row.action_type
            << ", " << row.action_param1
            << ", " << row.action_param2
            << ", " << row.action_param3
            << ", " << row.action_param4
            << ", " << row.action_param5
            << ", " << row.action_param6
            << ", " << static_cast<int>(row.target_type)
            << ", " << row.target_param1
            << ", " << row.target_param2
            << ", " << row.target_param3
            << ", " << row.target_param4
            << ", " << FormatCoord(row.target_x)
            << ", " << FormatCoord(row.target_y)
            << ", " << FormatCoord(row.target_z)
            << ", " << FormatCoord(row.target_o)
            << ", '" << EscapeSqlString(row.comment) << "');";
    } else {
        oss << "INSERT INTO `smart_scripts` (`entryorguid`, `source_type`, `id`, `link`, "
               "`event_type`, `event_phase_mask`, `event_chance`, `event_flags`, "
               "`event_param1`, `event_param2`, `event_param3`, `event_param4`, `event_param5`, `event_param_string`, "
               "`action_type`, `action_param1`, `action_param2`, `action_param3`, `action_param4`, `action_param5`, `action_param6`, "
               "`target_type`, `target_param1`, `target_param2`, `target_param3`, "
               "`target_x`, `target_y`, `target_z`, `target_o`, `comment`) VALUES\n"
            << "(" << row.entryorguid
            << ", " << static_cast<int>(row.source_type)
            << ", " << row.id
            << ", " << row.link
            << ", " << static_cast<int>(row.event_type)
            << ", " << static_cast<int>(row.event_phase_mask)
            << ", " << static_cast<int>(row.event_chance)
            << ", " << row.event_flags
            << ", " << row.event_param1
            << ", " << row.event_param2
            << ", " << row.event_param3
            << ", " << row.event_param4
            << ", " << row.event_param5
            << ", '" << EscapeSqlString(row.event_param_string) << "'"
            << ", " << row.action_type
            << ", " << row.action_param1
            << ", " << row.action_param2
            << ", " << row.action_param3
            << ", " << row.action_param4
            << ", " << row.action_param5
            << ", " << row.action_param6
            << ", " << static_cast<int>(row.target_type)
            << ", " << row.target_param1
            << ", " << row.target_param2
            << ", " << row.target_param3
            << ", " << FormatCoord(row.target_x)
            << ", " << FormatCoord(row.target_y)
            << ", " << FormatCoord(row.target_z)
            << ", " << FormatCoord(row.target_o)
            << ", '" << EscapeSqlString(row.comment) << "');";
    }
    return oss.str();
}

std::string GenerateConditionInsertSQL(CoreProfile profile, const ConditionRow& cond) {
    std::ostringstream oss;
    if (profile == CoreProfile::HeronCore) {
        oss << "INSERT INTO `conditions` (`SourceTypeOrReferenceId`, `SourceGroup`, `SourceEntry`, `SourceId`, "
               "`ElseGroup`, `ConditionTypeOrReference`, `ConditionTarget`, "
               "`ConditionValue1`, `ConditionValue2`, `ConditionValue3`, "
               "`NegativeCondition`, `ErrorTextId`, `ScriptName`, `Comment`) VALUES\n"
            << "(" << cond.source_type_or_reference_id
            << ", " << cond.source_group
            << ", " << cond.source_entry
            << ", " << cond.source_id
            << ", " << cond.else_group
            << ", " << cond.condition_type_or_reference
            << ", " << static_cast<int>(cond.condition_target)
            << ", " << cond.condition_value1
            << ", " << cond.condition_value2
            << ", " << cond.condition_value3
            << ", " << (cond.negative_condition ? 1 : 0)
            << ", " << cond.error_text_id
            << ", '" << EscapeSqlString(cond.script_name) << "'"
            << ", '" << EscapeSqlString(cond.comment) << "');";
    } else {
        oss << "INSERT INTO `conditions` (`SourceTypeOrReferenceId`, `SourceGroup`, `SourceEntry`, `SourceId`, "
               "`ElseGroup`, `ConditionTypeOrReference`, `ConditionTarget`, "
               "`ConditionValue1`, `ConditionValue2`, `ConditionValue3`, "
               "`NegativeCondition`, `ErrorType`, `ErrorTextId`, `ScriptName`) VALUES\n"
            << "(" << cond.source_type_or_reference_id
            << ", " << cond.source_group
            << ", " << cond.source_entry
            << ", " << cond.source_id
            << ", " << cond.else_group
            << ", " << cond.condition_type_or_reference
            << ", " << static_cast<int>(cond.condition_target)
            << ", " << cond.condition_value1
            << ", " << cond.condition_value2
            << ", " << cond.condition_value3
            << ", " << (cond.negative_condition ? 1 : 0)
            << ", " << cond.error_type
            << ", " << cond.error_text_id
            << ", '" << EscapeSqlString(cond.script_name) << "');";
    }
    return oss.str();
}

std::string GenerateFullExportSQL(
    CoreProfile profile,
    const std::vector<SmartScriptRow>& rows,
    const std::vector<ConditionRow>& conditions,
    bool include_header) {
    if (rows.empty()) return "";

    std::ostringstream oss;
    if (include_header) {
        oss << "-- FluxSAI SQL Export ("
            << (profile == CoreProfile::HeronCore ? "HeronCore" : "TrinityCore")
            << ")\n\n";
    }

    const auto& first = rows.front();
    oss << GenerateDeleteSQL(first.entryorguid, first.source_type) << "\n\n";
    std::string upd = GenerateUpdateTemplateSQL(first.entryorguid, first.source_type);
    if (!upd.empty()) {
        oss << upd << "\n\n";
    }

    for (size_t i = 0; i < rows.size(); ++i) {
        oss << GenerateInsertSQL(profile, rows[i]);
        if (i + 1 < rows.size()) oss << "\n\n";
    }

    if (!conditions.empty()) {
        oss << "\n\n-- Conditions\n\n";
        for (size_t i = 0; i < conditions.size(); ++i) {
            const auto& c = conditions[i];
            oss << "DELETE FROM `conditions` WHERE `SourceTypeOrReferenceId` = " << c.source_type_or_reference_id
                << " AND `SourceGroup` = " << c.source_group
                << " AND `SourceEntry` = " << c.source_entry
                << " AND `SourceId` = " << c.source_id
                << " AND `ElseGroup` = " << c.else_group
                << " AND `ConditionTypeOrReference` = " << c.condition_type_or_reference
                << " AND `ConditionTarget` = " << static_cast<int>(c.condition_target) << ";\n";
            oss << GenerateConditionInsertSQL(profile, c);
            if (i + 1 < conditions.size()) oss << "\n\n";
        }
    }

    return oss.str();
}

std::string HighlightSqlToRml(const std::string& sql) {
    static const char* keywords[] = {
        "INSERT", "INTO", "DELETE", "FROM", "WHERE", "VALUES", "UPDATE", "SET", "SELECT", "ORDER", "BY", "LIMIT", "AND"
    };
    auto is_kw = [&](const std::string& w) {
        std::string u;
        u.reserve(w.size());
        for (char c : w) u += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        for (const char* kw : keywords) {
            if (u == kw) return true;
        }
        return false;
    };

    std::string out;
    out.reserve(sql.size() * 2);
    size_t i = 0;
    const size_t n = sql.size();

    while (i < n) {
        // Line comment --
        if (sql[i] == '-' && i + 1 < n && sql[i + 1] == '-') {
            size_t end = sql.find('\n', i);
            if (end == std::string::npos) end = n;
            out += "<span class=\"sql-cmt\">";
            out += EscapeXml(sql.substr(i, end - i));
            out += "</span>";
            i = end;
        } else if (sql[i] == '`') {
            size_t end = sql.find('`', i + 1);
            if (end == std::string::npos) {
                out += EscapeXml(sql.substr(i, 1));
                ++i;
            } else {
                out += "<span class=\"sql-col\">";
                out += EscapeXml(sql.substr(i, end - i + 1));
                out += "</span>";
                i = end + 1;
            }
        } else if (sql[i] == '\'') {
            size_t end = i + 1;
            while (end < n) {
                if (sql[end] == '\'') {
                    if (end + 1 < n && sql[end + 1] == '\'') {
                        end += 2;
                        continue;
                    }
                    ++end;
                    break;
                }
                ++end;
            }
            out += "<span class=\"sql-str\">";
            out += EscapeXml(sql.substr(i, end - i));
            out += "</span>";
            i = end;
        } else if (std::isalpha(static_cast<unsigned char>(sql[i])) || sql[i] == '_') {
            size_t end = i + 1;
            while (end < n && (std::isalnum(static_cast<unsigned char>(sql[end])) || sql[end] == '_')) {
                ++end;
            }
            std::string word = sql.substr(i, end - i);
            if (is_kw(word)) {
                out += "<span class=\"sql-kw\">" + EscapeXml(word) + "</span>";
            } else {
                out += EscapeXml(word);
            }
            i = end;
        } else if (std::isdigit(static_cast<unsigned char>(sql[i])) ||
                   (sql[i] == '-' && i + 1 < n && std::isdigit(static_cast<unsigned char>(sql[i + 1])))) {
            size_t end = i + 1;
            while (end < n && (std::isdigit(static_cast<unsigned char>(sql[end])) || sql[end] == '.')) {
                ++end;
            }
            out += "<span class=\"sql-num\">" + EscapeXml(sql.substr(i, end - i)) + "</span>";
            i = end;
        } else if (sql[i] == '\n') {
            out += "<br/>";
            ++i;
        } else if (sql[i] == '\r') {
            ++i;
        } else {
            out += EscapeXml(sql.substr(i, 1));
            ++i;
        }
    }
    return out;
}

bool SaveEntryToFile(
    CoreProfile profile,
    const std::string& exe_dir,
    const std::vector<SmartScriptRow>& rows,
    const std::vector<ConditionRow>& conditions,
    std::string& out_message) {
    if (rows.empty()) {
        out_message = "No rows to save";
        return false;
    }

    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path dir = fs::path(exe_dir) / "FluxSAI Scripts";
    fs::create_directories(dir, ec);
    if (ec) {
        out_message = "Cannot create directory: " + ec.message();
        return false;
    }

    int64_t entry = rows[0].entryorguid;
    uint8_t st = rows[0].source_type;
    std::string filename = "entry_" + std::to_string(entry) + "_type_" + std::to_string(st) + ".sql";
    fs::path filepath = dir / filename;

    std::string sql = GenerateFullExportSQL(profile, rows, conditions, true);
    std::ofstream ofs(filepath, std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) {
        out_message = "Cannot write file: " + filepath.string();
        return false;
    }
    ofs << sql;
    ofs.close();

    out_message = "Saved to FluxSAI Scripts/" + filename;
    return true;
}

} // namespace flux
