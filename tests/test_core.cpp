// C++ tests. They must build and pass without any game data.
#include "version.hpp"

#include <iostream>

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    if (!ok) {
        ++failures;
        std::cerr << "[FAIL] " << what << '\n';
    }
}

}  // namespace

int main() {
    check(!bdu2005::version().empty(), "version is set");
    return failures == 0 ? 0 : 1;
}
