#include "mesh_parser.h"
#include "compat/sdk/c_instance.h"
#include "compat/sdk/c_mesh_part.h"
#include "compat/offsets.h"
#include "compat/memory.h"
#include "Core/WebAuth/skStr.h"

#include <cctype>
#include <string>
#include <unordered_set>

namespace cheat {
namespace mesh_parser {

namespace {

bool is_base_part_class(const std::string& cls) {
	return cls == XS("Part").c_str() || cls == XS("MeshPart").c_str() || cls == XS("UnionOperation").c_str() ||
	       cls == XS("NegateOperation").c_str() || cls == XS("IntersectOperation").c_str() ||
	       cls == XS("TrussPart").c_str() || cls == XS("WedgePart").c_str() || cls == XS("CornerWedgePart").c_str() ||
	       cls == XS("Seat").c_str() || cls == XS("VehicleSeat").c_str() || cls == XS("SpawnLocation").c_str();
}

bool is_skip_class(const std::string& cls) {
	return cls == XS("Humanoid").c_str() || cls == XS("Script").c_str() || cls == XS("LocalScript").c_str() ||
	       cls == XS("ModuleScript").c_str() || cls == XS("Sound").c_str() || cls == XS("Animation").c_str() ||
	       cls == XS("Animator").c_str() || cls == XS("BindableEvent").c_str() || cls == XS("BindableFunction").c_str() ||
	       cls == XS("RemoteEvent").c_str() || cls == XS("RemoteFunction").c_str() || cls == XS("Attachment").c_str() ||
	       cls == XS("Motor6D").c_str() || cls == XS("Weld").c_str() || cls == XS("WeldConstraint").c_str() ||
	       cls == XS("ManualWeld").c_str() || cls == XS("Snap").c_str() || cls == XS("BodyColors").c_str() ||
	       cls == XS("Shirt").c_str() || cls == XS("Pants").c_str() || cls == XS("ShirtGraphic").c_str() ||
	       cls == XS("BodyGyro").c_str() || cls == XS("BodyVelocity").c_str() || cls == XS("BodyForce").c_str() ||
	       cls == XS("Highlight").c_str() || cls == XS("BillboardGui").c_str() || cls == XS("SurfaceGui").c_str() ||
	       cls == XS("ProximityPrompt").c_str() || cls == XS("ClickDetector").c_str() ||
	       cls == XS("WrapTarget").c_str() || cls == XS("WrapLayer").c_str() || cls == XS("SurfaceAppearance").c_str() ||
	       cls == XS("NoCollisionConstraint").c_str();
}

bool name_has(const std::string& s, const char* needle) {
	if (s.empty() || !needle) return false;
	auto a = s;
	auto b = std::string(needle);
	for (char& c : a) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	for (char& c : b) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	return a.find(b) != std::string::npos;
}

bool is_skip_part_name(const std::string& name) {
	if (name.empty()) return false;
	if (name == XS("HumanoidRootPart").c_str() || name == XS("CollisionCapsule").c_str()) return true;
	return name_has(name, XS("collision").c_str()) || name_has(name, XS("hitbox").c_str()) ||
	       name_has(name, XS("capsule").c_str()) || name_has(name, XS("nocol").c_str());
}

bool is_skip_container_name(const std::string& name) {
	return name_has(name, XS("weapon").c_str()) || name_has(name, XS("gun").c_str()) ||
	       name_has(name, XS("viewmodel").c_str()) || name_has(name, XS("firstperson").c_str()) ||
	       name_has(name, XS("viewarms").c_str()) || name_has(name, XS("fakearm").c_str());
}

bool is_accessory_class(const std::string& cls) {
	return cls == XS("Accessory").c_str() || cls == XS("Hat").c_str() || cls == XS("Accoutrement").c_str();
}

kind classify(const std::string& part_name, const std::string& container, bool under_acc) {
	if (under_acc) {
		if (name_has(part_name, XS("face").c_str()) || name_has(container, XS("face").c_str()))
			return kind::face;
		if (name_has(container, XS("hair").c_str()) || name_has(part_name, XS("hair").c_str()) ||
		    name_has(container, XS("ponytail").c_str()) || name_has(container, XS("bun").c_str()) ||
		    name_has(container, XS("beetle").c_str()) || name_has(container, XS("ringo").c_str()))
			return kind::hair;
		return kind::accessory;
	}

	static std::string k_body_s[] = { XS("Head"), XS("Torso"), XS("UpperTorso"), XS("LowerTorso"), XS("LeftUpperArm"), XS("LeftLowerArm"), XS("LeftHand"), XS("Left Arm"), XS("RightUpperArm"), XS("RightLowerArm"), XS("RightHand"), XS("Right Arm"), XS("LeftUpperLeg"), XS("LeftLowerLeg"), XS("LeftFoot"), XS("Left Leg"), XS("RightUpperLeg"), XS("RightLowerLeg"), XS("RightFoot"), XS("Right Leg"), XS("HumanoidRootPart") }; static const char* k_body[] = { k_body_s[0].c_str(), k_body_s[1].c_str(), k_body_s[2].c_str(), k_body_s[3].c_str(), k_body_s[4].c_str(), k_body_s[5].c_str(), k_body_s[6].c_str(), k_body_s[7].c_str(), k_body_s[8].c_str(), k_body_s[9].c_str(), k_body_s[10].c_str(), k_body_s[11].c_str(), k_body_s[12].c_str(), k_body_s[13].c_str(), k_body_s[14].c_str(), k_body_s[15].c_str(), k_body_s[16].c_str(), k_body_s[17].c_str(), k_body_s[18].c_str(), k_body_s[19].c_str(), k_body_s[20].c_str() };
	for (auto n : k_body) {
		if (part_name == n)
			return kind::body;
	}
	return kind::other;
}

std::string read_content_string(std::uint64_t addr) {
	if (!(addr)) return {};
	auto s = memory->read_string(addr);
	if (!s.empty() && s != XS("Unknown").c_str()) return s;
	auto p = memory->read<std::uint64_t>(addr);
	if (!(p)) return {};
	s = memory->read_string(p);
	if (s == XS("Unknown").c_str()) return {};
	return s;
}

std::string read_special_mesh_id(std::uint64_t sm) {
	return read_content_string(sm + Offsets::SpecialMesh::MeshId);
}

std::string read_character_mesh_id(std::uint64_t cm) {
	return read_content_string(cm + Offsets::CharacterMesh::MeshId);
}

std::string read_mesh_part_id(std::uint64_t part) {
	auto s = sdk::c_mesh_part(part).get_mesh_id();
	if (s == XS("Unknown").c_str()) return {};
	return s;
}

void push_part(
	std::uint64_t character,
	sdk::c_instance& part,
	const std::string& container,
	bool under_acc,
	std::unordered_set<std::uint64_t>& seen,
	std::vector<entry>& out)
{
	if (!(part.address) || seen.count(part.address)) return;
	seen.insert(part.address);

	entry e{};
	e.part = part.address;
	e.character = character;
	e.name = part.get_name();
	e.class_name = part.get_class_name();
	e.container = container;
	e.kind = classify(e.name, container, under_acc);

	if (e.class_name == XS("MeshPart").c_str())
		e.mesh_id = read_mesh_part_id(part.address);

	for (auto& c : part.get_children()) {
		auto cc = c.get_class_name();
		if (cc == XS("SpecialMesh").c_str() || cc == XS("FileMesh").c_str() || cc == XS("CylinderMesh").c_str() || cc == XS("BlockMesh").c_str()) {
			e.special_mesh = c.address;
			if (e.mesh_id.empty())
				e.mesh_id = read_special_mesh_id(c.address);
			if (e.kind == kind::other)
				e.kind = kind::special;
			break;
		}
	}

	out.push_back(std::move(e));
}

void walk(
	std::uint64_t character,
	sdk::c_instance& node,
	int depth,
	const std::string& container,
	bool under_acc,
	std::unordered_set<std::uint64_t>& seen,
	std::vector<entry>& out)
{
	if (depth > 12 || !(node.address)) return;

	auto cls = node.get_class_name();
	if (is_skip_class(cls)) return;
	if (cls == XS("Tool").c_str()) return;

	if (is_accessory_class(cls)) {
		auto acc = node.get_name();
		for (auto& c : node.get_children())
			walk(character, c, depth + 1, acc, true, seen, out);
		return;
	}

	if (!under_acc && (cls == XS("Model").c_str() || cls == XS("Folder").c_str())) {
		auto nm = node.get_name();
		if (is_skip_container_name(nm)) return;
		bool maybe_acc = name_has(nm, XS("accessory").c_str()) || name_has(nm, XS("hat").c_str()) ||
			name_has(nm, XS("hair").c_str()) || name_has(nm, XS("layer").c_str()) || name_has(nm, XS("mesh").c_str()) ||
			name_has(nm, XS("armor").c_str()) || name_has(nm, XS("clothing").c_str()) || name_has(nm, XS("gear").c_str());
		for (auto& c : node.get_children())
			walk(character, c, depth + 1, maybe_acc ? nm : container, under_acc || maybe_acc, seen, out);
		return;
	}

	if (cls == XS("CharacterMesh").c_str()) {
		entry e{};
		e.character = character;
		e.name = node.get_name();
		e.class_name = cls;
		e.container = container;
		e.kind = kind::character_mesh;
		e.mesh_id = read_character_mesh_id(node.address);
		out.push_back(std::move(e));
		return;
	}

	if (is_base_part_class(cls)) {
		auto nm = node.get_name();
		if (is_skip_part_name(nm)) return;
		bool acc = under_acc || (nm == XS("Handle").c_str());
		push_part(character, node, container, acc, seen, out);
		for (auto& c : node.get_children()) {
			auto cc = c.get_class_name();
			if (is_base_part_class(cc) || is_accessory_class(cc) ||
			    cc == XS("Model").c_str() || cc == XS("Folder").c_str())
				walk(character, c, depth + 1, container, acc, seen, out);
		}
		return;
	}

	for (auto& c : node.get_children())
		walk(character, c, depth + 1, container, under_acc, seen, out);
}

} // anonymous namespace

const char* kind_name(kind k) {
	static const std::string k_body = XS("body");
	static const std::string k_accessory = XS("accessory");
	static const std::string k_face = XS("face");
	static const std::string k_hair = XS("hair");
	static const std::string k_charmesh = XS("charmesh");
	static const std::string k_special = XS("special");
	static const std::string k_other = XS("other");
	switch (k) {
	case kind::body: return k_body.c_str();
	case kind::accessory: return k_accessory.c_str();
	case kind::face: return k_face.c_str();
	case kind::hair: return k_hair.c_str();
	case kind::character_mesh: return k_charmesh.c_str();
	case kind::special: return k_special.c_str();
	default: return k_other.c_str();
	}
}

std::vector<entry> collect(std::uint64_t character) {
	std::vector<entry> out;
	if (!(character)) return out;
	out.reserve(48);
	std::unordered_set<std::uint64_t> seen;
	auto inst = sdk::c_instance(character);
	walk(character, inst, 0, {}, false, seen, out);
	return out;
}

std::vector<entry> collect_drawable(std::uint64_t character) {
	auto all = collect(character);
	std::vector<entry> out;
	out.reserve(all.size());
	for (auto& e : all) {
		if (!e.part || !(e.part)) continue;
		if (is_skip_part_name(e.name)) continue;
		if (e.kind == kind::other) continue;
		out.push_back(std::move(e));
	}
	return out;
}

std::vector<entry> collect_for_bounds(std::uint64_t character) {
	auto all = collect(character);
	std::vector<entry> out;
	out.reserve(all.size());
	for (auto& e : all) {
		if (!e.part || !(e.part)) continue;
		if (is_skip_part_name(e.name)) continue;
		out.push_back(std::move(e));
	}
	return out;
}

} // namespace mesh_parser
} // namespace cheat
