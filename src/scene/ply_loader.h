#pragma once

#include "accel/primitive.h"
#include <string>

namespace pt {

// Pure C++17 binary_little_endian and ASCII PLY mesh loader (Task B03).
// Supports arbitrary vertex properties (x, y, z, nx, ny, nz, u/s, v/t) and
// triangle/quad/polygon faces with fan triangulation.
bool load_ply_mesh(const std::string& path, TriangleMesh& out_mesh, const Transform* xform = nullptr);

} // namespace pt
