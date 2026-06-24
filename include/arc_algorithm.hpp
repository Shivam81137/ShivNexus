#pragma once

#include <cstdint>
#include <atomic>
#include <cmath>
#include <algorithm>

#include "lockfree_list.hpp"

using namespace std;

namespace ShivNexus {

    class ARCAlgorithmState {
    public:
        ARCAlgorithmState(size_t max_size)
            : cache_size(max_size),
              len_t1(0), len_t2(0), len_b1(0), len_b2(0),
              target_p(max_size / 2),
              ghost_hits_b1(0), ghost_hits_b2(0),
              eviction_count(0) {}

        struct State {
            uint64_t len_t1;
            uint64_t len_t2;
            uint64_t len_b1;
            uint64_t len_b2;
            uint64_t target_p;
            uint64_t ghost_hits_b1;
            uint64_t ghost_hits_b2;
            uint64_t eviction_count;
        };

        State capture_state() const {
            return State{
                len_t1.load(memory_order_acquire),
                len_t2.load(memory_order_acquire),
                len_b1.load(memory_order_acquire),
                len_b2.load(memory_order_acquire),
                target_p.load(memory_order_acquire),
                ghost_hits_b1.load(memory_order_acquire),
                ghost_hits_b2.load(memory_order_acquire),
                eviction_count.load(memory_order_acquire)
            };
        }

        void increment_t1() {
            len_t1.fetch_add(1, memory_order_release);
        }

        void increment_t2() {
            len_t2.fetch_add(1, memory_order_release);
        }

        void increment_b1() {
            len_b1.fetch_add(1, memory_order_release);
        }

        void increment_b2() {
            len_b2.fetch_add(1, memory_order_release);
        }

        void decrement_t1() {
            len_t1.fetch_sub(1, memory_order_release);
        }

        void decrement_t2() {
            len_t2.fetch_sub(1, memory_order_release);
        }

        void decrement_b1() {
            len_b1.fetch_sub(1, memory_order_release);
        }

        void decrement_b2() {
            len_b2.fetch_sub(1, memory_order_release);
        }

        void on_ghost_hit_b1() {
            ghost_hits_b1.fetch_add(1, memory_order_release);
            adapt_target_p_increase();
        }

        void on_ghost_hit_b2() {
            ghost_hits_b2.fetch_add(1, memory_order_release);
            adapt_target_p_decrease();
        }

        void on_eviction() {
            eviction_count.fetch_add(1, memory_order_release);
        }

        ListType select_eviction_victim(uint64_t current_len_t1,
                                        uint64_t current_len_t2,
                                        uint64_t current_target_p) {
            if (current_len_t1 >= max<uint64_t>(1UL, current_target_p)) {
                return ListType::T1;
            } else if (current_len_t2 > 0) {
                return ListType::T2;
            } else {
                return ListType::T1;
            }
        }

        bool requires_eviction(uint64_t current_len_t1,
                               uint64_t current_len_t2,
                               uint64_t current_len_b1,
                               uint64_t current_len_b2) const {
            uint64_t in_cache = current_len_t1 + current_len_t2;
            uint64_t in_ghost = current_len_b1 + current_len_b2;

            if (in_cache >= cache_size) {
                return true;
            }

            if ((in_cache + in_ghost) > 2 * cache_size) {
                return true;
            }

            return false;
        }

        size_t get_cache_size() const {
            return cache_size;
        }

     private:
        void adapt_target_p_increase() {
            uint64_t current_p = target_p.load(memory_order_acquire);
            uint64_t new_p = min<uint64_t>(current_p + 1, cache_size);

            target_p.compare_exchange_weak(
                current_p, new_p,
                memory_order_release,
                memory_order_acquire
            );
        }

        void adapt_target_p_decrease() {
            uint64_t current_p = target_p.load(memory_order_acquire);
            uint64_t new_p = (current_p > 0) ? current_p - 1 : 0;

            target_p.compare_exchange_weak(
                current_p, new_p,
                memory_order_release,
                memory_order_acquire
            );
        }

        size_t cache_size;
        atomic<uint64_t> len_t1;
        atomic<uint64_t> len_t2;
        atomic<uint64_t> len_b1;
        atomic<uint64_t> len_b2;
        atomic<uint64_t> target_p;
        atomic<uint64_t> ghost_hits_b1;
        atomic<uint64_t> ghost_hits_b2;
        atomic<uint64_t> eviction_count;
    };

}
