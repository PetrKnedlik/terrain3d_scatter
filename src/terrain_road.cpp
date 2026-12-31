#include "terrain_road.h"

#include <godot_cpp/classes/class_db_singleton.hpp>
#include <godot_cpp/classes/editor_interface.hpp>
#include <godot_cpp/classes/editor_selection.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/packed_scene.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/scene_state.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <string>

#include "legacy_nodes.h"
#include "terrain_scatter.h"

namespace {
// What the inspector shows, in this order. The groups strip "road_" from the labels; "enabled_" stands above them, where
// nothing is stripped, and is labelled "Enabled".
struct RoadSetting {
	const char *group;
	const char *name;
	const char *real; // TerrainPath's or TerrainArea's property: the stored one
	Variant::Type type;
	PropertyHint hint = PROPERTY_HINT_NONE;
	const char *hint_string = "";
};
const RoadSetting SETTINGS[] = {
	{ "", "enabled_", "enabled", Variant::BOOL },
	{ "Shape", "road_width", "width", Variant::FLOAT, PROPERTY_HINT_RANGE, "0.1,50,0.1,suffix:m" },
	{ "Shape", "road_flat_margin", "road_flat_margin", Variant::FLOAT, PROPERTY_HINT_RANGE, "0,3,0.1,suffix:m" },
	{ "Shape", "road_blend_distance", "shoulder_width", Variant::FLOAT, PROPERTY_HINT_RANGE, "0,20,0.1,suffix:m" },
	{ "Shape", "road_dent_depth", "depth", Variant::FLOAT, PROPERTY_HINT_RANGE, "0,2,0.01,suffix:m" },
	{ "Height", "road_follow", "height_mode", Variant::INT, PROPERTY_HINT_ENUM, "Terrain,Points" },
	{ "Height", "road_smoothing", "smoothing_length", Variant::FLOAT, PROPERTY_HINT_RANGE, "0,500,0.5,or_greater,suffix:m" },
	{ "Mesh", "road_material", "mesh_material", Variant::OBJECT, PROPERTY_HINT_RESOURCE_TYPE, "BaseMaterial3D,ShaderMaterial" },
	{ "Mesh", "road_texture_length", "uv_scale", Variant::FLOAT, PROPERTY_HINT_RANGE, "0.05,100,0.05,or_greater,suffix:m" },
	{ "Mesh", "road_height_above_ground", "mesh_offset", Variant::FLOAT, PROPERTY_HINT_RANGE, "0,1,0.005,or_greater,suffix:m" },
	{ "Mesh", "road_max_tilt", "road_max_tilt", Variant::FLOAT, PROPERTY_HINT_RANGE, "0,45,0.5,degrees" },
	{ "Mesh", "road_cast_shadows", "mesh_cast_shadows", Variant::BOOL },
	{ "Mesh", "road_rebuild_mesh_now", "rebuild_mesh_now", Variant::CALLABLE, PROPERTY_HINT_TOOL_BUTTON, "Rebuild Mesh,Reload" },
};

// Not shown and not taken over by a conversion: a converted road is like a new one.
const char *const RESET[] = { "bank_angle", "steep_narrowing", "bed_shape", "mesh_spacing", "mesh_cross_segments", "mesh_extra_width" };

std::string key(const String &p_name) { return p_name.utf8().get_data(); }

// Every property TerrainPath and the classes below it add to Node3D, whatever they are: read from ClassDB, so new ones are
// hidden too. (std::string: a static of Godot's own types outlives the engine.)
const std::set<std::string> &inherited_settings() {
	static const std::set<std::string> names = [] {
		std::set<std::string> out;
		for (StringName c = "TerrainPath"; c != StringName("Node3D") && c != StringName(); c = ClassDB::get_parent_class(c)) {
			const TypedArray<Dictionary> props = ClassDB::class_get_property_list(c, true);
			for (int i = 0; i < props.size(); i++) {
				const Dictionary d = props[i];
				if (!((int64_t)d["usage"] & (PROPERTY_USAGE_GROUP | PROPERTY_USAGE_SUBGROUP | PROPERTY_USAGE_CATEGORY))) out.insert(key(d["name"]));
			}
		}
		return out;
	}();
	return names;
}

// The settings in use on p_path that a TerrainRoad doesn't show: shown on the path itself and not at a TerrainRoad's default.
PackedStringArray settings_road_hides(const TerrainPath *p_path) {
	std::set<std::string> known = { "path_mode", "mesh_type", "curve", "surface_offset" };
	for (const RoadSetting &s : SETTINGS) known.insert(s.real);
	for (const char *n : RESET) known.insert(n);
	PackedStringArray out;
	const TypedArray<Dictionary> props = p_path->get_property_list();
	const int64_t shown = PROPERTY_USAGE_STORAGE | PROPERTY_USAGE_EDITOR;
	for (int i = 0; i < props.size(); i++) {
		const Dictionary d = props[i];
		const String name = d["name"];
		if (((int64_t)d["usage"] & shown) != shown || known.count(key(name)) || !inherited_settings().count(key(name))) continue;
		const Variant v = p_path->get(name);
		if (v.get_type() == Variant::OBJECT && !(Object *)v) continue; // an empty slot
		if (v != ClassDB::class_get_property_default_value("TerrainRoad", name)) out.push_back(name);
	}
	return out;
}

// p_path (as Node::get_path_to gives it) in a packed scene; -1 when the scene doesn't store that node.
int find_node(const Ref<SceneState> &p_state, const String &p_path) {
	for (int i = 0; i < p_state->get_node_count(); i++)
		if (String(p_state->get_node_path(i)).trim_prefix("./") == p_path) return i;
	return -1;
}

// Whether the edited scene saves this node with its class. A node that comes from an instanced or an inherited scene is
// saved as changes to that scene's node, and would load as the old class again.
bool saved_with_class(Node *p_root, Node *p_node) {
	Ref<PackedScene> ps;
	ps.instantiate();
	if (ps->pack(p_root) != OK) return false;
	const Ref<SceneState> st = ps->get_state();
	const int i = find_node(st, String(p_root->get_path_to(p_node)));
	return i >= 0 && st->get_node_type(i) != StringName(); // no type: instanced or inherited
}

void convert_path(int64_t p_id) {
	TerrainPath *path = Object::cast_to<TerrainPath>(UtilityFunctions::instance_from_id(p_id));
	if (!path || !path->can_convert_to_road() || !path->is_inside_tree()) return;
	EditorInterface *ei = EditorInterface::get_singleton();
	Node *root = ei ? ei->get_edited_scene_root() : nullptr;
	const String name = path->get_name();
	if (path == root || path->get_owner() != root || !path->get_scene_file_path().is_empty() || !saved_with_class(root, path)) {
		UtilityFunctions::push_warning("TerrainPath '", name, "': not converted. A scene's root can't be, and a path that comes from an instanced or inherited scene is converted in that scene.");
		return;
	}
	const PackedStringArray hidden = settings_road_hides(path);
	PackedStringArray reset;
	for (const char *n : RESET) {
		const Variant v = path->get(n), def = ClassDB::class_get_property_default_value("TerrainRoad", n);
		if (def.get_type() != Variant::NIL && v != def) reset.push_back(String(n) + " " + String(v) + " -> " + String(def));
	}
	const bool no_mesh = path->get_mesh_type() == 0;
	Node *parent = path->get_parent();
	const int at = path->get_index();
	if (legacy_nodes::convert({ path }) == 0) return;
	if (TerrainRoad *road = Object::cast_to<TerrainRoad>(parent->get_child(at))) { // the old one, still selected, left the tree
		ei->get_selection()->clear();
		ei->get_selection()->add_node(road);
		ei->edit_node(road);
	}
	if (hidden.is_empty() && reset.is_empty() && !no_mesh) return;
	String t = String("TerrainRoad '") + name + "': converted.";
	if (no_mesh) t += " The path had no mesh; it now has a road mesh.";
	if (!reset.is_empty()) t += " Settings a road doesn't have, now fixed: " + String(", ").join(reset) + ".";
	if (!hidden.is_empty()) t += " Still in use, but not shown in its inspector: " + String(", ").join(hidden) + ".";
	UtilityFunctions::print(t);
}
} // namespace

// ------------------------------------------------------------------ TerrainPath: Convert to TerrainRoad
// Plain paths only (not a TerrainRoad or an old ScatterPath), and no water: neither a river nor a road path with a water mesh.
bool TerrainPath::can_convert_to_road() const { return path_mode == 0 && mesh_type != 2 && get_class() == "TerrainPath"; }

void TerrainPath::convert_to_road() { callable_mp_static(&convert_path).call_deferred((int64_t)get_instance_id()); } // not from inside its own inspector

// ------------------------------------------------------------------ TerrainRoad
TerrainRoad::TerrainRoad() {
	// set directly: the class defaults, nothing to update yet
	mesh_type = 1;
	width = 2.f;
	shoulder_width = 1.f;
	depth = 0.1f;
	bed_shape = 0;
	bank_angle = 25.f; // where the ground beside it is far higher or lower, the blend widens (path_slope_reach)
	steep_narrowing = 0.f;
	smoothing_length = 3.f;
	mesh_offset = 0.05f;
	mesh_extra_width = 0.f;
	road_flat_margin = 1.5f; // a terrain square's diagonal and a bit: no slope under the mesh's edges
	road_max_tilt = 0.f;
	TerrainArea::set_surface_offset(0.f);
	mesh_spacing = 0.5f;
	uv_scale = 2.f;
	mesh_cast_shadows = false;
}

void TerrainRoad::set_road_flat_margin(float v) {
	v = std::min(3.f, std::max(0.f, v));
	if (v == road_flat_margin) return;
	road_flat_margin = v;
	notify_changed();
	on_mesh_setting_changed();
}

void TerrainRoad::set_road_max_tilt(float v) {
	v = std::min(89.f, std::max(0.f, v));
	if (v == road_max_tilt) return;
	road_max_tilt = v;
	on_mesh_setting_changed();
}

void TerrainRoad::take_over(const TerrainPath *p_path) {
	for (const char *n : RESET) {
		const Variant def = ClassDB::class_get_property_default_value("TerrainRoad", n);
		if (def.get_type() != Variant::NIL) set(n, def);
	}
	// its own curve: the points move down onto the road, and p_path keeps its curve for undo
	const Ref<Curve3D> old = p_path ? p_path->get_curve() : Ref<Curve3D>();
	if (old.is_null()) return;
	const Ref<Curve3D> c = old->duplicate();
	const Transform3D xf = p_path->get_global_transform(), inv = xf.affine_inverse();
	for (int i = 0; i < c->get_point_count(); i++) c->set_point_position(i, inv.xform(xf.xform(c->get_point_position(i)) - Vector3(0.f, p_path->get_surface_offset(), 0.f)));
	set_curve(c);
}

bool TerrainRoad::start_simulation() {
	UtilityFunctions::push_warning("TerrainRoad '", get_name(), "': a road has no water to simulate. Use a TerrainPath for a river.");
	return false;
}

// Its own list: TerrainPath's names settings that are hidden here.
PackedStringArray TerrainRoad::_get_configuration_warnings() const {
	PackedStringArray w;
	TerrainScatter *ts = get_scatter();
	if (!ts) {
		w.push_back("No TerrainScatter node found in this scene, so this road does nothing. Add a TerrainScatter node.");
	} else {
		const NodePath bound = get_scatter_node();
		bool ok = !bound.is_empty() && Object::cast_to<TerrainScatter>(get_node_or_null(bound)) == ts; // bound on purpose
		for (Node *n = get_parent(); n && !ok; n = n->get_parent()) ok = Object::cast_to<TerrainScatter>(n) != nullptr;
		if (!ok) w.push_back(String("This road is not a child of a TerrainScatter, so it uses '") + String(ts->get_name()) + "', the first one in the scene. Move it under the TerrainScatter you want to use.");
	}
	const Ref<Curve3D> c = get_curve();
	if (c.is_null() || c->get_point_count() < 2) w.push_back("The road needs at least 2 points. It does nothing until it has them.");
	return w;
}

// (called after TerrainPath's and TerrainArea's)
void TerrainRoad::_validate_property(PropertyInfo &p_property) const {
	const StringName n = p_property.name;
	if (n == StringName("road_smoothing") && get_height_mode() != 0) p_property.usage = PROPERTY_USAGE_NONE;
	if (inherited_settings().count(key(n))) p_property.usage &= ~PROPERTY_USAGE_EDITOR; // still saved
}

// The value an instanced scene gives one of the stored settings; null when none does. The engine looks a
// property up there by its name, and the road_* names are in no scene. As PropertyUtils::get_property_default_value: the
// outermost scene wins.
const Variant *TerrainRoad::base_scene_value(const StringName &p_setting) const {
	if (!Engine::get_singleton()->is_editor_hint() || !is_inside_tree()) return nullptr;
	Node *self = const_cast<TerrainRoad *>(this);
	const Node *root = EditorInterface::get_singleton()->get_edited_scene_root();
	std::vector<Node *> scenes; // from the inside out
	String key_now;
	for (Node *n = self; n && n != root; n = n->get_owner()) { // (the edited scene isn't read: a whole level, only to see what it inherits)
		if (n->get_scene_file_path().is_empty()) continue;
		scenes.push_back(n);
		key_now += n->get_scene_file_path() + String("|");
	}
	if (key_now != base_scenes) {
		base_scenes = key_now;
		base_values.clear();
		ResourceLoader *rl = ResourceLoader::get_singleton();
		for (Node *n : scenes) {
			const String file = n->get_scene_file_path();
			if (!rl->exists(file)) continue;
			const Ref<PackedScene> ps = rl->load(file, "PackedScene");
			if (ps.is_null()) continue;
			std::vector<Ref<SceneState>> chain; // each inherits from the next
			for (Ref<SceneState> st = ps->get_state(); st.is_valid(); st = st->get_base_scene_state()) chain.push_back(st);
			const String at = String(n->get_path_to(self));
			for (int c = (int)chain.size() - 1; c >= 0; c--) {
				const int i = find_node(chain[c], at);
				for (int p = 0; i >= 0 && p < chain[c]->get_node_property_count(i); p++) base_values[key(chain[c]->get_node_property_name(i, p))] = chain[c]->get_node_property_value(i, p);
			}
		}
	}
	const auto it = base_values.find(key(p_setting));
	return it == base_values.end() ? nullptr : &it->second;
}

bool TerrainRoad::_property_can_revert(const StringName &p_name) const {
	Variant v;
	return _property_get_revert(p_name, v);
}

// Only when a base scene sets it: otherwise the editor's own way, to the class default, is right.
bool TerrainRoad::_property_get_revert(const StringName &p_name, Variant &r_property) const {
	for (const RoadSetting &s : SETTINGS) {
		if (p_name != StringName(s.name)) continue;
		const Variant *v = base_scene_value(s.real);
		if (v) r_property = *v;
		return v != nullptr;
	}
	return false;
}

void TerrainRoad::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_road_flat_margin", "metres"), &TerrainRoad::set_road_flat_margin);
	ClassDB::bind_method(D_METHOD("get_road_flat_margin"), &TerrainRoad::get_road_flat_margin);
	ClassDB::bind_method(D_METHOD("set_road_max_tilt", "degrees"), &TerrainRoad::set_road_max_tilt);
	ClassDB::bind_method(D_METHOD("get_road_max_tilt"), &TerrainRoad::get_road_max_tilt);
	String group;
	for (const RoadSetting &s : SETTINGS) {
		if (group != s.group) {
			group = s.group;
			ADD_GROUP(group, "road_");
		}
		const bool button = s.type == Variant::CALLABLE;
		ADD_PROPERTY(PropertyInfo(s.type, s.name, s.hint, s.hint_string, String(s.name) == s.real ? PROPERTY_USAGE_DEFAULT : PROPERTY_USAGE_EDITOR), button ? String() : String("set_") + s.real, button ? String("get_btn_rebuild_mesh") : String("get_") + s.real);
	}
}
