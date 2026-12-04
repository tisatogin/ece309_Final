// include/util/lru_cache.h
// A Least Recently Used cache (spec §4.2).
//
// C++ techniques, following Beginning C++20 (Horton & Van Weert):
//   - a private nested Node class with a constructor, as in the Stack<T>
//     class template (Ch 17)
//   - a doubly-linked list: the Truckload/Package list of Ch 12, with the
//     extra "previous" pointer that Exercise 12-7 adds
//   - nodes created with new and released with delete, with the destructor
//     and deleted copy operations the book requires for raw pointers (Ch 12, Ch 18)
//   - std::unordered_map to find a node by key (Ch 20)
// LRU itself (map + list, both O(1)) is from lecture.
//
// m_head is the most recently used entry; m_tail is the next to be evicted.

#pragma once
#include <cstddef>
#include <functional>
#include <unordered_map>
#include <utility>
#include <vector>

template <typename Key, typename Value, typename Hash = std::hash<Key>>
class LruCache
{
public:
  struct Stats
  {
    std::size_t hits = 0;
    std::size_t misses = 0;
    std::size_t evictions = 0;
  };

  explicit LruCache(std::size_t capacity) : m_capacity{capacity} {}
  ~LruCache() { clear(); }

  LruCache(const LruCache&) = delete;              // Copying raw-pointer lists is not needed
  LruCache& operator=(const LruCache&) = delete;

  const Value* get(const Key& key)
  {
    auto found {m_nodes.find(key)};
    if (found == m_nodes.end())
    {
      ++m_stats.misses;
      return nullptr;
    }
    Node* node {found->second};
    moveToFront(node);                             // It was just used
    ++m_stats.hits;
    return &node->m_value;
  }

  void put(const Key& key, Value value)
  {
    if (m_capacity == 0)                           // A zero-size cache stores nothing
      return;

    auto found {m_nodes.find(key)};
    if (found != m_nodes.end())                    // Existing key: update and refresh
    {
      found->second->m_value = value;
      moveToFront(found->second);
      return;
    }

    if (m_nodes.size() == m_capacity)              // Full: evict the tail
    {
      Node* victim {m_tail};
      unlink(victim);
      m_nodes.erase(victim->m_key);                // Use the key before deleting the node
      delete victim;
      ++m_stats.evictions;
    }

    Node* node {new Node{key, value}};
    pushFront(node);
    m_nodes[key] = node;
  }

  bool contains(const Key& key) const
  {
    return m_nodes.find(key) != m_nodes.end();
  }

  bool erase(const Key& key)
  {
    auto found {m_nodes.find(key)};
    if (found == m_nodes.end())
      return false;

    Node* node {found->second};
    unlink(node);
    m_nodes.erase(found);
    delete node;
    return true;
  }

  void clear()                                     // Delete every node; stats are kept
  {
    Node* current {m_head};
    while (current)
    {
      Node* next {current->m_next};                // Save the link before deleting
      delete current;
      current = next;
    }
    m_head = m_tail = nullptr;
    m_nodes.clear();
  }

  std::size_t size() const noexcept { return m_nodes.size(); }
  std::size_t capacity() const noexcept { return m_capacity; }
  Stats stats() const noexcept { return m_stats; }

  std::vector<Key> keys_mru_to_lru() const         // Walk the list from the head
  {
    std::vector<Key> keys;
    for (Node* node {m_head}; node; node = node->m_next)
      keys.push_back(node->m_key);
    return keys;
  }

private:
  class Node                                       // Nested class (Ch 17)
  {
  public:
    Node(const Key& key, const Value& value) : m_key{key}, m_value{value} {}
    Key m_key;
    Value m_value;
    Node* m_previous {};                           // Toward the head (more recent)
    Node* m_next {};                               // Toward the tail (less recent)
  };

  void unlink(Node* node)                          // Take a node out of the list
  {
    if (node->m_previous)
      node->m_previous->m_next = node->m_next;
    else
      m_head = node->m_next;                       // It was the head

    if (node->m_next)
      node->m_next->m_previous = node->m_previous;
    else
      m_tail = node->m_previous;                   // It was the tail

    node->m_previous = node->m_next = nullptr;
  }

  void pushFront(Node* node)                       // Make a node the most recent
  {
    node->m_previous = nullptr;
    node->m_next = m_head;
    if (m_head)
      m_head->m_previous = node;
    m_head = node;
    if (!m_tail)                                   // The list was empty
      m_tail = node;
  }

  void moveToFront(Node* node)
  {
    if (node == m_head)
      return;
    unlink(node);
    pushFront(node);
  }

  std::unordered_map<Key, Node*, Hash> m_nodes;    // Key -> its node
  Node* m_head {};
  Node* m_tail {};
  std::size_t m_capacity;
  Stats m_stats;
};
