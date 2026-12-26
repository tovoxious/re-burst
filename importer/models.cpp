// SPDX-License-Identifier: GPL-3.0-or-later
// The compiled models (step 17b; docs/architecture.md, The importer): each tree and model a converter lays out,
// compiled by sonarlib's Ninja kit from the console's bytes, and the store that keeps them by the hash of the host's
// bytes they were laid out in, with the host offsets of each root and node model that the load binds (step 17c). The
// store's bytes and its entry's path are importer/model_store.cpp's, which the load links too.
#include "preburst_import.hpp"

#include "preburst.schema.h"

#include <sonar/hash.h>
#include <sonar/sonar.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <map>

namespace preburst_import {

namespace {

thread_local ModelSink* current_sink = nullptr;

} // namespace

ModelSinkScope::ModelSinkScope(ModelSink* sink) : previous_(current_sink) { current_sink = sink; }
ModelSinkScope::~ModelSinkScope() { current_sink = previous_; }
ModelSink* model_sink() { return current_sink; }

bool is_model_node(const sl_schema_type* type) {
    return type == &preburst_NjsChunkObject_type || type == &preburst_GinjaObject_type;
}
bool is_model_body(const sl_schema_type* type) {
    return type == &preburst_NjsCnkModel_type || type == &preburst_SceneModel_type;
}

sl_result compile_console_model(const uint8_t* data, size_t size, uint32_t address, ModelFormat format, uint32_t flags,
                                sl_ninja_model** out, const sl_ninja_smooth* smooth) {
    sl_ninja_buffer buffer{data, size, model_data_base};
    sl_ninja_source source{};
    source.struct_size = sizeof source;
    source.memory = sl_ninja_buffer_memory;
    source.user = &buffer;
    if (format == ModelFormat::ginja)
        return sl_ninja_compile_ginja(&source, address, flags, out);
    return smooth != nullptr ? sl_ninja_compile_chunk_smooth(&source, address, flags, smooth, out)
                             : sl_ninja_compile_chunk(&source, address, flags, out);
}

namespace {

std::string hex(uint64_t value) {
    char text[24];
    std::snprintf(text, sizeof text, "0x%llx", static_cast<unsigned long long>(value));
    return text;
}

const char* walk_name(ModelWalk walk) {
    switch (walk) {
    case ModelWalk::tree_static: return "static walk";
    case ModelWalk::tree_motion: return "motion walk";
    case ModelWalk::model: return "the model alone";
    }
    return "?";
}

// One element of the walk's objects the compiles read: a tree's node or a model.
struct Element {
    uint64_t console;
    size_t host;
    const sl_schema_type* type;
};

ModelFormat format_of(const sl_schema_type* type) {
    return type == &preburst_GinjaObject_type || type == &preburst_SceneModel_type ? ModelFormat::ginja
                                                                                   : ModelFormat::chunk;
}

// The nodes' child and sibling pointers (NjsChunkObject and GinjaObject in importer/preburst.schema).
constexpr uint64_t child_offset = 0x2C, sibling_offset = 0x30;

class CompileSink final : public ModelSink {
  public:
    CompileSink(ModelStore& store, std::vector<std::pair<std::string, ModelTally>>& tallies,
                std::vector<ModelNote>* notes, bool smooth)
        : tallies_(tallies), notes_(notes), smooths_(smooth) {
        use(store);
    }

    // Adds the units after this to store, whose models are kept apart from the stores' before it.
    void use(ModelStore& store) {
        store_ = &store;
        keys_.clear();
        for (uint32_t i = 0; i < store.models.size(); ++i)
            keys_.emplace(store.models[i].key, i);
    }

    void source(const char* recipe, const char* path) override {
        tally_ = &tally(recipe);
        path_ = path;
        unit_ = 0;
        cls_ = model_class(path);
        named_ = smooths_ ? find_smooth(path) : nullptr;
    }

    void unit(const ModelUnit& unit) override {
        ModelTally& t = *tally_;
        ++t.units;
        const std::string what = path_ + " unit " + std::to_string(unit_++) +
                                 (unit.kind == UnitKind::chunk ? " (a chunk's body)" : " (the file)");
        if (unit.host->size() > UINT32_MAX || unit.console_size > UINT32_MAX) {
            t.failures.push_back(what + ": larger than the store's offsets hold");
            return;
        }
        // The console's bytes as the game's loader leaves them: the data's address added to every slot.
        Bytes data(unit.console, unit.console + unit.console_size);
        for (const uint32_t slot : *unit.slots)
            if (uint64_t{slot} + 4 <= data.size())
                sl_store_be32(data.data() + slot, sl_load_be32(data.data() + slot) + model_data_base);
        elements_.clear();
        for (const sl_schema_walk_object& object : *unit.objects) {
            if (object.kind != SL_SCHEMA_TARGET_STRUCT || !(is_model_node(object.type) || is_model_body(object.type)))
                continue;
            const uint64_t step = object.type->console_size;
            for (uint64_t i = 0; i * step < object.console_size; ++i)
                elements_.push_back(
                    Element{object.console + i * step, object.host + i * object.type->host_size, object.type});
        }
        std::sort(elements_.begin(), elements_.end(),
                  [](const Element& a, const Element& b) { return a.console < b.console; });
        slots_.assign(unit.slots->begin(), unit.slots->end());
        std::sort(slots_.begin(), slots_.end());
        const auto listed = [&](uint64_t at) {
            return at <= UINT32_MAX && std::binary_search(slots_.begin(), slots_.end(), static_cast<uint32_t>(at));
        };
        std::vector<uint64_t> reached;
        for (const Element& e : elements_) {
            if (!is_model_node(e.type))
                continue;
            for (const uint64_t field : {child_offset, sibling_offset})
                if (listed(e.console + field) && e.console + field + 4 <= unit.console_size)
                    reached.push_back(sl_load_be32(unit.console + e.console + field));
        }
        std::sort(reached.begin(), reached.end());
        StoredUnit stored{sl_hash_xxh3(unit.host->data(), unit.host->size(), 0),
                          static_cast<uint32_t>(unit.host->size()),
                          unit.kind,
                          static_cast<uint32_t>(store_->compiles.size()),
                          0,
                          cls_};
        const sl_ninja_smooth* copy = smooths_ ? find_smooth_unit(stored.hash) : nullptr;
        smooth_ = copy != nullptr ? copy : named_;
        for (const Element& e : elements_) {
            if (is_model_node(e.type)) {
                if (std::binary_search(reached.begin(), reached.end(), e.console))
                    continue;
                ++t.trees;
                compile(t, what, data, e, ModelWalk::tree_static);
                compile(t, what, data, e, ModelWalk::tree_motion);
            } else {
                ++t.singles;
                compile(t, what, data, e, ModelWalk::model);
            }
        }
        stored.compile_count = static_cast<uint32_t>(store_->compiles.size()) - stored.first_compile;
        store_->units.push_back(stored);
    }

    ModelTally& tally(const char* recipe) {
        for (auto& [name, tally] : tallies_)
            if (name == recipe)
                return tally;
        tallies_.emplace_back(recipe, ModelTally{});
        return tallies_.back().second;
    }

  private:
    // The host offset of the element at a console address, or no_offset when no element of the walk's starts there.
    uint32_t host_of(uint32_t address, bool node) const {
        if (address < model_data_base)
            return no_offset;
        const uint64_t at = address - model_data_base;
        const auto it = std::lower_bound(elements_.begin(), elements_.end(), at,
                                         [](const Element& e, uint64_t v) { return e.console < v; });
        if (it == elements_.end() || it->console != at || is_model_node(it->type) != node)
            return no_offset;
        return static_cast<uint32_t>(it->host);
    }

    void compile(ModelTally& t, const std::string& unit, const Bytes& data, const Element& e, ModelWalk walk) {
        const auto start = std::chrono::steady_clock::now();
        uint32_t flags = SL_NINJA_COMPILE_ALL_NODES;
        if (walk == ModelWalk::tree_motion)
            flags |= SL_NINJA_COMPILE_MOTION;
        else if (walk == ModelWalk::model)
            flags |= SL_NINJA_COMPILE_MODEL;
        const ModelFormat format = format_of(e.type);
        const std::string what = unit + ", the " + (format == ModelFormat::ginja ? "Ginja " : "chunk ") +
                                 (walk == ModelWalk::model ? "model" : "tree") + " at " + hex(e.console) + ", " +
                                 walk_name(walk);
        sl_ninja_model* model = nullptr;
        // Crisp edges, pieces and moves are of the whole tree: its models drawn alone stay as they are, and grow no
        // fur.
        const bool alone = walk == ModelWalk::model && smooth_ != nullptr &&
                           (smooth_->crisp_edge_count != 0 || smooth_->piece_count != 0 || smooth_->move_count != 0 ||
                            smooth_->skin_count != 0 || smooth_->light_count != 0 || smooth_->blunt_count != 0);
        sl_ninja_smooth bare{};
        if (smooth_ != nullptr)
            bare = *smooth_;
        if (walk == ModelWalk::model)
            bare.fur = nullptr;
        const sl_result result =
            compile_console_model(data.data(), data.size(), model_data_base + static_cast<uint32_t>(e.console), format,
                                  flags, &model, alone || smooth_ == nullptr ? nullptr : &bare);
        sl_ninja_model_counts counts{};
        counts.struct_size = sizeof counts;
        if (result != SL_OK || sl_ninja_model_get_counts(model, &counts) != SL_OK) {
            t.failures.push_back(what + ": the compile fails, " + sl_result_string(result));
            sl_ninja_model_release(model);
            return;
        }
        const sl_ninja_model_node* nodes = nullptr;
        const uint32_t node_count = sl_ninja_model_nodes(model, &nodes);
        StoredCompile stored{
            static_cast<uint32_t>(e.host), walk, format, 0, static_cast<uint32_t>(store_->nodes.size()), node_count};
        std::vector<StoredNode> offsets;
        offsets.reserve(node_count);
        for (uint32_t i = 0; i < node_count; ++i) {
            StoredNode node{no_offset, no_offset};
            if (nodes[i].address != 0 && (node.object = host_of(nodes[i].address, true)) == no_offset) {
                t.failures.push_back(what + ": node " + std::to_string(i) + "'s NJS_OBJECT at " +
                                     hex(nodes[i].address - model_data_base) + " is not one the walk laid out");
                sl_ninja_model_release(model);
                return;
            }
            if (nodes[i].model != 0 && (node.model = host_of(nodes[i].model, false)) == no_offset) {
                t.failures.push_back(what + ": node " + std::to_string(i) + "'s model at " +
                                     hex(nodes[i].model - model_data_base) + " is not one the walk laid out");
                sl_ninja_model_release(model);
                return;
            }
            offsets.push_back(node);
        }
        const uint64_t key = sl_ninja_model_key(model);
        if (const auto it = keys_.find(key); it != keys_.end()) {
            stored.model = it->second;
        } else {
            StoredModel kept{key, Bytes(sl_ninja_model_write(model, nullptr, 0)), counts};
            if (kept.bytes.empty() ||
                sl_ninja_model_write(model, kept.bytes.data(), kept.bytes.size()) != kept.bytes.size()) {
                t.failures.push_back(what + ": the model cannot be written");
                sl_ninja_model_release(model);
                return;
            }
            stored.model = static_cast<uint32_t>(store_->models.size());
            keys_.emplace(key, stored.model);
            ++t.kept;
            t.sections += counts.sections;
            t.triangles += counts.triangles;
            t.model_bytes += kept.bytes.size();
            store_->models.push_back(std::move(kept));
        }
        sl_ninja_model_release(model);
        store_->nodes.insert(store_->nodes.end(), offsets.begin(), offsets.end());
        store_->compiles.push_back(stored);
        ++t.compiles;
        t.bad_parameters += counts.bad_parameters;
        t.unset_vertex_state += counts.unset_vertex_state;
        t.unset_material_state += counts.unset_material_state;
        t.hidden_reads += counts.hidden_reads;
        if (notes_ != nullptr && (counts.bad_parameters != 0 || counts.unset_vertex_state != 0))
            notes_->push_back(ModelNote{what, counts});
        t.seconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    }

    ModelStore* store_ = nullptr;
    std::vector<std::pair<std::string, ModelTally>>& tallies_;
    std::vector<ModelNote>* notes_;
    const bool smooths_;                      // rounds off the files find_smooth names
    const sl_ninja_smooth* named_ = nullptr;  // the file's, or nullptr
    const sl_ninja_smooth* smooth_ = nullptr; // the unit's: that of the unit it is a copy of, or the file's
    std::map<uint64_t, uint32_t> keys_;
    ModelTally* tally_ = nullptr;
    std::string path_;
    uint32_t unit_ = 0;
    sl_draw_class cls_ = SL_DRAW_CLASS_UNKNOWN; // the file's, which its units' models take
    std::vector<Element> elements_;
    std::vector<uint32_t> slots_;
};

// Each unit's models compiled into a store of that unit alone, and written as its entry beside the converted file.
class EntrySink final : public ModelSink {
  public:
    EntrySink(sl_import_output* out, std::vector<std::pair<std::string, ModelTally>>& tallies,
              std::vector<ModelNote>* notes, bool smooth)
        : out_(out), compile_(store_, tallies, notes, smooth) {}

    void source(const char* recipe, const char* path) override { compile_.source(recipe, path); }

    void unit(const ModelUnit& unit) override {
        if (failure_ != SL_OK)
            return;
        store_ = ModelStore{};
        store_.compile_version = sl_ninja_compile_version();
        store_.pointer_size = sizeof(void*);
        compile_.use(store_);
        compile_.unit(unit);
        if (store_.units.empty())
            return; // too large for the store, which the tally's failures name
        write_model_store(store_, bytes_);
        const std::string path = model_entry_path(store_.units.front().hash);
        const sl_result r = sl_import_write_entry(out_, path.c_str(), bytes_.data(), bytes_.size());
        if (r != SL_OK) {
            failure_ = r;
            // An entry of the same unit from a file of another class differs, and is refused as well.
            error_ = "cannot add " + path + ", the models of a unit it lays out, of class " +
                     class_name(store_.units.front().cls) + ": " + sl_result_string(r);
        }
    }

    sl_result failure() const { return failure_; }
    const std::string& error() const { return error_; }

  private:
    sl_import_output* out_;
    ModelStore store_;
    CompileSink compile_;
    Bytes bytes_;
    sl_result failure_ = SL_OK;
    std::string error_;
};

// The sink of a converter that does not lay out models: a unit it reports is a converter lays_out_models leaves out.
class NoModelsSink final : public ModelSink {
  public:
    void source(const char*, const char*) override {}
    void unit(const ModelUnit&) override { reported_ = true; }
    bool reported() const { return reported_; }

  private:
    bool reported_ = false;
};

// The recipes whose converters lay out models (importer/converters.cpp), and gsl, whose members' converters do.
constexpr const char* model_recipes[] = {
    "rel.njs_object",    "ninja.chunks", "bml.ninja",     "bml-packed.ninja", "bml-dolphin.ninja", "bml-sector.ninja",
    "rel.shape_samples", "afs.ninja",    "afs-prs.ninja", "rel.scene",        "rel.radar",         "gsl"};

// The version of what the rounding off makes: raised when the kit would round the same model another way.
constexpr uint32_t smooth_version = 5;

void fnv(uint32_t& hash, uint32_t value) {
    for (int i = 0; i < 4; ++i) {
        hash ^= (value >> (8 * i)) & 0xFF;
        hash *= 16777619u;
    }
}

} // namespace

bool compile_models(const Converter& converter, const char* path, const uint8_t* file, size_t size, ModelStore& store,
                    std::vector<std::pair<std::string, ModelTally>>& tallies, std::vector<ModelNote>* notes,
                    std::string& error) {
    store.compile_version = sl_ninja_compile_version();
    store.pointer_size = sizeof(void*);
    CompileSink sink(store, tallies, notes, false);
    sink.source(converter.recipe, path);
    const ModelSinkScope scope(&sink);
    Bytes host;
    return run_host(converter, path, file, size, host, error);
}

bool lays_out_models(const Converter& converter) {
    for (const char* recipe : model_recipes)
        if (std::strcmp(converter.recipe, recipe) == 0)
            return true;
    return false;
}

uint32_t model_entry_version(uint32_t version) {
    uint32_t hash = 2166136261u;
    fnv(hash, version);
    fnv(hash, model_store_version);
    fnv(hash, sl_ninja_compile_version());
    return hash;
}

uint32_t smooth_entry_version(uint32_t version, const char* path) {
    uint32_t hash = model_entry_version(version);
    const auto mix = [&](const char* name) {
        const sl_ninja_smooth* smooth = find_smooth(name);
        if (smooth == nullptr)
            return;
        uint32_t amount, angle;
        std::memcpy(&amount, &smooth->cage_amount, sizeof amount);
        std::memcpy(&angle, &smooth->sharp_angle, sizeof angle);
        for (const uint32_t value :
             {smooth_version, smooth->steps, smooth->cage_passes, amount, smooth->max_joints, angle,
              smooth->sharp_faces, smooth->smooth_texcoords, smooth->crisp_edge_count, smooth->piece_count})
            fnv(hash, value);
        for (uint32_t i = 0; i < 2 * smooth->crisp_edge_count; ++i)
            fnv(hash, smooth->crisp_edges[i]);
        const auto mix_floats = [&](const float* values, uint32_t count) {
            for (uint32_t i = 0; i < count; ++i) {
                uint32_t word;
                std::memcpy(&word, values + i, sizeof word);
                fnv(hash, word);
            }
        };
        fnv(hash, smooth->lining_count);
        for (uint32_t i = 0; i < smooth->lining_count; ++i) {
            fnv(hash, smooth->linings[i].corner);
            mix_floats(&smooth->linings[i].depth, 1);
            mix_floats(smooth->linings[i].facing, 3);
        }
        if (const sl_ninja_smooth_fur* fur = smooth->fur) {
            mix_floats(&fur->length, 1);
            fnv(hash, fur->layers);
            mix_floats(&fur->tile, 1);
            mix_floats(fur->lay, 3);
            for (uint32_t i = 0; i < fur->hair_count; ++i) {
                fnv(hash, fur->hairs[i].corner);
                mix_floats(&fur->hairs[i].share, 1);
            }
        }
        fnv(hash, smooth->skin_count);
        for (uint32_t i = 0; i < smooth->skin_count; ++i) {
            fnv(hash, smooth->skins[i].corner);
            mix_floats(smooth->skins[i].by, 2);
        }
        fnv(hash, smooth->blunt_count);
        for (uint32_t i = 0; i < smooth->blunt_count; ++i)
            fnv(hash, smooth->blunts[i]);
        fnv(hash, smooth->light_count);
        for (uint32_t i = 0; i < smooth->light_count; ++i) {
            fnv(hash, smooth->lights[i].corner);
            mix_floats(smooth->lights[i].towards, 3);
        }
        fnv(hash, smooth->move_count);
        for (uint32_t i = 0; i < smooth->move_count; ++i) {
            fnv(hash, smooth->moves[i].corner);
            mix_floats(smooth->moves[i].by, 3);
        }
        for (uint32_t i = 0; i < smooth->piece_count; ++i) {
            const sl_ninja_smooth_piece& piece = smooth->pieces[i];
            fnv(hash, piece.corner);
            mix_floats(&piece.scale, 1);
            mix_floats(piece.positions, 3 * piece.vertex_count);
            mix_floats(piece.normals, 3 * piece.vertex_count);
            mix_floats(piece.texcoords, 2 * piece.vertex_count);
            for (uint32_t k = 0; k < piece.index_count; ++k)
                fnv(hash, piece.indices[k]);
        }
        for (; *name != '\0'; ++name)
            fnv(hash, static_cast<unsigned char>(*name));
    };
    mix(path);
    for (const char* name : smooth_copies(path))
        mix(name);
    const std::string prefix = std::string(path) + "/";
    for (const ReleaseFile& member : release_members())
        if (member.path.compare(0, prefix.size(), prefix) == 0) {
            mix(member.path.c_str());
            for (const char* name : smooth_copies(member.path.c_str()))
                mix(name);
        }
    return hash;
}

sl_result convert_with_models(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    const ModelEntries& entries = *static_cast<const ModelEntries*>(user);
    const Converter& converter = *entries.converter;
    if (!lays_out_models(converter)) {
        NoModelsSink sink;
        const ModelSinkScope scope(&sink);
        const sl_result r = converter.convert(entries.user, inputs, sizes, out);
        if (r == SL_OK && sink.reported())
            return convert_failed(entries.user, SL_ERROR_INVALID_ARGUMENT,
                                  std::string("the converter ") + converter.recipe +
                                      " lays out models, which lays_out_models (importer/models.cpp) has to name");
        return r;
    }
    EntrySink sink(out, *entries.tallies, entries.notes, entries.smooth);
    sink.source(converter.recipe, entries.path);
    const ModelSinkScope scope(&sink);
    const sl_result r = converter.convert(entries.user, inputs, sizes, out);
    if (r == SL_OK && sink.failure() != SL_OK)
        return convert_failed(entries.user, sink.failure(), sink.error());
    return r;
}

bool run_host(const Converter& converter, const char* path, const uint8_t* file, size_t size, Bytes& out,
              std::string& error) {
    if (converter.convert == convert_gsl)
        return host_gsl(path, file, size, out, error);
    if (converter.host == nullptr) {
        error = std::string("the converter ") + converter.recipe + " has no work to run on its own";
        return false;
    }
    return converter.host(file, size, out, error);
}

} // namespace preburst_import
