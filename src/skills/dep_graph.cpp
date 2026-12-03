// src/skills/dep_graph.cpp — YOU IMPLEMENT. Spec §6.2.

#include "skills/dep_graph.h"
#include <queue>
#include <unordered_set>
#include <algorithm>

bool DepGraph::add_node(const std::string& name) {
    if (requires_.find(name) != requires_.end()){//node exists
        return false;
    }
    else{//new node
        requires_[name] = std::vector<std::string>();
        return true;
    }
}

bool DepGraph::add_edge(const std::string& from, const std::string& to) { // can help create from and to on the spot
    if (requires_.find(from) == requires_.end()){ //from isn't a node
        return false; 
    }
    else{
        auto node = requires_.find(from);
        std::vector<std::string>& require = node -> second;
        for (const std::string& existing : require) {  //loop for checking the same edge existence
            if (existing == to) {
                return false;                             
            }        
        }
        require.push_back(to); //bilateral connection
        required_by_[to].push_back(from);
        return true;
    }

}

bool DepGraph::has_node(const std::string& name) const {
    if (requires_.find(name) != requires_.end()){
        return true;
    }
    else{
        return false;

    }
}

std::size_t DepGraph::node_count() const noexcept {
    return requires_.size();

}

const std::vector<std::string>& DepGraph::requirements(const std::string& name) const {
    // TODO: return the stored list; for an unknown name return a reference
    // to an empty vector that outlives the call (e.g. a function-local
    // static const).
    static const std::vector<std::string> storList;
    auto list = requires_.find(name);
    if (list == requires_.end()){
        return storList;
    }
    else{
        return list -> second;
    }

}

bool DepGraph::dfs(const std::string& node, std::unordered_map<std::string, int>& color, std::vector<std::string>& path, std::vector<std::string>* out,std::string* error) const{
    int gray = 1; //current path
    int black = 2; //finished
    //white means it doesn't exist in graph


    color[node] = gray;

    path.push_back(node); //node on current path

    for(const std::string& edge: requirements(node)){//iteration through edges
        if (!has_node(edge)){//checks to see if doesn't exist and gives missing error
            *error = "missing: " + edge + " (required by " + node + ")";
            return false;
        }

        auto color1 = color.find(edge);

        if (color1 != color.end()){
            if (color1 -> second == gray){
                std::size_t i = 0;
                while (path[i] != edge){//iterate until edge is on the path, as it is known to be there
                    i = i + 1;
                }

                std::string cycle_descrip = "cycle: ";
                for (std::size_t j = i; j < path.size(); j++){
                    cycle_descrip = cycle_descrip + path[j] + " -> ";
                }

                cycle_descrip = cycle_descrip + edge; //cycle descript built
                *error = cycle_descrip;
                return false;
            }
        }
        else{//white condition
            if (dfs(edge,color,path,out,error) == false){
                return false;
            }
        }
    }

    color[node] = black;
    path.pop_back(); //current path exit
    out -> push_back(node);
    return true;
}

bool DepGraph::order_from(const std::string& root, std::vector<std::string>* out,
                          std::string* error) const {
    // TODO: DFS with three colors (white / gray = on the current path /
    // black = finished). Spec §6.2 gives the exact error strings, and
    // Appendix D traces the diamond.
    // Clues:
    //  * Keep a vector<string> path of the gray nodes: push_back when a node
    //    turns gray, pop_back when it turns black. When an edge reaches a
    //    gray node x, the cycle is the part of path from x to the end, then
    //    x again. Check yourself with a>b, a>c, c>a: the answer is
    //    "cycle: a -> c -> a" (b is already finished and must not appear).
    //  * Append a node to *out when it turns BLACK (after its requirements),
    //    never when it turns gray.
    //  * Order of checks for each edge: missing node, then gray (cycle),
    //    then white (visit). Black: skip, that is not a cycle.
    //  * Separators are exactly " -> " (space, dash, greater-than, space).
    
    if (!has_node(root)){
        *error = "unknown: " + root;
        return false;
    }

    out -> clear(); //fresh start
    std::unordered_map<std::string, int> color_map; //empty graph
    std::vector<std::string> path; //all gray graph

    return dfs(root,color_map,path,out,error);
 
}

std::vector<std::string> DepGraph::dependents(const std::string& name) const {
    // TODO: BFS over the reversed edges.
    // Clues:
    //  * Mark `name` itself as seen before you start, so a cycle can't add
    //    it to the result.
    //  * The order is by (distance, name). Easiest: sort each BFS level
    //    alphabetically before appending it. Sorting the whole result by
    //    name alone loses the nearest-first order.
    //  * std::queue<std::pair<std::string, int>> (node, distance) works, or
    //    process one level (a vector) at a time.

    //frontier based approach

    std::queue<std::pair<std::string,int>> frontier;
    std::vector<std::pair<int, std::string>> found; 
    frontier.push(std::make_pair(name,0));

    std::unordered_set<std::string> discovered; //unique nodes queue

    discovered.insert(name);

    while(!frontier.empty()){
        std::string node = frontier.front().first;
        std::size_t distance = frontier.front().second;

        frontier.pop();

        auto it = required_by_.find(node); //node relationship established
        if (it != required_by_.end()){
            for(const std::string& j : it -> second){
                if (discovered.find(j) == discovered.end()){
                    discovered.insert(j);
                    frontier.push(std::make_pair(j,distance + 1));
                    found.push_back(std::make_pair(distance + 1, j));
                }
            }
        }
    }

    std::sort(found.begin(),found.end()); //distance -> name
    std::vector<std::string> done;

    for (const auto& node: found){
        done.push_back(node.second); //name only kept
    }
    return done;
}
