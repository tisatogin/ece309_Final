// src/memory/memory_index.cpp
// A binary search tree of memory records, keyed by id (spec §4.3).
//
// C++ techniques, following Beginning C++20 (Horton & Van Weert):
//   - nested Node class and new/delete, as in the Stack<T> template (Ch 17)
//   - recursive functions for whole-tree work: delete, height, in-order (Ch 8)
//   - a while loop that walks node pointers, like walking the Truckload
//     list in Ch 12 (used for insert and find, so a deep tree is no problem)
//   - std::function for the visitor callback (Ch 19)
// The BST algorithms (three removal cases, in-order successor) are from
// lecture, weeks 10-11.

#include "memory/memory_index.h"

MemoryIndex::~MemoryIndex()
{
  deleteTree(m_root);
}

// Post-order: delete both subtrees, then the node itself
void MemoryIndex::deleteTree(Node* node)
{
  if (!node)
    return;
  deleteTree(node->m_left);
  deleteTree(node->m_right);
  delete node;
}

bool MemoryIndex::insert(MemoryRecord rec)
{
  if (!m_root)                                 // Empty tree
  {
    m_root = new Node{rec};
    ++m_count;
    return true;
  }

  Node* current {m_root};
  while (true)                                 // Walk down to the empty spot
  {
    if (rec.id == current->m_record.id)
      return false;                            // Duplicate id: change nothing

    if (rec.id < current->m_record.id)
    {
      if (!current->m_left)
      {
        current->m_left = new Node{rec};
        break;
      }
      current = current->m_left;
    }
    else
    {
      if (!current->m_right)
      {
        current->m_right = new Node{rec};
        break;
      }
      current = current->m_right;
    }
  }
  ++m_count;
  return true;
}

const MemoryRecord* MemoryIndex::find(std::uint64_t id) const
{
  const Node* current {m_root};
  while (current)
  {
    if (id == current->m_record.id)
      return &current->m_record;
    current = (id < current->m_record.id) ? current->m_left : current->m_right;
  }
  return nullptr;                              // Not in the tree
}

// The node with the smallest id in a subtree: keep going left
MemoryIndex::Node* MemoryIndex::leftmost(Node* node)
{
  while (node->m_left)
    node = node->m_left;
  return node;
}

// Removes id from the subtree rooted at node and returns the subtree's new
// root, so the caller can reconnect it. Sets removed to true if id was found.
MemoryIndex::Node* MemoryIndex::removeFrom(Node* node, std::uint64_t id, bool& removed)
{
  if (!node)
    return nullptr;                            // id is not in this subtree

  if (id < node->m_record.id)
  {
    node->m_left = removeFrom(node->m_left, id, removed);
    return node;
  }
  if (id > node->m_record.id)
  {
    node->m_right = removeFrom(node->m_right, id, removed);
    return node;
  }

  removed = true;                              // Found it

  // Leaf or one child: the child (possibly nullptr) takes the node's place
  if (!node->m_left)
  {
    Node* child {node->m_right};
    delete node;
    return child;
  }
  if (!node->m_right)
  {
    Node* child {node->m_left};
    delete node;
    return child;
  }

  // Two children: copy in the in-order successor, then remove the successor
  // from the right subtree. It has no left child, so that removal is one of
  // the simple cases above, and its right child is kept.
  Node* successor {leftmost(node->m_right)};
  node->m_record = successor->m_record;
  bool ignored {};
  node->m_right = removeFrom(node->m_right, successor->m_record.id, ignored);
  return node;
}

bool MemoryIndex::remove(std::uint64_t id)
{
  bool removed {};
  m_root = removeFrom(m_root, id, removed);
  if (removed)
    --m_count;
  return removed;
}

std::size_t MemoryIndex::size() const noexcept { return m_count; }

// Nodes on the longest path down from node (0 for an empty subtree)
std::size_t MemoryIndex::heightOf(const Node* node)
{
  if (!node)
    return 0;
  const std::size_t leftHeight {heightOf(node->m_left)};
  const std::size_t rightHeight {heightOf(node->m_right)};
  return 1 + (leftHeight > rightHeight ? leftHeight : rightHeight);
}

std::size_t MemoryIndex::height() const
{
  return heightOf(m_root);
}

// Left subtree, this node, right subtree: ascending ids
void MemoryIndex::visitInOrder(const Node* node,
                               const std::function<void(const MemoryRecord&)>& fn)
{
  if (!node)
    return;
  visitInOrder(node->m_left, fn);
  fn(node->m_record);
  visitInOrder(node->m_right, fn);
}

void MemoryIndex::for_each_in_order(const std::function<void(const MemoryRecord&)>& fn) const
{
  visitInOrder(m_root, fn);
}

void MemoryIndex::clear()
{
  deleteTree(m_root);
  m_root = nullptr;
  m_count = 0;
}
