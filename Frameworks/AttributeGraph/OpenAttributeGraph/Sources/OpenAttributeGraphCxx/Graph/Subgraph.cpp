//
//  Subgraph.cpp
//  OpenAttributeGraphCxx

#include <OpenAttributeGraphCxx/Graph/Subgraph.hpp>
#include <OpenAttributeGraph/OAGSubgraph.h>

extern "C" void OAGGraphDestroySubgraphAttributes(OAGSubgraphRef cf_subgraph);

pthread_key_t OAG::Subgraph::_current_subgraph_key;
static thread_local OAG::Subgraph *g_tls_current_subgraph = nullptr;

OAG::Subgraph *OAG::Subgraph::get_current() OAG_NOEXCEPT {
    return g_tls_current_subgraph;
}

int OAG::Subgraph::set_current(OAG::Subgraph *subgraph) OAG_NOEXCEPT {
    g_tls_current_subgraph = subgraph;
    return 0;
}

OAG::Subgraph* OAG::Subgraph::from_cf(OAGSubgraphRef storage) OAG_NOEXCEPT {
    return storage->subgraph;
}

void OAG::Subgraph::clear_object() const OAG_NOEXCEPT {
    if (_cf_subgraph != nullptr) {
        _cf_subgraph->subgraph = nullptr;
    }
}

void OAG::Subgraph::invalidate_and_delete_(bool should_delete) const OAG_NOEXCEPT {
    if (!_isInvalid) {
        const_cast<Subgraph *>(this)->setInvalid(true);
        OAGGraphDestroySubgraphAttributes(_cf_subgraph);
    }
    if (should_delete) {
        clear_object();
        delete this;
    }
}

void OAG::Subgraph::apply(OAGAttributeFlags flags, OAG::ClosureFunction<void, OAGAttribute> body) const OAG_NOEXCEPT {
    (void)flags;
    (void)body;
}

OAG::Subgraph::Subgraph(OAG::SubgraphObject* cf_subgraph, OAG::Graph::Context& context, OAG::AttributeID):
_cf_subgraph((OAGSubgraphRef)cf_subgraph),
_context((OAGGraphContextStorage &)context),
_isInvalid(false) {
}

OAGUniqueID OAG::Subgraph::add_observer(OAG::ClosureFunction<void> observer) const OAG_NOEXCEPT {
    (void)observer;
    return OAGMakeUniqueID();
}

void OAG::Subgraph::remove_observer(OAGUniqueID observerID) const OAG_NOEXCEPT {
    (void)observerID;
}

void OAG::Subgraph::begin_tree(OAG::AttributeID id, OAG::swift::metadata const* type, unsigned int flags) const OAG_NOEXCEPT {
    (void)id;
    (void)type;
    (void)flags;
}

void OAG::Subgraph::add_tree_value(OAG::AttributeID id, OAG::swift::metadata const *type, const char* key, uint32_t flags) const OAG_NOEXCEPT {
    (void)id;
    (void)type;
    (void)key;
    (void)flags;
}

void OAG::Subgraph::end_tree(OAG::AttributeID id) const OAG_NOEXCEPT {
    (void)id;
}
