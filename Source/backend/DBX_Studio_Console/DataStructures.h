#ifndef DBX_DATA_STRUCTURES_H
#define DBX_DATA_STRUCTURES_H

#include "Database.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace dbx {

using namespace std;

// Hash table index. One key can point to multiple matching records.
class HashTableIndex {
public:
    explicit HashTableIndex(size_t expectedItems);
    void insert(const Value& key, size_t recordIndex, uint64_t& comparisons);
    vector<size_t> find(const Value& key, uint64_t& comparisons) const;

private:
    struct Slot {
        bool occupied = false;
        Value key = int32_t{0};
        vector<size_t> records;
    };

    vector<Slot> slots_;
    size_t mask_ = 0;
};

// Basic, unbalanced binary search tree.
class BinarySearchTree {
public:
    ~BinarySearchTree();
    void insert(const Value& key, size_t recordIndex, uint64_t& comparisons);
    vector<size_t> find(const Value& key, uint64_t& comparisons) const;

private:
    struct Node {
        explicit Node(const Value& value) : key(value) {}
        Value key;
        vector<size_t> records;
        unique_ptr<Node> left;
        unique_ptr<Node> right;
    };

    unique_ptr<Node> root_;
};

// Self-balancing binary search tree.
class AvlTree {
public:
    void insert(const Value& key, size_t recordIndex, uint64_t& comparisons);
    vector<size_t> find(const Value& key, uint64_t& comparisons) const;

private:
    struct Node {
        explicit Node(const Value& value) : key(value) {}
        Value key;
        vector<size_t> records;
        int height = 1;
        unique_ptr<Node> left;
        unique_ptr<Node> right;
    };

    static int height(const unique_ptr<Node>& node);
    static void updateHeight(Node& node);
    static unique_ptr<Node> rotateLeft(unique_ptr<Node> root);
    static unique_ptr<Node> rotateRight(unique_ptr<Node> root);
    static unique_ptr<Node> insertNode(unique_ptr<Node> node, const Value& key,
                                            size_t recordIndex, uint64_t& comparisons);

    unique_ptr<Node> root_;
};

// Trie used for searching strings by prefix.
class TrieIndex {
public:
    ~TrieIndex();
    void insert(const string& key, size_t recordIndex, uint64_t& comparisons);
    vector<size_t> findPrefix(const string& prefix,
                                        uint64_t& comparisons) const;

private:
    struct Node {
        vector<pair<unsigned char, unique_ptr<Node>>> children;
        vector<size_t> recordsBelow;
    };

    static Node* findChild(Node* node, unsigned char character, uint64_t& comparisons);
    static const Node* findChild(const Node* node, unsigned char character,
                                 uint64_t& comparisons);

    Node root_;
};

} // namespace dbx

#endif
