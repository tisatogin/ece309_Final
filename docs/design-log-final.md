# Final Project Design Log
**Author:** Tisa Togin · **P2 code used:** instructor reference · **P3 code used:** instructor reference
**Tools used:** Claude (AI assistant) for testing the data structures and drafting this log. Code style and C++ techniques follow *Beginning C++20* (Horton & Van Weert) and ECE 309 class notes; each source file lists the chapters it draws on.

Configured with `-DUSE_P2_REFERENCE=ON -DUSE_P3_REFERENCE=ON`. Measurements below come from a Release build without sanitizers (`-DMH_SANITIZE=OFF`); the graded build with ASan and UBSan passes the same 33 tests, just more slowly.

## 1. LRU cache: why get and put are O(1)

The cache pairs an `unordered_map<Key, Node*>` with a hand written doubly linked list modeled on the book's `Truckload` list with the previous pointer from Exercise 12-7 (`m_head` is most recent, `m_tail` least recent).

**(a) `get` hit on a middle node X** in `H ⇄ ... ⇄ P ⇄ X ⇄ N ⇄ ... ⇄ T`: one hash lookup finds X, then:

1. `P->m_next = N`
2. `N->m_previous = P`
3. `X->m_previous = nullptr`
4. `X->m_next = H`
5. `H->m_previous = X`
6. `m_head = X`

**(b) `put` of a new key K into a full cache:**

1. `victim = m_tail`, `m_tail = victim->m_previous`
2. `m_tail->m_next = nullptr`
3. `m_nodes.erase(victim->m_key)`, then `delete victim` (key read before delete)
4. `node = new Node{K, V}`, `node->m_next = m_head`
5. `m_head->m_previous = node`, `m_head = node`
6. `m_nodes[K] = node`

Neither list touches more than a fixed number of pointers, and nothing walks the list. The only variable cost is hashing, which is expected O(1), so both operations are expected O(1) regardless of capacity.

## 2. Heap and top_k

`top_k` keeps a min heap of at most k items: the best k so far, with the worst of them on top. Each of the n items costs one comparison with `top()` and, if it wins, a `pop` and a `push` on a heap of size k, each O(log k). The final drain is k pops. Total: O(n log k + k log k) = O(n log k) time and O(k) space.

Measured on 100,000 random ints, k = 10: **`top_k` 0.067 ms vs. `std::sort` 4.97 ms**, about 74 times faster.

## 3. BST height

Printed heights for ids 1 to 1000: **sequential 1000, shuffled 20.**

`remember` assigns ids 1, 2, 3, ... so every new id is larger than everything in the tree and becomes the right child of the previous node. The tree is a linked list whose height equals n, so `find`, `insert` and `remove` all become O(n) instead of O(log n). Shuffled insertion gives a height near 2 to 3 times log₂ n (log₂ 1000 ≈ 10, measured 20). Because a degenerate tree can be thousands of levels deep, I wrote `insert` and `find` as loops; the other operations are recursive. For two children, `remove` copies in the in-order successor and then removes that node, keeping its right child, which still fits on the stack for the 5,000 sequential ids my test inserts. The fix for the shape itself is a self balancing tree: AVL rotations would keep the height under about 1.44 log₂ n (about 15 for 1000 ids) no matter the insertion order.

## 4. Three colors in DFS

A two color DFS only knows "visited or not", so it cannot tell "this node is an ancestor on my current path" (a real cycle) from "this node was finished earlier through another branch" (harmless). Consider the diamond `a > b, a > c, b > d, c > d`. The DFS visits a, b, d and finishes d. Later it explores c and follows `c > d`. With two colors, d is "visited", so the algorithm reports `cycle: d`, which is wrong because there is no path from d back to c. With three colors, d is black (finished), so the edge is skipped; only an edge to a gray node, one still on the stack, closes a loop. My recursive DFS keeps a `path` vector: a node is pushed when it turns gray and popped when it turns black, so the cycle message is the path from x to the end, and finished nodes never appear in it.

## 5. Inverted index vs. linear scan

200 two word queries over generated documents of 12 words each, drawn from a 400 word vocabulary:

| documents | index (ms/query) | linear (ms/query) | speedup |
|---|---|---|---|
| 100 | 0.0005 | 0.089 | 164× |
| 1,000 | 0.0031 | 1.00 | 327× |
| 5,000 | 0.0159 | 5.55 | 350× |

Both grow roughly linearly with the collection, but for different reasons. The linear scan re-tokenizes every document on every query, so its cost is proportional to the total text. The index only walks the posting lists of the two query words; each list holds about 3% of the documents here, so its cost is proportional to the matches, not the collection.

## 6. Threat model

The default chain blocks the obvious shell attacks: chaining or redirecting (`;`, `|`, `&`, `>`, `<`), command substitution (`` ` ``, `$(`), `sudo`, `rm -rf`, any program not on the allowlist, and runaway loops through the rate limit. It puts a human in the loop for `git`, `make`, `g++` and `python3`. It does not defend against what an allowed program can do with harmless looking arguments: `python3 -c "import os; os.remove('x')"` is caught only by the `;`, and `python3 evil.py` or `make` with a malicious Makefile runs arbitrary code once the user types y. Pattern matching on the command line is also easy to evade (`rm -r -f`, `rm -fr`), and `cat` or `grep` can read any file, so secrets could still leak through tool results.

## 7. What I would design differently

I would replace substring patterns with a parser that splits the command into program, flags and paths, then apply rules to each part: deny dangerous flag combinations however they are spelled, and restrict file arguments to the workspace. I would also make `MemoryIndex` an AVL tree from the start, since ids are always sequential and the unbalanced tree hits its worst case in every real session.
