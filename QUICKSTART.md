# ShivNexus ARC Cache - Quick Start Guide

## 30-Second Overview

ShivNexus is a **lock-free, thread-safe in-memory cache** using the Adaptive Replacement Cache algorithm. No locks. No mutexes. Full concurrency.

```cpp
#include "arc_cache.hpp"
using namespace ShivNexus;

// Create cache holding up to 1000 entries
ARCCache<string, string> cache(1000);

// Insert
cache.put("user:123", "Alice");

// Retrieve
string user;
if (cache.get("user:123", user)) {
    cout << "Found: " << user << "\n";
}
```

## Installation

### Step 1: Ensure C++20 Compiler
```bash
# Windows (Visual Studio 2019+)
# Ubuntu
sudo apt-get install build-essential cmake

# macOS
brew install cmake
```

### Step 2: Build the Project
```bash
cd ShivNexus
mkdir build && cd build
cmake -DCMAKE_BUILD_TYPE=Release ..
cmake --build . --config Release

# Verify with tests
ctest --output-on-failure
```

### Step 3: Use in Your Project

**Option A: Link the library**
```cpp
// In your code
#include <path-to-ShivNexus>/include/arc_cache.hpp>
using namespace ShivNexus;

// Then use as shown below
```

**Option B: Copy headers directly**
```bash
cp ShivNexus/include/* your_project/include/
```

## 5-Minute Tutorial

### Basic Usage

```cpp
#include "arc_cache.hpp"
#include <iostream>
using namespace ShivNexus;
using namespace std;

int main() {
    // Create cache for 1000 integers
    ARCCache<int, string> cache(1000);

    // PUT: Insert key-value pairs
    cache.put(1, "apple");
    cache.put(2, "banana");
    cache.put(3, "cherry");

    // GET: Retrieve values
    string fruit;
    
    if (cache.get(1, fruit)) {
        cout << "Cache hit: " << fruit << "\n";  // Output: apple
    }
    
    if (!cache.get(999, fruit)) {
        cout << "Cache miss: key not found\n";
    }

    // Statistics
    auto stats = cache.get_stats();
    cout << "Hit rate: " << (stats.hit_rate * 100) << "%\n";
    
    return 0;
}
```

### Concurrent Operations (The Power of Lock-Free!)

```cpp
#include "arc_cache.hpp"
#include <thread>
#include <vector>
using namespace ShivNexus;
using namespace std;

int main() {
    ARCCache<uint64_t, uint64_t> cache(5000);

    // NO LOCKS NEEDED - threads can access simultaneously!
    
    auto writer_thread = [&cache](int id) {
        for (int i = 0; i < 10000; ++i) {
            cache.put(id * 10000 + i, i * 42);
        }
    };

    auto reader_thread = [&cache](int id) {
        for (int i = 0; i < 10000; ++i) {
            uint64_t value;
            cache.get(id % 1000, value);  // Random key access
        }
    };

    // Launch 8 writers + 8 readers - NO SYNCHRONIZATION NEEDED!
    vector<thread> threads;
    
    for (int i = 0; i < 8; ++i) {
        threads.emplace_back(writer_thread, i);
    }
    
    for (int i = 0; i < 8; ++i) {
        threads.emplace_back(reader_thread, i);
    }

    for (auto& t : threads) {
        t.join();
    }

    // Print results
    cache.print_diagnostic_report();
    
    return 0;
}
```

### Working with Different Types

```cpp
#include "arc_cache.hpp"
using namespace ShivNexus;

// Integer keys and values
ARCCache<int, int> int_cache(100);

// String keys and values
ARCCache<string, string> string_cache(100);

// Custom types (must be copyable)
struct User {
    int id;
    string name;
    string email;
};

ARCCache<int, User> user_cache(1000);

User alice{1, "Alice", "alice@example.com"};
user_cache.put(1, alice);

User retrieved;
if (user_cache.get(1, retrieved)) {
    cout << "User: " << retrieved.name << "\n";
}
```

## Common Patterns

### Pattern 1: Cache Warming (Pre-populate)

```cpp
ARCCache<string, string> cache(5000);

// Warm cache with common values
map<string, string> initial_data = {
    {"config:db_host", "localhost"},
    {"config:db_port", "5432"},
    {"config:timeout", "30"},
};

for (auto& [key, value] : initial_data) {
    cache.put(key, value);
}

cout << "Cache warmed with " << initial_data.size() << " entries\n";
```

### Pattern 2: Error Handling

```cpp
ARCCache<string, string> cache(1000);

// Always check get() return value
string api_key;
if (cache.get("api_token", api_key)) {
    // Use api_key
} else {
    // Key not found - fetch from source
    api_key = fetch_from_database();
    cache.put("api_token", api_key);
}
```

### Pattern 3: Monitoring Performance

```cpp
ARCCache<int, int> cache(1000);

// Simulate workload
for (int i = 0; i < 10000; ++i) {
    cache.put(i % 100, i);
    cache.get(i % 50, i);
}

// Get comprehensive statistics
auto stats = cache.get_stats();

cout << "\n=== Cache Performance ===\n";
cout << "Puts: " << stats.total_puts << "\n";
cout << "Gets: " << stats.total_gets << "\n";
cout << "Hits: " << stats.cache_hits << "\n";
cout << "Misses: " << stats.cache_misses << "\n";
cout << "Hit Rate: " << (stats.hit_rate * 100) << "%\n";
cout << "Evictions: " << stats.evictions << "\n";
```

### Pattern 4: Diagnostics

```cpp
ARCCache<string, int> cache(500);

// Populate cache
for (int i = 0; i < 1000; ++i) {
    cache.put("key:" + to_string(i), i * 100);
}

// Access some keys to simulate working set
for (int i = 0; i < 100; ++i) {
    int value;
    cache.get("key:" + to_string(i), value);
}

// Print detailed diagnostic report
cache.print_diagnostic_report();

/* Output:
   =================================================================
               Lock-Free ARC Cache Engine Diagnostic Report
   =================================================================

   Cache Configuration:
     Maximum Cache Size:        500 entries

   Cache List Distribution:
     T1 (Top Recency):          234 entries
     T2 (Top Frequency):        201 entries
     B1 (Ghost Recency):        156 entries
     B2 (Ghost Frequency):      89 entries
     Total in Cache:            435 entries
     Total Ghost Entries:       245 entries

   Access Statistics:
     Total Puts:                1000 operations
     Total Gets:                100 operations
     Cache Hits:                100 operations
     Cache Misses:              0 operations
     Hit Rate:                  100.00%
     Total Evictions:           565 operations

   =================================================================
*/
```

## API Reference Cheat Sheet

### Constructor
```cpp
ARCCache<KeyType, ValueType> cache(max_size);
```

### Core Methods
```cpp
// Insert/Update
bool put(const KeyType& key, const ValueType& value);

// Retrieve
bool get(const KeyType& key, ValueType& out_value);
```

### Statistics
```cpp
struct CacheStats {
    uint64_t total_puts;      // Total put() calls
    uint64_t total_gets;      // Total get() calls
    uint64_t cache_hits;      // Successful get() calls
    uint64_t cache_misses;    // Failed get() calls
    uint64_t evictions;       // Total items evicted
    uint64_t len_t1;          // Items in T1 list
    uint64_t len_t2;          // Items in T2 list
    uint64_t len_b1;          // Items in B1 ghost list
    uint64_t len_b2;          // Items in B2 ghost list
    double hit_rate;          // Cache hit ratio (0.0 to 1.0)
};

// Get statistics
CacheStats stats = cache.get_stats();

// Print formatted report
cache.print_diagnostic_report();
```

## Performance Tips

### 1. Right-Size Your Cache
```cpp
// Too small = high eviction overhead
ARCCache<int, int> small_cache(10);  // Lots of churn

// Too large = memory waste
ARCCache<int, int> huge_cache(1000000);

// Just right for your workload
ARCCache<int, int> balanced_cache(10000);
```

### 2. Batch Similar Operations
```cpp
// Instead of random access patterns:
// cache.get(a); cache.get(b); cache.get(c);

// Pre-fetch related items:
cache.put("user:123:profile", profile);
cache.put("user:123:settings", settings);
cache.put("user:123:permissions", perms);

// Then batch retrieval in same thread
```

### 3. Monitor Hit Rate
```cpp
auto stats = cache.get_stats();
if (stats.hit_rate < 0.5) {
    cout << "Warning: Low hit rate. Consider increasing cache size.\n";
}
```

## Troubleshooting

### Issue: Cache seems slow
**Solution**: Check hit rate with `get_stats()`. If < 80%, increase cache size.

### Issue: Memory usage high
**Solution**: Check `len_b1 + len_b2` in stats. Ghost lists can grow; consider smaller cache.

### Issue: Compilation error with type
**Solution**: Ensure your key and value types are copyable. Add copy constructor if needed.

```cpp
struct MyType {
    MyType() = default;
    MyType(const MyType&) = default;  // Copyable
};
```

## Next Steps

1. **Build the project**: Follow [BUILD.md](BUILD.md)
2. **Run tests**: `./arc_cache_tests`
3. **Read architecture**: See [ARCHITECTURE.md](ARCHITECTURE.md) for deep dive
4. **Integrate**: Add to your project and start caching!

## Example: Web Service Cache

```cpp
#include "arc_cache.hpp"
#include <thread>
#include <mutex>
using namespace ShivNexus;

class UserService {
    ARCCache<int, UserRecord> cache;
    
public:
    UserService(size_t cache_size = 10000)
        : cache(cache_size) {}
    
    UserRecord get_user(int user_id) {
        // Try cache first
        UserRecord user;
        if (cache.get(user_id, user)) {
            return user;  // Cache hit!
        }
        
        // Cache miss - fetch from database
        user = database.query(user_id);
        
        // Store in cache for next access
        cache.put(user_id, user);
        
        return user;
    }
    
    void print_stats() {
        cache.print_diagnostic_report();
    }
};

// Usage (THREAD-SAFE - no explicit locks needed!)
int main() {
    UserService service;
    
    // Multiple threads accessing simultaneously
    vector<thread> threads;
    for (int i = 0; i < 16; ++i) {
        threads.emplace_back([&service]() {
            for (int j = 0; j < 1000; ++j) {
                UserRecord user = service.get_user(j % 100);
                // Process user...
            }
        });
    }
    
    for (auto& t : threads) {
        t.join();
    }
    
    service.print_stats();
}
```

## Performance Expectations

| Operation | Latency | Throughput |
|-----------|---------|-----------|
| get() hit | <1μs | 1M+ ops/sec |
| put() | <2μs | 500K+ ops/sec |
| eviction | <1μs | N/A |
| 16 threads | baseline | 5-10M ops/sec |

*Actual performance depends on CPU, workload pattern, and hit rate.*

---

**Ready to build? Start with: `mkdir build && cd build && cmake -DCMAKE_BUILD_TYPE=Release .. && cmake --build .`**
