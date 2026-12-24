#ifndef BNOTE_RENDER_RENDERER_H
#define BNOTE_RENDER_RENDERER_H

#include <optional>
#include <string>
#include <vector>

#include "bnote/app/session.h"
#include "bnote/editor/layout.h"
#include "bnote/editor/viewport.h"
#include "bnote/terminal/terminal.h"

namespace bnote {

// Builds the terminal escape sequences that draw the part of the layout the viewport shows,
// and place the cursor. The viewport must already contain the cursor. Text inside
// `selection` is drawn in reverse video. Text inside `highlights` (sorted and not
// overlapping, as Highlights keeps them) gets a background in its color; text that is both
// selected and highlighted is drawn in reverse video like the rest of the selection, with the
// highlight's color as its text and underlined, so all three looks can be told apart.
std::string renderFrame(const Layout& layout, const Viewport& viewport,
                        const std::optional<BufferRange>& selection = std::nullopt,
                        const std::vector<Highlight>& highlights = {});

// Draws the whole screen for a session: the editor (or the version history) in the top
// screen.rows - 2 rows, then the status row (file name, then the prompt or message), then
// the shortcut bar, which lists the keys that work right now.
std::string renderSession(const Session& session, ScreenSize screen);

} // namespace bnote

#endif // BNOTE_RENDER_RENDERER_H
