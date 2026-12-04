// src/skills/dep_graph.cpp
// A directed graph of skills (spec §6.2).
// An edge from -> to means "from requires to", so to must be loaded first.
//
// C++ techniques, following Beginning C++20 (Horton & Van Weert):
//   - std::unordered_map, std::vector, std::queue and std::sort (Ch 20)
//   - a recursive function for the depth-first search (Ch 8)
//   - a scoped enumeration for the three colors (Ch 3)
//   - passing containers by reference so the recursion shares them (Ch 8)
// DFS with three colors and BFS are from lecture, weeks 12 and 14.

#include "skills/dep_graph.h"

#include <algorithm>
#include <queue>

bool DepGraph::add_node(const std::string& name)
{
  if (has_node(name))
    return false;
  m_requires[name] = std::vector<std::string>{};
  return true;
}

bool DepGraph::add_edge(const std::string& from, const std::string& to)
{
  if (!has_node(from))
    return false;

  std::vector<std::string>& requirements {m_requires[from]};
  if (std::find(requirements.begin(), requirements.end(), to) != requirements.end())
    return false;                              // The edge already exists

  requirements.push_back(to);
  m_requiredBy[to].push_back(from);            // Reversed edge, used by dependents()
  return true;
}

bool DepGraph::has_node(const std::string& name) const
{
  return m_requires.find(name) != m_requires.end();
}

std::size_t DepGraph::node_count() const noexcept { return m_requires.size(); }

const std::vector<std::string>& DepGraph::requirements(const std::string& name) const
{
  static const std::vector<std::string> none;
  auto found {m_requires.find(name)};
  return found == m_requires.end() ? none : found->second;
}

// Depth-first visit of node and everything it requires. Returns false at the
// first problem and stores the message in error.
bool DepGraph::visit(const std::string& node,
                     std::unordered_map<std::string, Color>& colors,
                     std::vector<std::string>& path,
                     std::vector<std::string>& order,
                     std::string& error) const
{
  colors[node] = Color::Gray;                  // On the current path
  path.push_back(node);

  for (const auto& required : requirements(node))
  {
    // 1. The requirement does not exist
    if (!has_node(required))
    {
      error = "missing: " + required + " (required by " + node + ")";
      return false;
    }

    // Anything not yet in the map is white (not visited)
    auto found {colors.find(required)};
    const Color color {found == colors.end() ? Color::White : found->second};

    // 2. Gray: it is on our current path, so we have found a cycle
    if (color == Color::Gray)
    {
      std::size_t start {};
      while (path[start] != required)          // Where the cycle begins
        ++start;
      error = "cycle: ";
      for (std::size_t i {start}; i < path.size(); ++i)
        error += path[i] + " -> ";
      error += required;
      return false;
    }

    // 3. White: visit it now
    if (color == Color::White && !visit(required, colors, path, order, error))
      return false;

    // 4. Black: already finished (e.g. a diamond), so skip it
  }

  colors[node] = Color::Black;                 // Finished
  path.pop_back();                             // No longer on the path
  order.push_back(node);                       // Post-order: after its requirements
  return true;
}

bool DepGraph::order_from(const std::string& root, std::vector<std::string>* out,
                          std::string* error) const
{
  if (!has_node(root))
  {
    *error = "unknown: " + root;
    return false;
  }

  std::unordered_map<std::string, Color> colors;
  std::vector<std::string> path;
  std::vector<std::string> order;
  std::string message;

  if (!visit(root, colors, path, order, message))
  {
    *error = message;
    return false;
  }
  *out = order;
  return true;
}

// Breadth-first search over the reversed edges: every skill that needs name,
// directly or indirectly, nearest first, then alphabetical.
std::vector<std::string> DepGraph::dependents(const std::string& name) const
{
  std::unordered_map<std::string, std::size_t> distance;   // Also the visited set
  std::queue<std::string> waiting;                         // First in, first out (Ch 20)
  std::vector<std::pair<std::size_t, std::string>> found;  // (distance, name)

  distance[name] = 0;
  waiting.push(name);

  while (!waiting.empty())
  {
    const std::string current {waiting.front()};
    waiting.pop();

    auto needers {m_requiredBy.find(current)};
    if (needers == m_requiredBy.end())
      continue;                                // Nothing requires this skill

    for (const auto& needer : needers->second)
    {
      if (distance.find(needer) == distance.end())         // Not seen yet
      {
        distance[needer] = distance[current] + 1;
        found.push_back(std::make_pair(distance[needer], needer));
        waiting.push(needer);
      }
    }
  }

  std::sort(found.begin(), found.end());       // By distance, then by name

  std::vector<std::string> result;
  for (const auto& entry : found)
    result.push_back(entry.second);
  return result;
}
