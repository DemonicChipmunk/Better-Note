#ifndef BNOTE_RENDER_RENDERER_H
#define BNOTE_RENDER_RENDERER_H

#include <optional>
#include <string>

#include "bnote/app/session.h"
#include "bnote/editor/layout.h"
#include "bnote/editor/viewport.h"
#include "bnote/terminal/terminal.h"

namespace bnote {

// Builds the terminal escape sequences that draw the part of the layout the viewport shows,
// and place the cursor. The viewport must already contain the cursor. Text inside
// `selection` is drawn in reverse video.
std::string renderFrame(const Layout& layout, const Viewport& viewport,
                        const std::optional<BufferRange>& selection = std::nullopt);

// Draws the whole screen for a session: the editor (or the version history) in the top
// screen.rows - 2 rows, then the status row (file name, then the prompt or message), then
// the shortcut bar, which lists the keys that work right now.
std::string renderSession(const Session& session, ScreenSize screen);

} // namespace bnote

#endif // BNOTE_RENDER_RENDERER_H
