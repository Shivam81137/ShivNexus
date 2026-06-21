#include "arc_cache.hpp"

namespace ShivNexus {

    // Explicit template instantiations for common types
    // These allow faster compilation of client code and enable separate compilation

    template class ARCCache<uint64_t, uint64_t>;
    template class ARCCache<string, string>;
    template class ARCCache<uint32_t, string>;
    template class ARCCache<string, uint64_t>;

}
