#pragma once

#include <map>
#include <string>

#include "terrain_path.h"

using namespace godot;

// A TerrainPath that is always a road with a road mesh. Everything it does is TerrainPath's; only its inspector, its
// starting values, the flat margin and the tilt limit are its own: the settings a road needs are shown under plainer names (road_*, editor only, see SETTINGS
// in terrain_road.cpp), and every setting of TerrainPath and TerrainArea is hidden. Those are still the ones that are saved.
class TerrainRoad : public TerrainPath {
	GDCLASS(TerrainRoad, TerrainPath);

private:
	mutable String base_scenes; // what base_values was read from
	mutable std::map<std::string, Variant> base_values;
	const Variant *base_scene_value(const StringName &p_setting) const;

protected:
	static void _bind_methods();
	void _validate_property(PropertyInfo &p_property) const;
	bool _property_can_revert(const StringName &p_name) const;
	bool _property_get_revert(const StringName &p_name, Variant &r_property) const;
	TerrainPath *new_branch_node() const override { return memnew(TerrainRoad); }

public:
	TerrainRoad();

	PackedStringArray _get_configuration_warnings() const override;
	void set_path_mode(int v) override {} // always Road ...
	void set_mesh_type(int v) override {} // ... with a road mesh ...
	void set_mesh_extra_width(float v) override {} // ... exactly as wide as the road
	void set_surface_offset(float v) override {} // the points and lines lie on the ground, or at the road's own height
	void set_road_flat_margin(float v);
	float get_road_flat_margin() const { return road_flat_margin; }
	void set_road_max_tilt(float v);
	float get_road_max_tilt() const { return road_max_tilt; }
	void take_over(const TerrainPath *p_path); // after a conversion copied p_path's settings
	bool start_simulation() override;
};
