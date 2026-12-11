#ifndef DBX_ALGORITHMS_H
#define DBX_ALGORITHMS_H

#include "Database.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace dbx {

using namespace std;

// Searching methods supported by Search Lab.
enum class SearchAlgorithm {
    Linear,
    Binary,
    Jump,
    Interpolation,
    HashTable,
    BST,
    AVL,
    Trie
};

// Sorting methods supported by Sorting Lab.
enum class SortAlgorithm {
    Bubble,
    Insertion,
    Selection,
    Merge,
    Quick,
    Heap
};

enum class SortOrder {
    Ascending,
    Descending
};

// Measurements collected while an algorithm runs.
struct OperationStats {
    double milliseconds = 0.0;
    double buildMilliseconds = 0.0;
    uint64_t comparisons = 0;
    uint64_t buildComparisons = 0;
    uint64_t moves = 0;
};

// Search results contain positions in Table::records, not copied records.
struct SearchResult {
    vector<size_t> recordIndices;
    OperationStats stats;
};

const char* searchAlgorithmName(SearchAlgorithm algorithm);
const char* sortAlgorithmName(SortAlgorithm algorithm);
bool searchRecords(const Table& table, size_t columnIndex, const Value& query,
                   SearchAlgorithm algorithm, SearchResult& result, string& error);
bool sortRecords(const Table& table, size_t columnIndex, SortAlgorithm algorithm,
                 SortOrder order, vector<size_t>& sortedIndices,
                 OperationStats& stats, string& error);

} // namespace dbx

#endif
