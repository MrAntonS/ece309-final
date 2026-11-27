#include "skills/skill_index.h"
#include "util/min_heap.h"
#include "util/text.h"

#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

void SkillIndex::add(std::size_t doc_id, std::string_view text) {
    for (const std::string& token : unique_tokens(text))
        postings_[token].push_back(doc_id);
}

const std::vector<std::size_t>* SkillIndex::postings(std::string_view word) const {
    auto it = postings_.find(std::string(word));
    return it == postings_.end() ? nullptr : &it->second;
}

std::size_t SkillIndex::word_count() const noexcept { return postings_.size(); }

std::vector<std::size_t> SkillIndex::search(std::string_view query, std::size_t k) const {
    if (k == 0) return {};
    std::unordered_map<std::size_t, std::size_t> scores;
    for (const std::string& word : unique_tokens(query)) {
        const auto* hits = postings(word);
        if (hits == nullptr) continue;
        for (std::size_t id : *hits) ++scores[id];
    }

    using Ranked = std::pair<std::size_t, std::size_t>;
    std::vector<Ranked> ranked;
    ranked.reserve(scores.size());
    for (const auto& entry : scores) ranked.emplace_back(entry.second, entry.first);
    const auto worse = [](const Ranked& a, const Ranked& b) {
        return a.first != b.first ? a.first < b.first : a.second > b.second;
    };
    std::vector<std::size_t> result;
    for (const Ranked& hit : top_k(ranked, k, worse)) result.push_back(hit.second);
    return result;
}
