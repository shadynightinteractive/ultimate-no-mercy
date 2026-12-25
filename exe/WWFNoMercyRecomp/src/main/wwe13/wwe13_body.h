// wwe13_body -- a WWE '13 (Wii) skinned body read from its YOBJ (wwe13crowd step 2, 2026-11-30): the crowd's six 3D audience
// people (a stage's parts 20000-20005, nested in its part 20000; the lower-detail 20040-20045), the same family as the ring art's
// skinned parts. Its bones (local place and turn, parent), its vertices in the bind pose (the body's own world: y down) with
// their one to three bones and shares, its uvs and its strips' triangles, its texture's name (aud3d_NNa; the b / c variants
// are bound by name at draw time, 80104C40). The layout is in tools/wwe13/body.py, its developer twin: the same values, number
// for number (the test tool test/wwe13_body_test.cpp writes the JSON both make).
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>
#include "json/json.hpp"

namespace wwe13_body {

// A bone (its local place t and turn r, its parent), a vertex (bind position p, normal n, its bones and their
// shares w), a triangle, and a mesh of them.
struct Bone { std::string name; std::array<double, 3> t, r; int parent; double length; std::array<double, 4> sphere; };
struct Vertex { std::array<double, 3> p, n; std::vector<int> bones; std::vector<double> w; };   // (no bones: an unused slot)
struct Tri { int material; std::array<std::array<int, 2>, 3> v; };                              // (vertex, uv) x 3
struct Mesh { std::vector<Vertex> vertices; std::vector<std::array<double, 2>> uvs; std::vector<Tri> tris; std::array<double, 4> sphere; };
// The body as read: its bones, texture names, materials and meshes.
struct Body {
    int version = 0;
    std::vector<Bone> bones;
    std::vector<std::string> textures;
    std::vector<std::array<int, 4>> materials;
    std::vector<Mesh> meshes;
};

// d: a DUMY part (or a bare YOBJ). False (with why) when it isn't a skinned body or its tables run past it.
bool read(const std::vector<uint8_t>& d, Body& out, std::string& why);

// WWE '13's skinning (801084EC with 806F6C7C / 806F6D20 / 806F6EA4, every frame into the body object's position buffer):
// each used vertex's bind position as a row vector times its bones' skin matrices (4x4, row vectors, translation in the
// last row: the model's array at +0xA4, the bone's world turned by the inverse of its bind), weighted by its shares.
// Unused slots stay (0, 0, 0). mats: one per bone.
using Matrix = std::array<double, 16>;
std::vector<std::array<double, 3>> skin(const Mesh& m, const std::vector<Matrix>& mats);

// The canonical JSON (body.py's).
nlohmann::json to_json(const Body& b);

}  // namespace wwe13_body
