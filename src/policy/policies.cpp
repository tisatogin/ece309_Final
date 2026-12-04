// src/policy/policies.cpp
// The four command policies (spec §5.2).
//
// C++ techniques, following Beginning C++20 (Horton & Van Weert):
//   - classes derived from an abstract base, overriding its virtual
//     functions (Ch 14 inheritance, Ch 15 polymorphism)
//   - member initializer lists in constructors (Ch 12)
//   - std::string::find() compared with std::string::npos (Ch 7)
//   - std::unordered_set and std::queue containers (Ch 20)

#include "policy/policies.h"

#include <utility>

// ---- AllowlistPolicy: only listed programs may run ----

AllowlistPolicy::AllowlistPolicy(const std::vector<std::string>& programs)
  : m_programs{programs.begin(), programs.end()}
{}

Decision AllowlistPolicy::evaluate(const CommandRequest& req)
{
  if (m_programs.count(req.program) > 0)
    return Decision::allow("'" + req.program + "' is on the allowlist", name());
  return Decision::deny("'" + req.program + "' is not on the allowlist", name());
}

// ---- ArgumentPatternPolicy: forbidden text anywhere in the command ----

ArgumentPatternPolicy::ArgumentPatternPolicy(std::vector<std::string> patterns)
  : m_patterns{std::move(patterns)}
{}

Decision ArgumentPatternPolicy::evaluate(const CommandRequest& req)
{
  const std::string line {req.command_line()};
  for (const auto& pattern : m_patterns)
  {
    if (pattern.empty())                       // Every string contains "": skip it
      continue;
    if (line.find(pattern) != std::string::npos)
      return Decision::deny("command contains forbidden pattern \"" + pattern + "\"", name());
  }
  return Decision::allow("no forbidden pattern", name());
}

// ---- ConfirmPolicy: listed programs need a yes from the user ----

ConfirmPolicy::ConfirmPolicy(const std::vector<std::string>& programs)
  : m_programs{programs.begin(), programs.end()}
{}

Decision ConfirmPolicy::evaluate(const CommandRequest& req)
{
  if (m_programs.count(req.program) > 0)
    return Decision::ask("'" + req.program + "' needs confirmation", name());
  return Decision::allow("no confirmation needed", name());
}

// ---- RateLimitPolicy: at most m_max allowed requests per sliding window ----

RateLimitPolicy::RateLimitPolicy(std::size_t max_commands, double window_seconds, const Clock& clock)
  : m_max{max_commands}, m_window{window_seconds}, m_clock{clock}
{}

Decision RateLimitPolicy::evaluate(const CommandRequest&)
{
  const double now {m_clock.now_seconds()};

  // Forget times that have left the window. A time exactly m_window
  // seconds old no longer counts.
  while (!m_times.empty() && now - m_times.front() >= m_window)
    m_times.pop();

  if (m_times.size() >= m_max)                 // At the limit: deny, don't record
    return Decision::deny("rate limit: " + std::to_string(m_max) + " commands per "
                          + std::to_string(m_window) + " s", name());

  m_times.push(now);                           // Allowed: remember when
  return Decision::allow("within rate limit", name());
}

std::size_t RateLimitPolicy::tracked() const noexcept { return m_times.size(); }
