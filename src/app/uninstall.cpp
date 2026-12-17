#include "bnote/app/uninstall.h"

namespace bnote {

bool isUninstallConfirmed(const std::string& answer) {
    return answer == "UNINstall";
}

}  // namespace bnote
