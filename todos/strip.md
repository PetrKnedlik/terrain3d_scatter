# Code to strip or simplify

Investigated 2026-12-28 on branch `dedicated-road-node`, including its uncommitted changes. Each workflow finding was checked by a second agent; the "Quick" list was only checked by searching. Nothing was built or run. Line counts are estimates, and line numbers will drift: search by name.

Total: about 1,400 lines, plus about 130 in "Quick" and about 560 if the voxel shell goes.

Keep in every item: the order of `ADD_PROPERTY` / `ADD_GROUP` (it is the inspector order) and the `PROPERTY_USAGE_NONE` bindings (old scenes need them).

## Quick (~130 lines)
- [ ] `PathField::paint` (`src/core/path_field.h`, ~45): only tests call it. Delete it and test `paint_pair` instead.
- [ ] Four-corner ground readers (road mesh and river simulation in `terrain_path.cpp`, `PathZones::ground`, ~25): one shared reader. They treat holes differently, so keep each caller's behaviour. Keep the waterfall one, it takes the higher triangle split on purpose.
- [ ] `use_bank_angle`, `use_max_cut`, `use_downhill`, `use_smoothing_length`, `use_bed_shape`, `use_steep_narrowing` (`terrain_path.h`, 6): use the `get_` versions.
- [ ] `everywhere` and `total_volumes` (`terrain_scatter.cpp`): dead variables.

## Dead code (~375 lines)
- [ ] Old river solver `RiverSim::step` (`src/core/river_sim.h`, 280 of which ~215 in `src`, medium risk).
  - Delete `step`, `stable_dt`, `water_volume`, `spill_share` and the fields only they use; `steady()` becomes `return settled == 1` with `settled = 0` by default.
  - Also delete the third `SOLVERS` entry and the "no foam" fallbacks in `terrain_path.cpp`.
  - Keep the grid and result parts: `resize`, `finish_setup`, `source_count`, `total_inflow`, `natural_roughness`, `mark_corridor`, `manning_at`, foam, obstacles, `spilled`, `spill_at`.
  - Tests: port tributary merge, overflow, stepped bed and roughness to `SweCpu`. The 15 % ramp and stepped-bed checks must be rewritten, not retuned.
- [ ] Unused river members (21): `get_sim_progress`, `get_sim_obstacle_group_name`, `bank_len`, `WaterGrid::depth_at`, `curtain_throw`, `RiverCurtain::get_foam_material`, `RiverContact::changed`, the `make_fall_curtain` overload only two tests use.
- [ ] Unused path and editor members (~18): `get_stroke_hashes`, `has_sculpt` (`terrain_area.h`), `terrain_object()` (`path_zones.h`), `convert_timer` (`scatter_editor_plugin.h`), `polygon_area` (`outline_edit.h`, tests only).
- [ ] Unused scatter members (10): `dirty_clear_only`, `autoshade_hash`, `rules_poll`, `mask_only`, `Mask::has_distance`, `LayerCache::clear`.
- [ ] Variant import results nobody reads (`variant_import.h`, `scatter_variants.cpp`, 26). Also make `scatter_wind_rebase` void.
- [ ] LOD baking (`scatter_lod.cpp`, 19): the unused `materials_use` mode, and the always-null override parameters of `bake_impostor` and `impostor_look`. `materials_use` itself keeps its override parameter.
- [ ] `start_simulation` (1): `disp2` repeats `disp`.

## Repeated code: larger
- [ ] One bind macro in `scatter_resources.h` for `TerrainArea` (~40 hand-written pairs), `ScatterPaintLayer`, `ScatterAreaRule`, `ScatterPathRule`; drop `TA_BIND` and `PZ_BIND` (130).
- [ ] `scatter_resources.*` bindings: `SC_BIND_ENUM` for 12 enums, one new macro for 12 resource properties, one for 9 list-refreshing ints (55).
- [ ] `terrain_path.cpp` bindings: one macro for the per-point arrays, one for the enum ints (29).
- [ ] `terrain_path.*` setters: `SP_PROP` for seven pairs and a variant with a minimum for the four curl properties (30).
- [ ] Path tools panel (`scatter_editor_plugin.cpp`): `add_spin` and `add_button` helpers (60). Keep the per-field exceptions (min width, allow_lesser, allow_greater).
- [ ] Per-point arrays in `terrain_path.cpp`: one `grow` helper and one lambda in `get_curve_data` (35). Keep slot order and types; speed and sound keep the raw -1.
- [ ] `delete_point` (`scatter_outline_editor.cpp`): loop over all slots (25, medium risk). Duplicate each array before `remove_at`, or the undo data is corrupted.
- [ ] Impostor and voxel shell shaders: shared `impostor_common.gdshaderinc` (62, medium risk, needs a visual check). Mostly moot if the voxel shell goes.
- [ ] Load/save code of the data files (`terrain_scatter.cpp`, `terrain_sculpt.cpp`): shared helpers (45, medium risk). Keep formats, version checks and `paint_dirty` on a failed save.
- [ ] Relative transform, drawn mesh and Area3D checks (`scatter_lod.cpp`, `terrain_collider.cpp`, `scatter_variants.cpp`) (42, medium risk). The mesh pickers differ; check the order against Terrain3D's `set_scene_file` first.
- [ ] Three inspector rows (LOD, wind, variants): one base class (40).
- [ ] `build_stream_terrain` (`scatter_stream.cpp`): call `own_changes()` and `rule_paths()` (36).
- [ ] Inspector (`scatter_inspector.cpp`): picker helper, `on_up` / `on_down`, no-undo branches (34).
- [ ] Outline editor: closed line, point picking, per-point setters (32).

## Repeated code: small, only when already editing there
- [ ] `voxel_shell.h` triangle distance → `TriGrid` in `lod_compare.h` (48, medium risk). Look at the possible bug below first.
- [ ] `terrain_path.cpp`: width, centre line and water colour re-derived (23). Path meshes may rebuild once.
- [ ] "changed" signal loops for resource arrays (19) and the seven single-resource setters (13).
- [ ] `river_curtain.h` `WaterGrid::bed` / `surface` (14) and `river_curtain.cpp` `material` / `foam_material` (13).
- [ ] `scatter_core.h`: chamfer distance (14), footprint and crown hash loops (7).
- [ ] `scatter_lod.cpp`: `compact_surface` cases (14), impostor and shell material parameters (10).
- [ ] `terrain_collider.cpp`: primitive shapes and Basis unpacking (14).
- [ ] `terrain_scatter.cpp`: node-stack lookups (12), taking back delta, paint and colour (9, medium risk).
- [ ] `lake.h` `LakeShape::at` (8), `build_surface_mesh` stale checks (8), `scatter_presets.cpp` CSV split (8), `scatter_live_rules.cpp` fields key (7).
- [ ] `find_parts` / `find_shapes` (4), `LiveRock` grid setup (4), `river_live` `take_meshes` (3).

## To decide: these remove something users or tests have
- [ ] Voxel shell LOD, `lod_voxel` (~560, high risk): off by default, not in the README. Keep the V3 helpers, and keep the `impostor_shell*` shaders so baked scenes still load.
- [ ] Progress ring on rivers (42): the 3D view panel shows the same progress. Also update the `sim_live_preview` doc.
- [ ] Handle dropdown and Smooth all in the inspector (26): both are also in the 3D view bar. Also update the README and `TerrainPath.xml`.
- [ ] `parallax_step` in `auto_lod.h` (42): tests only; removing it loses the formula check for the shaders.
- [ ] Revert arrow code in `TerrainRoad` (~50): only matters for roads inside instanced scenes.

## Leave alone
- `clump_at` and `oct_encode`: only tests call them, but they check code that ships.
- `LayerCache` hits / misses: the debug log prints them.
- Old node names and the empty `water_fall_rocks` setters: old scenes need them.

## Possible bug, not confirmed
- `TriGrid::nearest` (`src/core/lod_compare.h`) stops at `outside + (r - 1) * cell`. For a point outside the grid that is not a lower bound (`sqrt(outside² + ((r - 1) * cell)²)` is), so it may return too large a distance.

## Not checked
- Large parts of `src/terrain_scatter.cpp`, including `build_layers` and most of `build_paths`.
