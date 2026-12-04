# Final Project Design Log
**Author:** <Shyam Rajaram> · **P2 code used:** <my own> · **P3 code used:** <my own>
**Tools used:** <Claude Pro: I used claude to read through the specification to help me understand what I needed to do and what I needed to read through in order to create code. It gave me a gameplan|schedule to follow. I also asked it to teach me about the LRU Cache, inverted index, new DFS methodology alongside tid bits of information. In addition, I also used it for numerous errors in linux when I had to build my code. I used various online resources, like Stack Overflow to understand the time and also for the random number generation (mt19937). I also used lectures as some of the code is given there, like for BST, graphs, and searching >


## 1. LRU cache: why get and put are O(1)
As the cache is implemented through a hashmap, get is always through the key based retrieval. With the find() operation, the key is found without using any iterative techniques. Overall, there aren't many iterative techniques as cache needs speed, and the access is very quick through the key based approach. The erase and insert aren't mutually exclusive, so they need to be done quickly. O(1) is needed for this application, so put is also used with a pointer/key based approach.

For [1,3,5,4,6] (in the appendix), with a capacity of 5, move_to_front(5), unlink(5), pushfront(5) is called. With unlink(5), 5 is deattached and 3 and 4 are connected in DLL format, so their next and prev pointers change. Then, 5 gets placed at the front, causing 5's prev pointer to be null and the next pointer to be 1. 1's prev pointer changes from null to 5: {5,1,3,4,6}.

For a put of the number 7, the cache is full and it is a miss. The victim is the tail, so 4's next pointer is null and the previous is still 3. However, 6 is erased and deleted. This is required to happen in that order because of the key being checked. Then, after that, the size is 4, so 7 is inserted at the head. 7's prev is null and it's next is 5: {7,5,1,3,4}.

## 2. Heap and top_k

For a size k min heap, a new item entering is O (log k) because of sift/percolate up of something that should go to the root. For the n items that needs to happen to, then it is O(n log k). For n = 100,000 and k = 10, the top_k was 0.200818 ms and the sort was 10.5072 ms.


## 3. BST height

When inserted in order, the height was 1000, and when shuffed, the height was 20. With just a sequential increasing insert, so everything goes right. It still qualifies like a BST, like in class, but it's just a linked list. The find for a degenerated tree is O(N), which is bad, because it should be O(log n) average case, but then again there is this denegrated case. This defeats the purpose of using a tree. What would fix it would be an AVL Tree, in which using rotations balance itself by calculating with the cost of overhead being the height, the balance factor, and the functions that are needed for its implementation.

## 4. Three colors in DFS

Gray and black represent two different states in the process of a DFS. Gray means that it is within the search being conducted and can be thought of it not being retraced to just yet. Black means that is has already been traced to and out, the path has been explored, and this happened on an earlier branch, so the current one is still fine go do. For the example of a visited/non-visited DFS a -> b, a -> c, b -> d, and c -> d (appendix example), is a good one. For the right side a -> c happens, but since d has already been visited, it says cycle. This is completely incorrect as it needs to go back to c and a. The three colors is important for this to not happen.

## 5. Inverted index vs. linear scan

| documents | index (ms/query) | linear (ms/query) |
|---|---|---|
| 100 | 0.00047305 | 0.0146567 |
| 1,000 | 0.00041375 | 0.158962  |
| 5,000 | 0.0005707  | 0.77187 |

The trend observed is that linear, as the name states, linearly grows. Index remains largely stagnant. Lemon6 is unique and doesn't repeat, so it is O(1) for index, but it is O(N) for linear since it needs to look through everything.

## 6. Threat model

The default policy chain defends against any malicious commands like rm -rf or special privlege like sudo. A full list is the following: {";", "|", "&", "`", "$(", ">", "<", "rm -rf", "sudo"}. However, it doesn't defend against "ls", "cat", "echo", "grep", "wc", "head", "tail", "git", "make", "g++", and "python3" or "git", "make", and "g++", "python3". Though the later is on an approval basis, it depends on the use case as grep is a dangerous one if someone got remote access or physical access to the device.

## 7. What I would design differently
In retrospect, something fun would have been implementing the AVL to protect against the BST's degeneration into a LL. I enjoyed learning about binary search on a sorted list in a prior class, but having this BST, and the possibility of a balanced one, would have been interesting to implement. Of course, this comes with the overhead that needs to be added. 
