/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#ifndef GUI_PAK_STARTUP_H
#define GUI_PAK_STARTUP_H

#include <string>

namespace pak_startup {

enum class Mode { Classic, Viewer, Full, Cancel };

// Pre-world modals using the game's display, theme and fonts.
Mode chooseMode(Mode initial = Mode::Full);
void showError(const std::string &message);

} // namespace pak_startup

#endif
