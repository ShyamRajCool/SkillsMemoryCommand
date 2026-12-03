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

#include <algorithm>
#include <chrono>
#include <iostream>
#include <random>
#include <stdexcept>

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

//test 9
TEST(heap_empty) {
    MinHeap<int> heap;

    bool top_heap = false;
    try { 
        (void)heap.top(); 
    } 
    catch (const std::out_of_range&) {
        top_heap = true; 
    }

    CHECK(top_heap);

    bool pop_heap= false;
    try {
        (void)heap.pop(); 
    } 
    catch (const std::out_of_range&) { 
        pop_heap = true; 
    }
    CHECK(pop_heap);

    heap.push(67);
    CHECK_EQ(heap.pop(), 67);

    bool pop_done = false;
    try { (void)heap.pop(); 
    } 
    catch (const std::out_of_range&) { 
        pop_done = true; 
    }

    CHECK(pop_done);
}


//test 10
TEST(heap_topk) {
    std::vector<int> nums{2, 212, 5, 306, 309, 310, 564};
    
    CHECK_EQ(top_k(nums, 0), (std::vector<int>{}));
    CHECK_EQ(top_k(std::vector<int>{}, 3), (std::vector<int>{}));
    CHECK_EQ(top_k(nums, 2), (std::vector<int>{564, 310}));
    CHECK_EQ(top_k(nums, 10), (std::vector<int>{564, 310, 309, 306, 212, 5, 2})); //everything is sorted and all n is returned
}

//test 11
TEST(heap_random) {
    constexpr std::size_t k1 = 100000;
    constexpr std::size_t k2 = 10;

    std::mt19937 rng(52);
    std::uniform_int_distribution<int> distribution(-1000000, 1000000);
    std::vector<int> data_vector(k1);

    
    for (int& x : data_vector){x = distribution(rng);}

    auto start_1 = std::chrono::steady_clock::now();
    std::vector<int> actual = top_k(data_vector, k2);
    auto end_1 = std::chrono::steady_clock::now();

    std::vector<int> sorted = data_vector;
    auto start_2 = std::chrono::steady_clock::now();

    std::sort(sorted.begin(), sorted.end(), std::greater<int>{});
    auto end_2 = std::chrono::steady_clock::now();

    std::vector<int> theoretical(sorted.begin(), sorted.begin() + k2); //first k of every sorted one
    CHECK_EQ(actual, theoretical);

    double topk_ms = std::chrono::duration<double, std::milli>(end_1 - start_1).count();
    double sort_ms = std::chrono::duration<double, std::milli>(end_2- start_2).count();
    std::cout << "For n = " << k1 << " and k = " << k2 << " the top_k is " << topk_ms << " and the sort is " << sort_ms << ", which are both measured in milliseconds" << std::endl;
}

//test 12
TEST(lru_update) {
    LruCache<std::string, int> cache_sample_1(2);

    cache_sample_1.put("apple", 1);
    cache_sample_1.put("banana", 2);
    cache_sample_1.put("banana", 3);   //same key as before

    CHECK_EQ(cache_sample_1.size(), std::size_t{2});
    CHECK_EQ(cache_sample_1.stats().evictions, std::size_t{0});

    REQUIRE(cache_sample_1.get("banana") != nullptr);  

    CHECK_EQ(*cache_sample_1.get("banana"), 3);      
    CHECK(cache_sample_1.get("67") == nullptr); //key shouldn't be added because of miss

    cache_sample_1.put("krillion", 4); 

    CHECK_EQ(cache_sample_1.keys_mru_to_lru(), (std::vector<std::string>{"krillion", "banana"}));
    CHECK_EQ(cache_sample_1.stats().hits, std::size_t{2}); //banana was found two times
    CHECK_EQ(cache_sample_1.stats().misses, std::size_t{1});
    CHECK_EQ(cache_sample_1.stats().evictions, std::size_t{1});
}

//test 13
TEST(lru_erase_and_empty_and_single) {
    LruCache<int, int> cache_sample_2(4);
    cache_sample_2.put(1, 109);
    cache_sample_2.put(2, 200);
    cache_sample_2.put(3, 301);  

    CHECK(cache_sample_2.erase(2));    //middle                                    
    CHECK_EQ(cache_sample_2.keys_mru_to_lru(), (std::vector<int>{3,1}));

    cache_sample_2.put(4, 492);

    CHECK(cache_sample_2.erase(4));          //front                              
    CHECK_EQ(cache_sample_2.keys_mru_to_lru(), (std::vector<int>{3, 1}));

    CHECK(cache_sample_2.erase(1));      //back                                  
    CHECK_EQ(cache_sample_2.keys_mru_to_lru(), (std::vector<int>{3}));
    CHECK(!cache_sample_2.erase(99)); //fake number                             

    LruCache<int, int> empty(0);                               
    empty.put(1, 109);
    CHECK_EQ(empty.size(), std::size_t{0});

    LruCache<int, int> single(1);                              
    single.put(1, 93);
    single.put(2, 1); //key 1 is evicted
    CHECK(!single.contains(1));
    CHECK(single.contains(2));
}

TEST(bst_remove_reject){
    MemoryIndex tree;

    std::vector<std::uint64_t> nums{212, 5, 306, 309, 310, 564}; //r = 212, children are 5 and 306. 306-309-310-564 LL format of BST (NO AVL)
    for (std::uint64_t num : nums) {
        REQUIRE(tree.insert(MemoryRecord{num, "Entry "}));
    }

    CHECK(!tree.remove(511)); 
    REQUIRE(tree.remove(564)); //Case 1 leaf
    REQUIRE(tree.remove(309)); //Case 2 has a child
    REQUIRE(tree.remove(212)); //Case 3 is a root with two children; successor operation

    CHECK_EQ(tree.size(), std::size_t{3});
}



TEST(bst_dup_hand_clear){
    MemoryIndex tree;
    CHECK_EQ(tree.height(), std::size_t{0});

    REQUIRE(tree.insert(MemoryRecord{250,"newEntry"}));
    CHECK_EQ(tree.height(), std::size_t{1});
    CHECK(!tree.insert(MemoryRecord{250,"Same"})); //no dupe IDs
    CHECK_EQ(tree.size(), std::size_t{1});

    std::vector<std::uint64_t> nums{2, 212, 5, 306, 309, 310, 564};
    for (std::uint64_t num: nums){   
        REQUIRE(tree.insert(MemoryRecord{num,"Entry "}));
    }

    CHECK_EQ(tree.height(),std::size_t{5}); //longest path is  250 -> 306 -> 309 -> 310 -> 564
    CHECK(tree.find(511) == nullptr);

    tree.clear();
    CHECK_EQ(tree.size(), std::size_t{0});
    CHECK_EQ(tree.height(), std::size_t{0});


}

TEST(bst_1000_shuffle_seq){
    MemoryIndex tree;
    for(std::size_t id = 1; id <= 1000; id++){
        REQUIRE(tree.insert(MemoryRecord{id, "New"}));
    }

    CHECK_EQ(tree.height(),std::size_t{1000});

    std::vector<int> idNums(1000);
    for (std::size_t i = 1; i <= 1000; i++){
        idNums[i-1] = i;
    }

    std::mt19937 rng(511);
    std::shuffle(idNums.begin(),idNums.end(), rng);

    MemoryIndex tree_2;

    for (std::size_t id: idNums){
        REQUIRE(tree_2.insert(MemoryRecord{id, "NewEd"}));
    }

    CHECK(tree_2.height() < tree.height());

    std::cout << "Sequential height is " << tree.height() << " and shuffled height is " << tree_2.height() << std::endl;
}

TEST(ctx_overbudget){
    std::vector<ContextItem> c_items{{Role::System,100,false},{Role::Tool,50,false},{Role::User,67,true},{Role::User,12,false},{Role::Tool,100,true}};

    ContextPlan plan = select_context(c_items,200,2);

    CHECK_EQ(plan.keep, (std::vector<std::size_t>{0,2,3,4}));
    CHECK_EQ(plan.total_tokens,std::size_t{279});
    CHECK(plan.over_budget);

}

TEST(ctx_within_budget){
    std::vector<ContextItem> c_items{{Role::System,100,false},{Role::System,50,true},{Role::User,67,true},{Role::User,12,false},{Role::Tool,100,true}};
    ContextPlan plan = select_context(c_items,350,0);


    CHECK_EQ(plan.keep,(std::vector<std::size_t>{0,1,2,3,4}));
    CHECK_EQ(plan.total_tokens,std::size_t{329});
    CHECK(!plan.over_budget);

    ContextPlan plan_2 = select_context(c_items,10,10);

    CHECK_EQ(plan_2.keep, (std::vector<std::size_t>{0,1,2,3,4}));
    CHECK_EQ(plan_2.total_tokens, std::size_t{329});
    CHECK(plan_2.over_budget);

}

TEST(pol_all_policy){
    AllowlistPolicy allowedCommand({"ls", "echo"}); //realistic commands
    CommandRequest req1;
    req1.program = "ls";

    CHECK(allowedCommand.evaluate(req1).kind == Decision::Kind::Allow);
    CommandRequest req2;
    req2.program = "rm";

    CHECK(allowedCommand.evaluate(req2).kind == Decision::Kind::Deny);

    ArgumentPatternPolicy pattern({"","?","#","rm -rf"});// no empty allowed
    CommandRequest prog;
    prog.program = "echo";
    prog.args = {"ECE 309"};
    CHECK(pattern.evaluate(prog).kind == Decision::Kind::Allow);

    CommandRequest deny;
    deny.program = "rm";
    deny.args = {"-rf"};

    CHECK(pattern.evaluate(deny).kind == Decision::Kind::Deny);

    ConfirmPolicy confirmedPolicies({"git","make"});
    CommandRequest req3;
    req3.program = "git";

    CHECK(confirmedPolicies.evaluate(req3).kind == Decision::Kind::Ask);
    CHECK(confirmedPolicies.evaluate(prog).kind == Decision::Kind::Allow);

}

TEST(pol_zeromax){
    ManualClock clk_set(46);
    RateLimitPolicy limit(0,23.0,clk_set);
    CommandRequest req;
    req.program = "echo";

    CHECK(limit.evaluate(req).kind == Decision::Kind::Deny);
    CHECK(limit.tracked() == std::size_t{0});
}

TEST(pol_predence_nullptr){
    PolicyChain chain1;
    CHECK(!chain1.add(nullptr));
    CHECK_EQ(chain1.size(),std::size_t{0});

    CommandRequest req;
    req.program = "rm";

    Decision eval = chain1.evaluate(req);
    CHECK(eval.kind == Decision::Kind::Deny);

    CHECK_EQ(eval.policy, std::string("chain"));

    auto ls = std::make_unique<PolicyChain>(); //nested chain

    REQUIRE(ls -> add(std::make_unique<AllowlistPolicy>(std::vector<std::string>{"ls"})));

    PolicyChain chain2;
    auto random = std::make_unique<FixedPolicy>(Decision::Kind::Allow, "random");
    FixedPolicy* r = random.get();

    REQUIRE(chain2.add(std::move(ls)));
    REQUIRE(chain2.add(std::move(random)));

    Decision final_decision = chain2.evaluate(req);
    CHECK(final_decision.kind == Decision::Kind::Deny);
    CHECK_EQ(final_decision.policy, std::string("allowlist"));
    CHECK_EQ(r -> calls, 0);

}

TEST(graph_chain){
    DepGraph graph1;

    CHECK(graph1.add_node("LENOVO"));
    CHECK(graph1.add_node("SAMSUNG"));
    CHECK(graph1.add_node("LG"));
    CHECK(graph1.add_edge("LENOVO", "SAMSUNG"));
    CHECK(graph1.add_edge("SAMSUNG","LG"));

    std::vector<std::string> order;
    std::string error;
    REQUIRE(graph1.order_from("LENOVO", &order, &error));
    CHECK_EQ(order, (std::vector<std::string>{"LG", "SAMSUNG", "LENOVO"}));

    DepGraph s_loop;
    CHECK(s_loop.add_node("blue"));
    CHECK(s_loop.add_node("orange"));
    CHECK(s_loop.add_edge("blue", "orange"));
    CHECK(s_loop.add_edge("orange","orange"));

    CHECK(!s_loop.order_from("blue",&order,&error));
    CHECK_EQ(error, std::string("cycle: orange -> orange"));

    DepGraph three_n_cycle;

    CHECK(three_n_cycle.add_node("Knicks"));
    CHECK(three_n_cycle.add_node("Cavs"));
    CHECK(three_n_cycle.add_node("Hornets"));

    CHECK(three_n_cycle.add_edge("Knicks","Cavs"));

    CHECK(three_n_cycle.add_edge("Cavs","Hornets"));
    CHECK(three_n_cycle.add_edge("Hornets","Knicks"));
    CHECK(!three_n_cycle.order_from("Knicks", &order, &error));
    CHECK_EQ(error, std::string("cycle: Knicks -> Cavs -> Hornets -> Knicks"));

    DepGraph missing_exact;
    CHECK(missing_exact.add_node("UNC"));
    CHECK(missing_exact.add_node("State"));
    CHECK(missing_exact.add_node("Duke"));
    CHECK(missing_exact.add_edge("UNC","State"));
    CHECK(missing_exact.add_edge("UNC","Duke"));
    CHECK(missing_exact.add_edge("UNC", "Imperial College London"));

    CHECK(!missing_exact.order_from("UNC",&order, &error));
    CHECK_EQ(error, std::string("missing: Imperial College London (required by UNC)"));

    DepGraph dependents_ordering;
    std::vector<std::string> movies = {"Endgame", "Into the spiderverse", "Secret Wars", "Doomsday"};

    CHECK(dependents_ordering.add_node("Avengers"));
    CHECK(dependents_ordering.add_node("Endgame"));
    CHECK(dependents_ordering.add_node("Secret Wars"));
    CHECK(dependents_ordering.add_node("Into the spiderverse"));
    CHECK(dependents_ordering.add_node("Doomsday"));

    CHECK(dependents_ordering.add_edge("Endgame", "Avengers"));
    CHECK(dependents_ordering.add_edge("Secret Wars", "Avengers"));
    CHECK(dependents_ordering.add_edge("Into the spiderverse", "Avengers"));
    CHECK(dependents_ordering.add_edge("Doomsday", "Endgame")); 
    
    CHECK_EQ(dependents_ordering.dependents("Avengers"), movies);

}

TEST(index_posting_rank_tie_avg){
    SkillIndex index;
    index.add(0,"RSV VERILOG git verilog");
    index.add(1, "cpp VERILOG RSV");
    REQUIRE(index.postings("verilog") != nullptr);
    CHECK_EQ(*index.postings("verilog"), (std::vector<std::size_t>{0,1}));
    std::string word = "lemon";

    std::vector<std::size_t> sizes = {100,1000,5000};

    for (std::size_t size : sizes){
        SkillIndex index;

        std::vector<std::string> document;
        for (std::size_t j = 0; j < size; j++){
            std::string temp = word + std::to_string(j % 5000);
            document.push_back(temp);
            index.add(j,temp);
        }



        auto clock_start_1 = std::chrono::steady_clock::now();

        for (int i = 0; i < 20; i++){
            index.search("lemon6",3);
        }

        auto clock_stop_1 = std::chrono::steady_clock::now();

        for (int i = 0; i < 20; i++){
            linear_search(document, "lemon6", 3);
        }

        auto clock_stop_2 = std::chrono::steady_clock::now();

        double index_time_ms = std::chrono::duration<double, std::milli>(clock_stop_1 - clock_start_1).count() / 20;
        double linear_time_ms = std::chrono::duration<double, std::milli>(clock_stop_2 - clock_stop_1).count() / 20;

        std::cout << "For size: " << size << " documents, the index speed was " << index_time_ms << " and the linear was " << linear_time_ms << " ,which were both in millisecond, for \"lemon6\"" << std::endl;
    }


}


int main(int argc, char** argv) { return mt::run_all(argc, argv); }
