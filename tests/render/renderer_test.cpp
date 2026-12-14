#include <gtest/gtest.h>

#include <string>

#include "bnote/editor/layout.h"
#include "bnote/editor/text_buffer.h"
#include "bnote/editor/viewport.h"
#include "bnote/render/renderer.h"
#include "bnote/text/utf8.h"

namespace {

using bnote::CursorPosition;
using bnote::Layout;
using bnote::TextBuffer;
using bnote::Viewport;

void typeText(TextBuffer& buffer, const std::string& text) {
    for (char32_t cp : bnote::toCodePoints(text)) {
        buffer.insert(cp);
    }
}

// Lays out and scrolls the buffer the way the editor does, then renders it.
std::string render(const TextBuffer& buffer, std::size_t height, std::size_t width,
                   bool wrap = true) {
    const Layout layout(buffer, width, wrap);
    Viewport viewport(height, width);
    const CursorPosition cursor = layout.cursor();
    viewport.scrollTo(cursor.visualRow, wrap ? 0 : cursor.column);
    return bnote::renderFrame(layout, viewport);
}

// Builds a buffer with the given lines; the cursor ends on the last line.
TextBuffer linesBuffer(std::initializer_list<const char*> lines) {
    TextBuffer buffer;
    bool first = true;
    for (const char* line : lines) {
        if (!first) {
            buffer.newline();
        }
        typeText(buffer, line);
        first = false;
    }
    return buffer;
}

} // namespace

TEST(RendererTest, FrameStartsByMovingToTopLeftAndHidesCursorWhileDrawing) {
    const std::string frame = render(TextBuffer{}, 24, 80);

    EXPECT_EQ(frame.rfind("\x1b[?25l\x1b[H", 0), 0u);
}

TEST(RendererTest, FrameEndsByPositioningAndShowingCursor) {
    TextBuffer buffer;
    typeText(buffer, "abc");
    const std::string frame = render(buffer, 24, 80);

    const std::string suffix = "\x1b[1;4H\x1b[?25h";
    ASSERT_GE(frame.size(), suffix.size());
    EXPECT_EQ(frame.substr(frame.size() - suffix.size()), suffix);
}

TEST(RendererTest, LinesAreWrittenWithClearToEndOfLineAndCrLfBetween) {
    const TextBuffer buffer = linesBuffer({"hello", "world"});

    EXPECT_NE(render(buffer, 24, 80).find("hello\x1b[K\r\nworld\x1b[K"), std::string::npos);
}

TEST(RendererTest, CursorIsPlacedAtOneBasedRowAndColumn) {
    TextBuffer buffer = linesBuffer({"ab", "cd"});
    buffer.moveLeft();

    EXPECT_NE(render(buffer, 24, 80).find("\x1b[2;2H"), std::string::npos);
}

TEST(RendererTest, EmptyBufferPlacesCursorAtTopLeft) {
    EXPECT_NE(render(TextBuffer{}, 24, 80).find("\x1b[1;1H"), std::string::npos);
}

TEST(RendererTest, OnlyRowsInsideViewportAreDrawn) {
    const TextBuffer buffer = linesBuffer({"a", "b", "c", "d", "e"}); // cursor on row 4

    const std::string frame = render(buffer, 2, 80); // shows rows 3 and 4

    EXPECT_NE(frame.find("d\x1b[K\r\ne\x1b[K"), std::string::npos);
    EXPECT_EQ(frame.find("a\x1b[K"), std::string::npos);
    EXPECT_EQ(frame.find("c\x1b[K"), std::string::npos);
    EXPECT_NE(frame.find("\x1b[2;2H\x1b[?25h"), std::string::npos);
}

TEST(RendererTest, RowsBelowTheTextAreDrawnBlank) {
    const TextBuffer buffer = linesBuffer({"hello"});

    EXPECT_NE(render(buffer, 3, 80).find("hello\x1b[K\r\n\x1b[K\r\n\x1b[K"), std::string::npos);
}

TEST(RendererTest, MultiByteTextIsWrittenUnchanged) {
    TextBuffer buffer;
    typeText(buffer, "\xC3\xA9\xE4\xB8\xAD");

    EXPECT_NE(render(buffer, 24, 80).find("\xC3\xA9\xE4\xB8\xAD\x1b[K"), std::string::npos);
}

TEST(RendererTest, WideCharacterAdvancesCursorByItsDisplayWidth) {
    TextBuffer buffer;
    typeText(buffer, "\xE4\xB8\xAD"); // 中 is two columns wide

    EXPECT_NE(render(buffer, 24, 80).find("\x1b[1;3H\x1b[?25h"), std::string::npos);
}

TEST(RendererTest, CombiningMarkDoesNotAdvanceCursor) {
    TextBuffer buffer;
    typeText(buffer, "e\xCC\x81"); // e followed by combining acute accent

    EXPECT_NE(render(buffer, 24, 80).find("\x1b[1;2H\x1b[?25h"), std::string::npos);
}

TEST(RendererTest, WrappedLongLineContinuesOnNextScreenRow) {
    const TextBuffer buffer = linesBuffer({"abcdefgh"});

    const std::string frame = render(buffer, 3, 5);

    EXPECT_NE(frame.find("abcde\x1b[K\r\nfgh\x1b[K"), std::string::npos);
    EXPECT_NE(frame.find("\x1b[2;4H\x1b[?25h"), std::string::npos);
}

TEST(RendererTest, UnwrappedLongLineIsScrolledSidewaysToCursor) {
    const TextBuffer buffer = linesBuffer({"abcdefghij"}); // cursor at the end

    const std::string frame = render(buffer, 2, 5, false);

    EXPECT_NE(frame.find("ghij\x1b[K"), std::string::npos);
    EXPECT_EQ(frame.find("abcdef"), std::string::npos);
    EXPECT_NE(frame.find("\x1b[1;5H\x1b[?25h"), std::string::npos);
}

// ---- renderSession ----

#include <cstdlib>
#include <filesystem>
#include <map>
#include <optional>

#include "bnote/app/session.h"
#include "bnote/storage/document_store.h"

namespace {

class FakeStore : public bnote::DocumentStore {
public:
    bool exists(const std::string& path) const override { return files.count(path) != 0; }
    bool read(const std::string& path, std::string& bytes) const override {
        auto it = files.find(path);
        if (it == files.end()) return false;
        bytes = it->second;
        return true;
    }
    bool remove(const std::string& path) override {
        return files.erase(path) > 0;
    }
    bool write(const std::string& path, const std::string& bytes) override {
        files[path] = bytes;
        return true;
    }
    std::map<std::string, std::string> files;
};

TEST(RendererTest, SelectedTextIsDrawnInReverseVideo) {
    const TextBuffer buffer = linesBuffer({"hello"});
    const Layout layout(buffer, 80, true);
    const Viewport viewport(24, 80);
    const std::string frame = bnote::renderFrame(layout, viewport, bnote::BufferRange{{0, 1}, {0, 3}});
    EXPECT_NE(frame.find("h\x1b[7mel\x1b[0mlo"), std::string::npos);
}

TEST(RendererTest, SelectionSpanningLinesIsReversedOnEachLine) {
    const TextBuffer buffer = linesBuffer({"ab", "cd"});
    const Layout layout(buffer, 80, true);
    const Viewport viewport(24, 80);
    const std::string frame = bnote::renderFrame(layout, viewport, bnote::BufferRange{{0, 1}, {1, 1}});
    EXPECT_NE(frame.find("a\x1b[7mb\x1b[0m"), std::string::npos);
    EXPECT_NE(frame.find("\x1b[7mc\x1b[0md"), std::string::npos);
}

TEST(RendererTest, NoSelectionDrawsNoReverseVideo) {
    EXPECT_EQ(render(linesBuffer({"hello"}), 24, 80).find("\x1b[7m"), std::string::npos);
}

class RendererSessionTest : public ::testing::Test {
protected:
    void SetUp() override {
        char* old = nullptr;
        std::size_t len = 0;
        if (_dupenv_s(&old, &len, "LOCALAPPDATA") == 0 && old != nullptr) oldLocalAppData_ = old;
        std::free(old);
        const std::filesystem::path dir =
            std::filesystem::temp_directory_path() / "bnote_renderer_test";
        std::filesystem::create_directories(dir);
        _putenv_s("LOCALAPPDATA", dir.string().c_str());
    }
    void TearDown() override {
        _putenv_s("LOCALAPPDATA", oldLocalAppData_ ? oldLocalAppData_->c_str() : "");
    }

    void press(bnote::KeyType type, char32_t ch = U'\0') { session.handle({type, ch}); }
    void type(const std::string& text) {
        for (char32_t cp : bnote::toCodePoints(text)) press(bnote::KeyType::Char, cp);
    }
    // Saves under a fresh name, then edits and saves again so two versions exist.
    void makeTwoVersions() {
        type("alpha");
        press(bnote::KeyType::Save);
        type("doc");
        press(bnote::KeyType::Save);
        press(bnote::KeyType::Backspace);
        type("X");
        press(bnote::KeyType::Save);
    }
    std::string draw(std::size_t rows = 10, std::size_t cols = 60) {
        session.editor().setViewSize(rows - 1, cols);
        return bnote::renderSession(session, {rows, cols});
    }

    std::optional<std::string> oldLocalAppData_;
    FakeStore store;
    std::int64_t now = 1000;
    bnote::Session session{store, [this] { return now += 10; }, "C:\\work"};
};

} // namespace

TEST_F(RendererSessionTest, BottomRowShowsSaveInternallyTitle) {
    press(bnote::KeyType::Save);
    type("abc");
    const std::string frame = draw();
    EXPECT_NE(frame.find("Save Internally: abc"), std::string::npos);
}

TEST_F(RendererSessionTest, BottomRowShowsSaveExternallyTitle) {
    press(bnote::KeyType::SaveExternal);
    const std::string frame = draw();
    EXPECT_NE(frame.find("Save Externally: C:\\work"), std::string::npos);
}

TEST_F(RendererSessionTest, MessageShownOnBottomRow) {
    type("x");
    press(bnote::KeyType::Save);
    type("doc");
    press(bnote::KeyType::Save);
    ASSERT_EQ(session.message(), "Saved");
    const std::string frame = draw();
    // Row 9 of 10 is the status row, row 10 the shortcut bar.
    EXPECT_NE(frame.find("\x1b[9;1H"), std::string::npos);
    EXPECT_NE(frame.find("|  Saved"), std::string::npos);
}

TEST_F(RendererSessionTest, EditorAreaIsTwoRowsShorter) {
    type("hello");
    const std::string frame = draw(5, 20);
    std::size_t breaks = 0;
    for (std::size_t at = frame.find("\r\n"); at != std::string::npos;
         at = frame.find("\r\n", at + 2)) {
        ++breaks;
    }
    EXPECT_EQ(breaks, 2u);  // 3 editor rows; the status row and shortcut bar follow them
}

TEST_F(RendererSessionTest, AddedLinesUseGreenEscape) {
    makeTwoVersions();
    press(bnote::KeyType::History);
    ASSERT_EQ(session.mode(), bnote::SessionMode::History);
    const std::string frame = draw();
    EXPECT_NE(frame.find("\x1b[32m"), std::string::npos);
    EXPECT_NE(frame.find("\x1b[0m"), std::string::npos);
}

TEST_F(RendererSessionTest, RemovedLinesUseRedEscape) {
    makeTwoVersions();
    press(bnote::KeyType::History);
    const std::string frame = draw();
    EXPECT_NE(frame.find("\x1b[31m"), std::string::npos);
}

TEST_F(RendererSessionTest, HistoryListsVersionsNewestFirstNumberedFromOne) {
    makeTwoVersions();
    press(bnote::KeyType::History);
    const std::string frame = draw();
    const std::size_t two = frame.find("Version 2");
    const std::size_t one = frame.find("Version 1");
    ASSERT_NE(two, std::string::npos);
    ASSERT_NE(one, std::string::npos);
    EXPECT_LT(two, one);
}

TEST_F(RendererSessionTest, WholeTextViewShowsUnchangedLinesToo) {
    type("keep");
    press(bnote::KeyType::Enter);
    type("one");
    press(bnote::KeyType::Save);
    press(bnote::KeyType::Backspace);
    press(bnote::KeyType::Backspace);
    press(bnote::KeyType::Backspace);
    type("two");
    press(bnote::KeyType::Save);
    press(bnote::KeyType::History);
    ASSERT_EQ(session.mode(), bnote::SessionMode::History);
    EXPECT_EQ(draw().find("|keep"), std::string::npos);  // changes only: keep is unchanged
    press(bnote::KeyType::Char, U't');
    EXPECT_NE(draw().find("|keep"), std::string::npos);
    EXPECT_NE(draw(10, 80).find("Changes only"), std::string::npos);
}

TEST_F(RendererSessionTest, TextColumnScrollsOnItsOwnWithoutMovingTheList) {
    session.setScreenSize(10, 60);
    type("line0");
    for (int i = 1; i < 20; ++i) {
        press(bnote::KeyType::Enter);
        type("line" + std::to_string(i));
    }
    press(bnote::KeyType::Save);
    type("scrolltest");
    press(bnote::KeyType::Enter);
    press(bnote::KeyType::History);
    press(bnote::KeyType::Char, U't');
    EXPECT_NE(draw().find("|line0"), std::string::npos);
    press(bnote::KeyType::Tab);
    for (int i = 0; i < 12; ++i) press(bnote::KeyType::Down);
    const std::string frame = draw();
    EXPECT_NE(frame.find("|line12"), std::string::npos);
    EXPECT_EQ(frame.find("|line0\r"), std::string::npos);
    EXPECT_NE(frame.find("> Version 1"), std::string::npos);  // the list still shows its selection
}

TEST_F(RendererSessionTest, HistoryRowShowsVersionTimeInUtc) {
    bnote::Session timed{store, [] { return std::int64_t{0}; }, "C:\\work"};
    timed.handle({bnote::KeyType::Char, U'a'});
    timed.handle({bnote::KeyType::Save, U'\0'});
    for (char32_t c : bnote::toCodePoints("timed")) timed.handle({bnote::KeyType::Char, c});
    timed.handle({bnote::KeyType::Save, U'\0'});
    timed.handle({bnote::KeyType::History, U'\0'});
    ASSERT_EQ(timed.mode(), bnote::SessionMode::History);
    timed.editor().setViewSize(9, 80);
    const std::string frame = bnote::renderSession(timed, {10, 80});
    EXPECT_NE(frame.find("1970-01-01 00:00:00 UTC"), std::string::npos);
}

TEST_F(RendererSessionTest, PromptKeepsErrorMessageVisibleOnBottomRow) {
    const std::optional<std::string> path = bnote::internalPathFor("notes");
    ASSERT_TRUE(path.has_value());
    store.files[*path] = "existing";
    type("x");
    press(bnote::KeyType::Save);
    type("notes");
    press(bnote::KeyType::Save);
    ASSERT_EQ(session.mode(), bnote::SessionMode::NamePrompt);
    ASSERT_FALSE(session.message().empty());
    const std::string frame = draw(10, 120);
    const std::string expected = "Save Internally: notes  -  " + session.message();
    EXPECT_NE(frame.find(expected), std::string::npos);
}

TEST_F(RendererSessionTest, PromptMessageIsCutToScreenWidth) {
    const std::optional<std::string> path = bnote::internalPathFor("notes");
    ASSERT_TRUE(path.has_value());
    store.files[*path] = "existing";
    press(bnote::KeyType::Save);
    type("notes");
    press(bnote::KeyType::Save);
    // At 44 columns the status row is cut partway through the message, and nothing more of it shows.
    const std::string frame = draw(10, 44);
    EXPECT_NE(frame.find("Save Internally: notes  -  A"), std::string::npos);
    EXPECT_EQ(frame.find("document"), std::string::npos);
}

TEST_F(RendererSessionTest, PromptShowsKeyHintWhenItFits) {
    press(bnote::KeyType::Save);
    type("abc");
    // The shortcut bar lists the prompt's keys whole, and drops them when they do not fit.
    EXPECT_NE(draw(10, 80).find("Enter or F2 Save   |   Esc Cancel"), std::string::npos);
    EXPECT_EQ(draw(10, 30).find("Esc Cancel"), std::string::npos);
}
