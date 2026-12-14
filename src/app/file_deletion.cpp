#include "bnote/app/file_deletion.h"

#include "bnote/storage/recent_files.h"

namespace bnote {

std::string deleteDocument(DocumentStore& store, const std::string& path,
                           std::vector<std::string>& recents) {
    if (!store.exists(path)) return "the file does not exist";
    // Taking the lock succeeds only when no other session has the file open.
    if (!store.tryLock(path)) return "it is open in another session";
    store.unlock(path);
    if (!store.remove(path)) return "the file could not be deleted";
    forgetRecentFile(recents, path);
    return std::string();
}

}  // namespace bnote
