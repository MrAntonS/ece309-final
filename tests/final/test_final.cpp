
#include "../mini_test.h"
#include "../test_helpers.h"

#include "memory/context_builder.h"
#include "memory/memory_index.h"
#include "memory/memory_store.h"
#include "policy/policies.h"
#include "policy/policy_chain.h"
#include "skills/dep_graph.h"
#include "skills/skill_catalog.h"
#include "skills/skill_index.h"
#include "util/lru_cache.h"
#include "util/min_heap.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <map>
#include <numeric>
#include <unordered_set>
#include <random>
#include <stdexcept>
#include <memory>
#include <string>
#include <utility>
#include <vector>

TEST(heap_pops_in_order) {
    MinHeap<int> h;
    for (int x : {5, 1, 4, 1, 3}) h.push(x);
    CHECK_EQ(h.size(), std::size_t{5});
    CHECK_EQ(h.top(), 1);
    std::vector<int> got;
    while (!h.empty()) got.push_back(h.pop());
    CHECK_EQ(got, (std::vector<int>{1, 1, 3, 4, 5}));
}

TEST(lru_evicts_least_recently_used) {
    LruCache<std::string, int> c(2);
    c.put("a", 1);
    c.put("b", 2);
    REQUIRE(c.get("a") != nullptr);
    c.put("c", 3);
    CHECK(c.contains("a"));
    CHECK(!c.contains("b"));
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"c", "a"}));
    CHECK_EQ(c.stats().evictions, std::size_t{1});
}

TEST(bst_remove_two_children) {
    MemoryIndex t;
    for (std::uint64_t id : {50, 30, 70, 60, 80}) REQUIRE(t.insert(MemoryRecord{id, "m" + std::to_string(id)}));
    REQUIRE(t.remove(70));
    std::vector<std::uint64_t> ids;
    t.for_each_in_order([&](const MemoryRecord& r) { ids.push_back(r.id); });
    CHECK_EQ(ids, (std::vector<std::uint64_t>{30, 50, 60, 80}));
    CHECK(t.find(70) == nullptr);
    REQUIRE(t.find(80) != nullptr);
    CHECK_EQ(t.find(80)->text, std::string("m80"));
    CHECK_EQ(t.size(), std::size_t{4});
}

TEST(ctx_spec_example) {
    std::vector<ContextItem> items{
        {Role::System, 10, false},
        {Role::User, 10, false},
        {Role::Assistant, 10, false},
        {Role::Tool, 10, false},
        {Role::Assistant, 10, false},
        {Role::Tool, 10, false},
        {Role::User, 10, false},
        {Role::Assistant, 10, false}};
    ContextPlan p = select_context(items, 50, 2);
    CHECK_EQ(p.keep, (std::vector<std::size_t>{0, 1, 4, 6, 7}));
    CHECK_EQ(p.total_tokens, std::size_t{50});
    CHECK(!p.over_budget);
}

TEST(pol_rate_limit_window_boundary) {
    ManualClock clock(100);
    RateLimitPolicy p(2, 10.0, clock);
    CommandRequest req;
    req.program = "ls";
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);
    clock.advance(1);
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);
    clock.advance(1);
    CHECK(p.evaluate(req).kind == Decision::Kind::Deny);
    clock.advance(8);
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);
    CHECK(p.tracked() <= 2u);
}

TEST(pol_chain_first_deny_stops_first_ask_wins) {
    auto ask1 = std::make_unique<FixedPolicy>(Decision::Kind::Ask, "ask1");
    auto ask2 = std::make_unique<FixedPolicy>(Decision::Kind::Ask, "ask2");
    PolicyChain chain;
    REQUIRE(chain.add(std::make_unique<FixedPolicy>(Decision::Kind::Allow, "ok")));
    REQUIRE(chain.add(std::move(ask1)));
    REQUIRE(chain.add(std::move(ask2)));
    CommandRequest req;
    req.program = "git";
    Decision d = chain.evaluate(req);
    CHECK(d.kind == Decision::Kind::Ask);
    CHECK_EQ(d.policy, std::string("ask1"));

    auto deny = std::make_unique<FixedPolicy>(Decision::Kind::Deny, "no");
    auto after = std::make_unique<FixedPolicy>(Decision::Kind::Allow, "after");
    FixedPolicy* after_ptr = after.get();
    REQUIRE(chain.add(std::move(deny)));
    REQUIRE(chain.add(std::move(after)));
    d = chain.evaluate(req);
    CHECK(d.kind == Decision::Kind::Deny);
    CHECK_EQ(d.policy, std::string("no"));
    CHECK_EQ(after_ptr->calls, 0);
}

TEST(graph_order_and_cycle_message) {
    DepGraph g;
    for (const char* n : {"a", "b", "c", "d"}) g.add_node(n);
    g.add_edge("a", "b");
    g.add_edge("a", "c");
    g.add_edge("b", "d");
    g.add_edge("c", "d");
    std::vector<std::string> order;
    std::string error;
    REQUIRE(g.order_from("a", &order, &error));
    CHECK_EQ(order, (std::vector<std::string>{"d", "b", "c", "a"}));

    g.add_edge("c", "a");
    CHECK(!g.order_from("a", &order, &error));
    CHECK_EQ(error, std::string("cycle: a -> c -> a"));
}

TEST(index_ranking_and_ties) {
    SkillIndex ix;
    ix.add(0, "format numbers");
    ix.add(1, "csv report with table and numbers");
    ix.add(2, "table format");
    ix.add(3, "unrelated");
    CHECK_EQ(ix.search("csv table numbers", 10), (std::vector<std::size_t>{1, 0, 2}));
    CHECK_EQ(ix.search("format table", 1), (std::vector<std::size_t>{2}));
    REQUIRE(ix.postings("numbers") != nullptr);
    CHECK_EQ(*ix.postings("numbers"), (std::vector<std::size_t>{0, 1}));
}

TEST(heap_empty_and_clear) {
    MinHeap<int> h;
    CHECK(h.empty());
    CHECK_THROWS(h.top(), std::out_of_range);
    CHECK_THROWS(h.pop(), std::out_of_range);
    h.push(4);
    h.push(2);
    CHECK_EQ(h.top(), 2);
    h.clear();
    CHECK(h.empty());
    CHECK_EQ(h.size(), std::size_t{0});
    CHECK_THROWS(h.top(), std::out_of_range);
}

TEST(heap_custom_comparator) {
    MinHeap<int, std::greater<int>> h(std::greater<int>{});
    for (int x : {2, 8, 5, 8, 1}) h.push(x);
    std::vector<int> got;
    while (!h.empty()) got.push_back(h.pop());
    CHECK_EQ(got, (std::vector<int>{8, 8, 5, 2, 1}));
}

TEST(heap_top_k_boundaries_and_duplicates) {
    const std::vector<int> data{5, 1, 9, 9, 3, 7};
    CHECK_EQ(top_k(data, 0), (std::vector<int>{}));
    CHECK_EQ(top_k(data, 2), (std::vector<int>{9, 9}));
    CHECK_EQ(top_k(data, data.size()), (std::vector<int>{9, 9, 7, 5, 3, 1}));
    CHECK_EQ(top_k(data, 100), (std::vector<int>{9, 9, 7, 5, 3, 1}));
    CHECK_EQ(top_k(std::vector<int>{}, 3), (std::vector<int>{}));
}

TEST(heap_top_k_lambda_without_operator_less) {
    struct Item { int rank; int id; };
    auto less = [](const Item& a, const Item& b) { return a.rank < b.rank; };
    std::vector<Item> data{{10, 1}, {50, 2}, {20, 3}, {30, 4}};
    const auto selected = top_k(data, 2, less);
    REQUIRE(selected.size() == 2);
    CHECK_EQ(selected[0].id, 2);
    CHECK_EQ(selected[1].id, 4);
}

TEST(heap_random_agrees_with_sort) {
    std::mt19937 rng(309);
    std::uniform_int_distribution<int> distribution(-1000, 1000);
    std::vector<int> values(3000);
    for (auto& x : values) x = distribution(rng);
    std::vector<int> ordered = values;
    std::sort(ordered.begin(), ordered.end(), std::greater<int>{});
    for (std::size_t k : {std::size_t{1}, std::size_t{3}, std::size_t{10},
                          std::size_t{500}, values.size()}) {
        auto actual = top_k(values, k);
        CHECK_EQ(actual, (std::vector<int>(ordered.begin(), ordered.begin() + k)));
    }
}

TEST(heap_top_k_benchmark) {
    using clock = std::chrono::steady_clock;
    std::mt19937 rng(309);
    std::vector<int> values(100000);
    for (int& x : values) x = static_cast<int>(rng());
    const auto begin_topk = clock::now();
    const auto selected = top_k(values, 10);
    const auto end_topk = clock::now();
    auto sorted = values;
    const auto begin_sort = clock::now();
    std::sort(sorted.begin(), sorted.end(), std::greater<int>{});
    const auto end_sort = clock::now();
    REQUIRE(selected.size() == 10);
    CHECK_EQ(selected, (std::vector<int>(sorted.begin(), sorted.begin() + 10)));
    const auto topk_ms = std::chrono::duration<double, std::milli>(end_topk - begin_topk).count();
    const auto sort_ms = std::chrono::duration<double, std::milli>(end_sort - begin_sort).count();
    std::printf("    top_k (100000, k=10): %.3f ms | full sort: %.3f ms\n", topk_ms, sort_ms);
}

TEST(lru_zero_and_one_capacity) {
    LruCache<int, std::string> none(0);
    none.put(1, "one");
    CHECK_EQ(none.size(), std::size_t{0});
    CHECK(none.get(1) == nullptr);
    CHECK_EQ(none.stats().misses, std::size_t{1});
    CHECK_EQ(none.stats().evictions, std::size_t{0});

    LruCache<int, std::string> one(1);
    one.put(7, "seven");
    REQUIRE(one.get(7) != nullptr);
    CHECK_EQ(*one.get(7), std::string("seven"));
    one.put(9, "nine");
    CHECK(!one.contains(7));
    CHECK_EQ(*one.get(9), std::string("nine"));
    CHECK_EQ(one.stats().evictions, std::size_t{1});
}

TEST(lru_update_stats_and_contains) {
    LruCache<std::string, int> cache(3);
    cache.put("a", 1);
    cache.put("b", 2);
    cache.put("a", 42);
    CHECK_EQ(cache.keys_mru_to_lru(), (std::vector<std::string>{"a", "b"}));
    CHECK_EQ(cache.size(), std::size_t{2});
    CHECK(cache.contains("missing") == false);
    CHECK_EQ(cache.stats().hits, std::size_t{0});
    CHECK_EQ(cache.stats().misses, std::size_t{0});
    REQUIRE(cache.get("a") != nullptr);
    CHECK_EQ(*cache.get("a"), 42);
    CHECK(cache.get("missing") == nullptr);
    CHECK_EQ(cache.stats().hits, std::size_t{2});
    CHECK_EQ(cache.stats().misses, std::size_t{1});
    CHECK_EQ(cache.stats().evictions, std::size_t{0});
}

TEST(lru_erase_all_positions_and_clear_stats) {
    LruCache<int, int> cache(5);
    for (int i = 1; i <= 5; ++i) cache.put(i, i * 10);
    CHECK_EQ(cache.keys_mru_to_lru(), (std::vector<int>{5, 4, 3, 2, 1}));
    CHECK(cache.erase(5));
    CHECK_EQ(cache.keys_mru_to_lru(), (std::vector<int>{4, 3, 2, 1}));
    CHECK(cache.erase(2));
    CHECK_EQ(cache.keys_mru_to_lru(), (std::vector<int>{4, 3, 1}));
    CHECK(cache.erase(1));
    CHECK_EQ(cache.keys_mru_to_lru(), (std::vector<int>{4, 3}));
    CHECK(!cache.erase(1));
    CHECK(cache.get(100) == nullptr);
    cache.clear();
    CHECK_EQ(cache.size(), std::size_t{0});
    CHECK_EQ(cache.stats().misses, std::size_t{1});
    cache.put(42, 42);
    CHECK_EQ(cache.keys_mru_to_lru(), (std::vector<int>{42}));
}

TEST(lru_many_operations) {
    LruCache<int, int> cache(16);
    for (int i = 0; i < 20000; ++i) {
        cache.put(i % 25, i);
        if (i % 3 == 0) cache.get(i % 25);
        if (i % 11 == 0) cache.erase((i + 7) % 25);
        CHECK(cache.size() <= cache.capacity());
    }
    const auto keys = cache.keys_mru_to_lru();
    CHECK_EQ(keys.size(), cache.size());
    std::unordered_set<int> unique(keys.begin(), keys.end());
    CHECK_EQ(unique.size(), keys.size());
}

TEST(bst_duplicates_leaf_and_one_child) {
    MemoryIndex tree;
    CHECK(tree.insert({20, "root"}));
    CHECK(tree.insert({10, "left"}));
    CHECK(tree.insert({30, "right"}));
    CHECK(tree.insert({25, "middle"}));
    CHECK(!tree.insert({20, "should not replace"}));
    CHECK_EQ(tree.find(20)->text, std::string("root"));
    CHECK_EQ(tree.height(), std::size_t{3});
    CHECK(tree.remove(10));
    CHECK(tree.remove(30));
    CHECK_EQ(tree.find(25)->text, std::string("middle"));
    CHECK(tree.remove(20));
    CHECK_EQ(tree.size(), std::size_t{1});
    CHECK_EQ(tree.find(25)->text, std::string("middle"));
    CHECK(!tree.remove(99));
    CHECK(tree.remove(25));
    CHECK_EQ(tree.height(), std::size_t{0});
    CHECK_EQ(tree.size(), std::size_t{0});
}

TEST(bst_successor_with_right_child_and_root) {
    MemoryIndex tree;
    for (int id : {50, 25, 80, 60, 90, 70, 65}) REQUIRE(tree.insert({static_cast<std::uint64_t>(id), "value"}));
    CHECK(tree.remove(50));
    std::vector<std::uint64_t> ids;
    tree.for_each_in_order([&](const MemoryRecord& r) { ids.push_back(r.id); });
    CHECK_EQ(ids, (std::vector<std::uint64_t>{25, 60, 65, 70, 80, 90}));
    CHECK_EQ(tree.size(), std::size_t{6});
    tree.clear();
    CHECK_EQ(tree.size(), std::size_t{0});
    CHECK(tree.find(60) == nullptr);
    REQUIRE(tree.insert({1, "reused"}));
    CHECK_EQ(tree.height(), std::size_t{1});
}

TEST(bst_many_random_ops_match_map) {
    std::mt19937 rng(309);
    MemoryIndex tree;
    std::map<std::uint64_t, std::string> reference;
    for (int i = 0; i < 4000; ++i) {
        auto id = std::uint64_t(rng() % 400);
        if (rng() % 3 != 0) {
            const auto text = "r" + std::to_string(i);
            CHECK_EQ(tree.insert({id, text}), reference.emplace(id, text).second);
        } else {
            CHECK_EQ(tree.remove(id), reference.erase(id) != 0);
        }
        CHECK_EQ(tree.size(), reference.size());
        const auto* rec = tree.find(id);
        const auto it = reference.find(id);
        CHECK_EQ(rec != nullptr, it != reference.end());
        if (rec != nullptr && it != reference.end()) CHECK_EQ(rec->text, it->second);
    }
    std::vector<std::uint64_t> ids;
    tree.for_each_in_order([&](const MemoryRecord& r) { ids.push_back(r.id); });
    std::vector<std::uint64_t> expected;
    for (const auto& entry : reference) expected.push_back(entry.first);
    CHECK_EQ(ids, expected);
}

TEST(bst_sequential_and_shuffled_heights) {
    MemoryIndex sequential, shuffled;
    std::vector<int> ids(1000);
    std::iota(ids.begin(), ids.end(), 1);
    for (const int id : ids) REQUIRE(sequential.insert({static_cast<std::uint64_t>(id), "s"}));
    std::mt19937 rng(309);
    std::shuffle(ids.begin(), ids.end(), rng);
    for (const int id : ids) REQUIRE(shuffled.insert({static_cast<std::uint64_t>(id), "s"}));
    CHECK_EQ(sequential.height(), std::size_t{1000});
    CHECK(shuffled.height() < 100);
    std::printf("    BST height after 1000 sequential inserts: %zu | shuffled: %zu\n",
                sequential.height(), shuffled.height());
}

TEST(ctx_protects_system_pinned_recent) {
    std::vector<ContextItem> items{
        {Role::System, 10, false}, {Role::User, 10, false},
        {Role::Tool, 10, true}, {Role::Tool, 10, false},
        {Role::Assistant, 10, false}, {Role::User, 10, false}
    };
    const auto plan = select_context(items, 35, 1);
    CHECK_EQ(plan.keep, (std::vector<std::size_t>{0, 2, 5}));
    CHECK_EQ(plan.total_tokens, std::size_t{30});
    CHECK(!plan.over_budget); 
}

TEST(ctx_fits_and_all_protected_overflow) {
    std::vector<ContextItem> items{{Role::System, 11, false}, {Role::Tool, 6, true},
                                   {Role::User, 8, false}};
    CHECK_EQ(select_context(items, 25, 0).keep,
             (std::vector<std::size_t>{0, 1, 2}));
    auto p = select_context(items, 5, 5);
    CHECK_EQ(p.keep, (std::vector<std::size_t>{0, 1, 2}));
    CHECK(p.over_budget);
    CHECK_EQ(p.total_tokens, std::size_t{25});
    p = select_context(items, 0, 0);
    CHECK_EQ(p.keep, (std::vector<std::size_t>{0, 1}));
    CHECK_EQ(p.total_tokens, std::size_t{17});
    CHECK(p.over_budget);
}

TEST(ctx_oldest_and_tools_first) {
    std::vector<ContextItem> items{{Role::User, 1, false}, {Role::Tool, 1, false},
                                   {Role::Tool, 1, false}, {Role::Assistant, 1, false},
                                   {Role::Assistant, 1, false}, {Role::User, 1, false}};
    auto p = select_context(items, 3, 0);
    CHECK_EQ(p.keep, (std::vector<std::size_t>{0, 4, 5}));
    CHECK_EQ(p.total_tokens, std::size_t{3});
}

TEST(pol_individual_allowlist_patterns_confirm) {
    AllowlistPolicy allowlist({"ls", "cat"});
    ArgumentPatternPolicy patterns({"", ";", "sudo", "rm -rf"});
    ConfirmPolicy confirm({"git", "make"});
    CommandRequest req{"ls", {"-la"}, "r1"};
    CHECK(allowlist.evaluate(req).kind == Decision::Kind::Allow);
    CHECK(patterns.evaluate(req).kind == Decision::Kind::Allow);
    CHECK(confirm.evaluate(req).kind == Decision::Kind::Allow);
    req.program = "rm";
    req.args = {"-rf", "/"};
    CHECK(allowlist.evaluate(req).kind == Decision::Kind::Deny);
    CHECK(patterns.evaluate(req).kind == Decision::Kind::Deny);
    req.program = "git";
    req.args = {"status"};
    CHECK(confirm.evaluate(req).kind == Decision::Kind::Ask);
    req.program = "echo";
    req.args = {"hello; echo no"};
    CHECK(patterns.evaluate(req).kind == Decision::Kind::Deny);
}

TEST(pol_zero_limit_and_bounded_queue) {
    ManualClock clock(100);
    RateLimitPolicy zero(0, 10.0, clock);
    RateLimitPolicy limited(2, 10.0, clock);
    CommandRequest cmd{"ls", {}, ""};
    CHECK(zero.evaluate(cmd).kind == Decision::Kind::Deny);
    CHECK_EQ(zero.tracked(), std::size_t{0});
    for (int i = 0; i < 1000; ++i) {
        limited.evaluate(cmd);
        CHECK(limited.tracked() <= 2);
        clock.advance(1);
    }
}

TEST(pol_nested_chain_and_empty_chain) {
    CommandRequest req{"git", {"status"}, "test"};
    PolicyChain outer;
    CHECK(outer.evaluate(req).kind == Decision::Kind::Deny);
    CHECK(!outer.add(nullptr));
    auto inner = std::make_unique<PolicyChain>();
    REQUIRE(inner->add(std::make_unique<FixedPolicy>(Decision::Kind::Ask, "inner-ask")));
    REQUIRE(outer.add(std::move(inner)));
    REQUIRE(outer.add(std::make_unique<FixedPolicy>(Decision::Kind::Allow, "outer-ok")));
    const auto decision = outer.evaluate(req);
    CHECK(decision.kind == Decision::Kind::Ask);
    CHECK_EQ(decision.policy, std::string("inner-ask"));
    CHECK_EQ(outer.size(), std::size_t{2});
}

TEST(graph_unknown_missing_and_cycles) {
    DepGraph g;
    std::vector<std::string> out;
    std::string error;
    CHECK(!g.order_from("nobody", &out, &error));
    CHECK_EQ(error, std::string("unknown: nobody"));
    REQUIRE(g.add_node("a"));
    REQUIRE(g.add_node("b"));
    REQUIRE(g.add_node("c"));
    CHECK(!g.add_node("a"));
    CHECK(!g.add_edge("unknown", "a"));
    CHECK(g.add_edge("a", "b"));
    CHECK(!g.add_edge("a", "b"));
    CHECK(g.add_edge("b", "missing"));
    CHECK(!g.order_from("a", &out, &error));
    CHECK_EQ(error, std::string("missing: missing (required by b)"));
    CHECK(g.add_node("missing"));
    CHECK(g.add_edge("b", "c"));
    CHECK(g.add_edge("c", "a"));
    CHECK(!g.order_from("a", &out, &error));
    CHECK_EQ(error, std::string("cycle: a -> b -> c -> a"));
    DepGraph loop;
    loop.add_node("self");
    loop.add_edge("self", "self");
    CHECK(!loop.order_from("self", &out, &error));
    CHECK_EQ(error, std::string("cycle: self -> self"));
}

TEST(graph_dependents_distance_then_alpha) {
    DepGraph g;
    for (const char* name : {"root", "a", "b", "aa", "z", "y", "other"}) g.add_node(name);
    g.add_edge("b", "root");
    g.add_edge("a", "root");
    g.add_edge("z", "a");
    g.add_edge("aa", "b");
    g.add_edge("y", "a");
    g.add_edge("root", "other");
    CHECK_EQ(g.dependents("root"),
             (std::vector<std::string>{"a", "b", "aa", "y", "z"}));
    g.add_edge("root", "z");
    CHECK_EQ(g.dependents("root"),
             (std::vector<std::string>{"a", "b", "aa", "y", "z"}));
    g.add_edge("a", "gone");
    CHECK_EQ(g.dependents("gone"), (std::vector<std::string>{"a", "y", "z", "root", "b", "aa"}));
}

TEST(graph_long_chain_load_order) {
    DepGraph graph;
    constexpr int count = 5000;
    for (int i = 0; i < count; ++i) REQUIRE(graph.add_node("n" + std::to_string(i)));
    for (int i = 1; i < count; ++i)
        REQUIRE(graph.add_edge("n" + std::to_string(i), "n" + std::to_string(i-1)));
    std::vector<std::string> order;
    std::string error;
    REQUIRE(graph.order_from("n4999", &order, &error));
    CHECK_EQ(order.size(), std::size_t{count});
    REQUIRE(order.size() == std::size_t{count});
    CHECK_EQ(order.front(), std::string("n0"));
    CHECK_EQ(order.back(), std::string("n4999"));
}

TEST(index_duplicate_terms_and_no_hits) {
    SkillIndex index;
    index.add(0, "Alpha alpha ALPHA beta");
    index.add(1, "beta gamma");
    CHECK_EQ(index.word_count(), std::size_t{3});
    REQUIRE(index.postings("alpha") != nullptr);
    CHECK_EQ(*index.postings("alpha"), (std::vector<std::size_t>{0}));
    CHECK_EQ(*index.postings("beta"), (std::vector<std::size_t>{0, 1}));
    CHECK(index.postings("missing") == nullptr);
    CHECK_EQ(index.search("", 5), (std::vector<std::size_t>{}));
    CHECK_EQ(index.search("alpha", 0), (std::vector<std::size_t>{}));
    CHECK_EQ(index.search("missing", 5), (std::vector<std::size_t>{}));
    CHECK_EQ(index.search("beta beta gamma", 2), (std::vector<std::size_t>{1, 0}));
}

TEST(index_random_matches_linear_search) {
    std::vector<std::string> docs;
    SkillIndex index;
    std::mt19937 rng(309);
    const std::vector<std::string> words{"alpha", "beta", "gamma", "delta", "epsilon", "zeta", "theta", "iota"};
    for (std::size_t i = 0; i < 500; ++i) {
        std::string doc;
        for (int j = 0; j < 5; ++j) doc += words[rng() % words.size()] + " ";
        docs.push_back(doc);
        index.add(i, doc);
    }
    for (int i = 0; i < 30; ++i) {
        const std::string query = words[rng() % words.size()] + " " + words[rng() % words.size()];
        CHECK_EQ(index.search(query, 10), linear_search(docs, query, 10));
    }
}

TEST(index_timing_table) {
    using clock = std::chrono::steady_clock;
    for (std::size_t count : {std::size_t{100}, std::size_t{1000}, std::size_t{5000}}) {
        std::vector<std::string> docs;
        docs.reserve(count);
        SkillIndex index;
        for (std::size_t i = 0; i < count; ++i) {
            const std::string doc = "category" + std::to_string(i % 17) +
                " label" + std::to_string(i) + " " + (i % 29 == 0 ? "target " : "other ") +
                "word" + std::to_string(i % 97);
            docs.push_back(doc);
            index.add(i, doc);
        }
        constexpr int repetitions = 30;
        auto start = clock::now();
        for (int i = 0; i < repetitions; ++i) {
            const auto got = index.search("target word3", 10);
            CHECK_EQ(got, linear_search(docs, "target word3", 10));
        }
        const auto mixed_end = clock::now();
        start = clock::now();
        for (int i = 0; i < repetitions; ++i) (void)index.search("target word3", 10);
        const auto index_end = clock::now();
        for (int i = 0; i < repetitions; ++i) (void)linear_search(docs, "target word3", 10);
        const auto linear_end = clock::now();
        (void)mixed_end;
        const double fast_ms = std::chrono::duration<double, std::milli>(index_end - start).count() / repetitions;
        const double slow_ms = std::chrono::duration<double, std::milli>(linear_end - index_end).count() / repetitions;
        std::printf("    index timing: documents=%zu, index=%.5f ms/query, linear=%.5f ms/query\n",
                    count, fast_ms, slow_ms);
    }
}

int main(int argc, char** argv) { return mt::run_all(argc, argv); }
