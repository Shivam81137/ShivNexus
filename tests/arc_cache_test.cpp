#include <gtest/gtest.h>
#include "arc_cache.hpp"
#include <thread>
#include <vector>
#include <random>
#include <chrono>
#include <atomic>

using namespace ShivNexus;
using namespace std;

class ARCCacheTest : public ::testing::Test {
protected:
    void SetUp() override {
        cache = make_unique<ARCCache<uint64_t, uint64_t>>(1000);
    }

    unique_ptr<ARCCache<uint64_t, uint64_t>> cache;
};

TEST_F(ARCCacheTest, BasicPutAndGet) {
    EXPECT_TRUE(cache->put(1, 100));
    uint64_t value;
    EXPECT_TRUE(cache->get(1, value));
    EXPECT_EQ(value, 100);
}

TEST_F(ARCCacheTest, PutSameKeyOverwrite) {
    cache->put(1, 100);
    cache->put(1, 200);
    uint64_t value;
    cache->get(1, value);
    EXPECT_EQ(value, 200);
}

TEST_F(ARCCacheTest, GetNonexistentKey) {
    uint64_t value;
    EXPECT_FALSE(cache->get(9999, value));
}

TEST_F(ARCCacheTest, MultipleEntriesInOrder) {
    for (uint64_t i = 1; i <= 100; ++i) {
        EXPECT_TRUE(cache->put(i, i * 10));
    }

    for (uint64_t i = 1; i <= 100; ++i) {
        uint64_t value;
        EXPECT_TRUE(cache->get(i, value));
        EXPECT_EQ(value, i * 10);
    }
}

TEST_F(ARCCacheTest, CacheEvictionOnSizeLimit) {
    ARCCache<uint64_t, uint64_t> small_cache(10);

    for (uint64_t i = 0; i < 20; ++i) {
        EXPECT_TRUE(small_cache.put(i, i * 100));
    }

    auto stats = small_cache.get_stats();
    EXPECT_GT(stats.evictions, 0);
}

TEST_F(ARCCacheTest, AccessFrequencyTracking) {
    cache->put(1, 100);

    uint64_t value;
    for (int i = 0; i < 5; ++i) {
        cache->get(1, value);
    }

    auto stats = cache->get_stats();
    EXPECT_EQ(stats.cache_hits, 5);
}

TEST_F(ARCCacheTest, CacheHitRate) {
    for (uint64_t i = 0; i < 100; ++i) {
        cache->put(i, i * 10);
    }

    uint64_t value;
    for (uint64_t i = 0; i < 100; ++i) {
        cache->get(i, value);
    }

    auto stats = cache->get_stats();
    EXPECT_EQ(stats.cache_hits, 100);
    EXPECT_EQ(stats.cache_misses, 0);
    EXPECT_DOUBLE_EQ(stats.hit_rate, 1.0);
}

TEST_F(ARCCacheTest, T1ToT2Promotion) {
    cache->put(1, 100);

    uint64_t value;
    auto initial_stats = cache->get_stats();
    EXPECT_EQ(initial_stats.len_t1, 1);

    cache->get(1, value);
    cache->get(1, value);

    auto after_access_stats = cache->get_stats();
    EXPECT_EQ(after_access_stats.len_t2, 1);
    EXPECT_EQ(after_access_stats.len_t1, 0);
}

class ConcurrentReadTest : public ::testing::Test {
protected:
    void SetUp() override {
        cache = make_unique<ARCCache<uint64_t, uint64_t>>(5000);

        for (uint64_t i = 0; i < 1000; ++i) {
            cache->put(i, i * 42);
        }
    }

    unique_ptr<ARCCache<uint64_t, uint64_t>> cache;
};

TEST_F(ConcurrentReadTest, 16ThreadsReadOnly) {
    atomic<uint64_t> total_hits{0};
    atomic<uint64_t> total_misses{0};
    vector<thread> workers;

    auto worker_fn = [this, &total_hits, &total_misses](uint32_t thread_id) {
        mt19937 rng(thread_id);
        uniform_int_distribution<uint64_t> dist(0, 999);

        for (int i = 0; i < 10000; ++i) {
            uint64_t key = dist(rng);
            uint64_t value;
            if (cache->get(key, value)) {
                total_hits.fetch_add(1, memory_order_relaxed);
            } else {
                total_misses.fetch_add(1, memory_order_relaxed);
            }
        }
    };

    for (uint32_t i = 0; i < 16; ++i) {
        workers.emplace_back(worker_fn, i);
    }

    for (auto& w : workers) {
        w.join();
    }

    EXPECT_EQ(total_hits.load(), 160000);
    EXPECT_EQ(total_misses.load(), 0);
}

class ConcurrentWriteTest : public ::testing::Test {
protected:
    void SetUp() override {
        cache = make_unique<ARCCache<uint64_t, uint64_t>>(10000);
    }

    unique_ptr<ARCCache<uint64_t, uint64_t>> cache;
};

TEST_F(ConcurrentWriteTest, 16ThreadsWriteOnly) {
    atomic<uint64_t> total_puts{0};
    vector<thread> workers;

    auto worker_fn = [this, &total_puts](uint32_t thread_id) {
        for (uint64_t i = 0; i < 1000; ++i) {
            uint64_t key = (thread_id * 1000) + i;
            if (cache->put(key, key * 7)) {
                total_puts.fetch_add(1, memory_order_relaxed);
            }
        }
    };

    for (uint32_t i = 0; i < 16; ++i) {
        workers.emplace_back(worker_fn, i);
    }

    for (auto& w : workers) {
        w.join();
    }

    EXPECT_EQ(total_puts.load(), 16000);

    auto stats = cache->get_stats();
    EXPECT_EQ(stats.total_puts, 16000);
}

class ConcurrentMixedWorkloadTest : public ::testing::Test {
protected:
    void SetUp() override {
        cache = make_unique<ARCCache<uint64_t, uint64_t>>(8000);

        for (uint64_t i = 0; i < 500; ++i) {
            cache->put(i, i * 99);
        }
    }

    unique_ptr<ARCCache<uint64_t, uint64_t>> cache;
};

TEST_F(ConcurrentMixedWorkloadTest, 8ReadersAnd8Writers) {
    atomic<uint64_t> read_hits{0};
    atomic<uint64_t> read_misses{0};
    atomic<uint64_t> write_count{0};
    vector<thread> workers;

    auto reader_fn = [this, &read_hits, &read_misses](uint32_t thread_id) {
        mt19937 rng(1000 + thread_id);
        uniform_int_distribution<uint64_t> dist(0, 4999);

        for (int i = 0; i < 5000; ++i) {
            uint64_t key = dist(rng);
            uint64_t value;
            if (cache->get(key, value)) {
                read_hits.fetch_add(1, memory_order_relaxed);
            } else {
                read_misses.fetch_add(1, memory_order_relaxed);
            }
        }
    };

    auto writer_fn = [this, &write_count](uint32_t thread_id) {
        for (uint64_t i = 0; i < 1000; ++i) {
            uint64_t key = 5000 + (thread_id * 1000) + i;
            if (cache->put(key, key * 13)) {
                write_count.fetch_add(1, memory_order_relaxed);
            }
        }
    };

    for (uint32_t i = 0; i < 8; ++i) {
        workers.emplace_back(reader_fn, i);
    }

    for (uint32_t i = 0; i < 8; ++i) {
        workers.emplace_back(writer_fn, i);
    }

    for (auto& w : workers) {
        w.join();
    }

    EXPECT_EQ(write_count.load(), 8000);
    EXPECT_GT(read_hits.load(), 0);

    auto stats = cache->get_stats();
    EXPECT_GT(stats.cache_hits, 0);
}

class HighContentionStressTest : public ::testing::Test {
protected:
    void SetUp() override {
        cache = make_unique<ARCCache<uint64_t, uint64_t>>(5000);
    }

    unique_ptr<ARCCache<uint64_t, uint64_t>> cache;
};

TEST_F(HighContentionStressTest, 16ThreadsIntenseContention) {
    atomic<uint64_t> operation_count{0};
    atomic<bool> stop_flag{false};
    vector<thread> workers;

    auto worker_fn = [this, &operation_count, &stop_flag](uint32_t thread_id) {
        mt19937 rng(thread_id);
        uniform_int_distribution<uint64_t> key_dist(0, 999);
        uniform_int_distribution<uint32_t> op_dist(0, 99);

        while (!stop_flag.load(memory_order_relaxed)) {
            uint64_t key = key_dist(rng);
            uint32_t op = op_dist(rng);

            if (op < 60) {
                cache->put(key, key * thread_id);
            } else {
                uint64_t value;
                cache->get(key, value);
            }

            operation_count.fetch_add(1, memory_order_relaxed);
        }
    };

    for (uint32_t i = 0; i < 16; ++i) {
        workers.emplace_back(worker_fn, i);
    }

    this_thread::sleep_for(chrono::seconds(3));
    stop_flag.store(true, memory_order_release);

    for (auto& w : workers) {
        w.join();
    }

    uint64_t ops = operation_count.load();
    EXPECT_GT(ops, 1000000);

    auto stats = cache->get_stats();
    EXPECT_GT(stats.total_puts, 0);
    EXPECT_GT(stats.total_gets, 0);

    cout << "\nStress test completed: " << ops << " operations\n";
}

class GhostListBehaviorTest : public ::testing::Test {
protected:
    void SetUp() override {
        cache = make_unique<ARCCache<uint64_t, uint64_t>>(100);
    }

    unique_ptr<ARCCache<uint64_t, uint64_t>> cache;
};

TEST_F(GhostListBehaviorTest, B1GhostListTracking) {
    for (uint64_t i = 0; i < 200; ++i) {
        cache->put(i, i * 5);
    }

    auto stats = cache->get_stats();
    EXPECT_GT(stats.len_b1, 0);
}

TEST_F(GhostListBehaviorTest, AdaptiveParameterAdjustment) {
    for (uint64_t i = 0; i < 500; ++i) {
        cache->put(i, i * 3);
    }

    for (uint64_t i = 0; i < 250; ++i) {
        uint64_t value;
        cache->get(i, value);
    }

    auto stats = cache->get_stats();
    EXPECT_GT(stats.cache_hits, 0);
}

class MemorySafetyTest : public ::testing::Test {
protected:
    void SetUp() override {
        cache = make_unique<ARCCache<uint64_t, uint64_t>>(2000);
    }

    unique_ptr<ARCCache<uint64_t, uint64_t>> cache;
};

TEST_F(MemorySafetyTest, NoDoubleFreeOnEviction) {
    for (uint64_t i = 0; i < 5000; ++i) {
        cache->put(i, i * 42);
    }

    auto stats = cache->get_stats();
    EXPECT_GT(stats.evictions, 0);
}

TEST_F(MemorySafetyTest, ConcurrentAccessNoSegmentationFault) {
    vector<thread> workers;
    atomic<bool> stop_flag{false};

    auto worker_fn = [this, &stop_flag](uint32_t thread_id) {
        mt19937 rng(thread_id);
        uniform_int_distribution<uint64_t> key_dist(0, 9999);

        for (int i = 0; i < 50000; ++i) {
            uint64_t key = key_dist(rng);
            uint64_t value;
            cache->put(key, key * 2);
            cache->get(key, value);
        }
    };

    for (uint32_t i = 0; i < 16; ++i) {
        workers.emplace_back(worker_fn, i);
    }

    for (auto& w : workers) {
        w.join();
    }

    auto stats = cache->get_stats();
    EXPECT_GT(stats.total_puts, 0);
    EXPECT_GT(stats.total_gets, 0);
}

class CacheStatisticsTest : public ::testing::Test {
protected:
    void SetUp() override {
        cache = make_unique<ARCCache<uint64_t, uint64_t>>(1000);
    }

    unique_ptr<ARCCache<uint64_t, uint64_t>> cache;
};

TEST_F(CacheStatisticsTest, StatisticsAccuracy) {
    for (uint64_t i = 0; i < 500; ++i) {
        cache->put(i, i * 2);
    }

    uint64_t value;
    for (uint64_t i = 0; i < 500; ++i) {
        cache->get(i, value);
    }

    for (uint64_t i = 500; i < 1000; ++i) {
        cache->get(i, value);
    }

    auto stats = cache->get_stats();
    EXPECT_EQ(stats.total_puts, 500);
    EXPECT_EQ(stats.total_gets, 1000);
    EXPECT_EQ(stats.cache_hits, 500);
    EXPECT_EQ(stats.cache_misses, 500);
    EXPECT_DOUBLE_EQ(stats.hit_rate, 0.5);
}

TEST_F(CacheStatisticsTest, DiagnosticReportGeneration) {
    for (uint64_t i = 0; i < 100; ++i) {
        cache->put(i, i * 10);
    }

    uint64_t value;
    for (uint64_t i = 0; i < 100; ++i) {
        cache->get(i, value);
    }

    cache->print_diagnostic_report();
}

class StringCacheTest : public ::testing::Test {
protected:
    void SetUp() override {
        cache = make_unique<ARCCache<string, string>>(500);
    }

    unique_ptr<ARCCache<string, string>> cache;
};

TEST_F(StringCacheTest, StringKeyAndValue) {
    EXPECT_TRUE(cache->put("key1", "value1"));
    string value;
    EXPECT_TRUE(cache->get("key1", value));
    EXPECT_EQ(value, "value1");
}

TEST_F(StringCacheTest, ConcurrentStringOperations) {
    vector<thread> workers;

    auto worker_fn = [this](uint32_t thread_id) {
        for (uint32_t i = 0; i < 100; ++i) {
            string key = "key_" + to_string(thread_id) + "_" + to_string(i);
            string value = "value_" + to_string(thread_id * 1000 + i);

            cache->put(key, value);

            string retrieved;
            cache->get(key, retrieved);
        }
    };

    for (uint32_t i = 0; i < 8; ++i) {
        workers.emplace_back(worker_fn, i);
    }

    for (auto& w : workers) {
        w.join();
    }

    auto stats = cache->get_stats();
    EXPECT_EQ(stats.total_puts, 800);
    EXPECT_EQ(stats.total_gets, 800);
}

class ExtendedStressTest : public ::testing::Test {
protected:
    void SetUp() override {
        cache = make_unique<ARCCache<uint64_t, uint64_t>>(10000);
    }

    unique_ptr<ARCCache<uint64_t, uint64_t>> cache;
};

TEST_F(ExtendedStressTest, 10MillionOperations) {
    atomic<uint64_t> ops_completed{0};
    vector<thread> workers;

    auto worker_fn = [this, &ops_completed](uint32_t thread_id) {
        mt19937 rng(thread_id);
        uniform_int_distribution<uint64_t> key_dist(0, 99999);
        uniform_int_distribution<uint32_t> op_dist(0, 99);

        for (int i = 0; i < 625000; ++i) {
            uint64_t key = key_dist(rng);
            uint32_t op = op_dist(rng);

            if (op < 40) {
                cache->put(key, key * (thread_id + 1));
            } else {
                uint64_t value;
                cache->get(key, value);
            }

            ops_completed.fetch_add(1, memory_order_relaxed);
        }
    };

    auto start = chrono::high_resolution_clock::now();

    for (uint32_t i = 0; i < 16; ++i) {
        workers.emplace_back(worker_fn, i);
    }

    for (auto& w : workers) {
        w.join();
    }

    auto end = chrono::high_resolution_clock::now();
    auto duration = chrono::duration_cast<chrono::milliseconds>(end - start);

    uint64_t total_ops = ops_completed.load();
    EXPECT_EQ(total_ops, 10000000);

    double ops_per_second = (total_ops / (duration.count() / 1000.0));
    cout << "\n10 Million Operations Test:\n";
    cout << "  Total Operations: " << total_ops << "\n";
    cout << "  Duration: " << duration.count() << " ms\n";
    cout << "  Throughput: " << fixed << setprecision(2)
         << (ops_per_second / 1000000.0) << " M ops/sec\n\n";

    auto stats = cache->get_stats();
    EXPECT_GT(stats.total_puts, 0);
    EXPECT_GT(stats.total_gets, 0);
    EXPECT_GT(stats.evictions, 0);

    cache->print_diagnostic_report();
}

int main(int argc, char** argv) {
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
