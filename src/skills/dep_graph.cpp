#include "skills/dep_graph.h"

#include <algorithm>
#include <functional>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

bool DepGraph::add_node(const std::string& name) {
    return requires_.emplace(name, std::vector<std::string>{}).second;
}

bool DepGraph::add_edge(const std::string& from, const std::string& to) {
    auto it = requires_.find(from);
    if (it == requires_.end()) return false;
    auto& dependencies = it->second;
    if (std::find(dependencies.begin(), dependencies.end(), to) != dependencies.end()) return false;
    dependencies.push_back(to);
    required_by_[to].push_back(from);
    return true;
}

bool DepGraph::has_node(const std::string& name) const {
    return requires_.find(name) != requires_.end();
}

std::size_t DepGraph::node_count() const noexcept { return requires_.size(); }

const std::vector<std::string>& DepGraph::requirements(const std::string& name) const {
    static const std::vector<std::string> kEmpty;
    const auto it = requires_.find(name);
    return it == requires_.end() ? kEmpty : it->second;
}

bool DepGraph::order_from(const std::string& root, std::vector<std::string>* out,
                          std::string* error) const {
    out->clear();
    if (!has_node(root)) {
        *error = "unknown: " + root;
        return false;
    }

    std::unordered_map<std::string, int> color;
    std::vector<std::string> path;
    std::function<bool(const std::string&)> visit = [&](const std::string& node) -> bool {
        color[node] = 1;
        path.push_back(node);
        for (const std::string& dependency : requirements(node)) {
            if (!has_node(dependency)) {
                *error = "missing: " + dependency + " (required by " + node + ")";
                return false;
            }
            const auto color_it = color.find(dependency);
            const int state = color_it == color.end() ? 0 : color_it->second;
            if (state == 1) {
                const auto start = std::find(path.begin(), path.end(), dependency);
                *error = "cycle: ";
                for (auto it = start; it != path.end(); ++it) {
                    if (it != start) *error += " -> ";
                    *error += *it;
                }
                *error += " -> " + dependency;
                return false;
            }
            if (state == 0 && !visit(dependency)) return false;
        }
        path.pop_back();
        color[node] = 2;
        out->push_back(node);
        return true;
    };
    return visit(root);
}

std::vector<std::string> DepGraph::dependents(const std::string& name) const {
    std::unordered_set<std::string> seen{name};
    std::vector<std::string> level{name};
    std::vector<std::string> result;
    while (!level.empty()) {
        std::vector<std::string> next;
        for (const std::string& node : level) {
            const auto it = required_by_.find(node);
            if (it == required_by_.end()) continue;
            for (const std::string& dependent : it->second) {
                if (seen.insert(dependent).second) next.push_back(dependent);
            }
        }
        std::sort(next.begin(), next.end());
        result.insert(result.end(), next.begin(), next.end());
        level = std::move(next);
    }
    return result;
}
