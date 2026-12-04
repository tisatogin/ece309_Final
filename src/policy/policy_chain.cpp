// src/policy/policy_chain.cpp
// A chain of policies that is itself a policy: the composite pattern (spec §5.3).
//
// C++ techniques, following Beginning C++20 (Horton & Van Weert):
//   - polymorphism: calling evaluate() through base-class pointers (Ch 15)
//   - std::unique_ptr to own the children (Ch 6)
//   - std::move, because a unique_ptr cannot be copied (Ch 18)

#include "policy/policy_chain.h"

#include <utility>

bool PolicyChain::add(std::unique_ptr<Policy> child)
{
  if (!child)
    return false;
  m_children.push_back(std::move(child));
  return true;
}

std::size_t PolicyChain::size() const noexcept { return m_children.size(); }

Decision PolicyChain::evaluate(const CommandRequest& req)
{
  if (m_children.empty())                      // No rules: deny by default
    return Decision::deny("empty policy chain denies by default", name());

  bool foundAsk {};
  Decision firstAsk;

  for (const auto& child : m_children)         // const auto&: never copy a unique_ptr
  {
    Decision decision {child->evaluate(req)};  // Virtual call: each child decides

    if (decision.kind == Decision::Kind::Deny)
      return decision;                         // Stop here: later children are skipped

    if (decision.kind == Decision::Kind::Ask && !foundAsk)
    {
      firstAsk = decision;                     // Keep only the FIRST Ask
      foundAsk = true;
    }
  }

  if (foundAsk)
    return firstAsk;
  return Decision::allow("every policy allowed it", name());
}
