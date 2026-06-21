#pragma once

#include "lockfree_list.hpp"
#include "concurrent_hashmap.hpp"
#include "hazard_pointers.hpp"
#include "arc_algorithm.hpp"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <iostream>
#include <iomanip>

using namespace std;

namespace ShivNexus {

    template<typename KeyType, typename ValueType>
    class ARCCache {
    public:
        using Node = CacheNode<KeyType, ValueType>;

        struct CacheStats {
            uint64_t total_puts;
            uint64_t total_gets;
            uint64_t cache_hits;
            uint64_t cache_misses;
            uint64_t evictions;
            uint64_t len_t1;
            uint64_t len_t2;
            uint64_t len_b1;
            uint64_t len_b2;
            double hit_rate;

            CacheStats()
                : total_puts(0), total_gets(0), cache_hits(0),
                  cache_misses(0), evictions(0),
                  len_t1(0), len_t2(0), len_b1(0), len_b2(0),
                  hit_rate(0.0) {}
        };

        explicit ARCCache(size_t max_cache_size)
            : max_size(max_cache_size),
              arc_state(make_unique<ARCAlgorithmState>(max_cache_size)),
              total_puts(0), total_gets(0),
              cache_hits(0), cache_misses(0),
              hashmap(make_unique<ConcurrentHashMap<KeyType, ValueType>>()) {

            t1_list = make_unique<LockFreeList<KeyType, ValueType>>(ListType::T1);
            t2_list = make_unique<LockFreeList<KeyType, ValueType>>(ListType::T2);
            b1_list = make_unique<LockFreeList<KeyType, ValueType>>(ListType::B1);
            b2_list = make_unique<LockFreeList<KeyType, ValueType>>(ListType::B2);

            HazardPointerManager::instance().register_thread();
        }

        ~ARCCache() {
            HazardPointerManager::instance().unregister_thread();
        }

        bool put(const KeyType& key, const ValueType& value) {
            total_puts.fetch_add(1, memory_order_release);

            Node* existing = hashmap->lookup(key);

            if (existing != nullptr) {
                existing->value = value;
                existing->frequency.fetch_add(1, memory_order_release);
                existing->last_access_time.store(
                    chrono::system_clock::now().time_since_epoch().count(),
                    memory_order_release
                );

                ListType current_list = existing->current_list.load(memory_order_acquire);
                if (current_list == ListType::T1) {
                    t1_list->move_to_front(existing);
                } else if (current_list == ListType::T2) {
                    t2_list->move_to_front(existing);
                }

                return true;
            }

            Node* new_node = new Node(key, value, ListType::T1);
            new_node->frequency.store(1, memory_order_release);
            new_node->last_access_time.store(
                chrono::system_clock::now().time_since_epoch().count(),
                memory_order_release
            );

            if (!hashmap->insert(new_node)) {
                delete new_node;
                return false;
            }

            t1_list->push_front(new_node);
            arc_state->increment_t1();

            check_and_evict_if_needed();

            return true;
        }

        bool get(const KeyType& key, ValueType& out_value) {
            total_gets.fetch_add(1, memory_order_release);

            Node* node = hashmap->lookup(key);

            if (node != nullptr && !node->is_ghost.load(memory_order_acquire)) {
                out_value = node->value;

                node->frequency.fetch_add(1, memory_order_release);
                node->last_access_time.store(
                    chrono::system_clock::now().time_since_epoch().count(),
                    memory_order_release
                );

                ListType current_list = node->current_list.load(memory_order_acquire);

                if (current_list == ListType::T1 && node->frequency.load(memory_order_acquire) >= 2) {
                    t1_list->unlink(node);
                    arc_state->decrement_t1();

                    t2_list->push_front(node);
                    node->current_list.store(ListType::T2, memory_order_release);
                    arc_state->increment_t2();
                } else if (current_list == ListType::T1 || current_list == ListType::T2) {
                    if (current_list == ListType::T1) {
                        t1_list->move_to_front(node);
                    } else {
                        t2_list->move_to_front(node);
                    }
                }

                cache_hits.fetch_add(1, memory_order_release);
                return true;
            }

            if (node != nullptr && node->is_ghost.load(memory_order_acquire)) {
                ListType ghost_list = node->current_list.load(memory_order_acquire);

                if (ghost_list == ListType::B1) {
                    arc_state->on_ghost_hit_b1();
                } else if (ghost_list == ListType::B2) {
                    arc_state->on_ghost_hit_b2();
                }
            }

            cache_misses.fetch_add(1, memory_order_release);
            return false;
        }

        CacheStats get_stats() const {
            CacheStats stats;
            stats.total_puts = total_puts.load(memory_order_acquire);
            stats.total_gets = total_gets.load(memory_order_acquire);
            stats.cache_hits = cache_hits.load(memory_order_acquire);
            stats.cache_misses = cache_misses.load(memory_order_acquire);

            ARCAlgorithmState::State arc_snapshot = arc_state->capture_state();
            stats.len_t1 = arc_snapshot.len_t1;
            stats.len_t2 = arc_snapshot.len_t2;
            stats.len_b1 = arc_snapshot.len_b1;
            stats.len_b2 = arc_snapshot.len_b2;
            stats.evictions = arc_snapshot.eviction_count;

            uint64_t total_access = stats.cache_hits + stats.cache_misses;
            if (total_access > 0) {
                stats.hit_rate = static_cast<double>(stats.cache_hits) / static_cast<double>(total_access);
            }

            return stats;
        }

        void print_diagnostic_report() const {
            CacheStats stats = get_stats();

            cout << "\n" << string(70, '=') << "\n";
            cout << "           Lock-Free ARC Cache Engine Diagnostic Report\n";
            cout << string(70, '=') << "\n\n";

            cout << "Cache Configuration:\n";
            cout << "  Maximum Cache Size:        " << max_size << " entries\n\n";

            cout << "Cache List Distribution:\n";
            cout << "  T1 (Top Recency):          " << stats.len_t1 << " entries\n";
            cout << "  T2 (Top Frequency):        " << stats.len_t2 << " entries\n";
            cout << "  B1 (Ghost Recency):        " << stats.len_b1 << " entries\n";
            cout << "  B2 (Ghost Frequency):      " << stats.len_b2 << " entries\n";
            cout << "  Total in Cache:            " << (stats.len_t1 + stats.len_t2) << " entries\n";
            cout << "  Total Ghost Entries:       " << (stats.len_b1 + stats.len_b2) << " entries\n\n";

            cout << "Access Statistics:\n";
            cout << "  Total Puts:                " << stats.total_puts << " operations\n";
            cout << "  Total Gets:                " << stats.total_gets << " operations\n";
            cout << "  Cache Hits:                " << stats.cache_hits << " operations\n";
            cout << "  Cache Misses:              " << stats.cache_misses << " operations\n";
            cout << "  Hit Rate:                  " << fixed << setprecision(2)
                 << (stats.hit_rate * 100.0) << "%\n";
            cout << "  Total Evictions:           " << stats.evictions << " operations\n\n";

            cout << string(70, '=') << "\n\n";
        }

    private:
        void check_and_evict_if_needed() {
            ARCAlgorithmState::State state = arc_state->capture_state();

            if (!arc_state->requires_eviction(state.len_t1, state.len_t2, state.len_b1, state.len_b2)) {
                return;
            }

            ListType evict_from = arc_state->select_eviction_victim(state.len_t1, state.len_t2, state.target_p);

            Node* victim = nullptr;

            if (evict_from == ListType::T1) {
                victim = t1_list->get_tail();
                if (victim != nullptr && !victim->is_ghost.load(memory_order_acquire)) {
                    if (t1_list->unlink(victim)) {
                        arc_state->decrement_t1();

                        victim->is_ghost.store(true, memory_order_release);
                        victim->current_list.store(ListType::B1, memory_order_release);

                        b1_list->push_front(victim);
                        arc_state->increment_b1();
                    }
                }
            } else if (evict_from == ListType::T2) {
                victim = t2_list->get_tail();
                if (victim != nullptr && !victim->is_ghost.load(memory_order_acquire)) {
                    if (t2_list->unlink(victim)) {
                        arc_state->decrement_t2();

                        victim->is_ghost.store(true, memory_order_release);
                        victim->current_list.store(ListType::B2, memory_order_release);

                        b2_list->push_front(victim);
                        arc_state->increment_b2();
                    }
                }
            }

            if (victim != nullptr) {
                arc_state->on_eviction();

                uint64_t total_ghost = state.len_b1 + state.len_b2;
                if (total_ghost > 2 * max_size) {
                    prune_ghost_lists(state.len_b1, state.len_b2);
                }
            }
        }

        void prune_ghost_lists(uint64_t len_b1, uint64_t len_b2) {
            if (len_b1 > len_b2) {
                Node* victim = b1_list->get_tail();
                if (victim != nullptr) {
                    b1_list->unlink(victim);
                    arc_state->decrement_b1();

                    hashmap->remove(victim->key);
                    HazardPointerManager::instance().retire_node(
                        victim, [](void* ptr) { delete reinterpret_cast<Node*>(ptr); }
                    );
                }
            } else {
                Node* victim = b2_list->get_tail();
                if (victim != nullptr) {
                    b2_list->unlink(victim);
                    arc_state->decrement_b2();

                    hashmap->remove(victim->key);
                    HazardPointerManager::instance().retire_node(
                        victim, [](void* ptr) { delete reinterpret_cast<Node*>(ptr); }
                    );
                }
            }
        }

        size_t max_size;
        unique_ptr<ARCAlgorithmState> arc_state;
        unique_ptr<ConcurrentHashMap<KeyType, ValueType>> hashmap;
        unique_ptr<LockFreeList<KeyType, ValueType>> t1_list;
        unique_ptr<LockFreeList<KeyType, ValueType>> t2_list;
        unique_ptr<LockFreeList<KeyType, ValueType>> b1_list;
        unique_ptr<LockFreeList<KeyType, ValueType>> b2_list;

        atomic<uint64_t> total_puts;
        atomic<uint64_t> total_gets;
        atomic<uint64_t> cache_hits;
        atomic<uint64_t> cache_misses;
    };

}
