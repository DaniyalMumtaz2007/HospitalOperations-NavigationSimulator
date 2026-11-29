#include "Directory.hpp"
#include <algorithm>

TrieNode::TrieNode() : is_end_of_word(false) {
    for (int i = 0; i < ALPHABET_SIZE; ++i) {
        children[i] = nullptr;
    }
}

TrieNode::~TrieNode() {
    // Child cleanup is handled by Directory::clear()
}

Directory::Directory() {
    root = new TrieNode();
}

Directory::~Directory() {
    clear(root);
}

void Directory::clear(TrieNode* node) {
    if (!node) return;
    for (int i = 0; i < TrieNode::ALPHABET_SIZE; ++i) {
        clear(node->children[i]);
    }
    delete node;
}

void Directory::insert(const std::string& key, int record_id) {
    TrieNode* current = root;
    for (char ch : key) {
        int index = static_cast<unsigned char>(ch);
        if (index >= TrieNode::ALPHABET_SIZE) return;
        if (!current->children[index]) {
            current->children[index] = new TrieNode();
        }
        current = current->children[index];
    }
    current->is_end_of_word = true;
    current->record_ids.push_back(record_id);
}

std::vector<int> Directory::searchExact(const std::string& key) const {
    TrieNode* current = root;
    for (char ch : key) {
        int index = static_cast<unsigned char>(ch);
        if (index >= TrieNode::ALPHABET_SIZE || !current->children[index]) {
            return {};
        }
        current = current->children[index];
    }
    return current->is_end_of_word ? current->record_ids : std::vector<int>{};
}

void Directory::collectAll(TrieNode* node, std::vector<int>& results) const {
    if (!node) return;
    if (node->is_end_of_word) {
        results.insert(results.end(), node->record_ids.begin(), node->record_ids.end());
    }
    for (int i = 0; i < TrieNode::ALPHABET_SIZE; ++i) {
        collectAll(node->children[i], results);
    }
}

std::vector<int> Directory::searchPrefix(const std::string& prefix) const {
    TrieNode* current = root;
    for (char ch : prefix) {
        int index = static_cast<unsigned char>(ch);
        if (index >= TrieNode::ALPHABET_SIZE || !current->children[index]) {
            return {};
        }
        current = current->children[index];
    }
    std::vector<int> results;
    collectAll(current, results);
    return results;
}

bool Directory::hasChildren(TrieNode* node) const {
    for (int i = 0; i < TrieNode::ALPHABET_SIZE; ++i) {
        if (node->children[i]) {
            return true;
        }
    }
    return false;
}

bool Directory::removeHelper(TrieNode* current, const std::string& key, size_t depth, int record_id, bool& removed) {
    if (!current) return false;

    if (depth == key.size()) {
        auto it = std::find(current->record_ids.begin(), current->record_ids.end(), record_id);
        if (it != current->record_ids.end()) {
            current->record_ids.erase(it);
            removed = true;
            if (current->record_ids.empty()) {
                current->is_end_of_word = false;
            }
        }
        // Return true only if this node should be pruned by its parent
        return !current->is_end_of_word && !hasChildren(current);
    }

    int index = static_cast<unsigned char>(key[depth]);
    if (index >= TrieNode::ALPHABET_SIZE || !current->children[index]) {
        return false;
    }

    if (removeHelper(current->children[index], key, depth + 1, record_id, removed)) {
        delete current->children[index];
        current->children[index] = nullptr;
        // Don't prune root if current == root
        return (current != root) && !current->is_end_of_word && !hasChildren(current);
    }

    return false;
}

bool Directory::remove(const std::string& key, int record_id) {
    bool removed = false;
    removeHelper(root, key, 0, record_id, removed);
    return removed;
}