// SPDX-License-Identifier: GPL-3.0-or-later
// rtr_smooth_check <folder> [<name>]: the Booma as the kit rounds it off, posed as smooth_reference.py posed it, or the
// model importer/rtr_models.txt has the name of, posed as hero_reference.py posed it, against the picture test's
// points. Each point of one is matched with the nearest of the other, both ways. Exits 77 with no folder.
#include <sonar/kit/ninja/ninja.h>
#include <sonar/sonar.h>

#include "compile.hpp"
#include "preburst_import.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {

using Bytes = std::vector<uint8_t>;
struct Point {
    double x, y, z;
};

Bytes read(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return Bytes(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

double farthest(const std::vector<Point>& from, const std::vector<Point>& to) {
    double most = 0.0;
    for (const Point& a : from) {
        double least = 1e30;
        for (const Point& b : to)
            least = std::min(least, (a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
        most = std::max(most, least);
    }
    return std::sqrt(most);
}

} // namespace

int main(int argc, char** argv) {
    const std::string folder = argc > 1 ? argv[1] : "";
    Bytes data = read(folder + "/model.bin");
    if (data.empty()) {
        std::puts("rtr_smooth_check: no reference (rtr/tools/smooth_reference.py)");
        return 77;
    }
    data.resize(data.size() + 4); // the kit reads a node's quaternion, 4 bytes past the last node's end
    sl_ninja_buffer buffer{data.data(), data.size(), 0x10000};
    sl_ninja_source source{};
    source.struct_size = sizeof source;
    source.memory = sl_ninja_buffer_memory;
    source.user = &buffer;
    source.pointer_base = 0x10000;
    sl_ninja_smooth smooth{};
    smooth.struct_size = sizeof smooth;
    smooth.steps = 2;
    smooth.cage_passes = 4;
    smooth.cage_amount = 0.7f;
    smooth.max_joints = 12;
    const sl_ninja_smooth* named = argc > 2 ? preburst_import::find_smooth(argv[2]) : nullptr;
    if (argc > 2 && named == nullptr) {
        std::puts("no such model in importer/rtr_models.txt");
        return 1;
    }
    if (named != nullptr)
        smooth = *named;
    int failures = 0;
    for (const uint32_t flags : {SL_NINJA_COMPILE_ALL_NODES, SL_NINJA_COMPILE_ALL_NODES | SL_NINJA_COMPILE_MOTION}) {
        sl_ninja_model *plain = nullptr, *model = nullptr;
        if (sl_ninja_compile_chunk(&source, 0x10000, flags, &plain) != SL_OK ||
            sl_ninja_compile_chunk_smooth(&source, 0x10000, flags, &smooth, &model) != SL_OK) {
            std::puts("the compile fails");
            return 1;
        }
        std::printf("before: %u triangles, %u vertices, %u sections, %u CPU vertices; after: %u triangles, %u "
                    "vertices, %u parts\n",
                    plain->counts.triangles, plain->counts.vertices, plain->counts.sections, plain->counts.cpu_vertices,
                    model->counts.triangles, model->counts.vertices, static_cast<unsigned>(model->parts.size()));
        failures += named == nullptr && model->counts.triangles != 5920 ? 1 : 0;
        const auto n = static_cast<uint32_t>(model->nodes.size());
        for (int frame = 0; frame < 3; ++frame) {
            const Bytes pose = read(folder + "/pose" + std::to_string(frame) + ".bin");
            uint32_t head[2] = {};
            if (pose.size() >= 8)
                std::memcpy(head, pose.data(), 8);
            if (head[0] != n || pose.size() != 8 + size_t{n} * 48 + size_t{head[1]} * 24) {
                std::printf("pose %d: %u nodes, not %u, or a short file\n", frame, head[0], n);
                return 1;
            }
            std::vector<sl_ninja_node> nodes;
            for (uint32_t i = 0; i < n; ++i) {
                double v[6];
                std::memcpy(v, pose.data() + 8 + size_t{i} * 48, sizeof v);
                sl_ninja_node node = model->nodes[i].node;
                node.flags &= ~(SL_NINJA_EVAL_UNIT_POS | SL_NINJA_EVAL_UNIT_ANG);
                for (int c = 0; c < 3; ++c) {
                    node.position[c] = static_cast<float>(v[c]);
                    node.angles[c] = static_cast<int32_t>(std::lround(v[3 + c] * 32768.0 / 3.14159265358979323846));
                }
                nodes.push_back(node);
            }
            std::vector<Point> wanted(head[1]), made;
            std::memcpy(wanted.data(), pose.data() + 8 + size_t{n} * 48, size_t{head[1]} * 24);
            std::vector<sl_mat34> at(n);
            sl_ninja_pose(model, nodes.data(), nullptr, at.data(), n);
            for (const auto& v : model->vertices) {
                double p[3] = {};
                for (uint32_t k = 0; k < v.part_count; ++k) {
                    const auto& part = model->parts[v.first_part + k];
                    const sl_mat34& m = at[part.joint];
                    for (int r = 0; r < 3; ++r)
                        p[r] += part.weight * (m.m[r][0] * part.position[0] + m.m[r][1] * part.position[1] +
                                               m.m[r][2] * part.position[2] + m.m[r][3]);
                }
                made.push_back({p[0], p[1], p[2]});
            }
            const double there = farthest(made, wanted), back = farthest(wanted, made);
            std::printf("pose %d: farthest apart %.6f and %.6f\n", frame, there, back);
            failures += !(there < 0.01 && back < 0.01) ? 1 : 0;
        }
        sl_ninja_model_release(plain);
        sl_ninja_model_release(model);
    }
    return failures == 0 ? 0 : 1;
}
