#pragma once

#include <QIcon>
#include <QSize>

#include "game/game_set.h"

namespace GameIcons {
[[nodiscard]] QIcon icon(GameId id);
[[nodiscard]] QSize list_icon_size();
[[nodiscard]] QSize combo_icon_size();
}  // namespace GameIcons
