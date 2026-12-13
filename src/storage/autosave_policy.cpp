#include "bnote/storage/autosave_policy.h"

namespace bnote {

void AutosavePolicy::noteEdit(std::int64_t nowSeconds) {
    if (!dirty_) {
        dirty_ = true;
        firstUnsaved_ = nowSeconds;
    }
    lastEdit_ = nowSeconds;
}

void AutosavePolicy::noteSaved() {
    dirty_ = false;
}

bool AutosavePolicy::due(std::int64_t nowSeconds) const {
    if (!dirty_) return false;
    return nowSeconds - lastEdit_ >= kIdleSeconds ||
           nowSeconds - firstUnsaved_ >= kMaxSeconds;
}

}  // namespace bnote
