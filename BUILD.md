# Build Instructions for ShivNexus ARC Cache Engine

## Quick Start

### Windows with Visual Studio

```powershell
# Install CMake (if not already installed)
# Download from: https://cmake.org/download/

# Navigate to project directory
cd C:\Users\HP-PC\Desktop\ShivNexus

# Create and configure build
mkdir build
cd build

# Configure for Release build
cmake -DCMAKE_BUILD_TYPE=Release -G "Visual Studio 17 2022" ..

# Build
cmake --build . --config Release

# Run tests
ctest --output-on-failure
# or directly:
Release\arc_cache_tests.exe
```

### Windows with MinGW/GCC

```bash
cd C:\Users\HP-PC\Desktop\ShivNexus
mkdir build && cd build

cmake -DCMAKE_BUILD_TYPE=Release -G "Unix Makefiles" ..
cmake --build . --config Release -- -j8

./arc_cache_tests
```

### Linux/macOS

```bash
cd ~/ShivNexus
mkdir build && cd build

cmake -DCMAKE_BUILD_TYPE=Release ..
cmake --build . --config Release -- -j$(nproc)

ctest --output-on-failure
# or:
./arc_cache_tests
```

## Prerequisites

### Windows
1. **CMake 3.20+**: https://cmake.org/download/
2. **Visual Studio 2019+** OR **MinGW-w64**
3. **C++20 compiler** (MSVC 2019+, GCC 10+, Clang 12+)

### Linux (Ubuntu/Debian)
```bash
sudo apt-get update
sudo apt-get install -y cmake build-essential
```

### macOS
```bash
brew install cmake
# Ensure XCode command line tools are installed
xcode-select --install
```

## Build Options

### Debug Build (with symbols and optimizations for debugging)
```bash
cmake -DCMAKE_BUILD_TYPE=Debug ..
```

### Release Build (optimized for performance)
```bash
cmake -DCMAKE_BUILD_TYPE=Release ..
```

### With Address Sanitizer (memory safety checking)
```bash
cmake -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined" \
      -DCMAKE_BUILD_TYPE=Debug ..
```

### With Thread Sanitizer (race condition detection)
```bash
cmake -DCMAKE_CXX_FLAGS="-fsanitize=thread" \
      -DCMAKE_BUILD_TYPE=Debug ..
```

## Running Tests

### All tests
```bash
cd build
ctest --output-on-failure -V
```

### Specific test suite
```bash
./arc_cache_tests --gtest_filter=BasicPutAndGet
./arc_cache_tests --gtest_filter=ConcurrentRead*
./arc_cache_tests --gtest_filter=*Stress*
```

### Individual test
```bash
./arc_cache_tests --gtest_filter=ARCCacheTest.BasicPutAndGet
```

### With verbose output
```bash
./arc_cache_tests --gtest_filter=* -v
```

## Troubleshooting

### CMake not found
- **Windows**: Add CMake to PATH after installation, or use full path
- **Linux**: Run `sudo apt-get install cmake`
- **macOS**: Run `brew install cmake`

### C++20 not supported
- **Visual Studio**: Ensure C++20 support is enabled in project properties
- **GCC**: Update to GCC 10 or later
- **Clang**: Update to Clang 12 or later

### Build fails with missing includes
- Ensure all header files in `include/` are present
- Check that `CMakeLists.txt` has correct paths

### Tests fail to link
- Ensure GoogleTest is properly downloaded (CMake FetchContent should handle this)
- If still failing, try: `cmake --build . --target gtest` (rebuild only Google Test)

## Project Structure After Build

```
ShivNexus/
├── build/
│   ├── CMakeFiles/
│   ├── arc_cache_lib         # Static library
│   ├── arc_cache_tests       # Test executable
│   └── CMakeCache.txt
├── include/
│   └── [header files]
├── src/
│   └── [implementation files]
├── tests/
│   └── arc_cache_test.cpp
└── README.md
```

## Next Steps After Successful Build

1. **Run the test suite**
   ```bash
   ./arc_cache_tests
   ```

2. **Verify diagnostic output**
   - Tests will print cache statistics and performance metrics

3. **Integrate into your project**
   - Include `arc_cache.hpp` in your code
   - Link against `arc_cache_lib`
   - Use the API as shown in README.md

## Performance Validation

After building in Release mode, run:

```bash
./arc_cache_tests --gtest_filter=ExtendedStressTest*
```

This will:
- Execute 10 million operations across 16 threads
- Report throughput in millions of operations per second
- Display comprehensive cache statistics
- Verify memory safety under high contention

Expected throughput: 1-5M ops/sec depending on CPU

## Continuous Integration

For CI/CD pipelines:

```bash
#!/bin/bash
set -e

cd ShivNexus
mkdir -p build_ci
cd build_ci

cmake -DCMAKE_BUILD_TYPE=Release ..
cmake --build . --config Release -- -j$(nproc)

# Run tests with timeout
timeout 60 ctest --output-on-failure -V

echo "Build and tests completed successfully"
```

---

**For any build issues, ensure:**
- C++20 compiler is available
- CMake version is 3.20+
- All source files are in correct directories
