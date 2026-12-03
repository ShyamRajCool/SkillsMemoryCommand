// src/skills/skill_index.cpp — YOU IMPLEMENT. Spec §6.3.

#include "skills/skill_index.h"
#include "util/min_heap.h"
#include "util/text.h"
#include  <unordered_map>
void SkillIndex::add(std::size_t doc_id, std::string_view text) {
    // TODO
    // Clue: use unique_tokens(text), not tokenize(text): a word that appears
    // twice in one document must post its doc_id only once.
    for (const std::string& word: unique_tokens(text)){
        postings_[word].push_back(doc_id);
    }
}

const std::vector<std::size_t>* SkillIndex::postings(std::string_view word) const {
    // TODO
    // Clue: the map's keys are std::string, so find(word) with a
    // string_view does not compile in C++17: use find(std::string(word)).
    // Return the address of the vector inside the map (&it->second).

    auto it = postings_.find(std::string(word));
    if (it == postings_.end()){
        return nullptr;
    }
    else{
        return &it -> second;
    }

}

std::size_t SkillIndex::word_count() const noexcept {
    // TODO
    return postings_.size();

}

struct Doc_matching{
    std::size_t doc_id;
    std::size_t score;
};

//helps find if a has a lower score than  b. If both are tied, then it is based on doc_id
//this is needed for the top_k function call
bool Less(const Doc_matching& a, const Doc_matching& b){
    if (a.score < b.score){
        return true;
    }
    else if (a.score > b.score){
        return false;
    }
    else{
        if (a.doc_id > b.doc_id){
            return true;
        }
        else{
            return false;
        }
    }
}

std::vector<std::size_t> SkillIndex::search(std::string_view query, std::size_t k) const {
    // TODO: score documents using only the posting lists of the query's
    // words, then rank with top_k().
    // Clues:
    //  * Count with  std::unordered_map<std::size_t, std::size_t> score;
    //    walking the posting list of each word of unique_tokens(query)
    //    (a repeated query word counts once).
    //  * Put (score, doc_id) pairs in a vector and call top_k with a
    //    comparator meaning "a is WORSE than b": lower score is worse; with
    //    equal scores the LARGER doc_id is worse.
    //  * Don't copy the lambda in skill_index_linear.cpp: that one is a
    //    std::sort order ("a comes first"), the opposite direction.

    std::vector<std::size_t> temp;

    if (k == 0){
        return temp;
    }

   
    std::unordered_map<std::size_t, std::size_t> score; //query word # found holder

    for (const std::string& word: unique_tokens(query)){
        auto it = postings_.find(word);
        if (it != postings_.end()){ //exists
            for (std::size_t quer_docu : it -> second){
                score[quer_docu] = score[quer_docu] + 1;
            }
        }
    }

    std::vector<std::pair<std::size_t, std::size_t>> pd_scores; //per document scores

    std::vector<Doc_matching> doc_match_vector;

    for (const auto& j: score){ //score doc into vector to be used for top_k
        Doc_matching d;
        d.doc_id = j.first;
        d.score = j.second;
        doc_match_vector.push_back(d);
    }

    //specified k number of results provided
    std::vector<Doc_matching> K_result = top_k(doc_match_vector,k,Less);
    std::vector<std::size_t> done;
    for(const Doc_matching& d: K_result){
        done.push_back(d.doc_id);
    }
    return done;

}
