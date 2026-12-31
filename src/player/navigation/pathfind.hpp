// Grid A* over a rectangle, for scripted traversal tests and for checking that a place can be reached on foot.
// Pure logic: the caller supplies the walkability rule, so the tests need neither terrain nor GL.
#pragma once
#include <functional>
#include <glm/glm.hpp>
#include <vector>

namespace wl::world {

// Returns waypoints from `from` to `to` (both included) or an empty vector when `to` cannot be reached. `cell` is the grid
// pitch in metres; `walkable` is asked about cell centres. If `from` or `to` sits on a blocked cell the nearest walkable
// cell within 6 cells is used instead. The result is string-pulled: points that a straight, walkable segment makes
// redundant are dropped.
std::vector<glm::vec2> findPath(glm::vec2 from, glm::vec2 to, glm::vec2 boundsMin, glm::vec2 boundsMax, float cell,
                                const std::function<bool(glm::vec2)>& walkable);

// Length of a polyline in metres.
float pathLength(const std::vector<glm::vec2>& path);

}  // namespace wl::world
