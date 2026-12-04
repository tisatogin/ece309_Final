// src/skills/skill_index.cpp
// An inverted index: word -> the documents that contain it (spec §6.3).
//
// C++ techniques, following Beginning C++20 (Horton & Van Weert):
//   - std::unordered_map and std::vector (Ch 20)
//   - std::string_view parameters (Ch 7)
//   - a lambda expression as the comparison function (Ch 19)
//   - the top_k() function template from util/min_heap.h (Ch 10)

#include "skills/skill_index.h"
#include "util/min_heap.h"
#include "util/text.h"

#include <utility>

void SkillIndex::add(std::size_t doc_id, std::string_view text)
{
  // unique_tokens() lists each word once, so a document is posted once per word
  for (const auto& word : unique_tokens(text))
    postings_[word].push_back(doc_id);
}

const std::vector<std::size_t>* SkillIndex::postings(std::string_view word) const
{
  auto found {postings_.find(std::string{word})};
  if (found == postings_.end())
    return nullptr;
  return &found->second;
}

std::size_t SkillIndex::word_count() const noexcept { return postings_.size(); }

std::vector<std::size_t> SkillIndex::search(std::string_view query, std::size_t k) const
{
  std::vector<std::size_t> result;
  if (k == 0)
    return result;

  // score[doc] = how many distinct query words the document contains.
  // Only the posting lists of the query's words are visited.
  std::unordered_map<std::size_t, std::size_t> score;
  for (const auto& word : unique_tokens(query))
  {
    auto found {postings_.find(word)};
    if (found != postings_.end())
    {
      for (std::size_t doc : found->second)
        ++score[doc];
    }
  }

  std::vector<std::pair<std::size_t, std::size_t>> candidates;   // (score, doc id)
  for (const auto& entry : score)
    candidates.push_back(std::make_pair(entry.second, entry.first));

  // "a is a worse match than b": lower score, or equal score and larger id
  auto worse {[](const std::pair<std::size_t, std::size_t>& a,
                 const std::pair<std::size_t, std::size_t>& b)
  {
    if (a.first != b.first)
      return a.first < b.first;
    return a.second > b.second;
  }};

  for (const auto& entry : top_k(candidates, k, worse))
    result.push_back(entry.second);
  return result;
}
