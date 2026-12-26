// SPDX-License-Identifier: GPL-3.0-or-later
// The release the importer supports: importer/disc.txt, which the build puts in the program as release_text, and the
// members of its archives that the importer converts one by one, importer/members.txt, as members_text
// (CMakeLists.txt). Each line is a path, its size in bytes, and its SHA-1 or "-"; a line that begins with '#' is a
// comment. A member's path is its archive's, a '/', and the name the archive's header gives it.
#include "preburst_import.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>

namespace preburst_import {

extern const char release_text[];
extern const char members_text[];
extern const char rtr_text[];
extern const char rtr_models_text[];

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

const sl_ninja_smooth* find_smooth(const char* path) {
    static const std::vector<SmoothRule> rules = [] {
        std::vector<SmoothRule> read;
        std::istringstream lines(rtr_models_text);
        for (std::string line; std::getline(lines, line);) {
            if (line.empty() || line[0] == '#')
                continue;
            SmoothRule rule{};
            rule.smooth.struct_size = sizeof rule.smooth;
            std::istringstream words(line);
            std::string extra;
            if (!(words >> rule.name >> rule.smooth.steps >> rule.smooth.cage_passes >> rule.smooth.cage_amount >>
                  rule.smooth.max_joints >> rule.smooth.sharp_angle >> rule.smooth.sharp_faces) ||
                words >> extra) {
                std::fprintf(stderr, "preburst-import: importer/rtr_models.txt: not a name and six settings: %s\n",
                             line.c_str());
                std::abort();
            }
            read.push_back(std::move(rule));
        }
        return read;
    }();
    const char* slash = std::strrchr(path, '/');
    for (const SmoothRule& rule : rules)
        if (rule.name == (slash != nullptr ? slash + 1 : path))
            return &rule.smooth;
    return nullptr;
}

bool is_rtr_file(const std::string& path, const char* sha1) {
    const ReleaseFile* file = find(rtr_files(), path.c_str());
    return file != nullptr && file->sha1 == sha1;
}

} // namespace preburst_import
