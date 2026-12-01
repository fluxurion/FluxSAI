#pragma once

#include "SmartTypes.h"
#include <string>
#include <vector>

namespace flux {

class Storage {
public:
    explicit Storage(std::string app_data_dir);

    AppSettings LoadSettings() const;
    void SaveSettings(const AppSettings& settings) const;

    std::vector<CachedScript> LoadRecentScripts() const;
    bool LoadCachedRows(
        int64_t entryorguid,
        uint8_t source_type,
        std::vector<SmartScriptRow>& out_rows,
        std::vector<ConditionRow>& out_conditions) const;

    void SaveCachedScript(
        CoreProfile profile,
        int64_t entryorguid,
        uint8_t source_type,
        const std::vector<SmartScriptRow>& rows,
        const std::vector<ConditionRow>& conditions,
        bool is_online);

    void RemoveCachedScript(int64_t entryorguid, uint8_t source_type);

private:
    std::string dir_;
    std::string ConfigPath() const;
    std::string CachePath() const;
};

} // namespace flux
