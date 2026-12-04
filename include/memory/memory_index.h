// include/memory/memory_index.h
//
// YOU IMPLEMENT (src/memory/memory_index.cpp). Spec §4.3.
//
// A binary search tree of memory records, keyed by id. The provided
// MemoryStore uses it for remember (insert), forget (remove), and
// list_memories (in-order traversal).
//
// Rules: write the BST yourself with Node pointers. Do NOT use std::map,
// std::set, std::unordered_map, or any other associative container, and do
// not keep the records in a sorted std::vector. The tree does not need to be
// balanced (balancing it as an AVL tree is the bonus, spec §9).
//
// The PUBLIC interface is fixed. The PRIVATE section is yours.

#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

struct MemoryRecord {
    std::uint64_t id = 0;     // unique key; shown to the model as "m<id>"
    std::string   text;
};

class MemoryIndex {
public:
    MemoryIndex() = default;
    ~MemoryIndex();                       // frees every node

    MemoryIndex(const MemoryIndex&) = delete;
    MemoryIndex& operator=(const MemoryIndex&) = delete;

    // Adds `rec`. Returns false (and changes nothing) if a record with the
    // same id is already stored.
    bool insert(MemoryRecord rec);

    // The record with this id, or nullptr. The pointer is valid until the
    // next insert/remove/clear.
    const MemoryRecord* find(std::uint64_t id) const;

    // Removes the record with this id. Returns false if there is none.
    // Handles all three cases: leaf, one child, two children.
    bool remove(std::uint64_t id);

    std::size_t size() const noexcept;

    // Number of nodes on the longest root-to-leaf path: 0 for an empty
    // tree, 1 for a single node.
    std::size_t height() const;

    // Calls fn on every record in ascending id order.
    void for_each_in_order(const std::function<void(const MemoryRecord&)>& fn) const;

    // Removes every record.
    void clear();

private:
    // ===== MY REPRESENTATION =====
    // A nested Node class with a constructor, in the style of the Stack<T>
    // template in Beginning C++20, Ch 17. The recursive helpers follow the
    // book's recursion chapter (Ch 8). m_count changes only in insert() and
    // remove(), once per success.
    class Node
    {
    public:
        explicit Node(const MemoryRecord& record) : m_record{record} {}
        MemoryRecord m_record;
        Node* m_left {};      // Smaller ids
        Node* m_right {};     // Larger ids
    };

    Node* m_root {};
    std::size_t m_count {};

    static void deleteTree(Node* node);
    static std::size_t heightOf(const Node* node);
    static void visitInOrder(const Node* node,
                             const std::function<void(const MemoryRecord&)>& fn);
    static Node* removeFrom(Node* node, std::uint64_t id, bool& removed);
    static Node* leftmost(Node* node);
};
