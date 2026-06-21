#include "hazard_pointers.hpp"
#include <iostream>

using namespace std;

namespace ShivNexus {

    thread_local uint32_t HazardPointerManager::thread_id = UINT32_MAX;

    HazardPointerManager& HazardPointerManager::instance() {
        static HazardPointerManager hp_manager;
        return hp_manager;
    }

    HazardPointerManager::HazardPointerManager()
        : next_thread_id(0) {

        for (uint32_t i = 0; i < MAX_THREADS; ++i) {
            for (uint32_t j = 0; j < MAX_HAZARD_POINTERS_PER_THREAD; ++j) {
                hazard_ptrs[i][j].store(nullptr, memory_order_release);
            }
            retired_ptrs[i].store(nullptr, memory_order_release);
            retired_count[i].store(0, memory_order_release);
            thread_active[i].store(false, memory_order_release);
        }
    }

    HazardPointerManager::~HazardPointerManager() {
        for (uint32_t i = 0; i < MAX_THREADS; ++i) {
            RetiredNode* curr = retired_ptrs[i].load(memory_order_acquire);
            while (curr) {
                RetiredNode* next = curr->next;
                if (curr->deleter) {
                    curr->deleter(curr->ptr);
                }
                delete curr;
                curr = next;
            }
        }
    }

    void HazardPointerManager::register_thread() {
        uint32_t tid = next_thread_id.fetch_add(1, memory_order_acq_rel);
        if (tid >= MAX_THREADS) {
            throw runtime_error("Maximum thread limit exceeded in HazardPointerManager");
        }
        thread_id = tid;
        thread_active[tid].store(true, memory_order_release);
    }

    void HazardPointerManager::unregister_thread() {
        if (thread_id != UINT32_MAX && thread_id < MAX_THREADS) {
            thread_active[thread_id].store(false, memory_order_release);
        }
    }

    uint32_t HazardPointerManager::get_thread_id() const {
        if (thread_id == UINT32_MAX) {
            throw runtime_error("Thread not registered with HazardPointerManager");
        }
        return thread_id;
    }

    void HazardPointerManager::scan_and_reclaim() {
        uint32_t tid = get_thread_id();
        RetiredNode* curr = retired_ptrs[tid].load(memory_order_acquire);

        if (!curr) {
            return;
        }

        static constexpr uint32_t SCAN_THRESHOLD = RETIRE_BATCH_SIZE * 2;
        if (retired_count[tid].load(memory_order_acquire) < SCAN_THRESHOLD) {
            return;
        }

        void* hazard_set[MAX_THREADS * MAX_HAZARD_POINTERS_PER_THREAD];
        uint32_t hazard_count = 0;

        for (uint32_t i = 0; i < MAX_THREADS; ++i) {
            if (!thread_active[i].load(memory_order_acquire)) {
                continue;
            }

            for (uint32_t j = 0; j < MAX_HAZARD_POINTERS_PER_THREAD; ++j) {
                void* hp = hazard_ptrs[i][j].load(memory_order_acquire);
                if (hp != nullptr) {
                    hazard_set[hazard_count++] = hp;
                }
            }
        }

        RetiredNode* prev = nullptr;
        curr = retired_ptrs[tid].load(memory_order_acquire);

        while (curr) {
            RetiredNode* next = curr->next;
            bool can_reclaim = true;

            for (uint32_t i = 0; i < hazard_count; ++i) {
                if (hazard_set[i] == curr->ptr) {
                    can_reclaim = false;
                    break;
                }
            }

            if (can_reclaim) {
                if (curr->deleter) {
                    curr->deleter(curr->ptr);
                }

                if (prev) {
                    prev->next = next;
                } else {
                    retired_ptrs[tid].store(next, memory_order_release);
                }

                delete curr;
                retired_count[tid].fetch_sub(1, memory_order_release);
            } else {
                prev = curr;
            }

            curr = next;
        }
    }

    void HazardPointerManager::print_diagnostics() const {
        cout << "\nHazard Pointer Manager Diagnostics:\n";
        cout << "  Active Threads: ";

        uint32_t active_count = 0;
        for (uint32_t i = 0; i < MAX_THREADS; ++i) {
            if (thread_active[i].load(memory_order_acquire)) {
                active_count++;
            }
        }
        cout << active_count << "\n";

        uint64_t total_retired = 0;
        for (uint32_t i = 0; i < MAX_THREADS; ++i) {
            uint32_t count = retired_count[i].load(memory_order_acquire);
            if (count > 0) {
                cout << "    Thread " << i << " pending retirements: " << count << "\n";
                total_retired += count;
            }
        }

        cout << "  Total Pending Retirements: " << total_retired << "\n\n";
    }

}
