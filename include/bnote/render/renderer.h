#ifndef BNOTE_RENDER_RENDERER_H
#define BNOTE_RENDER_RENDERER_H

#include <string>

#include "bnote/editor/layout.h"
#include "bnote/editor/viewport.h"

namespace bnote {

// Builds the terminal escape sequences that draw the part of the layout the viewport shows,
// and place the cursor. The viewport must already contain the cursor.
std::string renderFrame(const Layout& layout, const Viewport& viewport);

} // namespace bnote

#endif // BNOTE_RENDER_RENDERER_H
