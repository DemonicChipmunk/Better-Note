#ifndef BNOTE_APP_FILE_DELETION_H
#define BNOTE_APP_FILE_DELETION_H

#include <string>
#include <vector>

#include "bnote/storage/document_store.h"

namespace bnote {

// Deletes the file at `path` and removes it from the recent files list. Returns an empty
// string on success, or the reason it was not deleted. A file that another session has
// open for editing is not deleted.
std::string deleteDocument(DocumentStore& store, const std::string& path,
                           std::vector<std::string>& recents);

}  // namespace bnote

#endif  // BNOTE_APP_FILE_DELETION_H
