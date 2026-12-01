#pragma once

#include <string>

namespace flux {

enum class CoreProfile {
    HeronCore = 0,
    TrinityCore = 1,
};

inline const char* CoreProfileToString(CoreProfile profile) {
    return profile == CoreProfile::HeronCore ? "heroncore" : "trinitycore";
}

inline CoreProfile CoreProfileFromString(const std::string& s) {
    if (s == "trinitycore" || s == "TrinityCore" || s == "bfacore") {
        return CoreProfile::TrinityCore;
    }
    return CoreProfile::HeronCore;
}

} // namespace flux
