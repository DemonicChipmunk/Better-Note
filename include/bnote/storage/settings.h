#pragma once

#include <string>

namespace bnote {

// What the user has chosen to be remembered between runs. Kept in settings.txt in the storage folder.
struct Settings {
    // Documents in an older file format are upgraded when opened, without asking.
    bool autoUpgrade = false;
};

// One "name value" per line. Lines that are not a setting this program knows are ignored, so a damaged
// or newer settings file never stops bnote from starting; a setting that is missing or unclear is off.
Settings parseSettings(const std::string& text);
std::string serializeSettings(const Settings& settings);

}  // namespace bnote
