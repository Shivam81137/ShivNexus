# ShivNexus

ShivNexus is a lock-free, thread-safe concurrent in-memory cache engine written in C++20. It implements the Adaptive Replacement Cache (ARC) eviction algorithm, dynamically balancing recency and frequency patterns.

## Features

- **Lock-Free Concurrency**: Uses atomic operations and hazard pointer memory reclamation to eliminate lock contention.
- **Adaptive Eviction**: Implements the ARC algorithm (T1/T2 cache lists + B1/B2 ghost lists) to self-tune based on workload patterns.
- **Safe Memory Reclamation**: Prevents ABA issues using hazard pointers.
- **Diagnostic Reports**: Built-in cache statistics tracking (hit rates, puts/gets, evictions).

## Requirements

- C++20 compatible compiler (GCC 11+, Clang 13+, MSVC 2022+)
- CMake 3.20+
- Google Test (automatically fetched during configuration)

## Build & Test

Configure and compile the project using CMake:

```bash
# Configure the project in a build directory
cmake -B build -S . -DCMAKE_BUILD_TYPE=Release

# Build the targets
cmake --build build --config Release

# Run the test suite
ctest --test-dir build
```

## Quick Start

```cpp
#include "arc_cache.hpp"
#include <iostream>
#include <string>

using namespace std;
using namespace ShivNexus;

int main() {
    // Create a cache with a capacity of 1,000 entries
    ARCCache<string, string> cache(1000);

    // Put entries into the cache
    cache.put("user:100", "Shivam");
    cache.put("user:101", "Nexus");

    // Retrieve entries
    string val;
    if (cache.get("user:100", val)) {
        cout << "Found: " << val << endl;
    }

    // Print diagnostic statistics
    cache.print_diagnostic_report();

    return 0;
}
```

## License

This project is licensed under the MIT License.
