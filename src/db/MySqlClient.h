#pragma once

#include "../core/ScriptReview.h"
#include <mutex>
#include <optional>
#include <string>
#include <vector>

struct MYSQL;

namespace flux {

class MySqlClient {
public:
    MySqlClient();
    ~MySqlClient();

    MySqlClient(const MySqlClient&) = delete;
    MySqlClient& operator=(const MySqlClient&) = delete;

    bool TestConnection(const DbConfig& cfg, std::string& out_message);
    bool Connect(const DbConfig& cfg, std::string& out_message);
    void Disconnect();
    bool IsConnected() const;

    bool FetchScripts(
        std::optional<int64_t> entryorguid,
        std::optional<uint8_t> source_type,
        CoreProfile profile,
        std::vector<SmartScriptRow>& out_rows,
        std::string& out_error);

    bool SearchScriptsByName(
        const std::string& name,
        uint8_t source_type,
        CoreProfile profile,
        NameSearchResult& out_result,
        std::string& out_error);

    bool SearchScriptsByActionOrEvent(
        const std::string& field,
        int value,
        uint8_t source_type,
        CoreProfile profile,
        NameSearchResult& out_result,
        std::string& out_error);

    bool FetchCreatureTemplateInfo(
        uint32_t entry,
        CoreProfile profile,
        std::optional<CreatureTemplateInfo>& out_info,
        std::string& out_error);

    bool InsertScript(const SmartScriptRow& row, CoreProfile profile, std::string& out_error);
    bool DeleteScript(int64_t entryorguid, uint8_t source_type, uint16_t id, std::string& out_error);

    bool FetchConditions(
        int32_t source_entry,
        uint32_t source_id,
        CoreProfile profile,
        std::vector<ConditionRow>& out_rows,
        std::string& out_error);

    bool FetchAllConditionsForEntry(
        int32_t source_entry,
        CoreProfile profile,
        std::vector<ConditionRow>& out_rows,
        std::string& out_error);

    bool InsertCondition(const ConditionRow& row, CoreProfile profile, std::string& out_error);
    bool DeleteConditionsForSmartEvent(int32_t source_entry, uint32_t source_id, std::string& out_error);

    bool FetchSnapshot(int64_t entry, uint8_t source, CoreProfile profile, ScriptSnapshot& out, std::string& error);
    bool SaveSnapshot(int64_t entry, uint8_t source, CoreProfile profile, const ScriptSnapshot& expected,
                      const ScriptSnapshot& desired, std::string& error);

private:
    bool ReadSnapshot(int64_t entry, uint8_t source, CoreProfile profile, bool for_update,
                      ScriptSnapshot& out, std::string& error);
    bool InsertScriptUnlocked(const SmartScriptRow&, CoreProfile, std::string&);
    bool InsertConditionUnlocked(const ConditionRow&, CoreProfile, std::string&);
    MYSQL* OpenRawConnection(const DbConfig& cfg, std::string& out_error) const;
    std::string Escape(MYSQL* conn, const std::string& s) const;

    bool QuerySmartScriptsInternal(
        MYSQL* conn,
        const std::string& where_order_limit,
        CoreProfile profile,
        std::vector<SmartScriptRow>& out_rows,
        std::string& out_error) const;

    bool QueryConditionsInternal(
        MYSQL* conn,
        const std::string& where_order,
        CoreProfile profile,
        std::vector<ConditionRow>& out_rows,
        std::string& out_error) const;

    mutable std::mutex mutex_;
    MYSQL* conn_ = nullptr;
};

} // namespace flux
