#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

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
    virtual bool remove(const std::string& path) = 0;  // false on failure

    // Marks `path` as being edited by one session at a time. Returns false if another
    // session already holds it. The default never refuses, for stores without sharing.
    virtual bool tryLock(const std::string& path) { (void)path; return true; }
    virtual void unlock(const std::string& path) { (void)path; }
};

// Real implementation. The file operations are in document_store_windows.cpp or
// document_store_posix.cpp, depending on the platform.
class FileDocumentStore : public DocumentStore {
public:
    ~FileDocumentStore() override;

    bool exists(const std::string& path) const override;
    bool read(const std::string& path, std::string& bytes) const override;
    bool write(const std::string& path, const std::string& bytes) override;
    bool remove(const std::string& path) override;
    bool tryLock(const std::string& path) override;
    void unlock(const std::string& path) override;

private:
    // Lock key -> OS file handle, kept open while the lock is held.
    std::map<std::string, void*> locks_;
};

// <storage root>/documents/<name>.bnote; creates the folder if needed.
// Neither trims nor validates: the caller must pass a name that
// validateInternalName accepted (already trimmed).
std::optional<std::string> internalPathFor(const std::string& name);

// <storage root>/recovery/unsaved-<startedAt>.txt, for unnamed text left when
// the console closes. Creates the folder if needed.
std::optional<std::string> recoveryPathFor(std::int64_t startedAt);

// Full paths of the recovery files, newest first. Empty if there are none.
std::vector<std::string> listRecoveryFiles();

// Full paths of the internal documents, sorted by file name.
std::vector<std::string> listInternalDocuments();
// Full paths of the files directly inside `dir`, sorted. Empty if none or not a folder.
std::vector<std::string> listFiles(const std::string& dir);
bool isDirectory(const std::string& path);
// `path` as a full path, resolving a relative one against the current folder.
std::string absolutePath(const std::string& path);
// <storage root>/recent.txt, which holds the recent file list.
std::optional<std::string> recentFilesPath();

// <storage root>/settings.txt, which holds what the user chose to keep (see settings.h).
std::optional<std::string> settingsFilePath();

// The folder that holds every file bnote saves: %LOCALAPPDATA%\bnote on Windows,
// $XDG_DATA_HOME/bnote (or ~/.local/share/bnote) on Linux. Creates it if needed.
std::optional<std::string> storageRootPath();

}  // namespace bnote
