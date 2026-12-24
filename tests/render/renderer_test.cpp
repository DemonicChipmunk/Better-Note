#include <gtest/gtest.h>

#include <string>
#include <vector>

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
#include "../support/environment.h"
#include "../support/ranges.h"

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
        oldStorageRoot_ = bnote_test::getEnv(bnote_test::storageEnvName());
        const std::filesystem::path dir =
            std::filesystem::temp_directory_path() / "bnote_renderer_test";
        std::filesystem::create_directories(dir);
        bnote_test::setEnv(bnote_test::storageEnvName(), dir.string());
    }
    void TearDown() override {
        bnote_test::setEnv(bnote_test::storageEnvName(), oldStorageRoot_);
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
    void openHistoryWith(const std::vector<bnote::VersionTrigger>& reasons);

    std::optional<std::string> oldStorageRoot_;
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

TEST_F(RendererSessionTest, OpeningAnOldDocumentShowsTheUpgradeWarningAndAnswers) {
    store.files[*bnote::internalPathFor("old")] =
        "BNOTE 1\nCURRENT 2\nhiVERSIONS 1\nVERSION 0 1700000000 2\nhi";
    ASSERT_TRUE(session.openDocument(*bnote::internalPathFor("old")));
    ASSERT_EQ(session.mode(), bnote::SessionMode::ConfirmUpgrade);
    const std::string frame = draw(10, 100);
    EXPECT_NE(frame.find("old.bnote  |  Older file format. Upgrading makes it unreadable by earlier versions of bnote."),
              std::string::npos);
    EXPECT_NE(frame.find("Y Upgrade   |   A Always upgrade   |   N or Esc Not now (read-only)"), std::string::npos);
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

// Opens a stored document whose versions have the given reasons (oldest first) and shows its history.
void RendererSessionTest::openHistoryWith(const std::vector<bnote::VersionTrigger>& reasons) {
    std::vector<bnote::StoredVersion> versions;
    std::int64_t at = 0;
    for (bnote::VersionTrigger reason : reasons) versions.push_back({at += 60, "text", reason});
    const std::optional<std::string> path = bnote::internalPathFor("notes");
    ASSERT_TRUE(path.has_value());
    store.files[*path] = bnote::serializeDocument({"now", versions});
    ASSERT_TRUE(session.openDocument(*path));
    press(bnote::KeyType::History);
    ASSERT_EQ(session.mode(), bnote::SessionMode::History);
}

TEST_F(RendererSessionTest, HistoryRowsShowTheReasonEachVersionWasSaved) {
    using bnote::VersionTrigger;
    openHistoryWith({VersionTrigger::Manual, VersionTrigger::Close, VersionTrigger::Characters,
                     VersionTrigger::Time, VersionTrigger::Revert});
    const std::string frame = draw(10, 80);
    // Newest first: the revert is version 5.
    const std::size_t revert = frame.find("UTC  revert");
    const std::size_t time = frame.find("UTC  time");
    const std::size_t chars = frame.find("UTC  chars");
    const std::size_t close = frame.find("UTC  close");
    const std::size_t save = frame.find("UTC  save");
    ASSERT_NE(revert, std::string::npos);
    ASSERT_NE(time, std::string::npos);
    ASSERT_NE(chars, std::string::npos);
    ASSERT_NE(close, std::string::npos);
    ASSERT_NE(save, std::string::npos);
    EXPECT_LT(revert, time);
    EXPECT_LT(time, chars);
    EXPECT_LT(chars, close);
    EXPECT_LT(close, save);
}

TEST_F(RendererSessionTest, HistoryReasonsLineUpInOneColumn) {
    using bnote::VersionTrigger;
    std::vector<VersionTrigger> reasons(10, VersionTrigger::Manual);  // versions 1 to 10: two digit numbers
    reasons[0] = VersionTrigger::Close;
    openHistoryWith(reasons);
    const std::string frame = draw(12, 80);
    // The column of the tag, counted from the row's start; the first row is skipped because the frame
    // opens with cursor escape codes in front of it.
    const std::size_t secondRow = frame.find("\r\n") + 2;
    auto columnOf = [&](const std::string& tag) {
        const std::size_t at = frame.find(tag, secondRow);
        const std::size_t rowStart = frame.rfind("\r\n", at);
        return at - (rowStart + 2);
    };
    // Version 1 has a one digit number and version 10 two, yet their tags start in the same column.
    ASSERT_NE(frame.find("close"), std::string::npos);
    ASSERT_NE(frame.find("save"), std::string::npos);
    EXPECT_EQ(columnOf("close"), columnOf("save"));
}

TEST_F(RendererSessionTest, HistoryRowOfUnknownReasonHasNoTag) {
    using bnote::VersionTrigger;
    openHistoryWith({VersionTrigger::Unknown, VersionTrigger::Manual});
    const std::string frame = draw(10, 80);
    EXPECT_NE(frame.find("UTC  save"), std::string::npos);
    const std::size_t versionOne = frame.find("Version 1");
    ASSERT_NE(versionOne, std::string::npos);
    const std::size_t utc = frame.find(" UTC", versionOne);
    ASSERT_NE(utc, std::string::npos);
    const std::size_t divider = frame.find('|', utc);
    ASSERT_NE(divider, std::string::npos);
    EXPECT_EQ(frame.substr(utc + 4, divider - (utc + 4)).find_first_not_of(' '), std::string::npos);  // only padding
}

TEST_F(RendererSessionTest, HistoryDropsTheReasonBeforeCuttingTheTimeOnANarrowScreen) {
    using bnote::VersionTrigger;
    openHistoryWith({VersionTrigger::Manual});
    const std::string frame = draw(10, 60);
    EXPECT_NE(frame.find("1970-01-01 00:01:00 UTC"), std::string::npos);
    EXPECT_EQ(frame.find("save"), std::string::npos);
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

// ---- highlights ----

namespace {

using bnote::BufferRange;
using bnote::Highlight;
using bnote_test::Marked;
using bnote_test::Ranges;
using bnote_test::mark;
using bnote_test::range;

// The looks, written out so these tests do not just repeat the renderer. A highlight is the
// color as the background (40 + the color) with black text, or white text on black. A selected
// highlight is reverse video, as a selection is, with the color set and underlined: the text takes
// the highlight's color and the background stays the one every selection has.
constexpr const char* kHighlight = "\x1b[30;43m";               // the default: black on yellow
constexpr const char* kSelected = "\x1b[7m";                     // a selection: reverse video
constexpr const char* kSelectedHighlight = "\x1b[43;7;4m";       // both, in the default color
constexpr const char* kReset = "\x1b[0m";

// The look of a highlight, and of a selected one, for each color 0 to 7.
constexpr const char* kHighlightByColor[8] = {"\x1b[97;40m", "\x1b[30;41m", "\x1b[30;42m", "\x1b[30;43m",
                                              "\x1b[30;44m", "\x1b[30;45m", "\x1b[30;46m", "\x1b[30;47m"};
constexpr const char* kSelectedHighlightByColor[8] = {
    "\x1b[40;7;4m", "\x1b[41;7;4m", "\x1b[42;7;4m", "\x1b[43;7;4m",
    "\x1b[44;7;4m", "\x1b[45;7;4m", "\x1b[46;7;4m", "\x1b[47;7;4m"};

// Renders the buffer with the given selection and highlights, scrolled the way the editor does.
std::string renderColored(const TextBuffer& buffer, const std::optional<BufferRange>& selection,
                          const Marked& highlights, std::size_t height = 24,
                          std::size_t width = 80, bool wrap = true) {
    const Layout layout(buffer, width, wrap);
    Viewport viewport(height, width);
    const CursorPosition cursor = layout.cursor();
    viewport.scrollTo(cursor.visualRow, wrap ? 0 : cursor.column);
    return bnote::renderFrame(layout, viewport, selection, highlights);
}

// The same with every highlight in the default color.
std::string renderMarked(const TextBuffer& buffer, const std::optional<BufferRange>& selection,
                         const Ranges& highlights, std::size_t height = 24,
                         std::size_t width = 80, bool wrap = true) {
    Marked colored;
    for (const BufferRange& r : highlights) colored.push_back({r, bnote::kDefaultHighlightColor});
    return renderColored(buffer, selection, colored, height, width, wrap);
}

std::string join(std::initializer_list<const char*> parts) {
    std::string out;
    for (const char* part : parts) out += part;
    return out;
}

} // namespace

TEST(RendererHighlightTest, HighlightedTextIsDrawnWithItsOwnStyle) {
    const std::string frame = renderMarked(linesBuffer({"hello"}), std::nullopt, {range(0, 1, 0, 3)});
    EXPECT_NE(frame.find(join({"h", kHighlight, "el", kReset, "lo"})), std::string::npos);
}

TEST(RendererHighlightTest, ASelectedHighlightSetsNoTextColorSoItsBackgroundIsTheSelectionsOwn) {
    // Under reverse video a set text color becomes the background, which is what made it black.
    const std::string frame = renderMarked(linesBuffer({"hello"}), bnote::BufferRange{{0, 0}, {0, 5}}, {range(0, 1, 0, 3)});
    for (const char* textColor : {"\x1b[30;", "\x1b[97;", ";30;", ";97;"}) {
        EXPECT_EQ(frame.find(textColor), std::string::npos) << textColor;
    }
    EXPECT_NE(frame.find(join({kSelected, "h", kReset, kSelectedHighlight, "el", kReset, kSelected, "lo"})),
              std::string::npos);
}

TEST(RendererHighlightTest, NoHighlightsDrawsNoHighlightStyle) {
    const TextBuffer buffer = linesBuffer({"hello", "world"});
    const std::string frame = renderMarked(buffer, std::nullopt, {});
    EXPECT_EQ(frame.find(kHighlight), std::string::npos);
    EXPECT_EQ(frame.find(kSelectedHighlight), std::string::npos);
    EXPECT_EQ(frame, render(buffer, 24, 80));
}

TEST(RendererHighlightTest, TheStyleEndsBeforeTheClearToEndOfLine) {
    const std::string frame = renderMarked(linesBuffer({"hello"}), std::nullopt, {range(0, 3, 0, 5)});
    EXPECT_NE(frame.find(join({"hel", kHighlight, "lo", kReset, "\x1b[K"})), std::string::npos);
}

TEST(RendererHighlightTest, SeveralHighlightsOnOneLine) {
    const std::string frame =
        renderMarked(linesBuffer({"abcdef"}), std::nullopt, {range(0, 0, 0, 1), range(0, 3, 0, 5)});
    EXPECT_NE(frame.find(join({kHighlight, "a", kReset, "bc", kHighlight, "de", kReset, "f"})),
              std::string::npos);
}

TEST(RendererHighlightTest, HighlightSpanningLinesIsStyledOnEachLine) {
    const std::string frame =
        renderMarked(linesBuffer({"ab", "cd", "ef"}), std::nullopt, {range(0, 1, 2, 1)});
    EXPECT_NE(frame.find(join({"a", kHighlight, "b", kReset, "\x1b[K\r\n", kHighlight, "cd", kReset,
                               "\x1b[K\r\n", kHighlight, "e", kReset, "f"})),
              std::string::npos);
}

TEST(RendererHighlightTest, HighlightPassingThroughAnEmptyLineNeedsNoStyleThere) {
    const std::string frame =
        renderMarked(linesBuffer({"ab", "", "cd"}), std::nullopt, {range(0, 1, 2, 1)});
    EXPECT_NE(frame.find(join({"a", kHighlight, "b", kReset, "\x1b[K\r\n\x1b[K\r\n", kHighlight, "c",
                               kReset, "d"})),
              std::string::npos);
}

TEST(RendererHighlightTest, HighlightContinuesOnTheNextRowOfAWrappedLine) {
    // Five columns: "abcde" on the first row, "fghij" on the second.
    const std::string frame =
        renderMarked(linesBuffer({"abcdefghij"}), std::nullopt, {range(0, 3, 0, 7)}, 3, 5);
    EXPECT_NE(frame.find(join({"abc", kHighlight, "de", kReset, "\x1b[K\r\n", kHighlight, "fg", kReset,
                               "hij"})),
              std::string::npos);
}

TEST(RendererHighlightTest, WideCharactersAreStyledWhole) {
    const std::string frame = renderMarked(linesBuffer({"日本語"}), std::nullopt, {range(0, 1, 0, 2)});
    EXPECT_NE(frame.find(join({"日", kHighlight, "本", kReset, "語"})), std::string::npos);
}

TEST(RendererHighlightTest, HighlightPartlyScrolledOutOfTheViewportShowsTheVisiblePart) {
    // Unwrapped and five columns wide: the view has scrolled so that only "ghij" shows.
    const std::string frame = renderMarked(linesBuffer({"abcdefghij"}), std::nullopt,
                                           {range(0, 4, 0, 8)}, 2, 5, false);
    EXPECT_NE(frame.find(join({kHighlight, "gh", kReset, "ij\x1b[K"})), std::string::npos);
    EXPECT_EQ(frame.find("abcdef"), std::string::npos);
}

TEST(RendererHighlightTest, HighlightEntirelyOutOfViewDrawsNothing) {
    const std::string frame = renderMarked(linesBuffer({"abcdefghij"}), std::nullopt,
                                           {range(0, 0, 0, 3)}, 2, 5, false);
    EXPECT_EQ(frame.find(kHighlight), std::string::npos);
}

TEST(RendererHighlightTest, HighlightsOnRowsAboveTheViewportDrawNothing) {
    const TextBuffer buffer = linesBuffer({"a", "b", "c", "d", "e"});  // shows rows 3 and 4
    const std::string frame = renderMarked(buffer, std::nullopt, {range(0, 0, 1, 1)}, 2, 80);
    EXPECT_EQ(frame.find(kHighlight), std::string::npos);
}

TEST(RendererHighlightTest, OnlyTheRowsInTheViewportAreStyledWhenManyHighlightsExist) {
    const TextBuffer buffer = linesBuffer({"a", "b", "c", "d", "e"});
    const std::string frame = renderMarked(
        buffer, std::nullopt, {range(0, 0, 0, 1), range(2, 0, 2, 1), range(4, 0, 4, 1)}, 2, 80);
    // Rows 3 and 4 show: only the highlight on row 4 is drawn.
    EXPECT_NE(frame.find(join({"d\x1b[K\r\n", kHighlight, "e", kReset})), std::string::npos);
    EXPECT_EQ(frame.find(join({kHighlight, "a"})), std::string::npos);
    EXPECT_EQ(frame.find(join({kHighlight, "c"})), std::string::npos);
}

TEST(RendererHighlightTest, HighlightsDoNotMoveTheCursor) {
    const TextBuffer buffer = linesBuffer({"hello"});
    const std::string frame = renderMarked(buffer, std::nullopt, {range(0, 0, 0, 5)});
    EXPECT_NE(frame.find("\x1b[1;6H\x1b[?25h"), std::string::npos);
}

TEST(RendererHighlightTest, SelectionOverHighlightHasItsOwnStyle) {
    const std::string frame = renderMarked(linesBuffer({"hello"}), range(0, 0, 0, 5), {range(0, 1, 0, 3)});
    EXPECT_NE(frame.find(join({kSelected, "h", kReset, kSelectedHighlight, "el", kReset, kSelected, "lo",
                               kReset})),
              std::string::npos);
}

TEST(RendererHighlightTest, SelectionPartlyOverAHighlightSwitchesStylesAtTheRightCharacters) {
    // "abcde": a, b highlighted; c selected and highlighted; d, e selected.
    const std::string frame =
        renderMarked(linesBuffer({"abcde"}), range(0, 2, 0, 5), {range(0, 0, 0, 3)});
    EXPECT_NE(frame.find(join({kHighlight, "ab", kReset, kSelectedHighlight, "c", kReset, kSelected, "de",
                               kReset})),
              std::string::npos);
}

TEST(RendererHighlightTest, HighlightPartlyInsideTheSelectionToTheRight) {
    // "abcde": a, b selected; c, d selected and highlighted; e highlighted.
    const std::string frame =
        renderMarked(linesBuffer({"abcde"}), range(0, 0, 0, 4), {range(0, 2, 0, 5)});
    EXPECT_NE(frame.find(join({kSelected, "ab", kReset, kSelectedHighlight, "cd", kReset, kHighlight, "e",
                               kReset})),
              std::string::npos);
}

TEST(RendererHighlightTest, SelectionInsideAHighlightReturnsToTheHighlightAfterwards) {
    const std::string frame =
        renderMarked(linesBuffer({"abcdef"}), range(0, 2, 0, 4), {range(0, 0, 0, 6)});
    EXPECT_NE(frame.find(join({kHighlight, "ab", kReset, kSelectedHighlight, "cd", kReset, kHighlight, "ef",
                               kReset})),
              std::string::npos);
}

TEST(RendererHighlightTest, SelectionNextToAHighlightKeepsBothStylesApart) {
    const std::string frame =
        renderMarked(linesBuffer({"abcd"}), range(0, 0, 0, 2), {range(0, 2, 0, 4)});
    EXPECT_NE(frame.find(join({kSelected, "ab", kReset, kHighlight, "cd", kReset})), std::string::npos);
    EXPECT_EQ(frame.find(kSelectedHighlight), std::string::npos);
}

TEST(RendererHighlightTest, SelectionAcrossLinesOverAHighlightOnOneOfThem) {
    const std::string frame =
        renderMarked(linesBuffer({"ab", "cd"}), range(0, 0, 1, 2), {range(1, 0, 1, 1)});
    EXPECT_NE(frame.find(join({kSelected, "ab", kReset, "\x1b[K\r\n", kSelectedHighlight, "c", kReset,
                               kSelected, "d", kReset})),
              std::string::npos);
}

TEST(RendererHighlightTest, PlainSelectionIsStillReverseVideo) {
    const std::string frame = renderMarked(linesBuffer({"hello"}), range(0, 1, 0, 3), {});
    EXPECT_NE(frame.find(join({"h", kSelected, "el", kReset, "lo"})), std::string::npos);
}

TEST(RendererHighlightTest, ThePlainHighlightAndSelectionLooksAreAllDifferent) {
    const std::string plainHighlight = renderMarked(linesBuffer({"x"}), std::nullopt, {range(0, 0, 0, 1)});
    const std::string plainSelection = renderMarked(linesBuffer({"x"}), range(0, 0, 0, 1), {});
    const std::string both = renderMarked(linesBuffer({"x"}), range(0, 0, 0, 1), {range(0, 0, 0, 1)});
    EXPECT_NE(plainHighlight, plainSelection);
    EXPECT_NE(plainHighlight, both);
    EXPECT_NE(plainSelection, both);
}

TEST_F(RendererSessionTest, HighlightedTextIsDrawnInTheEditor) {
    type("hello");
    press(bnote::KeyType::Home);
    for (int i = 0; i < 3; ++i) press(bnote::KeyType::ShiftRight);
    press(bnote::KeyType::Highlight);
    press(bnote::KeyType::Escape);
    EXPECT_NE(draw().find(join({kHighlight, "hel", kReset, "lo"})), std::string::npos);
}

TEST_F(RendererSessionTest, SelectedHighlightedTextIsDrawnWithTheOverlapStyle) {
    type("hello");
    press(bnote::KeyType::Home);
    for (int i = 0; i < 3; ++i) press(bnote::KeyType::ShiftRight);
    press(bnote::KeyType::Highlight);  // the selection stays
    EXPECT_NE(draw().find(join({kSelectedHighlight, "hel", kReset, "lo"})), std::string::npos);
}

// ---- highlight colors ----

TEST(RendererHighlightColorTest, EveryColorHasItsOwnBackground) {
    for (int color = 0; color < 8; ++color) {
        SCOPED_TRACE(color);
        const std::string frame = renderColored(linesBuffer({"hello"}), std::nullopt,
                                                {mark(0, 1, 0, 3, static_cast<bnote::HighlightColor>(color))});
        EXPECT_NE(frame.find(join({"h", kHighlightByColor[color], "el", kReset, "lo"})), std::string::npos);
    }
}

TEST(RendererHighlightColorTest, BlackIsDrawnWithWhiteText) {
    const std::string frame = renderColored(linesBuffer({"hello"}), std::nullopt, {mark(0, 1, 0, 3, bnote::kBlack)});
    EXPECT_NE(frame.find("h\x1b[97;40mel\x1b[0mlo"), std::string::npos);
}

TEST(RendererHighlightColorTest, EveryOtherColorIsDrawnWithBlackText) {
    for (int color = 1; color < 8; ++color) {
        SCOPED_TRACE(color);
        const std::string frame = renderColored(linesBuffer({"a"}), std::nullopt,
                                                {mark(0, 0, 0, 1, static_cast<bnote::HighlightColor>(color))});
        EXPECT_NE(frame.find("\x1b[30;4"), std::string::npos);
    }
}

TEST(RendererHighlightColorTest, TheEightLooksAreAllDifferent) {
    std::vector<std::string> frames;
    for (int color = 0; color < 8; ++color) {
        frames.push_back(renderColored(linesBuffer({"a"}), std::nullopt,
                                       {mark(0, 0, 0, 1, static_cast<bnote::HighlightColor>(color))}));
    }
    for (std::size_t i = 0; i < frames.size(); ++i) {
        for (std::size_t j = i + 1; j < frames.size(); ++j) EXPECT_NE(frames[i], frames[j]) << i << " vs " << j;
    }
}

TEST(RendererHighlightColorTest, NeighboursOfDifferentColorsSwitchStyleAtTheBoundary) {
    const std::string frame = renderColored(linesBuffer({"abcdef"}), std::nullopt,
                                            {mark(0, 1, 0, 3, bnote::kRed), mark(0, 3, 0, 5, bnote::kBlue)});
    EXPECT_NE(frame.find(join({"a", kHighlightByColor[1], "bc", kReset, kHighlightByColor[4], "de", kReset, "f"})),
              std::string::npos);
}

TEST(RendererHighlightColorTest, SeparatedHighlightsEachKeepTheirOwnColor) {
    const std::string frame = renderColored(linesBuffer({"abcdef"}), std::nullopt,
                                            {mark(0, 0, 0, 1, bnote::kGreen), mark(0, 4, 0, 6, bnote::kMagenta)});
    EXPECT_NE(frame.find(join({kHighlightByColor[2], "a", kReset, "bcd", kHighlightByColor[5], "ef", kReset})),
              std::string::npos);
}

TEST(RendererHighlightColorTest, ASelectedHighlightKeepsItsColorAndAddsReverseVideoAndUnderline) {
    for (int color = 0; color < 8; ++color) {
        SCOPED_TRACE(color);
        const std::string frame = renderColored(linesBuffer({"hello"}), range(0, 0, 0, 5),
                                                {mark(0, 1, 0, 3, static_cast<bnote::HighlightColor>(color))});
        EXPECT_NE(frame.find(join({kSelected, "h", kReset, kSelectedHighlightByColor[color], "el", kReset,
                                   kSelected, "lo", kReset})),
                  std::string::npos);
    }
}

TEST(RendererHighlightColorTest, ASelectedHighlightLooksDifferentFromBothPlainLooksForEveryColor) {
    for (int color = 0; color < 8; ++color) {
        SCOPED_TRACE(color);
        const auto c = static_cast<bnote::HighlightColor>(color);
        const std::string plainHighlight = renderColored(linesBuffer({"x"}), std::nullopt, {mark(0, 0, 0, 1, c)});
        const std::string plainSelection = renderColored(linesBuffer({"x"}), range(0, 0, 0, 1), {});
        const std::string both = renderColored(linesBuffer({"x"}), range(0, 0, 0, 1), {mark(0, 0, 0, 1, c)});
        EXPECT_NE(both, plainHighlight);
        EXPECT_NE(both, plainSelection);
    }
}

TEST(RendererHighlightColorTest, TheSelectionOverTwoColorsSwitchesBetweenTheirSelectedLooks) {
    const std::string frame = renderColored(linesBuffer({"abcd"}), range(0, 0, 0, 4),
                                            {mark(0, 0, 0, 2, bnote::kRed), mark(0, 2, 0, 4, bnote::kGreen)});
    EXPECT_NE(frame.find(join({kSelectedHighlightByColor[1], "ab", kReset, kSelectedHighlightByColor[2], "cd",
                               kReset})),
              std::string::npos);
}

TEST(RendererHighlightColorTest, PartialOverlapKeepsEachHighlightsColorOutsideTheSelection) {
    // "abcdef": a, b red; c, d green; e, f unhighlighted. The selection covers b, c and d.
    const std::string frame = renderColored(linesBuffer({"abcdef"}), range(0, 1, 0, 4),
                                            {mark(0, 0, 0, 2, bnote::kRed), mark(0, 2, 0, 4, bnote::kGreen)});
    EXPECT_NE(frame.find(join({kHighlightByColor[1], "a", kReset, kSelectedHighlightByColor[1], "b", kReset,
                               kSelectedHighlightByColor[2], "cd", kReset, "ef"})),
              std::string::npos);
}

TEST(RendererHighlightColorTest, ColorsContinueOnTheNextRowOfAWrappedLine) {
    const std::string frame = renderColored(linesBuffer({"abcdefghij"}), std::nullopt,
                                            {mark(0, 3, 0, 7, bnote::kCyan)}, 3, 5);
    EXPECT_NE(frame.find(join({"abc", kHighlightByColor[6], "de", kReset, "\x1b[K\r\n", kHighlightByColor[6], "fg",
                               kReset, "hij"})),
              std::string::npos);
}

TEST(RendererHighlightColorTest, ColorsOnDifferentLinesStayWithTheirLines) {
    const std::string frame = renderColored(linesBuffer({"ab", "cd"}), std::nullopt,
                                            {mark(0, 0, 0, 2, bnote::kRed), mark(1, 0, 1, 2, bnote::kBlue)});
    EXPECT_NE(frame.find(join({kHighlightByColor[1], "ab", kReset, "\x1b[K\r\n", kHighlightByColor[4], "cd", kReset})),
              std::string::npos);
}

TEST_F(RendererSessionTest, ARecoloredHighlightIsDrawnInItsColor) {
    type("hello");
    press(bnote::KeyType::Home);
    for (int i = 0; i < 3; ++i) press(bnote::KeyType::ShiftRight);
    press(bnote::KeyType::Highlight);
    type("r");  // F4 then r: red
    press(bnote::KeyType::Escape);
    EXPECT_NE(draw().find(join({kHighlightByColor[1], "hel", kReset, "lo"})), std::string::npos);
}
