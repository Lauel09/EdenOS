//
//  OAGCompareValues.cpp
//  OpenAttributeGraphCxx

#include <OpenAttributeGraph/OAGComparison.h>
#include <OpenAttributeGraphCxx/Comparison/OAGComparisonPrivate.h>
#include <OpenAttributeGraphCxx/Runtime/metadata.hpp>
#include <cstring>

const void *OAGComparisonStateGetDestination(OAGComparisonState state) {
    return ((const OAGComparisonStateStorage *)state)->destination;
}

const void *OAGComparisonStateGetSource(OAGComparisonState state) {
    return ((const OAGComparisonStateStorage *)state)->source;
}

OAGFieldRange OAGComparisonStateGetFieldRange(OAGComparisonState state) {
    return ((const OAGComparisonStateStorage *)state)->field_range;
}

OAGTypeID OAGComparisonStateGetFieldType(OAGComparisonState state) {
    return ((const OAGComparisonStateStorage *)state)->field_type;
}

bool OAGCompareValues(const void *lhs, const void *rhs, OAGTypeID type, OAGComparisonOptions options) {
    if (lhs == rhs) {
        return true;
    }
    if (lhs == nullptr || rhs == nullptr || type == nullptr) {
        return false;
    }
    const auto *meta = reinterpret_cast<const OAG::swift::metadata *>(type);
    size_t sz = meta->vw_size();
    if (sz == 0) {
        return true;
    }
    const auto *vw = meta->getValueWitnesses();
    bool is_pod = (vw != nullptr) && vw->isPOD();
    uint32_t mode = static_cast<uint32_t>(options) & 0xffu;
    if (is_pod || mode == OAGComparisonModeBitwise) {
        return std::memcmp(lhs, rhs, sz) == 0;
    }
    return false;
}

const unsigned char *_Nullable OAGPrefetchCompareValues(OAGTypeID type_id,
                                                       OAGComparisonOptions options,
                                                       uint32_t priority) {
    // TODO
    return nullptr;
}

void OAGOverrideComparisonForTypeDescriptor(void *descriptor, OAGComparisonMode mode) {
    // TODO
}
