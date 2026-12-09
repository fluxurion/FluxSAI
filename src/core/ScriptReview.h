#pragma once

#include "SmartTypes.h"
#include <algorithm>
#include <map>
#include <tuple>

namespace flux {

struct ScriptSnapshot {
    std::vector<SmartScriptRow> rows;
    std::vector<ConditionRow> conditions;
};

struct ScriptChange {
    char kind;
    std::string before;
    std::string after;
};

inline auto ConditionKey(const ConditionRow& c) {
    return std::make_tuple(c.source_group, c.else_group, c.condition_type_or_reference,
        c.condition_target, c.condition_value1, c.condition_value2, c.condition_value3);
}

inline ScriptSnapshot NormalizeSnapshot(ScriptSnapshot snapshot, CoreProfile profile) {
    for (auto& r : snapshot.rows) {
        r.ui_event_id = -1;
        if (profile == CoreProfile::HeronCore) r.event_param_string.clear();
        else { r.difficulties.clear(); r.target_param4 = 0; }
    }
    for (auto& c : snapshot.conditions) {
        if (profile == CoreProfile::HeronCore) c.error_type = 0;
        else c.comment.clear();
    }
    return snapshot;
}

template<class Row, class Key, class Describe>
void DiffRows(const std::vector<Row>& before, const std::vector<Row>& after,
              Key key, Describe describe, std::vector<ScriptChange>& changes) {
    using K = decltype(key(std::declval<const Row&>()));
    std::multimap<K, const Row*> remaining;
    for (const auto& row : before) remaining.emplace(key(row), &row);
    std::vector<const Row*> unmatched;
    for (const auto& row : after) {
        auto [first, last] = remaining.equal_range(key(row));
        auto same = std::find_if(first, last, [&](const auto& item) { return *item.second == row; });
        if (same != last) remaining.erase(same);
        else unmatched.push_back(&row);
    }
    for (const auto* row : unmatched) {
        auto it = remaining.find(key(*row));
        if (it == remaining.end()) changes.push_back({'+', {}, describe(*row)});
        else {
            changes.push_back({'~', describe(*it->second), describe(*row)});
            remaining.erase(it);
        }
    }
    for (const auto& [key_value, row] : remaining) changes.push_back({'-', describe(*row), {}});
}

inline bool SameSnapshot(const ScriptSnapshot& lhs, const ScriptSnapshot& rhs, CoreProfile profile) {
    const auto a = NormalizeSnapshot(lhs, profile);
    const auto b = NormalizeSnapshot(rhs, profile);
    return std::is_permutation(a.rows.begin(), a.rows.end(), b.rows.begin(), b.rows.end()) &&
        std::is_permutation(a.conditions.begin(), a.conditions.end(), b.conditions.begin(), b.conditions.end());
}

} // namespace flux
