// SPDX-License-Identifier: GPL-3.0-or-later
// The release the importer supports: importer/disc.txt, which the build puts in the program as release_text, and the
// members of its archives that the importer converts one by one, importer/members.txt, as members_text
// (CMakeLists.txt). Each line is a path, its size in bytes, and its SHA-1 or "-"; a line that begins with '#' is a
// comment. A member's path is its archive's, a '/', and the name the archive's header gives it.
#include "preburst_import.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>

namespace preburst_import {

extern const char release_text[];
extern const char members_text[];
extern const char rtr_text[];
extern const char rtr_models_text[];
extern const char rtr_shapes_text[];

namespace {

std::vector<ReleaseFile> parse(const char* source, const char* name) {
    std::vector<ReleaseFile> files;
    const char* p = source;
    int line = 0;
    while (*p != '\0') {
        const char* end = std::strchr(p, '\n');
        if (end == nullptr)
            end = p + std::strlen(p);
        ++line;
        std::string text(p, end);
        p = *end == '\n' ? end + 1 : end;
        if (text.empty() || text[0] == '#')
            continue;
        const size_t a = text.find(' ');
        const size_t b = a == std::string::npos ? a : text.find(' ', a + 1);
        if (b == std::string::npos || text.find(' ', b + 1) != std::string::npos) {
            std::fprintf(stderr, "preburst-import: importer/%s:%d: not a path, a size and a SHA-1\n", name, line);
            std::abort();
        }
        ReleaseFile file;
        file.path = text.substr(0, a);
        char* size_end = nullptr;
        const std::string size = text.substr(a + 1, b - a - 1);
        file.size = std::strtoull(size.c_str(), &size_end, 10);
        const std::string sha1 = text.substr(b + 1);
        if (size.empty() || *size_end != '\0' || (sha1 != "-" && sha1.size() != 40) ||
            (!files.empty() && !(files.back().path < file.path))) {
            std::fprintf(stderr, "preburst-import: importer/%s:%d: a bad size or SHA-1, or out of order\n", name, line);
            std::abort();
        }
        if (sha1 != "-")
            file.sha1 = sha1;
        files.push_back(std::move(file));
    }
    return files;
}

const ReleaseFile* find(const std::vector<ReleaseFile>& files, const char* path) {
    if (path == nullptr)
        return nullptr;
    size_t lo = 0, hi = files.size();
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        const int c = std::strcmp(files[mid].path.c_str(), path);
        if (c == 0)
            return &files[mid];
        if (c < 0)
            lo = mid + 1;
        else
            hi = mid;
    }
    return nullptr;
}

} // namespace

const std::vector<ReleaseFile>& release_files() {
    static const std::vector<ReleaseFile> files = parse(release_text, "disc.txt");
    return files;
}

const ReleaseFile* find_release_file(const char* path) { return find(release_files(), path); }

const std::vector<ReleaseFile>& release_members() {
    static const std::vector<ReleaseFile> members = parse(members_text, "members.txt");
    return members;
}

const ReleaseFile* find_release_member(const char* path) { return find(release_members(), path); }

const std::vector<ReleaseFile>& rtr_files() {
    static const std::vector<ReleaseFile> files = parse(rtr_text, "rtr_files.txt");
    return files;
}

namespace {

[[noreturn]] void bad_line(const char* file, const char* what, const std::string& line) {
    std::fprintf(stderr, "preburst-import: importer/%s: %s: %s\n", file, what, line.c_str());
    std::abort();
}

// importer/rtr_shapes.txt into the rules it names; rtr/tools/export_hero.py says what its lines are.
void read_shapes(std::vector<SmoothRule>& rules) {
    const char* const file = "rtr_shapes.txt";
    SmoothRule* rule = nullptr;
    size_t vertices = 0, triangles = 0; // of the last piece, still to be read
    std::istringstream lines(rtr_shapes_text);
    for (std::string line; std::getline(lines, line);) {
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream words(line);
        std::string kind;
        words >> kind;
        if (kind != "model" && rule == nullptr)
            bad_line(file, "before any model", line);
        if ((vertices != 0 && kind != "v") || (vertices == 0 && triangles != 0 && kind != "f"))
            bad_line(file, "not a piece's next vertex or triangle", line);
        bool good = true;
        if (kind == "model") {
            std::string name;
            words >> name;
            rule = nullptr;
            for (SmoothRule& r : rules)
                rule = r.name == name ? &r : rule;
            good = rule != nullptr;
        } else if (kind == "crisp") {
            for (uint32_t corner; words >> corner;)
                rule->crisp_edges.push_back(corner);
            good = words.eof() && rule->crisp_edges.size() % 2 == 0;
            words.clear();
        } else if (kind == "move") {
            sl_ninja_smooth_move move{};
            words >> move.corner >> move.by[0] >> move.by[1] >> move.by[2];
            rule->moves.push_back(move);
        } else if (kind == "line") {
            sl_ninja_smooth_lining lining{};
            words >> lining.corner >> lining.depth >> lining.facing[0] >> lining.facing[1] >> lining.facing[2];
            rule->linings.push_back(lining);
        } else if (kind == "skin") {
            sl_ninja_smooth_skin skin{};
            words >> skin.corner >> skin.by[0] >> skin.by[1];
            rule->skins.push_back(skin);
        } else if (kind == "blunt") {
            uint32_t corner = 0;
            words >> corner;
            rule->blunts.push_back(corner);
        } else if (kind == "light") {
            sl_ninja_smooth_light light{};
            words >> light.corner >> light.towards[0] >> light.towards[1] >> light.towards[2];
            rule->lights.push_back(light);
        } else if (kind == "fur") {
            sl_ninja_smooth_fur& fur = rule->fur;
            good = fur.layers == 0;
            words >> fur.length >> fur.layers >> fur.tile >> fur.lay[0] >> fur.lay[1] >> fur.lay[2];
        } else if (kind == "hair") {
            sl_ninja_smooth_hair hair{};
            while (words >> hair.corner >> hair.share)
                rule->hairs.push_back(hair);
            good = words.eof() && rule->fur.layers != 0;
            words.clear();
        } else if (kind == "flat" || kind == "swap") {
            sl_ninja_smooth_piece piece{};
            piece.scale = 1.0f;
            words >> piece.corner;
            if (kind == "flat")
                words >> piece.scale;
            else
                good = (words >> vertices >> triangles) && vertices != 0 && triangles != 0;
            rule->pieces.push_back(piece);
            rule->shapes.emplace_back();
        } else if (kind == "v" && vertices != 0) {
            SmoothRule::Shape& shape = rule->shapes.back();
            float v[8] = {};
            for (float& x : v)
                words >> x;
            shape.positions.insert(shape.positions.end(), v, v + 3);
            shape.normals.insert(shape.normals.end(), v + 3, v + 6);
            shape.texcoords.insert(shape.texcoords.end(), v + 6, v + 8);
            --vertices;
        } else if (kind == "f" && triangles != 0) {
            for (int k = 0; k < 3; ++k) {
                uint32_t corner = 0;
                words >> corner;
                rule->shapes.back().indices.push_back(corner);
            }
            --triangles;
        } else {
            good = false;
        }
        std::string extra;
        if (!good || !words || words >> extra)
            bad_line(file, "not a line it can hold", line);
    }
    if (vertices != 0 || triangles != 0)
        bad_line(file, "ends in a piece", "");
    for (SmoothRule& r : rules) {
        for (size_t i = 0; i < r.pieces.size(); ++i) {
            const SmoothRule::Shape& shape = r.shapes[i];
            if (shape.positions.empty())
                continue;
            sl_ninja_smooth_piece& piece = r.pieces[i];
            piece.positions = shape.positions.data();
            piece.normals = shape.normals.data();
            piece.texcoords = shape.texcoords.data();
            piece.vertex_count = static_cast<uint32_t>(shape.positions.size() / 3);
            piece.indices = shape.indices.data();
            piece.index_count = static_cast<uint32_t>(shape.indices.size());
        }
        r.smooth.crisp_edges = r.crisp_edges.data();
        r.smooth.crisp_edge_count = static_cast<uint32_t>(r.crisp_edges.size() / 2);
        r.smooth.moves = r.moves.data();
        r.smooth.move_count = static_cast<uint32_t>(r.moves.size());
        r.smooth.linings = r.linings.data();
        r.smooth.lining_count = static_cast<uint32_t>(r.linings.size());
        r.smooth.skins = r.skins.data();
        r.smooth.skin_count = static_cast<uint32_t>(r.skins.size());
        r.smooth.lights = r.lights.data();
        r.smooth.light_count = static_cast<uint32_t>(r.lights.size());
        r.smooth.blunts = r.blunts.data();
        r.smooth.blunt_count = static_cast<uint32_t>(r.blunts.size());
        r.fur.hairs = r.hairs.data();
        r.fur.hair_count = static_cast<uint32_t>(r.hairs.size());
        r.smooth.fur = r.fur.layers != 0 ? &r.fur : nullptr;
        r.smooth.pieces = r.pieces.data();
        r.smooth.piece_count = static_cast<uint32_t>(r.pieces.size());
    }
}

struct SmoothRules {
    std::vector<SmoothRule> rules;
    std::vector<std::string> holders;
};

const SmoothRules& smooth_rules() {
    static const SmoothRules all = [] {
        SmoothRules out;
        std::vector<SmoothRule>& read = out.rules;
        std::istringstream lines(rtr_models_text);
        for (std::string line; std::getline(lines, line);) {
            if (line.empty() || line[0] == '#')
                continue;
            SmoothRule rule{};
            rule.smooth.struct_size = sizeof rule.smooth;
            std::istringstream words(line);
            std::string extra;
            if (line.compare(0, 7, "copies ") == 0) {
                out.holders.push_back(line.substr(7));
                continue;
            }
            if (!(words >> rule.name >> rule.smooth.steps >> rule.smooth.cage_passes >> rule.smooth.cage_amount >>
                  rule.smooth.max_joints >> rule.smooth.sharp_angle >> rule.smooth.sharp_faces >>
                  rule.smooth.smooth_texcoords) ||
                (words >> std::hex >> rule.unit, words.clear(), words >> extra))
                bad_line("rtr_models.txt", "not a name, seven settings and a unit's hash", line);
            read.push_back(std::move(rule));
        }
        read_shapes(read);
        return out;
    }();
    return all;
}

} // namespace

const sl_ninja_smooth* find_smooth(const char* path) {
    const char* slash = std::strrchr(path, '/');
    for (const SmoothRule& rule : smooth_rules().rules)
        if (rule.name == (slash != nullptr ? slash + 1 : path))
            return &rule.smooth;
    return nullptr;
}

const sl_ninja_smooth* find_smooth_unit(uint64_t unit) {
    for (const SmoothRule& rule : smooth_rules().rules)
        if (rule.unit != 0 && rule.unit == unit)
            return &rule.smooth;
    return nullptr;
}

std::vector<const char*> smooth_copies(const char* path) {
    const SmoothRules& all = smooth_rules();
    std::vector<const char*> names;
    const char* slash = std::strrchr(path, '/');
    if (std::find(all.holders.begin(), all.holders.end(), slash != nullptr ? slash + 1 : path) != all.holders.end())
        for (const SmoothRule& rule : all.rules)
            if (rule.unit != 0)
                names.push_back(rule.name.c_str());
    return names;
}

bool is_rtr_file(const std::string& path, const char* sha1) {
    const ReleaseFile* file = find(rtr_files(), path.c_str());
    return file != nullptr && file->sha1 == sha1;
}

} // namespace preburst_import
