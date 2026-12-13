#include <gtest/gtest.h>

#include <string>

#include "bnote/editor/text_buffer.h"
#include "bnote/render/renderer.h"

namespace {

using bnote::TextBuffer;
using bnote::renderFrame;

void typeText(TextBuffer& buffer, const std::string& text) {
    for (char c : text) {
        buffer.insert(c);
    }
}

} // namespace

TEST(RendererTest, FrameStartsByMovingToTopLeftAndHidesCursorWhileDrawing) {
    const std::string frame = renderFrame(TextBuffer{});

    EXPECT_EQ(frame.rfind("\x1b[?25l\x1b[H", 0), 0u);
}

TEST(RendererTest, FrameEndsByPositioningAndShowingCursor) {
    TextBuffer buffer;
    typeText(buffer, "abc");
    const std::string frame = renderFrame(buffer);

    const std::string suffix = "\x1b[1;4H\x1b[?25h";
    ASSERT_GE(frame.size(), suffix.size());
    EXPECT_EQ(frame.substr(frame.size() - suffix.size()), suffix);
}

TEST(RendererTest, LinesAreWrittenWithClearToEndOfLineAndCrLfBetween) {
    TextBuffer buffer;
    typeText(buffer, "hello");
    buffer.newline();
    typeText(buffer, "world");

    const std::string frame = renderFrame(buffer);

    EXPECT_NE(frame.find("hello\x1b[K\r\nworld\x1b[K"), std::string::npos);
}

TEST(RendererTest, CursorIsPlacedAtOneBasedRowAndColumn) {
    TextBuffer buffer;
    typeText(buffer, "ab");
    buffer.newline();
    typeText(buffer, "cd");
    buffer.moveLeft();

    const std::string frame = renderFrame(buffer);

    EXPECT_NE(frame.find("\x1b[2;2H"), std::string::npos);
}

TEST(RendererTest, EmptyBufferPlacesCursorAtTopLeft) {
    const std::string frame = renderFrame(TextBuffer{});

    EXPECT_NE(frame.find("\x1b[1;1H"), std::string::npos);
}
