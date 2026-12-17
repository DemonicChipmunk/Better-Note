#include "bnote/storage/document_store.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <string>

#ifdef _WIN32
#include <windows.h>
#endif

using bnote::FileDocumentStore;

namespace {
std::string tempPath(const std::string& name) {
    return (std::filesystem::temp_directory_path() / name).string();
}
}  // namespace

TEST(DocumentStoreTest, WriteThenReadRoundTrips) {
    FileDocumentStore store;
    const std::string path = tempPath("bnote_store_test.bnote");
    const std::string data("x\r\n\0y", 5);
    ASSERT_TRUE(store.write(path, data));
    EXPECT_TRUE(store.exists(path));
    std::string back;
    ASSERT_TRUE(store.read(path, back));
    EXPECT_EQ(back, data);
    EXPECT_TRUE(store.remove(path));
    EXPECT_FALSE(store.exists(path));
}

TEST(DocumentStoreTest, WriteFailsForMissingFolder) {
    FileDocumentStore store;
    EXPECT_FALSE(store.write(tempPath("bnote_no_such_folder_xyz/a.bnote"), "x"));
}

TEST(DocumentStoreTest, LockIsHeldByOneStoreAtATime) {
    FileDocumentStore first;
    FileDocumentStore second;
    const std::string path = tempPath("bnote_lock_test.bnote");
    EXPECT_TRUE(first.tryLock(path));
    EXPECT_FALSE(second.tryLock(path));
    first.unlock(path);
    EXPECT_TRUE(second.tryLock(path));
    second.unlock(path);
}

TEST(DocumentStoreTest, ReadFailsForMissingFile) {
    FileDocumentStore store;
    std::string out;
    EXPECT_FALSE(store.read(tempPath("bnote_missing_file.bnote"), out));
}

#ifdef _WIN32
// Windows refuses to replace a file that another handle holds open. Linux does not, so
// this check only applies to Windows.
TEST(DocumentStoreTest, FailedWriteKeepsOldContent) {
    FileDocumentStore store;
    const std::string path = tempPath("bnote_store_keep.bnote");
    ASSERT_TRUE(store.write(path, "old"));
    HANDLE h = CreateFileA(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    ASSERT_NE(h, INVALID_HANDLE_VALUE);
    EXPECT_FALSE(store.write(path, "new"));
    CloseHandle(h);
    std::string back;
    ASSERT_TRUE(store.read(path, back));
    EXPECT_EQ(back, "old");
    EXPECT_FALSE(store.exists(path + ".tmp"));
    EXPECT_TRUE(store.remove(path));
}
#endif
