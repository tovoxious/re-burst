// SPDX-License-Identifier: GPL-3.0-or-later
// rtr_model_corners <model.nj> <out>: the corners of a Ninja model's surface as the kit numbers them to round it off
// (sl_ninja_smooth.crisp_edges), for rtr/tools/export_hero.py: two counts, then each corner's x, y and z in the rest
// pose and each triangle's three corners, all 32-bit little-endian.
#include <sonar/kit/ninja/ninja.h>

#include "compile.hpp"
#include "smooth.hpp"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

int main(int argc, char** argv) {
    if (argc != 3)
        return 2;
    std::ifstream in(argv[1], std::ios::binary);
    const std::vector<char> file((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    size_t at = 0; // each chunk: a tag, its size little-endian, its data
    while (at + 8 <= file.size() && std::memcmp(file.data() + at, "NJCM", 4) != 0) {
        uint32_t size;
        std::memcpy(&size, file.data() + at + 4, 4);
        at += 8 + size_t{size};
    }
    if (at + 8 > file.size())
        return 1;
    uint32_t size;
    std::memcpy(&size, file.data() + at + 4, 4);
    if (size > file.size() - at - 8)
        return 1;
    sl_ninja_buffer buffer{reinterpret_cast<const uint8_t*>(file.data()) + at + 8, size, 0x10000};
    sl_ninja_source source{};
    source.struct_size = sizeof source;
    source.memory = sl_ninja_buffer_memory;
    source.user = &buffer;
    source.pointer_base = 0x10000;
    sonar::Vector<float> corners[2];
    sonar::Vector<uint32_t> triangles[2];
    for (int walk = 0; walk < 2; ++walk) { // both walks must number the corners alike
        sl_ninja_model* model = nullptr;
        if (sl_ninja_compile_chunk(&source, 0x10000, SL_NINJA_COMPILE_ALL_NODES | (walk ? SL_NINJA_COMPILE_MOTION : 0u),
                                   &model) != SL_OK ||
            !sonar::ninja::smooth_corners(*model, corners[walk], triangles[walk])) {
            std::puts("the model cannot be rounded off");
            return 1;
        }
        std::printf("%u triangles, %u sections, %u CPU vertices\n", model->counts.triangles, model->counts.sections,
                    model->counts.cpu_vertices);
        sl_ninja_model_release(model);
    }
    if (corners[0].size() != corners[1].size() || triangles[0].size() != triangles[1].size() ||
        std::memcmp(corners[0].data(), corners[1].data(), corners[0].size() * 4) != 0 ||
        std::memcmp(triangles[0].data(), triangles[1].data(), triangles[0].size() * 4) != 0) {
        std::puts("the two walks number the corners otherwise");
        return 1;
    }
    std::ofstream out(argv[2], std::ios::binary);
    const uint32_t counts[2] = {static_cast<uint32_t>(corners[0].size() / 3),
                                static_cast<uint32_t>(triangles[0].size() / 3)};
    out.write(reinterpret_cast<const char*>(counts), 8);
    out.write(reinterpret_cast<const char*>(corners[0].data()), static_cast<std::streamsize>(corners[0].size() * 4));
    out.write(reinterpret_cast<const char*>(triangles[0].data()),
              static_cast<std::streamsize>(triangles[0].size() * 4));
    return out ? 0 : 1;
}
