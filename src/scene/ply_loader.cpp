#include "scene/ply_loader.h"

#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace pt {

enum class PlyScalarType { Int8, UInt8, Int16, UInt16, Int32, UInt32, Float32, Float64 };

static PlyScalarType parse_ply_type(const std::string& t) {
    if (t == "char" || t == "int8") return PlyScalarType::Int8;
    if (t == "uchar" || t == "uint8") return PlyScalarType::UInt8;
    if (t == "short" || t == "int16") return PlyScalarType::Int16;
    if (t == "ushort" || t == "uint16") return PlyScalarType::UInt16;
    if (t == "int" || t == "int32") return PlyScalarType::Int32;
    if (t == "uint" || t == "uint32") return PlyScalarType::UInt32;
    if (t == "float" || t == "float32") return PlyScalarType::Float32;
    return PlyScalarType::Float64;
}

static size_t ply_type_size(PlyScalarType t) {
    switch (t) {
        case PlyScalarType::Int8:
        case PlyScalarType::UInt8: return 1;
        case PlyScalarType::Int16:
        case PlyScalarType::UInt16: return 2;
        case PlyScalarType::Int32:
        case PlyScalarType::UInt32:
        case PlyScalarType::Float32: return 4;
        case PlyScalarType::Float64: return 8;
    }
    return 4;
}

static double read_binary_scalar(const uint8_t*& p, PlyScalarType t) {
    switch (t) {
        case PlyScalarType::Int8:    { int8_t v;   std::memcpy(&v, p, 1); p += 1; return v; }
        case PlyScalarType::UInt8:   { uint8_t v;  std::memcpy(&v, p, 1); p += 1; return v; }
        case PlyScalarType::Int16:   { int16_t v;  std::memcpy(&v, p, 2); p += 2; return v; }
        case PlyScalarType::UInt16:  { uint16_t v; std::memcpy(&v, p, 2); p += 2; return v; }
        case PlyScalarType::Int32:   { int32_t v;  std::memcpy(&v, p, 4); p += 4; return v; }
        case PlyScalarType::UInt32:  { uint32_t v; std::memcpy(&v, p, 4); p += 4; return v; }
        case PlyScalarType::Float32: { float v;    std::memcpy(&v, p, 4); p += 4; return v; }
        case PlyScalarType::Float64: { double v;   std::memcpy(&v, p, 8); p += 8; return v; }
    }
    return 0.0;
}

struct PlyProp {
    std::string name;
    bool is_list = false;
    PlyScalarType count_type = PlyScalarType::UInt8;
    PlyScalarType val_type = PlyScalarType::Float32;
};

bool load_ply_mesh(const std::string& path, TriangleMesh& out_mesh, const Transform* xform) {
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        std::cerr << "[PLY] Failed to open: " << path << "\n";
        return false;
    }

    bool binary_le = false;
    bool is_ascii = false;
    size_t vertex_count = 0;
    size_t face_count = 0;
    std::vector<PlyProp> vert_props;
    std::vector<PlyProp> face_props;
    std::string current_elem;

    std::string line;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line == "end_header") break;
        std::istringstream iss(line);
        std::string tok;
        iss >> tok;
        if (tok == "format") {
            std::string fmt;
            iss >> fmt;
            if (fmt == "binary_little_endian") binary_le = true;
            else if (fmt == "ascii") is_ascii = true;
        } else if (tok == "element") {
            std::string ename;
            size_t cnt = 0;
            iss >> ename >> cnt;
            current_elem = ename;
            if (ename == "vertex") vertex_count = cnt;
            else if (ename == "face") face_count = cnt;
        } else if (tok == "property") {
            std::string p1;
            iss >> p1;
            PlyProp prop;
            if (p1 == "list") {
                std::string ct, vt, pname;
                iss >> ct >> vt >> pname;
                prop.is_list = true;
                prop.count_type = parse_ply_type(ct);
                prop.val_type = parse_ply_type(vt);
                prop.name = pname;
            } else {
                std::string pname;
                iss >> pname;
                prop.is_list = false;
                prop.val_type = parse_ply_type(p1);
                prop.name = pname;
            }
            if (current_elem == "vertex") vert_props.push_back(prop);
            else if (current_elem == "face") face_props.push_back(prop);
        }
    }

    if (!binary_le && !is_ascii) {
        std::cerr << "[PLY] Unsupported format in " << path << "\n";
        return false;
    }

    // Identify vertex property indices
    int ix = -1, iy = -1, iz = -1;
    int inx = -1, iny = -1, inz = -1;
    int iu = -1, iv = -1;
    for (int i = 0; i < static_cast<int>(vert_props.size()); ++i) {
        const auto& n = vert_props[i].name;
        if (n == "x") ix = i;
        else if (n == "y") iy = i;
        else if (n == "z") iz = i;
        else if (n == "nx") inx = i;
        else if (n == "ny") iny = i;
        else if (n == "nz") inz = i;
        else if (n == "u" || n == "s" || n == "texture_u") iu = i;
        else if (n == "v" || n == "t" || n == "texture_v") iv = i;
    }

    bool has_n = (inx >= 0 && iny >= 0 && inz >= 0);
    bool has_uv = (iu >= 0 && iv >= 0);

    out_mesh.positions.resize(vertex_count);
    if (has_n) out_mesh.normals.resize(vertex_count);
    if (has_uv) out_mesh.uvs.resize(vertex_count);
    out_mesh.indices.reserve(face_count * 3);

    if (binary_le) {
        // Read remaining file into buffer in one fast I/O call
        std::streampos cur_pos = f.tellg();
        f.seekg(0, std::ios::end);
        size_t rem = static_cast<size_t>(f.tellg() - cur_pos);
        f.seekg(cur_pos);
        std::vector<uint8_t> buf(rem);
        f.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(rem));
        const uint8_t* ptr = buf.data();

        // Fast path for standard 8-float (x,y,z,nx,ny,nz,u,v) vertices
        bool fast_pnuv = (vert_props.size() == 8 && ix == 0 && iy == 1 && iz == 2 &&
                          inx == 3 && iny == 4 && inz == 5 && iu == 6 && iv == 7);
        for (const auto& vp : vert_props) {
            if (vp.is_list || vp.val_type != PlyScalarType::Float32) fast_pnuv = false;
        }

        if (fast_pnuv) {
            for (size_t i = 0; i < vertex_count; ++i) {
                float v[8];
                std::memcpy(v, ptr, 32);
                ptr += 32;
                out_mesh.positions[i] = Vec3(v[0], v[1], v[2]);
                out_mesh.normals[i] = Vec3(v[3], v[4], v[5]);
                out_mesh.uvs[i] = Vec2(v[6], v[7]);
            }
        } else {
            for (size_t i = 0; i < vertex_count; ++i) {
                Vec3 pos(0.0f), nrm(0.0f);
                Vec2 uv(0.0f, 0.0f);
                for (int p = 0; p < static_cast<int>(vert_props.size()); ++p) {
                    float val = static_cast<float>(read_binary_scalar(ptr, vert_props[p].val_type));
                    if (p == ix) pos.x = val;
                    else if (p == iy) pos.y = val;
                    else if (p == iz) pos.z = val;
                    else if (p == inx) nrm.x = val;
                    else if (p == iny) nrm.y = val;
                    else if (p == inz) nrm.z = val;
                    else if (p == iu) uv.x = val;
                    else if (p == iv) uv.y = val;
                }
                out_mesh.positions[i] = pos;
                if (has_n) out_mesh.normals[i] = nrm;
                if (has_uv) out_mesh.uvs[i] = uv;
            }
        }

        std::vector<uint32_t> poly;
        poly.reserve(8);
        for (size_t fi = 0; fi < face_count; ++fi) {
            for (const auto& fp : face_props) {
                if (fp.is_list) {
                    int cnt = static_cast<int>(read_binary_scalar(ptr, fp.count_type));
                    bool is_idx = (fp.name == "vertex_indices" || fp.name == "vertex_index");
                    if (is_idx) {
                        poly.clear();
                        for (int k = 0; k < cnt; ++k) {
                            poly.push_back(static_cast<uint32_t>(read_binary_scalar(ptr, fp.val_type)));
                        }
                        for (int k = 1; k + 1 < cnt; ++k) {
                            out_mesh.indices.push_back(poly[0]);
                            out_mesh.indices.push_back(poly[k]);
                            out_mesh.indices.push_back(poly[k + 1]);
                        }
                    } else {
                        ptr += static_cast<size_t>(cnt) * ply_type_size(fp.val_type);
                    }
                } else {
                    ptr += ply_type_size(fp.val_type);
                }
            }
        }
    } else {
        // ASCII PLY
        for (size_t i = 0; i < vertex_count; ++i) {
            std::getline(f, line);
            std::istringstream iss(line);
            Vec3 pos(0.0f), nrm(0.0f);
            Vec2 uv(0.0f, 0.0f);
            for (int p = 0; p < static_cast<int>(vert_props.size()); ++p) {
                float val = 0.0f;
                iss >> val;
                if (p == ix) pos.x = val;
                else if (p == iy) pos.y = val;
                else if (p == iz) pos.z = val;
                else if (p == inx) nrm.x = val;
                else if (p == iny) nrm.y = val;
                else if (p == inz) nrm.z = val;
                else if (p == iu) uv.x = val;
                else if (p == iv) uv.y = val;
            }
            out_mesh.positions[i] = pos;
            if (has_n) out_mesh.normals[i] = nrm;
            if (has_uv) out_mesh.uvs[i] = uv;
        }
        std::vector<uint32_t> poly;
        for (size_t fi = 0; fi < face_count; ++fi) {
            std::getline(f, line);
            std::istringstream iss(line);
            int cnt = 0;
            iss >> cnt;
            poly.resize(cnt);
            for (int k = 0; k < cnt; ++k) iss >> poly[k];
            for (int k = 1; k + 1 < cnt; ++k) {
                out_mesh.indices.push_back(poly[0]);
                out_mesh.indices.push_back(poly[k]);
                out_mesh.indices.push_back(poly[k + 1]);
            }
        }
    }

    if (xform && !xform->is_identity()) {
        bool flip = xform->swaps_handedness();
        for (auto& p : out_mesh.positions) p = xform->apply_point(p);
        for (auto& n : out_mesh.normals) n = normalize(xform->apply_normal(n));
        if (flip) {
            for (size_t i = 0; i + 2 < out_mesh.indices.size(); i += 3) {
                std::swap(out_mesh.indices[i + 1], out_mesh.indices[i + 2]);
            }
        }
    }
    return true;
}

} // namespace pt
