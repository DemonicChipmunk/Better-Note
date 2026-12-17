#ifndef BNOTE_TESTS_SUPPORT_ENVIRONMENT_H
#define BNOTE_TESTS_SUPPORT_ENVIRONMENT_H

#include <cstdlib>
#include <optional>
#include <string>

#ifdef _WIN32
#include <stdlib.h>
#endif

namespace bnote_test {

// The environment variable that holds the per-user storage folder: %LOCALAPPDATA% on
// Windows, XDG_DATA_HOME on Linux (see storageRootPath in document_store.h).
inline const char* storageEnvName() {
#ifdef _WIN32
    return "LOCALAPPDATA";
#else
    return "XDG_DATA_HOME";
#endif
}

inline std::optional<std::string> getEnv(const char* name) {
#ifdef _WIN32
    char* value = nullptr;
    std::size_t len = 0;
    if (_dupenv_s(&value, &len, name) != 0 || value == nullptr) {
        std::free(value);
        return std::nullopt;
    }
    std::string text(value);
    std::free(value);
    return text;
#else
    const char* value = std::getenv(name);
    if (value == nullptr) return std::nullopt;
    return std::string(value);
#endif
}

// Sets the variable to `value`, or removes it when `value` is empty.
inline void setEnv(const char* name, const std::optional<std::string>& value) {
#ifdef _WIN32
    _putenv_s(name, value ? value->c_str() : "");
#else
    if (value) {
        setenv(name, value->c_str(), 1);
    } else {
        unsetenv(name);
    }
#endif
}

} // namespace bnote_test

#endif // BNOTE_TESTS_SUPPORT_ENVIRONMENT_H
