// src/memory/context_builder.cpp
// Chooses which messages to send to the model (spec §4.4).
//
// C++ techniques, following Beginning C++20 (Horton & Van Weert):
//   - std::vector and indexed for loops (Ch 5)
//   - std::pair, which compares its first member, then its second (Ch 20)
//   - the MinHeap class template from util/min_heap.h (Ch 17)

#include "memory/context_builder.h"
#include "util/min_heap.h"

#include <utility>
#include <vector>

ContextPlan select_context(const std::vector<ContextItem>& items,
                           std::size_t budget, std::size_t keep_recent)
{
  const std::size_t count {items.size()};

  std::size_t total {};
  for (const auto& item : items)
    total += item.tokens;

  std::vector<bool> keep(count, true);           // Start by keeping everything

  if (total > budget)
  {
    // The last keep_recent items are protected. Compare before subtracting:
    // size_t is unsigned, so count - keep_recent could wrap around.
    std::size_t firstRecent {};
    if (keep_recent < count)
      firstRecent = count - keep_recent;

    // Every droppable item goes into a min-heap of (drop rank, index): the
    // lowest rank comes out first, and the oldest index among equal ranks.
    MinHeap<std::pair<int, std::size_t>> heap;
    for (std::size_t i {}; i < firstRecent; ++i)
    {
      const bool isProtected {items[i].role == Role::System || items[i].pinned};
      if (!isProtected)
        heap.push(std::make_pair(drop_rank(items[i].role), i));
    }

    while (total > budget && !heap.empty())      // Drop until it fits
    {
      const std::size_t index {heap.pop().second};
      keep[index] = false;
      total -= items[index].tokens;
    }
  }

  ContextPlan plan;
  for (std::size_t i {}; i < count; ++i)
  {
    if (keep[i])
      plan.keep.push_back(i);
  }
  plan.total_tokens = total;
  plan.over_budget = total > budget;
  return plan;
}
