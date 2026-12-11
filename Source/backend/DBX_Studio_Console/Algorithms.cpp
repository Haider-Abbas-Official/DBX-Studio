#include "Algorithms.h"

#include "DataStructures.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <numeric>
#include <utility>

using namespace std;

namespace dbx {
namespace {

using Clock = chrono::steady_clock;

double elapsedMilliseconds(Clock::time_point start, Clock::time_point end) {
    return chrono::duration<double, milli>(end - start).count();
}

bool isNumeric(DataType type) {
    return type == DataType::Int32 || type == DataType::Int64 || type == DataType::Double;
}

bool matchesType(const Value& value, DataType type) {
    switch (type) {
        case DataType::Int32: return holds_alternative<int32_t>(value);
        case DataType::Int64: return holds_alternative<int64_t>(value);
        case DataType::Double: return holds_alternative<double>(value);
        case DataType::String: return holds_alternative<string>(value);
        case DataType::Boolean: return holds_alternative<bool>(value);
    }
    return false;
}

// Convert a numeric Value into a common type for Interpolation Search.
long double numericValue(const Value& value) {
    if (holds_alternative<int32_t>(value)) return get<int32_t>(value);
    if (holds_alternative<int64_t>(value)) return get<int64_t>(value);
    return get<double>(value);
}

// Binary Search, Jump Search and Interpolation Search need sorted data.
// This function sorts record positions without changing the original table.
bool makeSortedIndex(const Table& table, size_t columnIndex,
                     vector<size_t>& indices, uint64_t& comparisons) {
    const size_t count = table.records.size();
    indices.resize(count);
    iota(indices.begin(), indices.end(), 0);
    if (count < 2) return true;

    vector<size_t> temporary(count);
    for (size_t width = 1; width < count;) {
        for (size_t start = 0; start < count; start += width * 2) {
            const size_t middle = min(start + width, count);
            const size_t end = min(start + width * 2, count);
            size_t left = start;
            size_t right = middle;
            size_t output = start;

            while (left < middle && right < end) {
                ++comparisons;
                if (compareValues(table.records[indices[left]].values[columnIndex],
                                  table.records[indices[right]].values[columnIndex]) <= 0) {
                    temporary[output++] = indices[left++];
                } else {
                    temporary[output++] = indices[right++];
                }
            }
            while (left < middle) temporary[output++] = indices[left++];
            while (right < end) temporary[output++] = indices[right++];
        }
        indices.swap(temporary);
        if (width > count / 2) break;
        width *= 2;
    }
    return true;
}

// Add all consecutive records that contain the requested value.
void collectEqual(const Table& table, size_t columnIndex,
                  const vector<size_t>& indices, size_t start,
                  const Value& query, SearchResult& result) {
    for (size_t i = start; i < indices.size(); ++i) {
        ++result.stats.comparisons;
        const int order = compareValues(table.records[indices[i]].values[columnIndex], query);
        if (order != 0) break;
        result.recordIndices.push_back(indices[i]);
    }
}

bool before(const Table& table, size_t columnIndex, size_t left,
            size_t right, SortOrder order) {
    const int comparison = compareValues(table.records[left].values[columnIndex],
                                          table.records[right].values[columnIndex]);
    return order == SortOrder::Ascending ? comparison < 0 : comparison > 0;
}

bool beforeValue(const Table& table, size_t columnIndex, size_t index,
                 const Value& value, SortOrder order) {
    const int comparison = compareValues(table.records[index].values[columnIndex], value);
    return order == SortOrder::Ascending ? comparison < 0 : comparison > 0;
}

// Bubble Sort repeatedly swaps neighbouring items that are out of order.
void bubbleSort(const Table& table, size_t column, SortOrder order,
                vector<size_t>& items, OperationStats& stats) {
    for (size_t end = items.size(); end > 1; --end) {
        bool changed = false;
        for (size_t i = 1; i < end; ++i) {
            ++stats.comparisons;
            if (before(table, column, items[i], items[i - 1], order)) {
                swap(items[i], items[i - 1]);
                stats.moves += 3;
                changed = true;
            }
        }
        if (!changed) break;
    }
}

// Insertion Sort grows a sorted section one item at a time.
void insertionSort(const Table& table, size_t column, SortOrder order,
                   vector<size_t>& items, OperationStats& stats) {
    for (size_t i = 1; i < items.size(); ++i) {
        const size_t value = items[i];
        size_t position = i;
        while (position > 0) {
            ++stats.comparisons;
            if (!before(table, column, value, items[position - 1], order)) break;
            items[position] = items[position - 1];
            ++stats.moves;
            --position;
        }
        items[position] = value;
        ++stats.moves;
    }
}

// Selection Sort repeatedly selects the smallest (or largest) remaining item.
void selectionSort(const Table& table, size_t column, SortOrder order,
                   vector<size_t>& items, OperationStats& stats) {
    for (size_t i = 0; i < items.size(); ++i) {
        size_t selected = i;
        for (size_t j = i + 1; j < items.size(); ++j) {
            ++stats.comparisons;
            if (before(table, column, items[j], items[selected], order)) selected = j;
        }
        if (selected != i) {
            swap(items[i], items[selected]);
            stats.moves += 3;
        }
    }
}

// Merge Sort combines small sorted sections into larger sorted sections.
void mergeSort(const Table& table, size_t column, SortOrder order,
               vector<size_t>& items, OperationStats& stats) {
    const size_t count = items.size();
    vector<size_t> temporary(count);

    for (size_t width = 1; width < count;) {
        for (size_t start = 0; start < count; start += width * 2) {
            const size_t middle = min(start + width, count);
            const size_t end = min(start + width * 2, count);
            size_t left = start;
            size_t right = middle;
            size_t output = start;

            while (left < middle && right < end) {
                ++stats.comparisons;
                if (before(table, column, items[left], items[right], order)) {
                    temporary[output++] = items[left++];
                } else {
                    temporary[output++] = items[right++];
                }
                ++stats.moves;
            }
            while (left < middle) {
                temporary[output++] = items[left++];
                ++stats.moves;
            }
            while (right < end) {
                temporary[output++] = items[right++];
                ++stats.moves;
            }
        }
        items.swap(temporary);
        if (width > count / 2) break;
        width *= 2;
    }
}

// Quick Sort partitions the list around a pivot value.
void quickSort(const Table& table, size_t column, SortOrder order,
               vector<size_t>& items, OperationStats& stats) {
    if (items.size() < 2) return;

    using Range = pair<ptrdiff_t, ptrdiff_t>;
    vector<Range> pending;
    pending.emplace_back(0, static_cast<ptrdiff_t>(items.size() - 1));

    while (!pending.empty()) {
        const Range currentRange = pending.back();
        pending.pop_back();
        ptrdiff_t low = currentRange.first;
        ptrdiff_t high = currentRange.second;
        ptrdiff_t left = low;
        ptrdiff_t right = high;
        const size_t pivotIndex = items[static_cast<size_t>(low + (high - low) / 2)];
        const Value pivot = table.records[pivotIndex].values[column];

        while (left <= right) {
            while (left <= high) {
                ++stats.comparisons;
                if (!beforeValue(table, column, items[static_cast<size_t>(left)], pivot, order)) break;
                ++left;
            }
            while (right >= low) {
                ++stats.comparisons;
                const int comparison = compareValues(pivot,
                    table.records[items[static_cast<size_t>(right)]].values[column]);
                const bool shouldMove = order == SortOrder::Ascending ? comparison < 0 : comparison > 0;
                if (!shouldMove) break;
                --right;
            }
            if (left <= right) {
                if (left != right) {
                    swap(items[static_cast<size_t>(left)],
                              items[static_cast<size_t>(right)]);
                    stats.moves += 3;
                }
                ++left;
                --right;
            }
        }

        if (low < right) pending.emplace_back(low, right);
        if (left < high) pending.emplace_back(left, high);
    }
}

// Restore the heap property starting at one position.
void siftDown(const Table& table, size_t column, SortOrder order,
              vector<size_t>& items, OperationStats& stats,
              size_t root, size_t end) {
    while (root * 2 + 1 < end) {
        size_t child = root * 2 + 1;

        // Choose the child that should appear later in the final order.
        if (child + 1 < end) {
            ++stats.comparisons;
            if (before(table, column, items[child], items[child + 1], order)) {
                ++child;
            }
        }

        ++stats.comparisons;
        if (!before(table, column, items[root], items[child], order)) return;

        swap(items[root], items[child]);
        stats.moves += 3;
        root = child;
    }
}

// Heap Sort builds a heap, then moves its root to the end repeatedly.
void heapSort(const Table& table, size_t column, SortOrder order,
              vector<size_t>& items, OperationStats& stats) {
    size_t count = items.size();

    for (size_t start = count / 2; start > 0; --start) {
        siftDown(table, column, order, items, stats, start - 1, count);
    }

    for (size_t end = count; end > 1; --end) {
        swap(items[0], items[end - 1]);
        stats.moves += 3;
        siftDown(table, column, order, items, stats, 0, end - 1);
    }
}

} // namespace

const char* searchAlgorithmName(SearchAlgorithm algorithm) {
    switch (algorithm) {
        case SearchAlgorithm::Linear: return "Linear Search";
        case SearchAlgorithm::Binary: return "Binary Search";
        case SearchAlgorithm::Jump: return "Jump Search";
        case SearchAlgorithm::Interpolation: return "Interpolation Search";
        case SearchAlgorithm::HashTable: return "Hash Table";
        case SearchAlgorithm::BST: return "Binary Search Tree";
        case SearchAlgorithm::AVL: return "AVL Tree";
        case SearchAlgorithm::Trie: return "Trie Prefix Search";
    }
    return "Unknown";
}

const char* sortAlgorithmName(SortAlgorithm algorithm) {
    switch (algorithm) {
        case SortAlgorithm::Bubble: return "Bubble Sort";
        case SortAlgorithm::Insertion: return "Insertion Sort";
        case SortAlgorithm::Selection: return "Selection Sort";
        case SortAlgorithm::Merge: return "Merge Sort";
        case SortAlgorithm::Quick: return "Quick Sort";
        case SortAlgorithm::Heap: return "Heap Sort";
    }
    return "Unknown";
}

// Run the selected search algorithm and return positions of matching records.
bool searchRecords(const Table& table, size_t columnIndex, const Value& query,
                   SearchAlgorithm algorithm, SearchResult& result, string& error) {
    result = SearchResult{};
    if (columnIndex >= table.columns.size()) {
        error = "Invalid column selection.";
        return false;
    }
    if (!matchesType(query, table.columns[columnIndex].type)) {
        error = "The search value has the wrong data type.";
        return false;
    }
    if (algorithm == SearchAlgorithm::Interpolation && !isNumeric(table.columns[columnIndex].type)) {
        error = "Interpolation Search supports numeric columns only.";
        return false;
    }
    if (algorithm == SearchAlgorithm::Trie && table.columns[columnIndex].type != DataType::String) {
        error = "Trie search supports STRING columns only.";
        return false;
    }
    if (table.records.empty()) return true;

    if (algorithm == SearchAlgorithm::Linear) {
        const auto start = Clock::now();
        for (size_t i = 0; i < table.records.size(); ++i) {
            ++result.stats.comparisons;
            if (compareValues(table.records[i].values[columnIndex], query) == 0) {
                result.recordIndices.push_back(i);
            }
        }
        result.stats.milliseconds = elapsedMilliseconds(start, Clock::now());
        return true;
    }

    if (algorithm == SearchAlgorithm::HashTable) {
        const auto buildStart = Clock::now();
        HashTableIndex index(table.records.size());
        for (size_t i = 0; i < table.records.size(); ++i) {
            index.insert(table.records[i].values[columnIndex], i, result.stats.buildComparisons);
        }
        result.stats.buildMilliseconds = elapsedMilliseconds(buildStart, Clock::now());
        const auto searchStart = Clock::now();
        result.recordIndices = index.find(query, result.stats.comparisons);
        result.stats.milliseconds = elapsedMilliseconds(searchStart, Clock::now());
        return true;
    }

    if (algorithm == SearchAlgorithm::BST || algorithm == SearchAlgorithm::AVL) {
        const auto buildStart = Clock::now();
        if (algorithm == SearchAlgorithm::BST) {
            BinarySearchTree index;
            for (size_t i = 0; i < table.records.size(); ++i) {
                index.insert(table.records[i].values[columnIndex], i, result.stats.buildComparisons);
            }
            result.stats.buildMilliseconds = elapsedMilliseconds(buildStart, Clock::now());
            const auto searchStart = Clock::now();
            result.recordIndices = index.find(query, result.stats.comparisons);
            result.stats.milliseconds = elapsedMilliseconds(searchStart, Clock::now());
        } else {
            AvlTree index;
            for (size_t i = 0; i < table.records.size(); ++i) {
                index.insert(table.records[i].values[columnIndex], i, result.stats.buildComparisons);
            }
            result.stats.buildMilliseconds = elapsedMilliseconds(buildStart, Clock::now());
            const auto searchStart = Clock::now();
            result.recordIndices = index.find(query, result.stats.comparisons);
            result.stats.milliseconds = elapsedMilliseconds(searchStart, Clock::now());
        }
        return true;
    }

    if (algorithm == SearchAlgorithm::Trie) {
        const auto buildStart = Clock::now();
        TrieIndex index;
        for (size_t i = 0; i < table.records.size(); ++i) {
            index.insert(get<string>(table.records[i].values[columnIndex]), i, result.stats.buildComparisons);
        }
        result.stats.buildMilliseconds = elapsedMilliseconds(buildStart, Clock::now());
        const auto searchStart = Clock::now();
        result.recordIndices = index.findPrefix(get<string>(query), result.stats.comparisons);
        result.stats.milliseconds = elapsedMilliseconds(searchStart, Clock::now());
        return true;
    }

    vector<size_t> sortedIndices;
    const auto buildStart = Clock::now();
    makeSortedIndex(table, columnIndex, sortedIndices, result.stats.buildComparisons);
    result.stats.buildMilliseconds = elapsedMilliseconds(buildStart, Clock::now());

    const auto searchStart = Clock::now();
    if (algorithm == SearchAlgorithm::Binary) {
        size_t low = 0;
        size_t high = sortedIndices.size();
        while (low < high) {
            const size_t middle = low + (high - low) / 2;
            ++result.stats.comparisons;
            if (compareValues(table.records[sortedIndices[middle]].values[columnIndex], query) < 0) {
                low = middle + 1;
            } else {
                high = middle;
            }
        }
        if (low < sortedIndices.size()) {
            collectEqual(table, columnIndex, sortedIndices, low, query, result);
        }
    } else if (algorithm == SearchAlgorithm::Jump) {
        const size_t count = sortedIndices.size();
        const size_t blockSize = max<size_t>(1, static_cast<size_t>(sqrt(count)));
        size_t start = 0;
        size_t end = min(blockSize, count);
        bool possible = true;

        while (end > 0) {
            ++result.stats.comparisons;
            if (compareValues(table.records[sortedIndices[end - 1]].values[columnIndex], query) >= 0) break;
            start = end;
            if (start == count) {
                possible = false;
                break;
            }
            end = min(end + blockSize, count);
        }

        if (possible) {
            size_t position = start;
            while (position < end) {
                ++result.stats.comparisons;
                const int comparison = compareValues(
                    table.records[sortedIndices[position]].values[columnIndex], query);
                if (comparison >= 0) {
                    if (comparison == 0) collectEqual(table, columnIndex, sortedIndices, position, query, result);
                    break;
                }
                ++position;
            }
        }
    } else if (algorithm == SearchAlgorithm::Interpolation) {
        ptrdiff_t low = 0;
        ptrdiff_t high = static_cast<ptrdiff_t>(sortedIndices.size()) - 1;
        const long double target = numericValue(query);
        ptrdiff_t found = -1;

        while (low <= high) {
            const long double lowValue = numericValue(
                table.records[sortedIndices[static_cast<size_t>(low)]].values[columnIndex]);
            const long double highValue = numericValue(
                table.records[sortedIndices[static_cast<size_t>(high)]].values[columnIndex]);
            ++result.stats.comparisons;
            if (target < lowValue) break;
            ++result.stats.comparisons;
            if (target > highValue) break;

            if (lowValue == highValue) {
                ++result.stats.comparisons;
                if (target == lowValue) found = low;
                break;
            }

            const long double fraction = (target - lowValue) / (highValue - lowValue);
            const ptrdiff_t position = low + static_cast<ptrdiff_t>(
                fraction * static_cast<long double>(high - low));
            ++result.stats.comparisons;
            const int comparison = compareValues(
                table.records[sortedIndices[static_cast<size_t>(position)]].values[columnIndex], query);
            if (comparison == 0) {
                found = position;
                break;
            }
            if (comparison < 0) low = position + 1;
            else high = position - 1;
        }

        if (found >= 0) {
            ptrdiff_t first = found;
            while (first > 0) {
                ++result.stats.comparisons;
                if (compareValues(table.records[sortedIndices[static_cast<size_t>(first - 1)]].values[columnIndex], query) != 0) break;
                --first;
            }
            collectEqual(table, columnIndex, sortedIndices, static_cast<size_t>(first), query, result);
        }
    }
    result.stats.milliseconds = elapsedMilliseconds(searchStart, Clock::now());
    return true;
}

// Sort record positions. The original records remain in their existing order.
bool sortRecords(const Table& table, size_t columnIndex, SortAlgorithm algorithm,
                 SortOrder order, vector<size_t>& sortedIndices,
                 OperationStats& stats, string& error) {
    stats = OperationStats{};
    if (columnIndex >= table.columns.size()) {
        error = "Invalid column selection.";
        return false;
    }

    sortedIndices.resize(table.records.size());
    iota(sortedIndices.begin(), sortedIndices.end(), 0);
    const auto start = Clock::now();

    switch (algorithm) {
        case SortAlgorithm::Bubble: bubbleSort(table, columnIndex, order, sortedIndices, stats); break;
        case SortAlgorithm::Insertion: insertionSort(table, columnIndex, order, sortedIndices, stats); break;
        case SortAlgorithm::Selection: selectionSort(table, columnIndex, order, sortedIndices, stats); break;
        case SortAlgorithm::Merge: mergeSort(table, columnIndex, order, sortedIndices, stats); break;
        case SortAlgorithm::Quick: quickSort(table, columnIndex, order, sortedIndices, stats); break;
        case SortAlgorithm::Heap: heapSort(table, columnIndex, order, sortedIndices, stats); break;
    }

    stats.milliseconds = elapsedMilliseconds(start, Clock::now());
    return true;
}

} // namespace dbx
