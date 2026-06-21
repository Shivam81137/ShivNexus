#pragma once

#include <atomic>
#include <cstdint>
#include <utility>
#include <cassert>

using namespace std;

namespace ShivNexus {

    enum class ListType : uint8_t {
        T1 = 0,  // Top Recency list
        T2 = 1,  // Top Frequency list
        B1 = 2,  // Bottom Recency ghost list
        B2 = 3   // Bottom Frequency ghost list
    };

    template<typename KeyType, typename ValueType>
    struct CacheNode {
        atomic<CacheNode*> prev;
        atomic<CacheNode*> next;

        KeyType key;
        ValueType value;

        atomic<uint32_t> frequency;
        atomic<uint64_t> last_access_time;
        atomic<ListType> current_list;
        atomic<bool> is_ghost;
        atomic<bool> marked_for_deletion;

        CacheNode(const KeyType& k, const ValueType& v, ListType list_type)
            : prev(nullptr), next(nullptr), key(k), value(v),
              frequency(0), last_access_time(0), current_list(list_type),
              is_ghost(list_type == ListType::B1 || list_type == ListType::B2),
              marked_for_deletion(false) {}

        CacheNode(const KeyType& k, ListType list_type)
            : prev(nullptr), next(nullptr), key(k), value(),
              frequency(0), last_access_time(0), current_list(list_type),
              is_ghost(list_type == ListType::B1 || list_type == ListType::B2),
              marked_for_deletion(false) {}
    };

    template<typename KeyType, typename ValueType>
    class LockFreeList {
    public:
        using Node = CacheNode<KeyType, ValueType>;

        LockFreeList(ListType list_type)
            : list_type(list_type), size(0) {
            Node* sentinel = new Node(KeyType(), list_type);
            head.store(sentinel, memory_order_release);
            tail.store(sentinel, memory_order_release);
            sentinel->prev.store(nullptr, memory_order_release);
            sentinel->next.store(nullptr, memory_order_release);
        }

        ~LockFreeList() {
            Node* curr = head.load(memory_order_acquire);
            while (curr) {
                Node* next = curr->next.load(memory_order_acquire);
                delete curr;
                curr = next;
            }
        }

        bool push_front(Node* node) {
            assert(node != nullptr);
            node->marked_for_deletion.store(false, memory_order_release);
            node->current_list.store(list_type, memory_order_release);

            while (true) {
                Node* old_head = head.load(memory_order_acquire);

                node->next.store(old_head, memory_order_release);
                node->prev.store(nullptr, memory_order_release);

                if (old_head->prev.compare_exchange_weak(
                        nullptr, node,
                        memory_order_release,
                        memory_order_acquire)) {

                    if (head.compare_exchange_weak(
                            old_head, node,
                            memory_order_release,
                            memory_order_acquire)) {

                        size.fetch_add(1, memory_order_release);
                        return true;
                    }
                }
            }
        }

        bool push_back(Node* node) {
            assert(node != nullptr);
            node->marked_for_deletion.store(false, memory_order_release);
            node->current_list.store(list_type, memory_order_release);

            while (true) {
                Node* old_tail = tail.load(memory_order_acquire);

                node->prev.store(old_tail, memory_order_release);
                node->next.store(nullptr, memory_order_release);

                if (old_tail->next.compare_exchange_weak(
                        nullptr, node,
                        memory_order_release,
                        memory_order_acquire)) {

                    if (tail.compare_exchange_weak(
                            old_tail, node,
                            memory_order_release,
                            memory_order_acquire)) {

                        size.fetch_add(1, memory_order_release);
                        return true;
                    }
                }
            }
        }

        bool unlink(Node* node) {
            assert(node != nullptr);

            Node* prev_node = node->prev.load(memory_order_acquire);
            Node* next_node = node->next.load(memory_order_acquire);

            if (prev_node == nullptr || next_node == nullptr) {
                return false;
            }

            node->marked_for_deletion.store(true, memory_order_release);

            while (true) {
                Node* expected_next = next_node;

                if (prev_node->next.compare_exchange_weak(
                        expected_next, next_node,
                        memory_order_release,
                        memory_order_acquire)) {

                    Node* expected_prev = prev_node;

                    if (next_node->prev.compare_exchange_weak(
                            expected_prev, prev_node,
                            memory_order_release,
                            memory_order_acquire)) {

                        size.fetch_sub(1, memory_order_release);
                        return true;
                    }
                }

                next_node = node->next.load(memory_order_acquire);
                if (next_node == nullptr) {
                    return false;
                }
            }
        }

        void move_to_front(Node* node) {
            assert(node != nullptr);

            if (!unlink(node)) {
                return;
            }

            push_front(node);
        }

        uint64_t get_size() const {
            return size.load(memory_order_acquire);
        }

        ListType get_list_type() const {
            return list_type;
        }

        Node* get_head() const {
            Node* h = head.load(memory_order_acquire);
            return (h && h->next.load(memory_order_acquire)) ?
                   h->next.load(memory_order_acquire) : nullptr;
        }

        Node* get_tail() const {
            Node* t = tail.load(memory_order_acquire);
            return (t && t->prev.load(memory_order_acquire)) ?
                   t->prev.load(memory_order_acquire) : nullptr;
        }

    private:
        atomic<Node*> head;
        atomic<Node*> tail;
        atomic<uint64_t> size;
        ListType list_type;
    };

}
