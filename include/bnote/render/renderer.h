#ifndef BNOTE_RENDER_RENDERER_H
#define BNOTE_RENDER_RENDERER_H

#include <string>

#include "bnote/editor/text_buffer.h"
#include "bnote/editor/viewport.h"

namespace bnote {

// Builds the terminal escape sequences that draw the visible part of the buffer
// and place the cursor. The viewport must already contain the cursor.
std::string renderFrame(const TextBuffer& buffer, const Viewport& viewport);

} // namespace bnote

#endif // BNOTE_RENDER_RENDERER_H
