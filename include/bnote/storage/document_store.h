#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace bnote {

// Pure: returns an error message, or nullopt if the name is acceptable.
std::optional<std::string> validateInternalName(const std::string& name);

// Abstract storage so the session can be tested without touching disk.
class DocumentStore {
public:
    virtual ~DocumentStore() = default;
    virtual bool exists(const std::string& path) const = 0;
    virtual bool read(const std::string& path, std::string& bytes) const = 0;
    virtual bool write(const std::string& path, const std::string& bytes) = 0;  // false on failure
};

// Real implementation (Windows file API).
class FileDocumentStore : public DocumentStore {
public:
    bool exists(const std::string& path) const override;
    bool read(const std::string& path, std::string& bytes) const override;
    bool write(const std::string& path, const std::string& bytes) override;
};

// %LOCALAPPDATA%\bnote\documents\<name>.bnote; creates the folder if needed.
// Neither trims nor validates: the caller must pass a name that
// validateInternalName accepted (already trimmed).
std::optional<std::string> internalPathFor(const std::string& name);

// %LOCALAPPDATA%\bnote\recovery\unsaved-<startedAt>.txt, for unnamed text left when
// the console closes. Creates the folder if needed.
std::optional<std::string> recoveryPathFor(std::int64_t startedAt);

}  // namespace bnote
