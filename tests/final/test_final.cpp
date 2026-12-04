// tests/final/test_final.cpp — YOUR TEST SUITE (spec §8).
//
// You need at least 20 tests. The 8 examples below are given and count:
//   Memory  (4): heap, lru, bst, ctx
//   Policy  (2): pol x2
//   Skills  (2): graph, index
// Write at least 12 more of your own, covering the list in spec §8.
// Name tests <area>_<what> with the areas heap, lru, bst, ctx, pol, graph,
// index, so the summary groups them.
//
//   ./build/test_final              run everything
//   ./build/test_final lru_         only tests whose names start with lru_
//   ./build/test_final =lru_evicts_least_recently_used    one test, exactly
//   ./build/test_final --list       list test names
//
// If a sanitizer error (ASan/UBSan) aborts the run, the tests after it do
// not run: rerun the failing test alone with =its_name and read the FIRST
// stack frame that is in your own file.
//
// CHECK_EQ(a, b) prints both values when it fails (vectors too), so prefer
// it over CHECK(a == b).
//
// Helpers you can use (tests/test_helpers.h): TempDir, write_text,
// write_skill, FixedPolicy, ScriptedConfirmer, LinesInput, StringOutput,
// parse_ok, args1. ManualClock is in policy/policy.h.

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

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

// =========================================================================
// Memory — 4 examples
// =========================================================================

// Example 1 (heap): items come back smallest first, duplicates included.
TEST(heap_pops_in_order) {
    MinHeap<int> h;
    for (int x : {5, 1, 4, 1, 3}) h.push(x);
    CHECK_EQ(h.size(), std::size_t{5});
    CHECK_EQ(h.top(), 1);
    std::vector<int> got;
    while (!h.empty()) got.push_back(h.pop());
    CHECK_EQ(got, (std::vector<int>{1, 1, 3, 4, 5}));
}

// Example 2 (lru): the least recently USED entry is evicted, and get()
// counts as a use.
TEST(lru_evicts_least_recently_used) {
    LruCache<std::string, int> c(2);
    c.put("a", 1);
    c.put("b", 2);
    REQUIRE(c.get("a") != nullptr);   // "a" is now the most recent
    c.put("c", 3);                    // full: "b" must go
    CHECK(c.contains("a"));
    CHECK(!c.contains("b"));
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"c", "a"}));
    CHECK_EQ(c.stats().evictions, std::size_t{1});
}

// Example 3 (bst): removing a node with two children keeps the tree sorted,
// keeps every other record, and lowers size() by exactly one.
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

// Example 4 (ctx): the worked example in spec §4.4.
TEST(ctx_spec_example) {
    std::vector<ContextItem> items{
        {Role::System, 10, false},     // 0  protected
        {Role::User, 10, false},       // 1
        {Role::Assistant, 10, false},  // 2  dropped 3rd (oldest assistant)
        {Role::Tool, 10, false},       // 3  dropped 1st
        {Role::Assistant, 10, false},  // 4
        {Role::Tool, 10, false},       // 5  dropped 2nd
        {Role::User, 10, false},       // 6  recent: protected
        {Role::Assistant, 10, false}}; // 7  recent: protected
    ContextPlan p = select_context(items, 50, 2);
    CHECK_EQ(p.keep, (std::vector<std::size_t>{0, 1, 4, 6, 7}));
    CHECK_EQ(p.total_tokens, std::size_t{50});
    CHECK(!p.over_budget);
}

// =========================================================================
// Policy — 2 examples
// =========================================================================

// Example 5 (pol): the sliding window. A request exactly `window` seconds
// after an allowed one no longer counts it.
TEST(pol_rate_limit_window_boundary) {
    ManualClock clock(100);
    RateLimitPolicy p(2, 10.0, clock);   // at most 2 per 10 s
    CommandRequest req;
    req.program = "ls";
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);   // t = 100
    clock.advance(1);
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);   // t = 101
    clock.advance(1);
    CHECK(p.evaluate(req).kind == Decision::Kind::Deny);    // t = 102: two in the window
    clock.advance(8);
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);   // t = 110: 100 has left (110 - 100 = 10)
    CHECK(p.tracked() <= 2u);
}

// Example 6 (pol): first Deny wins and later policies are not asked; with no
// Deny, the FIRST Ask is returned unchanged.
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
    FixedPolicy* after_ptr = after.get();   // still valid: the chain owns it now
    REQUIRE(chain.add(std::move(deny)));
    REQUIRE(chain.add(std::move(after)));
    d = chain.evaluate(req);
    CHECK(d.kind == Decision::Kind::Deny);
    CHECK_EQ(d.policy, std::string("no"));
    CHECK_EQ(after_ptr->calls, 0);     // never evaluated: the chain stopped at the Deny
}

// =========================================================================
// Skills — 2 examples
// =========================================================================

// Example 7 (graph): post-order load order, and a cycle message that lists
// only the nodes still on the DFS path (b is already finished).
TEST(graph_order_and_cycle_message) {
    DepGraph g;
    for (const char* n : {"a", "b", "c", "d"}) g.add_node(n);
    g.add_edge("a", "b");   // a requires b
    g.add_edge("a", "c");
    g.add_edge("b", "d");
    g.add_edge("c", "d");   // diamond: d is reached twice, but it is not a cycle
    std::vector<std::string> order;
    std::string error;
    REQUIRE(g.order_from("a", &order, &error));
    CHECK_EQ(order, (std::vector<std::string>{"d", "b", "c", "a"}));

    g.add_edge("c", "a");   // now a -> c -> a is a cycle
    CHECK(!g.order_from("a", &order, &error));
    CHECK_EQ(error, std::string("cycle: a -> c -> a"));
}

// Example 8 (index): rank by number of distinct query words; ties go to the
// smaller doc id.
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

// =========================================================================
// Your tests (at least 12 more). Spec §8 lists what they must cover.
// =========================================================================


// ----- extra includes for the tests below -----
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <functional>
#include <numeric>
#include <random>
#include <stdexcept>

namespace {
double ms_since(std::chrono::steady_clock::time_point t0) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}
std::vector<std::uint64_t> in_order_ids(const MemoryIndex& t) {
    std::vector<std::uint64_t> ids;
    t.for_each_in_order([&](const MemoryRecord& r) { ids.push_back(r.id); });
    return ids;
}
CommandRequest cmd(std::string program, std::vector<std::string> args = {}) {
    CommandRequest r;
    r.program = std::move(program);
    r.args = std::move(args);
    return r;
}
}  // namespace

// ----- Heap -------------------------------------------------------------

TEST(heap_empty_top_and_pop_throw) {
    MinHeap<int> h;
    CHECK_THROWS(h.top(), std::out_of_range);
    CHECK_THROWS(h.pop(), std::out_of_range);
    h.push(7);
    CHECK_EQ(h.pop(), 7);
    CHECK(h.empty());
    CHECK_THROWS(h.pop(), std::out_of_range);
}

TEST(heap_custom_comparator_is_max_heap) {
    MinHeap<int, std::greater<int>> h;
    for (int x : {3, 9, 1, 9, 4}) h.push(x);
    std::vector<int> got;
    while (!h.empty()) got.push_back(h.pop());
    CHECK_EQ(got, (std::vector<int>{9, 9, 4, 3, 1}));
}

TEST(heap_top_k_edge_cases) {
    std::vector<int> v{5, 1, 9, 3, 7};
    CHECK_EQ(top_k(v, 0), std::vector<int>{});
    CHECK_EQ(top_k(std::vector<int>{}, 3), std::vector<int>{});
    CHECK_EQ(top_k(v, 2), (std::vector<int>{9, 7}));                 // spec example
    CHECK_EQ(top_k(v, 99), (std::vector<int>{9, 7, 5, 3, 1}));      // k > n
    CHECK_EQ(top_k(v, 5), (std::vector<int>{9, 7, 5, 3, 1}));       // k == n
    // a lambda comparator (no default construction possible)
    auto by_abs = [](int a, int b) { return std::abs(a) < std::abs(b); };
    CHECK_EQ(top_k(std::vector<int>{-10, 2, -3, 8}, 2, by_abs), (std::vector<int>{-10, 8}));
}

TEST(heap_top_k_matches_full_sort_and_timing) {
    std::mt19937 rng(42);
    std::uniform_int_distribution<int> dist(0, 1000000);
    std::vector<int> data(100000);
    for (int& x : data) x = dist(rng);

    auto t0 = std::chrono::steady_clock::now();
    std::vector<int> best = top_k(data, 10);
    double heap_ms = ms_since(t0);

    std::vector<int> sorted = data;
    t0 = std::chrono::steady_clock::now();
    std::sort(sorted.begin(), sorted.end(), std::greater<int>());
    double sort_ms = ms_since(t0);

    CHECK_EQ(best, std::vector<int>(sorted.begin(), sorted.begin() + 10));
    // several random k values against the sorted reference
    for (std::size_t k : {1u, 7u, 100u, 1000u}) {
        CHECK_EQ(top_k(data, k), std::vector<int>(sorted.begin(), sorted.begin() + static_cast<long>(k)));
    }
    std::printf("    [timing] n=100000: top_k(k=10) %.3f ms, std::sort %.3f ms\n", heap_ms, sort_ms);
}

// ----- LRU --------------------------------------------------------------

TEST(lru_get_refreshes_and_put_updates_in_place) {
    LruCache<std::string, int> c(3);
    c.put("a", 1);
    c.put("b", 2);
    c.put("c", 3);
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"c", "b", "a"}));
    REQUIRE(c.get("a") != nullptr);
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"a", "c", "b"}));
    c.put("b", 20);                                   // update, no eviction
    CHECK_EQ(c.size(), std::size_t{3});
    CHECK_EQ(c.stats().evictions, std::size_t{0});
    CHECK_EQ(*c.get("b"), 20);
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"b", "a", "c"}));
    c.put("d", 4);                                    // evicts c (LRU)
    CHECK(!c.contains("c"));
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"d", "b", "a"}));
    // contains() changes neither recency nor stats
    auto before = c.stats();
    CHECK(c.contains("a"));
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"d", "b", "a"}));
    CHECK_EQ(c.stats().hits, before.hits);
    CHECK_EQ(c.stats().misses, before.misses);
}

TEST(lru_capacity_zero_and_one) {
    LruCache<int, int> zero(0);
    zero.put(1, 1);
    CHECK_EQ(zero.size(), std::size_t{0});
    CHECK(zero.get(1) == nullptr);
    CHECK_EQ(zero.stats().misses, std::size_t{1});
    CHECK_EQ(zero.stats().evictions, std::size_t{0});

    LruCache<int, int> one(1);
    one.put(1, 10);
    one.put(2, 20);
    CHECK(!one.contains(1));
    CHECK_EQ(*one.get(2), 20);
    one.put(2, 21);                                    // update, not eviction
    CHECK_EQ(one.stats().evictions, std::size_t{1});
    CHECK_EQ(one.keys_mru_to_lru(), (std::vector<int>{2}));
    CHECK(one.erase(2));
    CHECK_EQ(one.size(), std::size_t{0});
    one.put(3, 30);                                    // list was empty again
    CHECK_EQ(one.keys_mru_to_lru(), (std::vector<int>{3}));
}

TEST(lru_erase_head_middle_tail) {
    LruCache<int, std::string> c(5);
    for (int k = 1; k <= 5; ++k) c.put(k, "v" + std::to_string(k));   // MRU: 5 4 3 2 1
    CHECK(c.erase(5));                                                  // head
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<int>{4, 3, 2, 1}));
    CHECK(c.erase(3));                                                  // middle
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<int>{4, 2, 1}));
    CHECK(c.erase(1));                                                  // tail
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<int>{4, 2}));
    CHECK(!c.erase(99));
    c.put(6, "v6");
    c.put(7, "v7");
    c.put(8, "v8");                                                     // full now (4 slots used of 5)
    c.put(9, "v9");                                                     // evicts 2? no: size 5 -> evicts tail 2
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<int>{9, 8, 7, 6, 4}));
    CHECK_EQ(c.stats().evictions, std::size_t{1});
    c.clear();
    CHECK_EQ(c.size(), std::size_t{0});
    CHECK_EQ(c.keys_mru_to_lru(), std::vector<int>{});
    CHECK_EQ(c.stats().evictions, std::size_t{1});                      // stats kept
}

TEST(lru_stats_counts) {
    LruCache<std::string, int> c(2);
    CHECK(c.get("x") == nullptr);          // miss 1
    c.put("a", 1);
    c.put("b", 2);
    CHECK(c.get("a") != nullptr);          // hit 1
    CHECK(c.get("b") != nullptr);          // hit 2
    c.put("c", 3);                         // evicts a (eviction 1)
    CHECK(c.get("a") == nullptr);          // miss 2
    c.put("d", 4);                         // evicts b (eviction 2)
    auto st = c.stats();
    CHECK_EQ(st.hits, std::size_t{2});
    CHECK_EQ(st.misses, std::size_t{2});
    CHECK_EQ(st.evictions, std::size_t{2});
}

// ----- BST --------------------------------------------------------------

TEST(bst_remove_leaf_one_child_and_root) {
    // Appendix C tree
    MemoryIndex t;
    for (std::uint64_t id : {50, 30, 70, 20, 40, 60, 80}) REQUIRE(t.insert(MemoryRecord{id, "x"}));
    REQUIRE(t.remove(20));                                      // leaf
    CHECK_EQ(in_order_ids(t), (std::vector<std::uint64_t>{30, 40, 50, 60, 70, 80}));
    REQUIRE(t.remove(30));                                      // one child (40)
    CHECK_EQ(in_order_ids(t), (std::vector<std::uint64_t>{40, 50, 60, 70, 80}));
    REQUIRE(t.remove(50));                                      // root, two children
    CHECK_EQ(in_order_ids(t), (std::vector<std::uint64_t>{40, 60, 70, 80}));
    CHECK(!t.remove(50));                                       // already gone
    CHECK_EQ(t.size(), std::size_t{4});
    // empty the tree through the root
    for (std::uint64_t id : {60, 40, 70, 80}) REQUIRE(t.remove(id));
    CHECK_EQ(t.size(), std::size_t{0});
    CHECK_EQ(t.height(), std::size_t{0});
    CHECK(t.find(70) == nullptr);
    REQUIRE(t.insert(MemoryRecord{5, "again"}));
    CHECK_EQ(t.height(), std::size_t{1});
}

TEST(bst_successor_with_right_child) {
    // 50's successor is 60, which has a right child 65: 65 must not be lost.
    MemoryIndex t;
    for (std::uint64_t id : {50, 30, 70, 60, 80, 65}) REQUIRE(t.insert(MemoryRecord{id, "m" + std::to_string(id)}));
    REQUIRE(t.remove(50));
    CHECK_EQ(in_order_ids(t), (std::vector<std::uint64_t>{30, 60, 65, 70, 80}));
    REQUIRE(t.find(65) != nullptr);
    CHECK_EQ(t.find(60)->text, std::string("m60"));
    CHECK_EQ(t.size(), std::size_t{5});
}

TEST(bst_duplicate_rejected_and_height_by_hand) {
    MemoryIndex t;
    CHECK_EQ(t.height(), std::size_t{0});
    REQUIRE(t.insert(MemoryRecord{50, "first"}));
    CHECK(!t.insert(MemoryRecord{50, "second"}));
    CHECK_EQ(t.find(50)->text, std::string("first"));
    CHECK_EQ(t.size(), std::size_t{1});
    CHECK_EQ(t.height(), std::size_t{1});
    // Shape: 50 has children 30 and 70; 30 has left child 20; 70 has right
    // child 80; 80 has right child 90. Longest path 50-70-80-90 = 4 nodes.
    for (std::uint64_t id : {30, 70, 20, 80, 90}) REQUIRE(t.insert(MemoryRecord{id, "x"}));
    CHECK_EQ(t.height(), std::size_t{4});
}

TEST(bst_random_ops_and_height_report) {
    // random operations, checked against a sorted id list kept in the test
    std::mt19937 rng(7);
    MemoryIndex t;
    std::vector<std::uint64_t> ref;
    for (int i = 0; i < 3000; ++i) {
        std::uint64_t id = rng() % 500;
        auto pos = std::lower_bound(ref.begin(), ref.end(), id);
        bool present = pos != ref.end() && *pos == id;
        if (rng() % 3 == 0) {
            CHECK_EQ(t.remove(id), present);
            if (present) ref.erase(pos);
        } else {
            CHECK_EQ(t.insert(MemoryRecord{id, ""}), !present);
            if (!present) ref.insert(pos, id);
        }
    }
    CHECK_EQ(in_order_ids(t), ref);
    CHECK_EQ(t.size(), ref.size());

    MemoryIndex seq;
    for (std::uint64_t id = 1; id <= 1000; ++id) seq.insert(MemoryRecord{id, ""});
    std::vector<std::uint64_t> ids(1000);
    std::iota(ids.begin(), ids.end(), 1);
    std::shuffle(ids.begin(), ids.end(), std::mt19937(2026));
    MemoryIndex shuf;
    for (std::uint64_t id : ids) shuf.insert(MemoryRecord{id, ""});
    CHECK_EQ(seq.height(), std::size_t{1000});
    CHECK(shuf.height() < 40u);
    std::printf("    [height] 1000 ids: sequential %zu, shuffled %zu\n", seq.height(), shuf.height());

    MemoryIndex big;  // 5,000 sequential ids still work
    for (std::uint64_t id = 1; id <= 5000; ++id) REQUIRE(big.insert(MemoryRecord{id, ""}));
    CHECK(big.find(5000) != nullptr);
    CHECK_EQ(big.height(), std::size_t{5000});
}

// ----- Context ----------------------------------------------------------

TEST(ctx_protected_items_survive_and_over_budget) {
    std::vector<ContextItem> items{
        {Role::System, 30, false},   // 0 protected
        {Role::Tool, 30, true},      // 1 pinned, protected even though it is a tool
        {Role::Tool, 10, false},     // 2
        {Role::User, 10, false},     // 3
        {Role::Assistant, 40, false} // 4 recent
    };
    ContextPlan p = select_context(items, 60, 1);
    // everything droppable (2, 3) is dropped, still 100 > 60
    CHECK_EQ(p.keep, (std::vector<std::size_t>{0, 1, 4}));
    CHECK_EQ(p.total_tokens, std::size_t{100});
    CHECK(p.over_budget);

    // fits entirely: keep everything
    ContextPlan all = select_context(items, 1000, 0);
    CHECK_EQ(all.keep, (std::vector<std::size_t>{0, 1, 2, 3, 4}));
    CHECK(!all.over_budget);

    // keep_recent larger than the list: nothing can be dropped (no wrap-around)
    ContextPlan none = select_context(items, 5, 99);
    CHECK_EQ(none.keep.size(), std::size_t{5});
    CHECK(none.over_budget);
}

TEST(ctx_tools_first_then_oldest) {
    std::vector<ContextItem> items{
        {Role::User, 10, false},       // 0
        {Role::Assistant, 10, false},  // 1
        {Role::Tool, 10, false},       // 2  dropped 1st
        {Role::User, 10, false},       // 3
        {Role::Tool, 10, false},       // 4  dropped 2nd
        {Role::Assistant, 10, false},  // 5
        {Role::User, 10, false}};      // 6  recent
    // budget 40: drop 3 items -> tools 2, 4, then oldest assistant 1
    ContextPlan p = select_context(items, 40, 1);
    CHECK_EQ(p.keep, (std::vector<std::size_t>{0, 3, 5, 6}));
    CHECK_EQ(p.total_tokens, std::size_t{40});
    CHECK(!p.over_budget);
    // budget 20: next drops are assistant 5, then user 0, then user 3
    ContextPlan q = select_context(items, 20, 1);
    CHECK_EQ(q.keep, (std::vector<std::size_t>{3, 6}));
}

// ----- Policy -----------------------------------------------------------

TEST(pol_allowlist_patterns_confirm_cases) {
    AllowlistPolicy allow({"ls", "git"});
    CHECK(allow.evaluate(cmd("ls")).kind == Decision::Kind::Allow);
    Decision d = allow.evaluate(cmd("rm", {"x"}));
    CHECK(d.kind == Decision::Kind::Deny);
    CHECK_EQ(d.policy, std::string("allowlist"));
    CHECK(!d.reason.empty());
    CHECK(allow.evaluate(cmd("lsx")).kind == Decision::Kind::Deny);   // exact match only

    ArgumentPatternPolicy pat({";", "rm -rf", ""});
    CHECK(pat.evaluate(cmd("cat", {"a;", "rm", "b"})).kind == Decision::Kind::Deny);
    CHECK(pat.evaluate(cmd("rm", {"-rf", "/"})).kind == Decision::Kind::Deny);
    CHECK(pat.evaluate(cmd("ls", {"-l"})).kind == Decision::Kind::Allow);  // "" ignored
    CHECK_EQ(pat.evaluate(cmd("ls")).policy, std::string("patterns"));

    ConfirmPolicy conf({"git"});
    CHECK(conf.evaluate(cmd("git", {"status"})).kind == Decision::Kind::Ask);
    CHECK(conf.evaluate(cmd("ls")).kind == Decision::Kind::Allow);
    CHECK_EQ(conf.evaluate(cmd("git")).policy, std::string("confirm"));
}

TEST(pol_rate_limit_zero_and_bounded_memory) {
    ManualClock clock(0);
    RateLimitPolicy none(0, 10.0, clock);
    CHECK(none.evaluate(cmd("ls")).kind == Decision::Kind::Deny);
    CHECK_EQ(none.tracked(), std::size_t{0});

    RateLimitPolicy p(3, 5.0, clock);
    for (int i = 0; i < 100; ++i) {
        p.evaluate(cmd("ls"));
        CHECK(p.tracked() <= 3u);
        clock.advance(1);
    }
    // denied requests are not recorded: 3 allowed at t=0, rest denied until t=5
    ManualClock c2(0);
    RateLimitPolicy q(3, 5.0, c2);
    for (int i = 0; i < 3; ++i) CHECK(q.evaluate(cmd("ls")).kind == Decision::Kind::Allow);
    c2.advance(4);
    CHECK(q.evaluate(cmd("ls")).kind == Decision::Kind::Deny);   // t=4, not recorded
    c2.advance(1);
    CHECK(q.evaluate(cmd("ls")).kind == Decision::Kind::Allow);  // t=5, t=0 entries left
    CHECK_EQ(q.tracked(), std::size_t{1});
}

TEST(pol_chain_empty_all_allow_and_nested) {
    PolicyChain empty;
    Decision d = empty.evaluate(cmd("ls"));
    CHECK(d.kind == Decision::Kind::Deny);
    CHECK_EQ(d.policy, std::string("chain"));
    CHECK(!empty.add(nullptr));
    CHECK_EQ(empty.size(), std::size_t{0});

    PolicyChain allow_all;
    allow_all.add(std::make_unique<FixedPolicy>(Decision::Kind::Allow, "a"));
    allow_all.add(std::make_unique<FixedPolicy>(Decision::Kind::Allow, "b"));
    d = allow_all.evaluate(cmd("ls"));
    CHECK(d.kind == Decision::Kind::Allow);
    CHECK_EQ(d.policy, std::string("chain"));
    CHECK(!d.reason.empty());

    // nested: a Deny inside an inner chain keeps the leaf's name
    auto inner = std::make_unique<PolicyChain>();
    inner->add(std::make_unique<AllowlistPolicy>(std::vector<std::string>{"ls"}));
    PolicyChain outer;
    auto first = std::make_unique<FixedPolicy>(Decision::Kind::Ask, "asker");
    outer.add(std::move(first));
    outer.add(std::move(inner));
    d = outer.evaluate(cmd("rm"));
    CHECK(d.kind == Decision::Kind::Deny);
    CHECK_EQ(d.policy, std::string("allowlist"));
    d = outer.evaluate(cmd("ls"));
    CHECK(d.kind == Decision::Kind::Ask);
    CHECK_EQ(d.policy, std::string("asker"));
}

TEST(pol_default_chain_order_spends_rate_only_when_reached) {
    // Mirrors main.cpp: a request denied earlier never uses up the rate budget.
    ManualClock clock(0);
    auto rl = std::make_unique<RateLimitPolicy>(2, 60.0, clock);
    RateLimitPolicy* rl_ptr = rl.get();
    PolicyChain chain;
    chain.add(std::make_unique<ArgumentPatternPolicy>(std::vector<std::string>{";", "sudo"}));
    chain.add(std::make_unique<AllowlistPolicy>(std::vector<std::string>{"ls", "git"}));
    chain.add(std::make_unique<ConfirmPolicy>(std::vector<std::string>{"git"}));
    chain.add(std::move(rl));
    CHECK_EQ(chain.evaluate(cmd("rm")).policy, std::string("allowlist"));
    CHECK_EQ(chain.evaluate(cmd("ls", {";"})).policy, std::string("patterns"));
    CHECK_EQ(rl_ptr->tracked(), std::size_t{0});
    CHECK(chain.evaluate(cmd("git", {"status"})).kind == Decision::Kind::Ask);   // uses a slot
    CHECK(chain.evaluate(cmd("ls")).kind == Decision::Kind::Allow);
    Decision d = chain.evaluate(cmd("ls"));
    CHECK(d.kind == Decision::Kind::Deny);
    CHECK_EQ(d.policy, std::string("ratelimit"));
}

// ----- Graph ------------------------------------------------------------

TEST(graph_chain_and_add_rules) {
    DepGraph g;
    CHECK(g.add_node("a"));
    CHECK(!g.add_node("a"));
    g.add_node("b");
    g.add_node("c");
    CHECK(g.add_edge("a", "b"));
    CHECK(!g.add_edge("a", "b"));          // duplicate edge
    CHECK(!g.add_edge("zzz", "a"));        // from is not a node
    CHECK(g.add_edge("b", "c"));
    CHECK(g.add_edge("b", "later"));       // to need not exist yet
    CHECK_EQ(g.node_count(), std::size_t{3});
    CHECK_EQ(g.requirements("b"), (std::vector<std::string>{"c", "later"}));
    CHECK(g.requirements("nope").empty());

    std::vector<std::string> out;
    std::string err;
    CHECK(!g.order_from("a", &out, &err));
    CHECK_EQ(err, std::string("missing: later (required by b)"));
    g.add_node("later");
    REQUIRE(g.order_from("a", &out, &err));
    CHECK_EQ(out, (std::vector<std::string>{"c", "later", "b", "a"}));
    CHECK(!g.order_from("ghost", &out, &err));
    CHECK_EQ(err, std::string("unknown: ghost"));
}

TEST(graph_cycle_messages_exact) {
    std::vector<std::string> out;
    std::string err;
    DepGraph self;
    self.add_node("a");
    self.add_edge("a", "a");
    CHECK(!self.order_from("a", &out, &err));
    CHECK_EQ(err, std::string("cycle: a -> a"));

    DepGraph three;
    for (const char* n : {"a", "b", "c"}) three.add_node(n);
    three.add_edge("a", "b");
    three.add_edge("b", "c");
    three.add_edge("c", "a");
    CHECK(!three.order_from("a", &out, &err));
    CHECK_EQ(err, std::string("cycle: a -> b -> c -> a"));

    DepGraph not_root;   // cycle that does not pass through the root
    for (const char* n : {"a", "b", "c"}) not_root.add_node(n);
    not_root.add_edge("a", "b");
    not_root.add_edge("b", "c");
    not_root.add_edge("c", "b");
    CHECK(!not_root.order_from("a", &out, &err));
    CHECK_EQ(err, std::string("cycle: b -> c -> b"));

    DepGraph missing;
    missing.add_node("a");
    missing.add_node("b");
    missing.add_edge("a", "b");
    missing.add_edge("b", "gone");
    CHECK(!missing.order_from("a", &out, &err));
    CHECK_EQ(err, std::string("missing: gone (required by b)"));
}

TEST(graph_diamond_each_once_and_long_chain) {
    DepGraph g;
    for (const char* n : {"top", "l", "r", "base"}) g.add_node(n);
    g.add_edge("top", "l");
    g.add_edge("top", "r");
    g.add_edge("l", "base");
    g.add_edge("r", "base");
    std::vector<std::string> out;
    std::string err;
    REQUIRE(g.order_from("top", &out, &err));
    CHECK_EQ(out, (std::vector<std::string>{"base", "l", "r", "top"}));

    DepGraph chain;   // 5,000-node chain n0 -> n1 -> ... -> n4999
    const int N = 5000;
    for (int i = 0; i < N; ++i) chain.add_node("n" + std::to_string(i));
    for (int i = 0; i + 1 < N; ++i) chain.add_edge("n" + std::to_string(i), "n" + std::to_string(i + 1));
    REQUIRE(chain.order_from("n0", &out, &err));
    CHECK_EQ(out.size(), static_cast<std::size_t>(N));
    CHECK_EQ(out.front(), std::string("n4999"));
    CHECK_EQ(out.back(), std::string("n0"));
}

TEST(graph_dependents_bfs_order) {
    // csv-report needs read-csv, table-format, number-format; table-format needs number-format
    DepGraph g;
    for (const char* n : {"csv-report", "read-csv", "table-format", "number-format", "invoice", "x", "y"}) g.add_node(n);
    g.add_edge("csv-report", "read-csv");
    g.add_edge("csv-report", "table-format");
    g.add_edge("csv-report", "number-format");
    g.add_edge("table-format", "number-format");
    g.add_edge("invoice", "csv-report");
    CHECK_EQ(g.dependents("number-format"),
             (std::vector<std::string>{"csv-report", "table-format", "invoice"}));
    CHECK(g.dependents("invoice").empty());
    // cycles terminate; name itself is never included
    g.add_edge("x", "y");
    g.add_edge("y", "x");
    CHECK_EQ(g.dependents("x"), (std::vector<std::string>{"y"}));
    // a missing requirement still has dependents
    g.add_edge("read-csv", "csv-lib");
    CHECK_EQ(g.dependents("csv-lib"), (std::vector<std::string>{"read-csv", "csv-report", "invoice"}));
}

// ----- Index ------------------------------------------------------------

TEST(index_postings_once_and_empty_cases) {
    SkillIndex ix;
    ix.add(0, "table table TABLE format");
    ix.add(1, "table");
    REQUIRE(ix.postings("table") != nullptr);
    CHECK_EQ(*ix.postings("table"), (std::vector<std::size_t>{0, 1}));
    CHECK(ix.postings("nothing") == nullptr);
    CHECK_EQ(ix.word_count(), std::size_t{2});
    CHECK(ix.search("", 5).empty());
    CHECK(ix.search("zebra", 5).empty());
    CHECK(ix.search("table", 0).empty());
    CHECK_EQ(ix.search("table table format", 5), (std::vector<std::size_t>{0, 1}));  // repeat counts once
}

TEST(index_matches_linear_and_timing) {
    std::mt19937 rng(99);
    std::vector<std::string> vocab;
    for (int i = 0; i < 400; ++i) vocab.push_back("w" + std::to_string(i));
    for (std::size_t n : {100u, 1000u, 5000u}) {
        std::vector<std::string> docs;
        SkillIndex ix;
        for (std::size_t d = 0; d < n; ++d) {
            std::string text;
            for (int w = 0; w < 12; ++w) text += vocab[rng() % vocab.size()] + " ";
            docs.push_back(text);
            ix.add(d, text);
        }
        std::vector<std::string> queries;
        for (int q = 0; q < 200; ++q) queries.push_back(vocab[rng() % vocab.size()] + " " + vocab[rng() % vocab.size()]);

        for (int q = 0; q < 20; ++q) CHECK_EQ(ix.search(queries[q], 5), linear_search(docs, queries[q], 5));

        auto t0 = std::chrono::steady_clock::now();
        std::size_t sink = 0;
        for (const auto& q : queries) sink += ix.search(q, 5).size();
        double idx_ms = ms_since(t0) / queries.size();
        t0 = std::chrono::steady_clock::now();
        for (const auto& q : queries) sink += linear_search(docs, q, 5).size();
        double lin_ms = ms_since(t0) / queries.size();
        CHECK(sink > 0);
        std::printf("    [timing] %zu docs: index %.4f ms/query, linear %.4f ms/query (%.0fx)\n", n, idx_ms,
                    lin_ms, lin_ms / idx_ms);
    }
}

// ----- Integration: catalog loads lazily through the LRU cache ----------

TEST(lru_catalog_reads_skill_bodies_lazily) {
    TempDir dir;
    write_skill(dir.path(), "base", "base helpers", {}, "BASE BODY");
    write_skill(dir.path(), "top", "top level", {"base"}, "TOP BODY");
    SkillCatalog cat(4);
    cat.scan(dir.path());
    CHECK_EQ(cat.body_reads(), std::size_t{0});        // scan reads only front matter
    std::string text, err;
    REQUIRE(cat.load("top", &text, &err));
    CHECK(text.find("BASE BODY") < text.find("TOP BODY")); // dependencies first
    CHECK_EQ(cat.body_reads(), std::size_t{2});
    REQUIRE(cat.load("top", &text, &err));
    CHECK_EQ(cat.body_reads(), std::size_t{2});        // second load served by the LRU cache
    CHECK(cat.cache_stats().hits >= 2u);
}

int main(int argc, char** argv) { return mt::run_all(argc, argv); }
