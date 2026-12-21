//
//  OAGAttribute.cpp
//  OpenAttributeGraphCxx
//
//  Completes upstream OpenAttributeGraphCxx TODO attribute evaluation engine
//  with Swift metadata value-witness lifecycle, automatic dependency tracking,
//  early-cutoff incremental DAG propagation via OAGCompareValues, and
//  deterministic subgraph teardown.

#include <OpenAttributeGraph/OAGAttribute.h>
#include <OpenAttributeGraph/OAGComparison.h>
#include <OpenAttributeGraph/OAGSubgraph.h>
#include <OpenAttributeGraphCxx/Attribute/AttributeID.hpp>
#include <OpenAttributeGraphCxx/Graph/Subgraph.hpp>
#include <OpenAttributeGraphCxx/Misc/assert.hpp>
#include <OpenAttributeGraphCxx/Runtime/metadata.hpp>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include <optional>
#include <unordered_map>
#include <vector>

const OAGAttribute OAGAttributeNil = OAGAttribute(OAG::AttributeID::Kind::Null);

namespace {

using OAGUpdateTrampoline = void (*)(void *ctx, void *body, OAGAttribute attr);

struct AttributeTypeEntry {
    const OAG::swift::metadata *body_meta = nullptr;
    const OAG::swift::metadata *value_meta = nullptr;
    uint32_t flags = 0;
    OAGUpdateTrampoline trampoline = nullptr;
    void *closure_ctx = nullptr;
};

struct InputDep {
    OAGAttribute attr = OAGAttributeNil;
    uint64_t seed = 0;
};

struct AttributeNode {
    OAGAttribute id = OAGAttributeNil;
    OAGSubgraphRef subgraph = nullptr;
    OAGGraphRef graph = nullptr;
    const AttributeTypeEntry *type = nullptr;

    void *body_storage = nullptr;
    void *value_storage = nullptr;
    bool has_value = false;
    bool is_external = false;
    bool needs_verify = true;
    bool destroyed = false;

    uint64_t value_seed = 0;
    OAGAttributeFlags flags = OAGAttributeFlagsNone;

    std::vector<InputDep> inputs;
    std::vector<OAGAttribute> outputs;
};

struct EvalFrame {
    OAGAttribute attr = OAGAttributeNil;
    bool output_written = false;
    bool output_changed = false;
};

static std::recursive_mutex g_dag_mutex;
static std::deque<AttributeTypeEntry> g_type_table;
static std::unordered_map<OAGAttribute, AttributeNode *> g_nodes;
static std::unordered_map<OAGSubgraphRef, std::vector<OAGAttribute>> g_subgraph_nodes;
static uint32_t g_next_attr_id = 4; // Multiples of 4 so low 2 bits == 0 (Direct AttributeID)

static thread_local std::vector<EvalFrame> tls_eval_stack;

static void *alloc_swift_storage(const OAG::swift::metadata *meta) {
    if (meta == nullptr) {
        return nullptr;
    }
    size_t sz = meta->vw_size();
    size_t align = meta->vw_alignment();
    if (sz == 0) {
        sz = 1;
    }
    if (align < sizeof(void *)) {
        align = sizeof(void *);
    }
    size_t padded = (sz + align - 1) & ~(align - 1);
    void *ptr = nullptr;
    if (posix_memalign(&ptr, align, padded) != 0) {
        return nullptr;
    }
    std::memset(ptr, 0, padded);
    return ptr;
}

static AttributeNode *find_node_locked(OAGAttribute attr) {
    if (attr == OAGAttributeNil) {
        return nullptr;
    }
    auto it = g_nodes.find(attr);
    if (it == g_nodes.end() || it->second == nullptr || it->second->destroyed) {
        return nullptr;
    }
    return it->second;
}

static void add_edge_locked(AttributeNode *upstream, AttributeNode *downstream, uint64_t seen_seed) {
    if (upstream == nullptr || downstream == nullptr || upstream == downstream) {
        return;
    }
    auto it = std::find_if(downstream->inputs.begin(), downstream->inputs.end(),
                           [&](const InputDep &d) { return d.attr == upstream->id; });
    if (it == downstream->inputs.end()) {
        downstream->inputs.push_back(InputDep{upstream->id, seen_seed});
    } else {
        it->seed = seen_seed;
    }
    if (std::find(upstream->outputs.begin(), upstream->outputs.end(), downstream->id) == upstream->outputs.end()) {
        upstream->outputs.push_back(downstream->id);
    }
}

static void detach_inputs_locked(AttributeNode *node) {
    for (const auto &dep : node->inputs) {
        if (auto *up = find_node_locked(dep.attr)) {
            auto &outs = up->outputs;
            outs.erase(std::remove(outs.begin(), outs.end(), node->id), outs.end());
        }
    }
    node->inputs.clear();
}

static void mark_downstream_needs_verify_locked(AttributeNode *root) {
    std::vector<AttributeNode *> stack;
    for (OAGAttribute out_id : root->outputs) {
        if (auto *out_node = find_node_locked(out_id)) {
            if (!out_node->needs_verify) {
                out_node->needs_verify = true;
                stack.push_back(out_node);
            }
        }
    }
    while (!stack.empty()) {
        AttributeNode *cur = stack.back();
        stack.pop_back();
        for (OAGAttribute out_id : cur->outputs) {
            if (auto *out_node = find_node_locked(out_id)) {
                if (!out_node->needs_verify) {
                    out_node->needs_verify = true;
                    stack.push_back(out_node);
                }
            }
        }
    }
}

static bool ensure_updated_locked(AttributeNode *node) {
    if (node == nullptr || node->destroyed) {
        return false;
    }
    if (node->is_external) {
        node->needs_verify = false;
        return false;
    }

    if (!node->needs_verify && node->has_value) {
        return false;
    }

    // Early-cutoff check: if node already has a cached value and inputs,
    // update each upstream input first and check whether ANY input's value_seed changed.
    bool must_recompute = !node->has_value;
    if (!must_recompute) {
        std::vector<InputDep> snapshot = node->inputs;
        if (snapshot.empty()) {
            must_recompute = true;
        } else {
            for (const auto &dep : snapshot) {
                AttributeNode *up = find_node_locked(dep.attr);
                if (up == nullptr) {
                    must_recompute = true;
                    break;
                }
                ensure_updated_locked(up);
                if (up->value_seed != dep.seed) {
                    must_recompute = true;
                    break;
                }
            }
        }
    }

    if (!must_recompute) {
        node->needs_verify = false;
        return false;
    }

    // Recompute node via Swift Rule._update trampoline
    detach_inputs_locked(node);

    uint64_t prev_seed = node->value_seed;
    tls_eval_stack.push_back(EvalFrame{node->id, false, false});

    if (node->type != nullptr && node->type->trampoline != nullptr) {
        node->type->trampoline(node->type->closure_ctx, node->body_storage, node->id);
    }

    EvalFrame frame = tls_eval_stack.back();
    tls_eval_stack.pop_back();
    node->needs_verify = false;

    return frame.output_changed || (node->value_seed != prev_seed);
}

static void destroy_node_locked(AttributeNode *node) {
    if (node == nullptr || node->destroyed) {
        return;
    }
    node->destroyed = true;
    detach_inputs_locked(node);
    for (OAGAttribute out_id : node->outputs) {
        if (auto *down = find_node_locked(out_id)) {
            auto &ins = down->inputs;
            ins.erase(std::remove_if(ins.begin(), ins.end(),
                                     [&](const InputDep &d) { return d.attr == node->id; }),
                      ins.end());
            down->needs_verify = true;
        }
    }
    node->outputs.clear();

    if (node->value_storage != nullptr) {
        if (node->has_value && node->type != nullptr && node->type->value_meta != nullptr) {
            node->type->value_meta->vw_destroy(reinterpret_cast<::swift::OpaqueValue *>(node->value_storage));
        }
        std::free(node->value_storage);
        node->value_storage = nullptr;
    }
    if (node->body_storage != nullptr) {
        if (node->type != nullptr && node->type->body_meta != nullptr) {
            node->type->body_meta->vw_destroy(reinterpret_cast<::swift::OpaqueValue *>(node->body_storage));
        }
        std::free(node->body_storage);
        node->body_storage = nullptr;
    }
    node->has_value = false;
    g_nodes.erase(node->id);
    delete node;
}

} // namespace

extern "C" {

OAG_EXPORT
long _OAGGraphInternAttributeType(OAGGraphContextRef ctx,
                                  OAGTypeID bodyType,
                                  OAGTypeID valueType,
                                  uint32_t flags,
                                  OAGUpdateTrampoline trampoline,
                                  void *closureCtx) {
    (void)ctx;
    std::lock_guard<std::recursive_mutex> lock(g_dag_mutex);
    if (g_type_table.empty()) {
        // Reserve index 0 as sentinel
        g_type_table.push_back(AttributeTypeEntry{});
    }
    AttributeTypeEntry entry;
    entry.body_meta = reinterpret_cast<const OAG::swift::metadata *>(bodyType);
    entry.value_meta = reinterpret_cast<const OAG::swift::metadata *>(valueType);
    entry.flags = flags;
    entry.trampoline = trampoline;
    entry.closure_ctx = closureCtx;
    g_type_table.push_back(entry);
    return static_cast<long>(g_type_table.size() - 1);
}

void OAGGraphDestroySubgraphAttributes(OAGSubgraphRef cf_subgraph) {
    if (cf_subgraph == nullptr) {
        return;
    }
    std::lock_guard<std::recursive_mutex> lock(g_dag_mutex);
    auto it = g_subgraph_nodes.find(cf_subgraph);
    if (it == g_subgraph_nodes.end()) {
        return;
    }
    std::vector<OAGAttribute> ids = std::move(it->second);
    g_subgraph_nodes.erase(it);
    for (OAGAttribute attr : ids) {
        auto nit = g_nodes.find(attr);
        if (nit != g_nodes.end()) {
            destroy_node_locked(nit->second);
        }
    }
}

} // extern "C"

OAGAttribute OAGGraphGetCurrentAttribute(void) {
    if (tls_eval_stack.empty()) {
        return OAGAttributeNil;
    }
    return tls_eval_stack.back().attr;
}

bool OAGGraphCurrentAttributeWasModified(void) {
    if (tls_eval_stack.empty()) {
        return false;
    }
    return tls_eval_stack.back().output_changed;
}

namespace {
OAGAttribute create_offset_attribute(OAGAttribute attribute, uint64_t offset, std::optional<uint64_t> size) {
    (void)attribute;
    (void)offset;
    (void)size;
    return OAGAttributeNil;
}
}

OAGAttribute OAGGraphCreateOffsetAttribute(OAGAttribute attribute, long offset) {
    return create_offset_attribute(attribute, offset, std::nullopt);
}

OAGAttribute OAGGraphCreateOffsetAttribute2(OAGAttribute attribute, long offset, uint64_t size) {
    return create_offset_attribute(attribute, offset, std::optional(size));
}

namespace {
OAGAttribute create_indirect_attribute(OAGAttribute attribute, std::optional<uint64_t> size) {
    (void)attribute;
    (void)size;
    return OAGAttributeNil;
}
}

OAGAttribute OAGGraphCreateIndirectAttribute(OAGAttribute attribute) {
    return create_indirect_attribute(attribute, std::nullopt);
}

OAGAttribute OAGGraphCreateIndirectAttribute2(OAGAttribute attribute, uint64_t size) {
    return create_indirect_attribute(attribute, std::optional(size));
}

OAGAttributeFlags OAGGraphGetFlags(OAGAttribute attribute) {
    std::lock_guard<std::recursive_mutex> lock(g_dag_mutex);
    if (auto *node = find_node_locked(attribute)) {
        return node->flags;
    }
    return OAGAttributeFlagsNone;
}

void OAGGraphSetFlags(OAGAttribute attribute, OAGAttributeFlags flags) {
    std::lock_guard<std::recursive_mutex> lock(g_dag_mutex);
    if (auto *node = find_node_locked(attribute)) {
        node->flags = flags;
    }
}

void OAGGraphAddInput(OAGAttribute attribute1, OAGAttribute attribute2, OAGInputOptions options, long token) {
    (void)options;
    (void)token;
    std::lock_guard<std::recursive_mutex> lock(g_dag_mutex);
    AttributeNode *dst = find_node_locked(attribute1);
    AttributeNode *src = find_node_locked(attribute2);
    if (dst != nullptr && src != nullptr) {
        add_edge_locked(src, dst, src->value_seed);
    }
}

const OAGAttributeInfo OAGGraphGetAttributeInfo(OAGAttribute attribute) {
    std::lock_guard<std::recursive_mutex> lock(g_dag_mutex);
    if (auto *node = find_node_locked(attribute)) {
        return { nullptr, node->body_storage };
    }
    return { nullptr, nullptr };
}

void OAGGraphMutateAttribute(OAGAttribute attribute,
                            const OAGTypeID type,
                            bool invalidating,
                            const void (*function)(const void * _Nullable context OAG_SWIFT_CONTEXT, void *body) OAG_SWIFT_CC(swift),
                            const void * _Nullable context) {
    (void)type;
    std::lock_guard<std::recursive_mutex> lock(g_dag_mutex);
    AttributeNode *node = find_node_locked(attribute);
    if (node == nullptr || function == nullptr) {
        return;
    }
    function(context, node->body_storage);
    if (invalidating) {
        node->needs_verify = true;
        mark_downstream_needs_verify_locked(node);
    }
}

OAGAttribute OAGGraphGetIndirectDependency(OAGAttribute attribute) {
    (void)attribute;
    return OAGAttributeNil;
}

void OAGGraphSetIndirectDependency(OAGAttribute attribute1, OAGAttribute attribute2) {
    (void)attribute1;
    (void)attribute2;
}

OAGAttribute OAGGraphGetIndirectAttribute(OAGAttribute attribute) {
    (void)attribute;
    return OAGAttributeNil;
}

void OAGGraphSetIndirectAttribute(OAGAttribute attribute1, OAGAttribute attribute2) {
    (void)attribute1;
    (void)attribute2;
}

OAGAttribute OAGGraphCreateAttribute(long index, const void *body, const void *value) {
    std::lock_guard<std::recursive_mutex> lock(g_dag_mutex);
    if (index <= 0 || static_cast<size_t>(index) >= g_type_table.size()) {
        return OAGAttributeNil;
    }
    const AttributeTypeEntry *type = &g_type_table[static_cast<size_t>(index)];

    OAGSubgraphRef current_sg = OAGSubgraphGetCurrent();
    OAGGraphRef current_graph = (current_sg != nullptr) ? OAGSubgraphGetGraph(current_sg) : nullptr;

    auto *node = new AttributeNode();
    node->id = g_next_attr_id;
    g_next_attr_id += 4;
    node->subgraph = current_sg;
    node->graph = current_graph;
    node->type = type;
    node->is_external = (type->flags & OAGAttributeTypeFlagsExternal) != 0;

    if (body != nullptr && type->body_meta != nullptr) {
        node->body_storage = alloc_swift_storage(type->body_meta);
        if (node->body_storage != nullptr) {
            type->body_meta->vw_initializeWithCopy(
                reinterpret_cast<::swift::OpaqueValue *>(node->body_storage),
                reinterpret_cast<::swift::OpaqueValue *>(const_cast<void *>(body)));
        }
    }

    if (type->value_meta != nullptr) {
        node->value_storage = alloc_swift_storage(type->value_meta);
        if (value != nullptr && node->value_storage != nullptr) {
            type->value_meta->vw_initializeWithCopy(
                reinterpret_cast<::swift::OpaqueValue *>(node->value_storage),
                reinterpret_cast<::swift::OpaqueValue *>(const_cast<void *>(value)));
            node->has_value = true;
            node->needs_verify = false;
            node->value_seed = 1;
        }
    }

    g_nodes[node->id] = node;
    if (current_sg != nullptr) {
        g_subgraph_nodes[current_sg].push_back(node->id);
    }
    return node->id;
}

const OAGValue OAGGraphGetValue(OAGAttribute attribute, OAGValueOptions options, OAGTypeID type) {
    (void)options;
    (void)type;
    std::lock_guard<std::recursive_mutex> lock(g_dag_mutex);
    AttributeNode *node = find_node_locked(attribute);
    if (node == nullptr) {
        return OAGValue { nullptr, static_cast<OAGChangedValueFlags>(0) };
    }

    bool changed = ensure_updated_locked(node);

    // Record automatic dependency edge if we are currently evaluating a downstream Rule
    if (!tls_eval_stack.empty()) {
        OAGAttribute caller_id = tls_eval_stack.back().attr;
        if (caller_id != attribute) {
            if (auto *caller = find_node_locked(caller_id)) {
                add_edge_locked(node, caller, node->value_seed);
            }
        }
    }

    return OAGValue {
        node->value_storage,
        changed ? OAGChangedValueFlagsChanged : static_cast<OAGChangedValueFlags>(0)
    };
}

bool OAGGraphSetValue(OAGAttribute attribute, const void *value, OAGTypeID type) {
    if (value == nullptr) {
        return false;
    }
    std::lock_guard<std::recursive_mutex> lock(g_dag_mutex);
    AttributeNode *node = find_node_locked(attribute);
    if (node == nullptr || node->type == nullptr || node->type->value_meta == nullptr) {
        return false;
    }

    if (node->value_storage == nullptr) {
        node->value_storage = alloc_swift_storage(node->type->value_meta);
        if (node->value_storage == nullptr) {
            return false;
        }
    }

    if (node->has_value) {
        OAGTypeID cmp_type = (type != nullptr) ? type : reinterpret_cast<OAGTypeID>(node->type->value_meta);
        if (OAGCompareValues(node->value_storage, value, cmp_type, OAGComparisonModeEquatableUnlessPOD)) {
            return false;
        }
        node->type->value_meta->vw_assignWithCopy(
            reinterpret_cast<::swift::OpaqueValue *>(node->value_storage),
            reinterpret_cast<::swift::OpaqueValue *>(const_cast<void *>(value)));
    } else {
        node->type->value_meta->vw_initializeWithCopy(
            reinterpret_cast<::swift::OpaqueValue *>(node->value_storage),
            reinterpret_cast<::swift::OpaqueValue *>(const_cast<void *>(value)));
        node->has_value = true;
    }

    node->value_seed++;
    node->needs_verify = false;
    mark_downstream_needs_verify_locked(node);
    return true;
}

const OAGValue OAGGraphGetInputValue(OAGAttribute attribute, OAGAttribute inputAttribute, OAGValueOptions options, const OAGTypeID type) {
    (void)attribute;
    return OAGGraphGetValue(inputAttribute, options, type);
}

const void * _Nullable OAGGraphGetOutputValue(OAGTypeID type) {
    (void)type;
    std::lock_guard<std::recursive_mutex> lock(g_dag_mutex);
    if (tls_eval_stack.empty()) {
        return nullptr;
    }
    AttributeNode *node = find_node_locked(tls_eval_stack.back().attr);
    if (node == nullptr || !node->has_value) {
        return nullptr;
    }
    return node->value_storage;
}

void OAGGraphSetOutputValue(const void *value, const OAGTypeID type) {
    if (value == nullptr || tls_eval_stack.empty()) {
        return;
    }
    std::lock_guard<std::recursive_mutex> lock(g_dag_mutex);
    EvalFrame &frame = tls_eval_stack.back();
    AttributeNode *node = find_node_locked(frame.attr);
    if (node == nullptr || node->type == nullptr || node->type->value_meta == nullptr) {
        return;
    }

    if (node->value_storage == nullptr) {
        node->value_storage = alloc_swift_storage(node->type->value_meta);
        if (node->value_storage == nullptr) {
            return;
        }
    }

    bool changed = true;
    if (node->has_value) {
        OAGTypeID cmp_type = (type != nullptr) ? type : reinterpret_cast<OAGTypeID>(node->type->value_meta);
        if (OAGCompareValues(node->value_storage, value, cmp_type, OAGComparisonModeEquatableUnlessPOD)) {
            changed = false;
        } else {
            node->type->value_meta->vw_assignWithCopy(
                reinterpret_cast<::swift::OpaqueValue *>(node->value_storage),
                reinterpret_cast<::swift::OpaqueValue *>(const_cast<void *>(value)));
        }
    } else {
        node->type->value_meta->vw_initializeWithCopy(
            reinterpret_cast<::swift::OpaqueValue *>(node->value_storage),
            reinterpret_cast<::swift::OpaqueValue *>(const_cast<void *>(value)));
        node->has_value = true;
    }

    frame.output_written = true;
    frame.output_changed = changed;
    if (changed) {
        node->value_seed++;
    }
}

OAGValueState OAGGraphGetValueState(OAGAttribute attribute) {
    std::lock_guard<std::recursive_mutex> lock(g_dag_mutex);
    AttributeNode *node = find_node_locked(attribute);
    if (node == nullptr) {
        return OAGValueStateNone;
    }
    uint8_t st = OAGValueStateNone;
    if (node->needs_verify) {
        st |= OAGValueStateDirty;
    }
    if (node->has_value) {
        st |= OAGValueStateUpdating; // value initialized
    }
    return static_cast<OAGValueState>(st);
}

bool OAGGraphHasValue(OAGAttribute attribute) {
    std::lock_guard<std::recursive_mutex> lock(g_dag_mutex);
    AttributeNode *node = find_node_locked(attribute);
    return node != nullptr && node->has_value;
}

void OAGGraphUpdateValue(OAGAttribute attribute) {
    std::lock_guard<std::recursive_mutex> lock(g_dag_mutex);
    if (auto *node = find_node_locked(attribute)) {
        ensure_updated_locked(node);
    }
}

void OAGGraphPrefetchValue(OAGAttribute attribute) {
    OAGGraphUpdateValue(attribute);
}

void OAGGraphInvalidateValue(OAGAttribute attribute) {
    std::lock_guard<std::recursive_mutex> lock(g_dag_mutex);
    if (auto *node = find_node_locked(attribute)) {
        node->needs_verify = true;
        mark_downstream_needs_verify_locked(node);
    }
}

void OAGGraphVerifyType(OAGAttribute attribute, OAGTypeID type) {
    (void)attribute;
    (void)type;
}

OAGGraphRef OAGGraphGetAttributeGraph(OAGAttribute attribute) {
    std::lock_guard<std::recursive_mutex> lock(g_dag_mutex);
    if (auto *node = find_node_locked(attribute)) {
        return node->graph;
    }
    return nullptr;
}

OAGSubgraphRef OAGGraphGetAttributeSubgraph(OAGAttribute attribute) {
    OAGSubgraphRef subgraph = OAGGraphGetAttributeSubgraph2(attribute);
    if (subgraph == nullptr) {
        OAG::precondition_failure("no subgraph");
    }
    return subgraph;
}

_Nullable OAGSubgraphRef OAGGraphGetAttributeSubgraph2(OAGAttribute attribute) {
    std::lock_guard<std::recursive_mutex> lock(g_dag_mutex);
    if (auto *node = find_node_locked(attribute)) {
        return node->subgraph;
    }
    return nullptr;
}

const void * OAGGraphReadCachedAttribute(long hashValue, OAGTypeID bodyType, const void *bodyPointer, OAGTypeID valueType, OAGCachedValueOptions options, OAGAttribute attribute, bool unknown) {
    (void)hashValue;
    (void)bodyType;
    (void)bodyPointer;
    (void)valueType;
    (void)options;
    (void)attribute;
    (void)unknown;
    return nullptr;
}

const void * _Nullable OAGGraphReadCachedAttributeIfExists(long hashValue, OAGTypeID bodyType, const void *bodyPointer, OAGTypeID valueType, OAGCachedValueOptions options, OAGAttribute attribute, bool unknown) {
    (void)hashValue;
    (void)bodyType;
    (void)bodyPointer;
    (void)valueType;
    (void)options;
    (void)attribute;
    (void)unknown;
    return nullptr;
}

void OAGGraphWithUpdate(
    OAGAttribute attribute,
    void (* callback)(const void *context OAG_SWIFT_CONTEXT) OAG_SWIFT_CC(swift),
    const void *context
) {
    (void)attribute;
    if (callback != nullptr) {
        callback(context);
    }
}
