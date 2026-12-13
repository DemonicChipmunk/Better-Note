#include "bnote/storage/document_store.h"

namespace bnote {

std::optional<std::string> validateInternalName(const std::string& name) {
    const char* ws = " \t\r\n";
    std::size_t b = name.find_first_not_of(ws);
    if (b == std::string::npos) return std::string("Name must not be empty.");
    std::size_t e = name.find_last_not_of(ws);
    std::string t = name.substr(b, e - b + 1);

    if (t == "." || t == "..") return std::string("Name must not be \".\" or \"..\".");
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
