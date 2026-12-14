#include <gtest/gtest.h>

#include <map>
#include <set>
#include <string>
#include <vector>

#include "bnote/app/file_deletion.h"

namespace {

class FakeStore : public bnote::DocumentStore {
public:
    std::map<std::string, std::string> files;
    std::set<std::string> locked;
    bool failRemove = false;

    bool exists(const std::string& path) const override { return files.count(path) != 0; }
    bool read(const std::string& path, std::string& bytes) const override {
        auto it = files.find(path);
        if (it == files.end()) return false;
        bytes = it->second;
        return true;
    }
    bool write(const std::string& path, const std::string& bytes) override {
        files[path] = bytes;
        return true;
    }
    bool remove(const std::string& path) override {
        if (failRemove) return false;
        return files.erase(path) != 0;
    }
    bool tryLock(const std::string& path) override { return locked.count(path) == 0; }
    void unlock(const std::string& path) override { (void)path; }
};

}  // namespace

TEST(FileDeletionTest, DeletesFileAndForgetsItAsRecent) {
    FakeStore store;
    store.files["C:\\a.txt"] = "x";
    std::vector<std::string> recents{"C:\\a.txt", "C:\\b.txt"};
    EXPECT_EQ(bnote::deleteDocument(store, "C:\\a.txt", recents), "");
    EXPECT_FALSE(store.exists("C:\\a.txt"));
    EXPECT_EQ(recents, (std::vector<std::string>{"C:\\b.txt"}));
}

TEST(FileDeletionTest, MissingFileIsReportedAndNothingChanges) {
    FakeStore store;
    std::vector<std::string> recents;
    EXPECT_EQ(bnote::deleteDocument(store, "C:\\gone.txt", recents), "the file does not exist");
}

TEST(FileDeletionTest, FileOpenInAnotherSessionIsKept) {
    FakeStore store;
    store.files["C:\\busy.txt"] = "x";
    store.locked.insert("C:\\busy.txt");
    std::vector<std::string> recents;
    EXPECT_EQ(bnote::deleteDocument(store, "C:\\busy.txt", recents), "it is open in another session");
    EXPECT_TRUE(store.exists("C:\\busy.txt"));
}

TEST(FileDeletionTest, FailedRemoveIsReportedAndRecentsKept) {
    FakeStore store;
    store.files["C:\\a.txt"] = "x";
    store.failRemove = true;
    std::vector<std::string> recents{"C:\\a.txt"};
    EXPECT_EQ(bnote::deleteDocument(store, "C:\\a.txt", recents), "the file could not be deleted");
    EXPECT_EQ(recents, (std::vector<std::string>{"C:\\a.txt"}));
}
