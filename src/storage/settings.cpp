#include "bnote/storage/settings.h"

#include <string>

namespace bnote {

namespace {

constexpr const char* kAutoUpgrade = "auto-upgrade";

std::string yesNo(bool on) { return on ? "yes" : "no"; }

}  // namespace

Settings parseSettings(const std::string& text) {
    Settings settings;
    const std::string autoUpgradeLine = std::string(kAutoUpgrade) + " ";
    std::size_t start = 0;
    while (start <= text.size()) {
        std::size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(start, end - start);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.compare(0, autoUpgradeLine.size(), autoUpgradeLine) == 0) {
            settings.autoUpgrade = line.substr(autoUpgradeLine.size()) == "yes";
        }
        start = end + 1;
    }
    return settings;
}

std::string serializeSettings(const Settings& settings) {
    return std::string(kAutoUpgrade) + " " + yesNo(settings.autoUpgrade) + "\n";
}

}  // namespace bnote
