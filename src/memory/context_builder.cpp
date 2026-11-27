#include "memory/context_builder.h"
#include "util/min_heap.h"

#include <utility>
#include <vector>

ContextPlan select_context(const std::vector<ContextItem>& items,
                           std::size_t budget, std::size_t keep_recent) {
    ContextPlan plan;
    for (const auto& item : items) plan.total_tokens += item.tokens;

    std::vector<bool> keep(items.size(), true);
    if (plan.total_tokens > budget) {
        MinHeap<std::pair<int, std::size_t>> candidates;
        const std::size_t recent_start = keep_recent >= items.size() ? 0 : items.size() - keep_recent;
        for (std::size_t i = 0; i < items.size(); ++i) {
            const bool protected_item = items[i].role == Role::System || items[i].pinned || i >= recent_start;
            if (!protected_item) candidates.push({drop_rank(items[i].role), i});
        }
        while (!candidates.empty() && plan.total_tokens > budget) {
            const auto next = candidates.pop();
            keep[next.second] = false;
            plan.total_tokens -= items[next.second].tokens;
        }
    }
    for (std::size_t i = 0; i < items.size(); ++i)
        if (keep[i]) plan.keep.push_back(i);
    plan.over_budget = plan.total_tokens > budget;
    return plan;
}
