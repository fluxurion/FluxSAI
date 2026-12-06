#include "SqlParser.h"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <sstream>

namespace flux {

namespace {

std::string Trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) ++start;
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
    return s.substr(start, end - start);
}

std::string ToLower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string ToUpper(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

std::string StripQuotesAndBackticks(const std::string& s) {
    std::string t = Trim(s);
    if (t.size() >= 2 && t.front() == '`' && t.back() == '`') {
        return t.substr(1, t.size() - 2);
    }
    return t;
}

std::string ParseSqlStringValue(const std::string& raw) {
    std::string s = Trim(raw);
    if (ToUpper(s) == "NULL") return "";
    if (s.size() >= 2 && s.front() == '\'' && s.back() == '\'') {
        std::string inner = s.substr(1, s.size() - 2);
        std::string out;
        out.reserve(inner.size());
        for (size_t i = 0; i < inner.size(); ++i) {
            if (inner[i] == '\'' && i + 1 < inner.size() && inner[i + 1] == '\'') {
                out += '\'';
                ++i;
            } else if (inner[i] == '\\' && i + 1 < inner.size()) {
                char next = inner[i + 1];
                if (next == '\'' || next == '\\' || next == '"') {
                    out += next;
                    ++i;
                } else if (next == 'n') {
                    out += '\n';
                    ++i;
                } else {
                    out += inner[i];
                }
            } else {
                out += inner[i];
            }
        }
        return out;
    }
    return s;
}

int64_t ParseInt64(const std::string& raw, int64_t def = 0) {
    std::string s = Trim(raw);
    if (s.empty() || ToUpper(s) == "NULL") return def;
    if (s.size() >= 2 && s.front() == '\'' && s.back() == '\'') {
        s = s.substr(1, s.size() - 2);
    }
    char* end = nullptr;
    long long v = std::strtoll(s.c_str(), &end, 0);
    if (end == s.c_str()) return def;
    return static_cast<int64_t>(v);
}

uint32_t ParseUInt32(const std::string& raw, uint32_t def = 0) {
    return static_cast<uint32_t>(ParseInt64(raw, def));
}

float ParseFloat(const std::string& raw, float def = 0.0f) {
    std::string s = Trim(raw);
    if (s.empty() || ToUpper(s) == "NULL") return def;
    char* end = nullptr;
    float v = std::strtof(s.c_str(), &end);
    if (end == s.c_str()) return def;
    return v;
}

std::vector<std::string> SplitStatements(const std::string& sql) {
    std::string clean = sql;
    // Strip UTF-8 BOM
    if (clean.size() >= 3 &&
        static_cast<unsigned char>(clean[0]) == 0xEF &&
        static_cast<unsigned char>(clean[1]) == 0xBB &&
        static_cast<unsigned char>(clean[2]) == 0xBF) {
        clean = clean.substr(3);
    }

    std::vector<std::string> stmts;
    std::string cur;
    bool in_quote = false;
    bool in_line_comment = false;

    for (size_t i = 0; i < clean.size(); ++i) {
        char c = clean[i];
        if (in_line_comment) {
            if (c == '\n') in_line_comment = false;
            continue;
        }
        if (in_quote) {
            cur += c;
            if (c == '\'') {
                if (i + 1 < clean.size() && clean[i + 1] == '\'') {
                    cur += clean[i + 1];
                    ++i;
                } else {
                    in_quote = false;
                }
            } else if (c == '\\' && i + 1 < clean.size()) {
                cur += clean[i + 1];
                ++i;
            }
            continue;
        }

        if (c == '-' && i + 1 < clean.size() && clean[i + 1] == '-') {
            in_line_comment = true;
            ++i;
            continue;
        }
        if (c == '#') {
            in_line_comment = true;
            continue;
        }
        if (c == '\'') {
            in_quote = true;
            cur += c;
            continue;
        }
        if (c == ';') {
            std::string trimmed = Trim(cur);
            if (!trimmed.empty()) stmts.push_back(std::move(trimmed));
            cur.clear();
        } else {
            cur += c;
        }
    }
    std::string rem = Trim(cur);
    if (!rem.empty()) stmts.push_back(std::move(rem));
    return stmts;
}

// Find keyword `VALUES` outside quotes
size_t FindValuesKeyword(const std::string& stmt) {
    bool in_quote = false;
    for (size_t i = 0; i < stmt.size(); ++i) {
        char c = stmt[i];
        if (in_quote) {
            if (c == '\'' && i + 1 < stmt.size() && stmt[i + 1] == '\'') { ++i; continue; }
            if (c == '\\' && i + 1 < stmt.size()) { ++i; continue; }
            if (c == '\'') in_quote = false;
            continue;
        }
        if (c == '\'') { in_quote = true; continue; }
        if (i + 6 <= stmt.size()) {
            bool prev_ok = (i == 0) || !std::isalnum(static_cast<unsigned char>(stmt[i - 1]));
            bool next_ok = (i + 6 == stmt.size()) || !std::isalnum(static_cast<unsigned char>(stmt[i + 6]));
            if (prev_ok && next_ok && ToUpper(stmt.substr(i, 6)) == "VALUES") {
                return i;
            }
        }
    }
    return std::string::npos;
}

std::vector<std::string> ExtractColumnList(const std::string& header) {
    auto open = header.find('(');
    auto close = header.rfind(')');
    if (open == std::string::npos || close == std::string::npos || close <= open) return {};
    std::string inside = header.substr(open + 1, close - open - 1);
    std::vector<std::string> cols;
    std::stringstream ss(inside);
    std::string col;
    while (std::getline(ss, col, ',')) {
        std::string c = ToLower(StripQuotesAndBackticks(col));
        if (!c.empty()) cols.push_back(std::move(c));
    }
    return cols;
}

std::vector<std::vector<std::string>> ExtractValueTuples(const std::string& after_values) {
    std::vector<std::vector<std::string>> tuples;
    bool in_quote = false;
    int depth = 0;
    std::vector<std::string> cur_tuple;
    std::string cur_val;

    for (size_t i = 0; i < after_values.size(); ++i) {
        char c = after_values[i];
        if (in_quote) {
            cur_val += c;
            if (c == '\'') {
                if (i + 1 < after_values.size() && after_values[i + 1] == '\'') {
                    cur_val += after_values[i + 1];
                    ++i;
                } else {
                    in_quote = false;
                }
            } else if (c == '\\' && i + 1 < after_values.size()) {
                cur_val += after_values[i + 1];
                ++i;
            }
            continue;
        }
        if (c == '\'') {
            in_quote = true;
            cur_val += c;
            continue;
        }
        if (c == '(') {
            ++depth;
            if (depth == 1) {
                cur_tuple.clear();
                cur_val.clear();
            } else {
                cur_val += c;
            }
        } else if (c == ')') {
            --depth;
            if (depth == 0) {
                cur_tuple.push_back(Trim(cur_val));
                tuples.push_back(std::move(cur_tuple));
                cur_tuple.clear();
                cur_val.clear();
            } else if (depth > 0) {
                cur_val += c;
            }
        } else if (c == ',' && depth == 1) {
            cur_tuple.push_back(Trim(cur_val));
            cur_val.clear();
        } else if (depth >= 1) {
            cur_val += c;
        }
    }
    return tuples;
}

void AssignSmartField(SmartScriptRow& row, const std::string& col, const std::string& val) {
    if (col == "entryorguid") row.entryorguid = ParseInt64(val);
    else if (col == "source_type") row.source_type = static_cast<uint8_t>(ParseUInt32(val));
    else if (col == "id") row.id = static_cast<uint16_t>(ParseUInt32(val));
    else if (col == "link") row.link = static_cast<uint16_t>(ParseUInt32(val));
    else if (col == "difficulties") row.difficulties = ParseSqlStringValue(val);
    else if (col == "event_type") row.event_type = static_cast<uint8_t>(ParseUInt32(val));
    else if (col == "event_phase_mask") row.event_phase_mask = static_cast<uint16_t>(ParseUInt32(val));
    else if (col == "event_chance") row.event_chance = static_cast<uint8_t>(ParseUInt32(val, 100));
    else if (col == "event_flags") row.event_flags = ParseUInt32(val);
    else if (col == "event_param1") row.event_param1 = ParseUInt32(val);
    else if (col == "event_param2") row.event_param2 = ParseUInt32(val);
    else if (col == "event_param3") row.event_param3 = ParseUInt32(val);
    else if (col == "event_param4") row.event_param4 = ParseUInt32(val);
    else if (col == "event_param5") row.event_param5 = ParseUInt32(val);
    else if (col == "event_param_string") row.event_param_string = ParseSqlStringValue(val);
    else if (col == "action_type") row.action_type = static_cast<uint16_t>(ParseUInt32(val));
    else if (col == "action_param1") row.action_param1 = static_cast<int32_t>(ParseInt64(val));
    else if (col == "action_param2") row.action_param2 = static_cast<int32_t>(ParseInt64(val));
    else if (col == "action_param3") row.action_param3 = static_cast<int32_t>(ParseInt64(val));
    else if (col == "action_param4") row.action_param4 = static_cast<int32_t>(ParseInt64(val));
    else if (col == "action_param5") row.action_param5 = static_cast<int32_t>(ParseInt64(val));
    else if (col == "action_param6") row.action_param6 = static_cast<int32_t>(ParseInt64(val));
    else if (col == "target_type") row.target_type = static_cast<uint8_t>(ParseUInt32(val));
    else if (col == "target_param1") row.target_param1 = ParseUInt32(val);
    else if (col == "target_param2") row.target_param2 = ParseUInt32(val);
    else if (col == "target_param3") row.target_param3 = ParseUInt32(val);
    else if (col == "target_param4") row.target_param4 = ParseUInt32(val);
    else if (col == "target_x") row.target_x = ParseFloat(val);
    else if (col == "target_y") row.target_y = ParseFloat(val);
    else if (col == "target_z") row.target_z = ParseFloat(val);
    else if (col == "target_o") row.target_o = ParseFloat(val);
    else if (col == "comment") row.comment = ParseSqlStringValue(val);
}

void AssignConditionField(ConditionRow& row, const std::string& col, const std::string& val) {
    if (col == "sourcetypeorreferenceid") row.source_type_or_reference_id = static_cast<int32_t>(ParseInt64(val, 22));
    else if (col == "sourcegroup") row.source_group = ParseUInt32(val);
    else if (col == "sourceentry") row.source_entry = static_cast<int32_t>(ParseInt64(val));
    else if (col == "sourceid") row.source_id = ParseUInt32(val);
    else if (col == "elsegroup") row.else_group = ParseUInt32(val);
    else if (col == "conditiontypeorreference") row.condition_type_or_reference = static_cast<int32_t>(ParseInt64(val));
    else if (col == "conditiontarget") row.condition_target = static_cast<uint8_t>(ParseUInt32(val));
    else if (col == "conditionvalue1") row.condition_value1 = ParseUInt32(val);
    else if (col == "conditionvalue2") row.condition_value2 = ParseUInt32(val);
    else if (col == "conditionvalue3") row.condition_value3 = ParseUInt32(val);
    else if (col == "negativecondition") row.negative_condition = ParseInt64(val) != 0 || ToLower(Trim(val)) == "true";
    else if (col == "errortype") row.error_type = ParseUInt32(val);
    else if (col == "errortextid") row.error_text_id = ParseUInt32(val);
    else if (col == "scriptname") row.script_name = ParseSqlStringValue(val);
    else if (col == "comment") row.comment = ParseSqlStringValue(val);
}

} // namespace

ParseResult ParseSqlScript(const std::string& sql, CoreProfile fallback_profile) {
    ParseResult result;
    auto statements = SplitStatements(sql);

    for (const auto& stmt : statements) {
        size_t values_pos = FindValuesKeyword(stmt);
        if (values_pos == std::string::npos) continue;

        std::string header = stmt.substr(0, values_pos);
        std::string upper_hdr = ToUpper(header);
        bool is_smart = (upper_hdr.find("INSERT") != std::string::npos) &&
                        (upper_hdr.find("SMART_SCRIPTS") != std::string::npos);
        bool is_cond = (upper_hdr.find("INSERT") != std::string::npos) &&
                       (upper_hdr.find("CONDITIONS") != std::string::npos);
        if (!is_smart && !is_cond) continue;

        auto cols = ExtractColumnList(header);
        auto tuples = ExtractValueTuples(stmt.substr(values_pos + 6));

        if (is_smart) {
            for (const auto& tuple : tuples) {
                if (tuple.size() < 20) continue;
                SmartScriptRow row;
                if (!cols.empty() && cols.size() == tuple.size()) {
                    for (size_t i = 0; i < cols.size(); ++i) {
                        AssignSmartField(row, cols[i], tuple[i]);
                    }
                } else {
                    static const std::vector<std::string> hc_cols = {
                        "entryorguid", "source_type", "id", "link", "difficulties",
                        "event_type", "event_phase_mask", "event_chance", "event_flags",
                        "event_param1", "event_param2", "event_param3", "event_param4", "event_param5",
                        "action_type", "action_param1", "action_param2", "action_param3", "action_param4", "action_param5", "action_param6",
                        "target_type", "target_param1", "target_param2", "target_param3", "target_param4",
                        "target_x", "target_y", "target_z", "target_o", "comment"
                    };
                    static const std::vector<std::string> tc_cols = {
                        "entryorguid", "source_type", "id", "link",
                        "event_type", "event_phase_mask", "event_chance", "event_flags",
                        "event_param1", "event_param2", "event_param3", "event_param4", "event_param5", "event_param_string",
                        "action_type", "action_param1", "action_param2", "action_param3", "action_param4", "action_param5", "action_param6",
                        "target_type", "target_param1", "target_param2", "target_param3",
                        "target_x", "target_y", "target_z", "target_o", "comment"
                    };
                    const auto& pos_cols = (tuple.size() == 31 || (fallback_profile == CoreProfile::HeronCore && tuple.size() != 30))
                        ? hc_cols : tc_cols;
                    for (size_t i = 0; i < tuple.size() && i < pos_cols.size(); ++i) {
                        AssignSmartField(row, pos_cols[i], tuple[i]);
                    }
                }
                result.scripts.push_back(std::move(row));
            }
        } else if (is_cond) {
            for (const auto& tuple : tuples) {
                if (tuple.size() < 12) continue;
                ConditionRow row;
                if (!cols.empty() && cols.size() == tuple.size()) {
                    for (size_t i = 0; i < cols.size(); ++i) {
                        AssignConditionField(row, cols[i], tuple[i]);
                    }
                } else {
                    static const std::vector<std::string> hc_cols_14 = {
                        "sourcetypeorreferenceid", "sourcegroup", "sourceentry", "sourceid",
                        "elsegroup", "conditiontypeorreference", "conditiontarget",
                        "conditionvalue1", "conditionvalue2", "conditionvalue3",
                        "negativecondition", "errortextid", "scriptname", "comment"
                    };
                    static const std::vector<std::string> hc_cols_13 = {
                        "sourcetypeorreferenceid", "sourcegroup", "sourceentry", "sourceid",
                        "elsegroup", "conditiontypeorreference", "conditiontarget",
                        "conditionvalue1", "conditionvalue2", "conditionvalue3",
                        "negativecondition", "errortextid", "scriptname"
                    };
                    static const std::vector<std::string> tc_cols = {
                        "sourcetypeorreferenceid", "sourcegroup", "sourceentry", "sourceid",
                        "elsegroup", "conditiontypeorreference", "conditiontarget",
                        "conditionvalue1", "conditionvalue2", "conditionvalue3",
                        "negativecondition", "errortype", "errortextid", "scriptname"
                    };
                    const auto& pos_cols = (fallback_profile == CoreProfile::HeronCore)
                        ? (tuple.size() >= 14 ? hc_cols_14 : hc_cols_13)
                        : tc_cols;
                    for (size_t i = 0; i < tuple.size() && i < pos_cols.size(); ++i) {
                        AssignConditionField(row, pos_cols[i], tuple[i]);
                    }
                }
                result.conditions.push_back(std::move(row));
            }
        }
    }

    return result;
}

} // namespace flux
