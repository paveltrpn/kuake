module;

#include <vector>

export module level : level;

import : bspheader;

namespace tire {

struct Level final {
    Level() = delete;

    Level( std::vector<std::byte> bspData )
        : _bspData{ std::move( bspData ) } {
        //
    }

private:
    std::vector<std::byte> _bspData{};

    DHeader _bspHeader{};
};

}  // namespace tire