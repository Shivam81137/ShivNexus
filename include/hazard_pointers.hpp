#pragma once

#include <atomic>
#include <vector>
#include <array>
#include <cstdint>
#include <thread>
#include <memory>
#include <cassert>

using namespace std;

namespace ShivNexus {

    constexpr uint32_t MAX_HAZARD_POINTERS_PER_THREAD = 3;
    constexpr uint32_t MAX_THREADS = 128;
    constexpr uint32_t RETIRE_BATCH_SIZE = 256;

    struct RetiredNode {
        void* ptr;
        void (*deleter)(void*);
        RetiredNode* next;
    };

    class HazardPointerManager {
    public:
        static HazardPointerManager& instance();

        void register_thread();
        void unregister_thread();

        uint32_t get_thread_id() const;

        template<typename T>
        void announce_hazard(uint32_t hazard_index, T* ptr) {
            assert(hazard_index < MAX_HAZARD_POINTERS_PER_THREAD);
            uint32_t tid = get_thread_id();
            assert(tid < MAX_THREADS);

            hazard_ptrs[tid][hazard_index].store(
                reinterpret_cast<void*>(ptr),
                memory_order_release
            );
        }

        void retract_hazard(uint32_t hazard_index) {
            assert(hazard_index < MAX_HAZARD_POINTERS_PER_THREAD);
            uint32_t tid = get_thread_id();
            assert(tid < MAX_THREADS);

            hazard_ptrs[tid][hazard_index].store(
                nullptr,
                memory_order_release
            );
        }

        template<typename T>
        void retire_node(T* ptr, void (*deleter)(void*)) {
            uint32_t tid = get_thread_id();
            assert(tid < MAX_THREADS);

            RetiredNode* node = new RetiredNode{
                reinterpret_cast<void*>(ptr),
                deleter,
                nullptr
            };

            node->next = retired_ptrs[tid].load(memory_order_acquire);
            while (!retired_ptrs[tid].compare_exchange_weak(
                node->next,
                node,
                memory_order_release,
                memory_order_acquire
            )) {
                // Retry CAS
            }

            retired_count[tid].fetch_add(1, memory_order_release);

            if (retired_count[tid].load(memory_order_acquire) >= RETIRE_BATCH_SIZE) {
                scan_and_reclaim();
            }
        }

        void scan_and_reclaim();

        void print_diagnostics() const;

    private:
        HazardPointerManager();
        ~HazardPointerManager();

        HazardPointerManager(const HazardPointerManager&) = delete;
        HazardPointerManager& operator=(const HazardPointerManager&) = delete;

        array<array<atomic<void*>, MAX_HAZARD_POINTERS_PER_THREAD>, MAX_THREADS> hazard_ptrs;
        array<atomic<RetiredNode*>, MAX_THREADS> retired_ptrs;
        array<atomic<uint32_t>, MAX_THREADS> retired_count;
        array<atomic<bool>, MAX_THREADS> thread_active;

        atomic<uint32_t> next_thread_id;

        thread_local static uint32_t thread_id;
    };

}
