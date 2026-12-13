#ifndef BNOTE_RENDER_RENDERER_H
#define BNOTE_RENDER_RENDERER_H

#include <string>

#include "bnote/editor/text_buffer.h"

namespace bnote {

// Builds the terminal escape sequences that draw the whole buffer and place the cursor.
std::string renderFrame(const TextBuffer& buffer);

} // namespace bnote

#endif // BNOTE_RENDER_RENDERER_H
