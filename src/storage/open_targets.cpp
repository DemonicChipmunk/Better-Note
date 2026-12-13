#include "bnote/storage/open_targets.h"

#include <cctype>
#include <cstddef>

namespace bnote {

namespace {

std::string lowered(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// Lower case with forward slashes turned into backslashes, for comparing paths.
std::string comparable(const std::string& path) {
    std::string s = lowered(path);
    for (char& c : s) {
        if (c == '/') c = '\\';
    }
    return s;
}

std::string baseName(const std::string& path) {
    const std::size_t slash = path.find_last_of("\\/");
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

}  // namespace

bool isInternalPath(const std::string& path) {
    const std::string name = lowered(baseName(path));
    const std::string ext = ".bnote";
    return name.size() > ext.size() && name.compare(name.size() - ext.size(), ext.size(), ext) == 0;
}

std::string displayName(const std::string& path) {
    std::string name = baseName(path);
    if (isInternalPath(path)) name = name.substr(0, name.size() - std::string(".bnote").size());
    return name;
}

OpenChoice choiceFor(const std::string& path) {
    if (isInternalPath(path)) return {displayName(path) + "  (saved internally)", path};
    return {path + "  (saved externally)", path};
}

std::vector<OpenChoice> matchOpenTargets(const std::string& target,
                                         const std::vector<std::string>& internalPaths,
                                         const std::vector<std::string>& recentPaths) {
    std::vector<OpenChoice> out;
    std::vector<std::string> seen;
    auto add = [&](const std::string& path) {
        const std::string key = comparable(path);
        for (const std::string& s : seen) {
            if (s == key) return;
        }
        seen.push_back(key);
        out.push_back(choiceFor(path));
    };

    const std::string want = lowered(target);
    const std::string wantPath = comparable(target);
    for (const std::string& path : internalPaths) {
        if (lowered(displayName(path)) == want || lowered(baseName(path)) == want) add(path);
    }
    for (const std::string& path : recentPaths) {
        if (isInternalPath(path)) continue;  // internal documents match by name above
        if (lowered(baseName(path)) == want || comparable(path) == wantPath) add(path);
    }
    return out;
}

}  // namespace bnote
