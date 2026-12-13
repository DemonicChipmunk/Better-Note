#ifndef BNOTE_RENDER_RENDERER_H
#define BNOTE_RENDER_RENDERER_H

#include <string>

#include "bnote/app/session.h"
#include "bnote/editor/layout.h"
#include "bnote/editor/viewport.h"
#include "bnote/terminal/terminal.h"

namespace bnote {

// Builds the terminal escape sequences that draw the part of the layout the viewport shows,
// and place the cursor. The viewport must already contain the cursor.
std::string renderFrame(const Layout& layout, const Viewport& viewport);

// Draws the whole screen for a session: the editor (or the version history) in the top
// screen.rows - 1 rows, and the status row at the bottom (the prompt followed by any message,
// else the message, else empty).
std::string renderSession(const Session& session, ScreenSize screen);

} // namespace bnote

#endif // BNOTE_RENDER_RENDERER_H
