#include "DataStructures.h"

#include <cstring>
#include <limits>

using namespace std;

namespace dbx {
namespace {

// Mix the bits so nearby numbers are spread across different hash slots.
uint64_t mix(uint64_t value) {
    value += 0x9E3779B97F4A7C15ULL;
    value = (value ^ (value >> 30)) * 0xBF58476D1CE4E5B9ULL;
    value = (value ^ (value >> 27)) * 0x94D049BB133111EBULL;
    return value ^ (value >> 31);
}

// Create a hash value for any supported database data type.
uint64_t hashValue(const Value& key) {
    uint64_t hash = 0;

    if (holds_alternative<string>(key)) {
        // Use a character-by-character hash for strings.
        hash = 1469598103934665603ULL;
        const string& text = get<string>(key);
        for (unsigned char character : text) {
            hash ^= character;
            hash *= 1099511628211ULL;
        }
    }
    else if (holds_alternative<double>(key)) {
        // Use the actual 8 bytes of the double. Treat -0 and +0 as equal.
        double number = get<double>(key);
        if (number == 0.0) number = 0.0;
        memcpy(&hash, &number, sizeof(hash));
    }
    else if (holds_alternative<bool>(key)) {
        hash = get<bool>(key) ? 1 : 0;
    }
    else if (holds_alternative<int32_t>(key)) {
        hash = static_cast<uint64_t>(get<int32_t>(key));
    }
    else {
        hash = static_cast<uint64_t>(get<int64_t>(key));
    }

    return mix(hash);
}

} // namespace

// The table uses linear probing and keeps its capacity as a power of two.
HashTableIndex::HashTableIndex(size_t expectedItems) {
    size_t capacity = 8;
    const size_t target = expectedItems > (numeric_limits<size_t>::max() / 2)
        ? numeric_limits<size_t>::max() : expectedItems * 2;
    while (capacity < target && capacity <= numeric_limits<size_t>::max() / 2) {
        capacity *= 2;
    }
    slots_.resize(capacity);
    mask_ = capacity - 1;
}

// Add a key. Duplicate keys share one slot and store several record positions.
void HashTableIndex::insert(const Value& key, size_t recordIndex, uint64_t& comparisons) {
    size_t position = static_cast<size_t>(hashValue(key)) & mask_;
    for (size_t attempts = 0; attempts < slots_.size(); ++attempts) {
        Slot& slot = slots_[position];
        if (!slot.occupied) {
            slot.occupied = true;
            slot.key = key;
            slot.records.push_back(recordIndex);
            return;
        }
        ++comparisons;
        if (compareValues(slot.key, key) == 0) {
            slot.records.push_back(recordIndex);
            return;
        }
        position = (position + 1) & mask_;
    }
}

// Look for a key and return every record position stored for it.
vector<size_t> HashTableIndex::find(const Value& key, uint64_t& comparisons) const {
    size_t position = static_cast<size_t>(hashValue(key)) & mask_;
    for (size_t attempts = 0; attempts < slots_.size(); ++attempts) {
        const Slot& slot = slots_[position];
        if (!slot.occupied) return {};
        ++comparisons;
        if (compareValues(slot.key, key) == 0) return slot.records;
        position = (position + 1) & mask_;
    }
    return {};
}

// Delete nodes iteratively so a very unbalanced BST does not cause deep recursion.
BinarySearchTree::~BinarySearchTree() {
    vector<Node*> pending;
    if (root_) pending.push_back(root_.release());
    while (!pending.empty()) {
        Node* node = pending.back();
        pending.pop_back();
        if (node->left) pending.push_back(node->left.release());
        if (node->right) pending.push_back(node->right.release());
        delete node;
    }
}

void BinarySearchTree::insert(const Value& key, size_t recordIndex,
                              uint64_t& comparisons) {
    unique_ptr<Node>* current = &root_;
    while (*current) {
        ++comparisons;
        const int order = compareValues(key, (*current)->key);
        if (order == 0) {
            (*current)->records.push_back(recordIndex);
            return;
        }
        current = order < 0 ? &(*current)->left : &(*current)->right;
    }
    *current = make_unique<Node>(key);
    (*current)->records.push_back(recordIndex);
}

vector<size_t> BinarySearchTree::find(const Value& key,
                                               uint64_t& comparisons) const {
    const Node* current = root_.get();
    while (current) {
        ++comparisons;
        const int order = compareValues(key, current->key);
        if (order == 0) return current->records;
        current = order < 0 ? current->left.get() : current->right.get();
    }
    return {};
}

// A missing child has height zero.
int AvlTree::height(const unique_ptr<Node>& node) {
    return node ? node->height : 0;
}

void AvlTree::updateHeight(Node& node) {
    const int leftHeight = height(node.left);
    const int rightHeight = height(node.right);
    node.height = 1 + (leftHeight > rightHeight ? leftHeight : rightHeight);
}

// AVL rotations restore balance after an insertion.
unique_ptr<AvlTree::Node> AvlTree::rotateRight(unique_ptr<Node> root) {
    unique_ptr<Node> pivot = move(root->left);
    root->left = move(pivot->right);
    updateHeight(*root);
    pivot->right = move(root);
    updateHeight(*pivot);
    return pivot;
}

unique_ptr<AvlTree::Node> AvlTree::rotateLeft(unique_ptr<Node> root) {
    unique_ptr<Node> pivot = move(root->right);
    root->right = move(pivot->left);
    updateHeight(*root);
    pivot->left = move(root);
    updateHeight(*pivot);
    return pivot;
}

// Insert recursively, update heights, then rotate if the node becomes unbalanced.
unique_ptr<AvlTree::Node> AvlTree::insertNode(unique_ptr<Node> node,
                                                   const Value& key,
                                                   size_t recordIndex,
                                                   uint64_t& comparisons) {
    if (!node) {
        auto created = make_unique<Node>(key);
        created->records.push_back(recordIndex);
        return created;
    }

    ++comparisons;
    const int order = compareValues(key, node->key);
    if (order == 0) {
        node->records.push_back(recordIndex);
        return node;
    }
    if (order < 0) node->left = insertNode(move(node->left), key, recordIndex, comparisons);
    else node->right = insertNode(move(node->right), key, recordIndex, comparisons);

    updateHeight(*node);
    const int balance = height(node->left) - height(node->right);

    if (balance > 1) {
        ++comparisons;
        if (compareValues(key, node->left->key) > 0) {
            node->left = rotateLeft(move(node->left));
        }
        return rotateRight(move(node));
    }
    if (balance < -1) {
        ++comparisons;
        if (compareValues(key, node->right->key) < 0) {
            node->right = rotateRight(move(node->right));
        }
        return rotateLeft(move(node));
    }
    return node;
}

void AvlTree::insert(const Value& key, size_t recordIndex,
                    uint64_t& comparisons) {
    root_ = insertNode(move(root_), key, recordIndex, comparisons);
}

vector<size_t> AvlTree::find(const Value& key,
                                       uint64_t& comparisons) const {
    const Node* current = root_.get();
    while (current) {
        ++comparisons;
        const int order = compareValues(key, current->key);
        if (order == 0) return current->records;
        current = order < 0 ? current->left.get() : current->right.get();
    }
    return {};
}

TrieIndex::Node* TrieIndex::findChild(Node* node, unsigned char character,
                                      uint64_t& comparisons) {
    for (auto& child : node->children) {
        ++comparisons;
        if (child.first == character) return child.second.get();
    }
    return nullptr;
}

const TrieIndex::Node* TrieIndex::findChild(const Node* node, unsigned char character,
                                            uint64_t& comparisons) {
    for (const auto& child : node->children) {
        ++comparisons;
        if (child.first == character) return child.second.get();
    }
    return nullptr;
}

TrieIndex::~TrieIndex() {
    vector<Node*> pending;
    for (auto& child : root_.children) {
        if (child.second) pending.push_back(child.second.release());
    }
    root_.children.clear();

    while (!pending.empty()) {
        Node* node = pending.back();
        pending.pop_back();
        for (auto& child : node->children) {
            if (child.second) pending.push_back(child.second.release());
        }
        node->children.clear();
        delete node;
    }
}

void TrieIndex::insert(const string& key, size_t recordIndex,
                       uint64_t& comparisons) {
    Node* current = &root_;
    current->recordsBelow.push_back(recordIndex);
    for (unsigned char character : key) {
        Node* next = findChild(current, character, comparisons);
        if (!next) {
            current->children.emplace_back(character, make_unique<Node>());
            next = current->children.back().second.get();
        }
        current = next;
        current->recordsBelow.push_back(recordIndex);
    }
}

// The final node contains all records whose strings start with this prefix.
vector<size_t> TrieIndex::findPrefix(const string& prefix,
                                                uint64_t& comparisons) const {
    const Node* current = &root_;
    for (unsigned char character : prefix) {
        current = findChild(current, character, comparisons);
        if (!current) return {};
    }
    return current->recordsBelow;
}

} // namespace dbx
