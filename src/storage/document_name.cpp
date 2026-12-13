#include "bnote/storage/document_store.h"

#include <cctype>

namespace bnote {

std::optional<std::string> validateInternalName(const std::string& name) {
    const char* ws = " \t\r\n";
    std::size_t b = name.find_first_not_of(ws);
    if (b == std::string::npos) return std::string("Name must not be empty.");
    std::size_t e = name.find_last_not_of(ws);
    std::string t = name.substr(b, e - b + 1);

    if (t == "." || t == "..") return std::string("Name must not be \".\" or \"..\".");
    if (t.back() == '.') return std::string("Name must not end with a dot.");
    {
        std::string stem = t.substr(0, t.find('.'));
        std::size_t e2 = stem.find_last_not_of(' ');
        stem = e2 == std::string::npos ? std::string() : stem.substr(0, e2 + 1);
        for (char& c : stem) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        bool reserved = stem == "CON" || stem == "PRN" || stem == "AUX" || stem == "NUL";
        if (stem.size() == 4 && (stem.compare(0, 3, "COM") == 0 || stem.compare(0, 3, "LPT") == 0) &&
            stem[3] >= '1' && stem[3] <= '9')
            reserved = true;
        if (reserved) return std::string("Name is a reserved device name.");
    }
    for (char c : t) {
        unsigned char u = static_cast<unsigned char>(c);
        if (u < 0x20 || u == 0x7F) return std::string("Name must not contain control characters.");
        switch (c) {
            case '\\': case '/': case ':': case '*': case '?':
            case '"': case '<': case '>': case '|':
                return std::string("Name must not contain any of \\ / : * ? \" < > |");
            default: break;
        }
    }
    return std::nullopt;
}

}  // namespace bnote
