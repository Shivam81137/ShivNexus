#pragma once

#include "lockfree_list.hpp"
#include <functional>
#include <array>
#include <cstring>

using namespace std;

namespace ShivNexus {

    template<typename KeyType, typename ValueType>
    class ConcurrentHashMap {
    public:
        using Node = CacheNode<KeyType, ValueType>;
        static constexpr size_t NUM_BUCKETS = 65536;

        ConcurrentHashMap() : bucket_count(NUM_BUCKETS) {
            for (size_t i = 0; i < NUM_BUCKETS; ++i) {
                buckets[i].store(nullptr, memory_order_release);
            }
        }

        ~ConcurrentHashMap() {
            for (size_t i = 0; i < NUM_BUCKETS; ++i) {
                Node* curr = buckets[i].load(memory_order_acquire);
                while (curr) {
                    Node* next = curr->next.load(memory_order_acquire);
                    // Do not delete here as nodes are managed by ARC cache
                    curr = next;
                }
            }
        }

        bool insert(Node* node) {
            assert(node != nullptr);
            size_t bucket_idx = hash_key(node->key) % NUM_BUCKETS;

            node->next.store(nullptr, memory_order_release);

            while (true) {
                Node* bucket_head = buckets[bucket_idx].load(memory_order_acquire);

                if (bucket_head != nullptr && keys_equal(bucket_head->key, node->key)) {
                    return false;
                }

                node->next.store(bucket_head, memory_order_release);

                if (buckets[bucket_idx].compare_exchange_weak(
                        bucket_head, node,
                        memory_order_release,
                        memory_order_acquire)) {

                    return true;
                }
            }
        }

        Node* lookup(const KeyType& key) {
            size_t bucket_idx = hash_key(key) % NUM_BUCKETS;
            Node* curr = buckets[bucket_idx].load(memory_order_acquire);

            while (curr) {
                if (keys_equal(curr->key, key)) {
                    return curr;
                }
                curr = curr->next.load(memory_order_acquire);
            }

            return nullptr;
        }

        bool remove(const KeyType& key) {
            size_t bucket_idx = hash_key(key) % NUM_BUCKETS;

            while (true) {
                Node* curr = buckets[bucket_idx].load(memory_order_acquire);
                Node* prev = nullptr;

                while (curr && !keys_equal(curr->key, key)) {
                    prev = curr;
                    curr = curr->next.load(memory_order_acquire);
                }

                if (curr == nullptr) {
                    return false;
                }

                Node* next = curr->next.load(memory_order_acquire);

                if (prev == nullptr) {
                    if (buckets[bucket_idx].compare_exchange_weak(
                            curr, next,
                            memory_order_release,
                            memory_order_acquire)) {
                        return true;
                    }
                } else {
                    if (prev->next.compare_exchange_weak(
                            curr, next,
                            memory_order_release,
                            memory_order_acquire)) {
                        return true;
                    }
                }
            }
        }

        uint64_t get_total_nodes() const {
            uint64_t count = 0;
            for (size_t i = 0; i < NUM_BUCKETS; ++i) {
                Node* curr = buckets[i].load(memory_order_acquire);
                while (curr) {
                    count++;
                    curr = curr->next.load(memory_order_acquire);
                }
            }
            return count;
        }

    private:
        size_t hash_key(const KeyType& key) const {
            return hash<KeyType>{}(key);
        }

        bool keys_equal(const KeyType& a, const KeyType& b) const {
            return a == b;
        }

        array<atomic<Node*>, NUM_BUCKETS> buckets;
        size_t bucket_count;
    };

}
