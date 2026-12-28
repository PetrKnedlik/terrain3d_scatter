# Backlog

From the review of 2026-12-28 on branch `dedicated-road-node`. Found by reading the code, not reproduced in Godot. Line numbers will drift: search by name. Code to strip is in [strip.md](strip.md).

## Should fix
- [ ] Reverse moves `width_curve` on closed paths (`TerrainPath::reverse_path`, `src/terrain_path.cpp`).
  - Problem: a closed path starts at its old last point after reversing, but the mirrored curve assumes the old first one. On a square loop, a wide spot between points 1 and 2 jumps to another side. Open paths are fine.
  - Fix: on closed paths keep point 1 first and reverse only the rest, with all per-point data. Point ranges (`reverse_point_pairs`, `src/core/path_field.h`) follow: 1 stays 1, any other `q` becomes `n + 2 - q`. Add a test.

## Nice to have
- [ ] No warning when a road can't change the ground (`TerrainRoad::_get_configuration_warnings`, `src/terrain_road.cpp`): with `terrain_changes` off on the parent, the road isn't dug in and nothing says why. Add one line, like the lake warning in `src/terrain_area.cpp`.
- [ ] Renaming a path changes its painted edges (`r_def.seed` in `build_path_def`, `src/terrain_scatter.cpp`): the seed is the hash of the node's name. Save it once, as layers do with `name_seed`. Older than this branch.
