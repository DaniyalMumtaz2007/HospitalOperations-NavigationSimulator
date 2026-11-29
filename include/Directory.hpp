#ifndef DIRECTORY_HPP
#define DIRECTORY_HPP

#include <string>
#include <vector>

struct TrieNode {
    static constexpr int ALPHABET_SIZE = 128;
    TrieNode* children[ALPHABET_SIZE];
    std::vector<int> record_ids;
    bool is_end_of_word;

    TrieNode();
    ~TrieNode();
};

class Directory {
private:
    TrieNode* root;

    void clear(TrieNode* node);
    void collectAll(TrieNode* node, std::vector<int>& results) const;
    bool removeHelper(TrieNode* current, const std::string& key, size_t depth, int record_id, bool& removed);
    bool hasChildren(TrieNode* node) const;

public:
    Directory();
    ~Directory();

    Directory(const Directory&) = delete;
    Directory& operator=(const Directory&) = delete;

    void insert(const std::string& key, int record_id);
    std::vector<int> searchExact(const std::string& key) const;
    std::vector<int> searchPrefix(const std::string& prefix) const;
    bool remove(const std::string& key, int record_id);
};

#endif // DIRECTORY_HPP