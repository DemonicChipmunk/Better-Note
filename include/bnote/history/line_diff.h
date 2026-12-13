#pragma once

#include <string>
#include <vector>

namespace bnote {

enum class DiffKind { Same, Added, Removed };

struct DiffLine {
    DiffKind kind;
    std::string text;

    bool operator==(const DiffLine& other) const {
        return kind == other.kind && text == other.text;
    }
};

// Line diff of two whole texts, each split on '\n'. Lines are emitted in
// order; a changed line appears as Removed followed by Added.
std::vector<DiffLine> diffLines(const std::string& before, const std::string& after);

}  // namespace bnote
