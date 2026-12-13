#pragma once

#include <cstdint>

namespace bnote {

// Decides when an unsaved internal document should be autosaved. It has no
// clock of its own: callers pass the current time in plain seconds.
class AutosavePolicy {
public:
    static constexpr std::int64_t kIdleSeconds = 10;
    static constexpr std::int64_t kMaxSeconds = 180;

    // Call on every edit to an internal document.
    void noteEdit(std::int64_t nowSeconds);
    // Call after any save, or whenever the document is clean.
    void noteSaved();
    // True if an autosave should run now.
    bool due(std::int64_t nowSeconds) const;

private:
    bool dirty_ = false;
    std::int64_t firstUnsaved_ = 0;
    std::int64_t lastEdit_ = 0;
};

}  // namespace bnote
