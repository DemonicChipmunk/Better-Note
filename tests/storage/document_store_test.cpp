#include "bnote/storage/document_store.h"

#include <gtest/gtest.h>

#include <windows.h>

#include <string>

using bnote::FileDocumentStore;

namespace {
std::string tempFolder() {
    char buf[MAX_PATH + 1];
    DWORD n = GetTempPathA(MAX_PATH, buf);
    return std::string(buf, n);
}
}  // namespace

TEST(DocumentStoreTest, WriteThenReadRoundTrips) {
    FileDocumentStore store;
    std::string path = tempFolder() + "bnote_store_test.bnote";
    std::string data("x\r\n\0y", 5);
    ASSERT_TRUE(store.write(path, data));
    EXPECT_TRUE(store.exists(path));
    std::string back;
    ASSERT_TRUE(store.read(path, back));
    EXPECT_EQ(back, data);
    DeleteFileA(path.c_str());
    EXPECT_FALSE(store.exists(path));
}

TEST(DocumentStoreTest, WriteFailsForMissingFolder) {
    FileDocumentStore store;
    std::string path = tempFolder() + "bnote_no_such_folder_xyz\\a.bnote";
    EXPECT_FALSE(store.write(path, "x"));
}

TEST(DocumentStoreTest, LockIsHeldByOneStoreAtATime) {
    FileDocumentStore first;
    FileDocumentStore second;
    const std::string path = "C:\\bnote_lock_test\\held.bnote";
    EXPECT_TRUE(first.tryLock(path));
    EXPECT_FALSE(second.tryLock(path));
    first.unlock(path);
    EXPECT_TRUE(second.tryLock(path));
    second.unlock(path);
}

TEST(DocumentStoreTest, ReadFailsForMissingFile) {
    FileDocumentStore store;
    std::string out;
    EXPECT_FALSE(store.read(tempFolder() + "bnote_missing_file.bnote", out));
}

TEST(DocumentStoreTest, FailedWriteKeepsOldContent) {
    FileDocumentStore store;
    std::string path = tempFolder() + "bnote_store_keep.bnote";
    ASSERT_TRUE(store.write(path, "old"));
    // Hold the target open exclusively so the replace step must fail.
    HANDLE h = CreateFileA(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    ASSERT_NE(h, INVALID_HANDLE_VALUE);
    EXPECT_FALSE(store.write(path, "new"));
    CloseHandle(h);
    std::string back;
    ASSERT_TRUE(store.read(path, back));
    EXPECT_EQ(back, "old");
    EXPECT_FALSE(store.exists(path + ".tmp"));
    DeleteFileA(path.c_str());
}
