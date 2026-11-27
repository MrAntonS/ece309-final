# Final Project Design Log

**Author:** Anton Saenko  
**P2 code:** My Project 2 code, carried forward from my Project 3 repository.  
**P3 code:** My Project 3 code, carried forward unchanged.  
**Tools used:** No AI assistant was used. Linux CMake/C++ toolchain with AddressSanitizer and UndefinedBehaviorSanitizer for building and testing. All timing results below were measured from the compiled test executable on the development system.

## 1. LRU cache: pointer operations and O(1) behavior

The LRU representation uses an `unordered_map<Key, Node*>` to locate entries and a custom doubly linked list to maintain recency. The head is the most recently used key and the tail is the least recently used. A `get` hit on a middle node `X` changes: `X->prev->next = X->next`, `X->next->prev = X->prev`, `X->prev = nullptr`, `X->next = head_`, `head_->prev = X`, and `head_ = X`. The first two unlink it; the last four reinsert it at the head.

At capacity, `put` evicts the tail: `tail_ = tail_->prev`, followed by `tail_->next = nullptr` when nonempty; otherwise `head_ = nullptr`. The implementation then erases the victim's key from the map **before** deleting the node, increments the eviction counter, creates a new node, sets `node->prev = nullptr` and `node->next = head_`, updates the former head's `prev` or sets `tail_` if empty, sets `head_ = node`, and inserts the new map entry. Constant pointer updates and expected O(1) hashing make both operations O(1) on average. Tests cover capacity limits, updates, and erasure.

## 2. Binary heap and top-k selection

The heap stores its complete binary tree in a vector. `push` sifts a new element upward; `pop` replaces the root with the last element and sifts it down. The tree height is O(log n), so each operation costs O(log n). Comparisons use `Less`, supporting custom lambdas.

`top_k` retains at most k candidates in a min-heap. When full, an item replaces the minimum only if better. Each of n elements costs at most O(log k), plus O(k log k) for result extraction. Thus the complete bound is O(n log k), rather than sorting all n values in O(n log n), with O(k) auxiliary storage. In a test on 100,000 random integers with k = 10, `top_k` took **3.032 ms** and full sorting took **40.320 ms**. These are sanitizer-enabled measurements.

## 3. Binary-search-tree degeneration

I measured the BST height after inserting IDs from 1 through 1,000 in two orders. Increasing-order inserts produced height **1,000**, while a seeded shuffle produced height **25**. Increasing IDs always insert along the right spine, creating a linked list. A `find` on a deep node therefore takes O(n) rather than the O(log n) behavior usually expected of a reasonably shaped tree. AVL rotations would maintain logarithmic height, but the core spec requires an unbalanced BST.

BST removal updates the parent-to-child link to handle leaf and single-child deletions. For a node with two children, it copies the in-order successor's record and splices the successor's right subtree into its old position. Tests cover these cases and randomized operations against `std::map`.

## 4. Why DFS requires three colors

Skill loading requires a dependency-first depth-first traversal. White = unseen, gray = active path, black = finished; only gray edges prove cycles. A two-color algorithm that considers any edge to an already visited vertex a cycle would fail on the diamond `a -> b`, `a -> c`, `b -> d`, `c -> d`. After processing `d` through `b`, the traversal meets `d` again through `c`; this is sharing, not a cycle. The black state distinguishes it from a gray ancestor. Nodes are emitted on return from DFS, giving a dependency-before-dependent order. The recursion path is retained to format exact cycle error messages. Dependents use reverse-edge BFS and alphabetic ordering per level.

## 5. Inverted-index timings

The inverted index maps each normalized word to document IDs containing it. Deduplicated queries count only the documents in matching postings. Its score comparison prefers more matches and then the smaller document ID, using the custom bounded-heap `top_k` rather than sorting all candidates. The linear baseline tokenizes every document for each query.

| Documents | Index (ms/query) | Linear scan (ms/query) |
|---:|---:|---:|
| 100 | 0.00771 | 0.23184 |
| 1,000 | 0.03578 | 2.45262 |
| 5,000 | 0.08835 | 12.03687 |

Thirty-query averages agreed with `linear_search`. Indexing scales better on this workload, although common terms still have long postings.

## 6. Command-policy threat model

The default chain rejects command lines containing particular forbidden substrings, rejects programs outside the exact allowlist, asks for confirmation on selected programs, and caps requests in a sliding one-minute window. Earlier denials short-circuit, so rejected commands do not consume the later rate-limit allowance. Commands are **simulated**, not executed, so the demo cannot actually delete files. This would not secure real execution: allowlisted `python3` can perform harmful actions beyond substring checks. Production use needs argument validation and sandboxing.

## 7. What I would redesign

I would use temporary RAII ownership during LRU insertion: a failed hash-map allocation could otherwise leak the new node. Command matching should also validate structured arguments rather than substrings.
