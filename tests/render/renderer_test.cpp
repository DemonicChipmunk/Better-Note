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
