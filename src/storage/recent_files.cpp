#include "bnote/storage/recent_files.h"

#include <cctype>

namespace bnote {

namespace {

std::string comparable(const std::string& path) {
    std::string s = path;
    for (char& c : s) {
        if (c == '/') c = '\\';
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

}  // namespace

std::vector<std::string> parseRecentFiles(const std::string& text) {
    std::vector<std::string> paths;
    std::string line;
    auto flush = [&] {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!line.empty()) paths.push_back(line);
        line.clear();
    };
    for (char c : text) {
        if (c == '\n') {
            flush();
        } else {
            line += c;
        }
    }
    flush();
    return paths;
}

std::string serializeRecentFiles(const std::vector<std::string>& paths) {
    std::string out;
    for (const std::string& p : paths) {
        out += p;
        out += '\n';
    }
    return out;
}

bool forgetRecentFile(std::vector<std::string>& recents, const std::string& path) {
    for (std::size_t i = 0; i < recents.size(); ++i) {
        if (comparable(recents[i]) == comparable(path)) {
            recents.erase(recents.begin() + static_cast<std::ptrdiff_t>(i));
            return true;
        }
    }
    return false;
}

bool touchRecentFile(std::vector<std::string>& recents, const std::string& path) {
    if (!recents.empty() && comparable(recents.front()) == comparable(path)) return false;
    for (std::size_t i = 0; i < recents.size(); ++i) {
        if (comparable(recents[i]) == comparable(path)) {
            recents.erase(recents.begin() + static_cast<std::ptrdiff_t>(i));
            break;
        }
    }
    recents.insert(recents.begin(), path);
    if (recents.size() > kMaxRecentFiles) recents.resize(kMaxRecentFiles);
    return true;
}

}  // namespace bnote
