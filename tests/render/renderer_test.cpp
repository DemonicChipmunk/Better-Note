#include <gtest/gtest.h>

#include <string>

#include "bnote/editor/text_buffer.h"
#include "bnote/editor/viewport.h"
#include "bnote/render/renderer.h"
#include "bnote/text/utf8.h"

namespace {

using bnote::TextBuffer;
using bnote::Viewport;
using bnote::renderFrame;

void typeText(TextBuffer& buffer, const std::string& text) {
    for (char32_t cp : bnote::toCodePoints(text)) {
        buffer.insert(cp);
    }
}

} // namespace

TEST(RendererTest, FrameStartsByMovingToTopLeftAndHidesCursorWhileDrawing) {
    const std::string frame = renderFrame(TextBuffer{}, Viewport(24));

    EXPECT_EQ(frame.rfind("\x1b[?25l\x1b[H", 0), 0u);
}

TEST(RendererTest, FrameEndsByPositioningAndShowingCursor) {
    TextBuffer buffer;
    typeText(buffer, "abc");
    const std::string frame = renderFrame(buffer, Viewport(24));

    const std::string suffix = "\x1b[1;4H\x1b[?25h";
    ASSERT_GE(frame.size(), suffix.size());
    EXPECT_EQ(frame.substr(frame.size() - suffix.size()), suffix);
}

TEST(RendererTest, LinesAreWrittenWithClearToEndOfLineAndCrLfBetween) {
    TextBuffer buffer;
    typeText(buffer, "hello");
    buffer.newline();
    typeText(buffer, "world");

    const std::string frame = renderFrame(buffer, Viewport(24));

    EXPECT_NE(frame.find("hello\x1b[K\r\nworld\x1b[K"), std::string::npos);
}

TEST(RendererTest, CursorIsPlacedAtOneBasedRowAndColumn) {
    TextBuffer buffer;
    typeText(buffer, "ab");
    buffer.newline();
    typeText(buffer, "cd");
    buffer.moveLeft();

    const std::string frame = renderFrame(buffer, Viewport(24));

    EXPECT_NE(frame.find("\x1b[2;2H"), std::string::npos);
}

TEST(RendererTest, EmptyBufferPlacesCursorAtTopLeft) {
    const std::string frame = renderFrame(TextBuffer{}, Viewport(24));

    EXPECT_NE(frame.find("\x1b[1;1H"), std::string::npos);
}

TEST(RendererTest, MultiByteTextIsWrittenUnchanged) {
    TextBuffer buffer;
    typeText(buffer, "\xC3\xA9\xE4\xB8\xAD");

    const std::string frame = renderFrame(buffer, Viewport(24));

    EXPECT_NE(frame.find("\xC3\xA9\xE4\xB8\xAD\x1b[K"), std::string::npos);
}

TEST(RendererTest, WideCharacterAdvancesCursorByItsDisplayWidth) {
    TextBuffer buffer;
    typeText(buffer, "\xE4\xB8\xAD"); // 中 is two columns wide

    const std::string frame = renderFrame(buffer, Viewport(24));

    EXPECT_NE(frame.find("\x1b[1;3H\x1b[?25h"), std::string::npos);
}

TEST(RendererTest, CombiningMarkDoesNotAdvanceCursor) {
    TextBuffer buffer;
    typeText(buffer, "e\xCC\x81"); // e followed by combining acute accent

    const std::string frame = renderFrame(buffer, Viewport(24));

    EXPECT_NE(frame.find("\x1b[1;2H\x1b[?25h"), std::string::npos);
}

TEST(RendererTest, OnlyLinesInsideViewportAreDrawn) {
    TextBuffer buffer;
    for (const char* line : {"a", "b", "c", "d", "e"}) {
        typeText(buffer, line);
        if (std::string(line) != "e") {
            buffer.newline();
        }
    }
    Viewport viewport(2);
    viewport.scrollToCursor(buffer); // cursor on row 4 -> shows rows 3 and 4

    const std::string frame = renderFrame(buffer, viewport);

    EXPECT_NE(frame.find("d\x1b[K\r\ne\x1b[K"), std::string::npos);
    EXPECT_EQ(frame.find("a\x1b[K"), std::string::npos);
    EXPECT_EQ(frame.find("c\x1b[K"), std::string::npos);
}

TEST(RendererTest, CursorIsPlacedRelativeToViewportTop) {
    TextBuffer buffer;
    for (const char* line : {"a", "b", "c", "d", "e"}) {
        typeText(buffer, line);
        if (std::string(line) != "e") {
            buffer.newline();
        }
    }
    Viewport viewport(2);
    viewport.scrollToCursor(buffer);

    const std::string frame = renderFrame(buffer, viewport);

    // Cursor is on buffer row 4, which is the second visible row; column 1 after "e".
    EXPECT_NE(frame.find("\x1b[2;2H\x1b[?25h"), std::string::npos);
}

TEST(RendererTest, RowsBelowTheTextAreDrawnBlank) {
    TextBuffer buffer;
    typeText(buffer, "hello");

    const std::string frame = renderFrame(buffer, Viewport(3));

    EXPECT_NE(frame.find("hello\x1b[K\r\n\x1b[K\r\n\x1b[K"), std::string::npos);
}
