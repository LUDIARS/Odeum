// Domain: program-production
#pragma once
#include "augur/contract_runtime.hpp"
#include "../native/program/core/layout.hpp"
#include <algorithm>

namespace odeum::contracts {
// C-18: no tiles on the standby and closing boards, four even-sized ones in the grid, one otherwise.
inline const auto program_layout_checks = augur::post_only([](const program::ProgramLayout& result, const program::Scene& scene, const auto&...) {
    const auto& tiles = result.tiles;
    switch (scene.mode) {
    case program::SceneMode::standby:
    case program::SceneMode::ended: return tiles.empty();
    case program::SceneMode::quad:
        return tiles.size() == 4 && std::all_of(tiles.begin(), tiles.end(), [](const program::Tile& tile) {
            return tile.area.width % 2 == 0 && tile.area.height % 2 == 0;
        });
    case program::SceneMode::full: break;
    }
    return tiles.size() == 1;
});
}
