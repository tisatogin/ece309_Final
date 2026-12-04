// include/util/min_heap.h
// A binary min-heap and top_k() (spec §4.1).
//
// C++ techniques, following Beginning C++20 (Horton & Van Weert):
//   - class template with a type parameter and a default argument (Ch 17)
//   - std::vector as the storage array (Ch 5, Ch 20)
//   - throwing std::out_of_range for misuse (Ch 16)
//   - a callable comparator object, like the book's less-than examples (Ch 19)
// The heap algorithm itself (sift up / sift down) is from lecture, week 11.
//
// Array layout: the children of index i are 2i+1 and 2i+2; its parent is (i-1)/2.

#pragma once
#include <algorithm>
#include <cstddef>
#include <functional>
#include <stdexcept>
#include <utility>
#include <vector>

template <typename T, typename Less = std::less<T>>
class MinHeap
{
public:
  explicit MinHeap(Less less = Less{}) : m_less{less} {}

  void push(const T& value)              // Add a value, then restore the heap
  {
    m_data.push_back(value);
    siftUp(m_data.size() - 1);
  }

  const T& top() const                   // The smallest value
  {
    if (m_data.empty())
      throw std::out_of_range{"top() called on an empty heap"};
    return m_data[0];
  }

  T pop()                                // Remove and return the smallest value
  {
    if (m_data.empty())
      throw std::out_of_range{"pop() called on an empty heap"};

    T smallest {m_data[0]};
    m_data[0] = m_data.back();           // Last value moves to the root
    m_data.pop_back();
    if (!m_data.empty())
      siftDown(0);
    return smallest;
  }

  std::size_t size() const noexcept { return m_data.size(); }
  bool empty() const noexcept { return m_data.empty(); }
  void clear() noexcept { m_data.clear(); }

private:
  void siftUp(std::size_t index)         // Swap with the parent while smaller
  {
    while (index > 0)
    {
      const std::size_t parent {(index - 1) / 2};
      if (!m_less(m_data[index], m_data[parent]))
        break;
      std::swap(m_data[index], m_data[parent]);
      index = parent;
    }
  }

  void siftDown(std::size_t index)       // Swap with the smaller child while larger
  {
    const std::size_t count {m_data.size()};
    while (true)
    {
      const std::size_t left {2 * index + 1};
      const std::size_t right {2 * index + 2};
      std::size_t smallest {index};

      if (left < count && m_less(m_data[left], m_data[smallest]))
        smallest = left;
      if (right < count && m_less(m_data[right], m_data[smallest]))
        smallest = right;

      if (smallest == index)             // Both children are larger (or absent)
        break;
      std::swap(m_data[index], m_data[smallest]);
      index = smallest;
    }
  }

  std::vector<T> m_data;                 // The heap, stored level by level
  Less m_less;                           // Comparison function object
};

// Returns the k largest items, largest first, in O(n log k).
// The heap holds the best k items found so far; its top is the worst of them.
// A function template with a comparator parameter (Ch 10, Ch 19).
template <typename T, typename Less = std::less<T>>
std::vector<T> top_k(const std::vector<T>& items, std::size_t k, Less less = Less{})
{
  std::vector<T> result;
  if (k == 0 || items.empty())
    return result;

  MinHeap<T, Less> heap {less};
  for (const auto& item : items)         // Range-based for loop (Ch 5)
  {
    if (heap.size() < k)
    {
      heap.push(item);
    }
    else if (less(heap.top(), item))     // New item beats the worst of the top k
    {
      heap.pop();
      heap.push(item);
    }
  }

  while (!heap.empty())                  // Pops come out smallest first...
    result.push_back(heap.pop());
  std::reverse(result.begin(), result.end());   // ...so reverse them (Ch 20)
  return result;
}
