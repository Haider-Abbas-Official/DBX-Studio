#include "Benchmark.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <random>
#include <utility>

using namespace std;

namespace dbx {
namespace {

constexpr int BenchmarkRuns = 5;

// Five runs are compared, so a small insertion sort is enough to find the median.
double median(vector<double> values) {
    if (values.empty()) return 0.0;
    for (size_t i = 1; i < values.size(); ++i) {
        const double current = values[i];
        size_t position = i;
        while (position > 0 && current < values[position - 1]) {
            values[position] = values[position - 1];
            --position;
        }
        values[position] = current;
    }
    return values[values.size() / 2];
}

// Generate a random value that matches the column's data type.
Value randomValue(DataType type, mt19937_64& generator, size_t count) {
    const int64_t upper = static_cast<int64_t>(
        min<size_t>(max<size_t>(count * 10, 100), 1000000000));
    uniform_int_distribution<int64_t> integers(0, upper);
    uniform_real_distribution<double> decimals(0.0, static_cast<double>(upper));
    uniform_int_distribution<int> booleans(0, 1);

    switch (type) {
        case DataType::Int32: return static_cast<int32_t>(integers(generator));
        case DataType::Int64: return integers(generator);
        case DataType::Double: return round(decimals(generator) * 100.0) / 100.0;
        case DataType::String: return string("Item_") + to_string(integers(generator));
        case DataType::Boolean: return booleans(generator) == 1;
    }
    return string{};
}

} // namespace

// Add generated records to the selected table.
bool Benchmark::generateRecords(Table& table, size_t count, string& error) {
    if (table.columns.empty()) {
        error = "Create a table with at least one column first.";
        return false;
    }
    if (count > 1000000 || count > numeric_limits<uint64_t>::max() - table.nextRecordId) {
        error = "The requested dataset is too large.";
        return false;
    }

    mt19937_64 generator(random_device{}());
    vector<Record> generated;
    generated.reserve(count);

    for (size_t i = 0; i < count; ++i) {
        Record record;
        record.id = table.nextRecordId + i;
        record.values.reserve(table.columns.size());
        for (const Column& column : table.columns) {
            record.values.push_back(randomValue(column.type, generator, count));
        }
        generated.push_back(move(record));
    }

    table.records.reserve(table.records.size() + generated.size());
    table.records.insert(table.records.end(),
                         make_move_iterator(generated.begin()),
                         make_move_iterator(generated.end()));
    table.nextRecordId += count;
    return true;
}

// Run each searching algorithm five times and report the median measurements.
vector<BenchmarkRow> Benchmark::search(const Table& table, size_t columnIndex,
                                             const Value& query) {
    const SearchAlgorithm algorithms[] = {
        SearchAlgorithm::Linear, SearchAlgorithm::Binary, SearchAlgorithm::Jump,
        SearchAlgorithm::Interpolation, SearchAlgorithm::HashTable, SearchAlgorithm::BST,
        SearchAlgorithm::AVL, SearchAlgorithm::Trie
    };

    vector<BenchmarkRow> rows;
    for (SearchAlgorithm algorithm : algorithms) {
        BenchmarkRow row;
        row.algorithm = searchAlgorithmName(algorithm);
        vector<double> buildTimes;
        vector<double> searchTimes;
        vector<double> comparisons;
        vector<double> buildComparisons;
        bool supported = true;

        for (int run = 0; run < BenchmarkRuns; ++run) {
            SearchResult result;
            string error;
            if (!searchRecords(table, columnIndex, query, algorithm, result, error)) {
                row.note = error;
                supported = false;
                break;
            }
            buildTimes.push_back(result.stats.buildMilliseconds);
            searchTimes.push_back(result.stats.milliseconds);
            comparisons.push_back(static_cast<double>(result.stats.comparisons));
            buildComparisons.push_back(static_cast<double>(result.stats.buildComparisons));
            row.matches = result.recordIndices.size();
        }

        if (supported) {
            row.buildMilliseconds = median(buildTimes);
            row.operationMilliseconds = median(searchTimes);
            row.comparisons = static_cast<uint64_t>(median(comparisons));
            row.buildComparisons = static_cast<uint64_t>(median(buildComparisons));
        }
        rows.push_back(move(row));
    }
    return rows;
}

// Compare sorting algorithms on the same table and selected column.
vector<BenchmarkRow> Benchmark::sorting(const Table& table, size_t columnIndex,
                                              SortOrder order) {
    const SortAlgorithm algorithms[] = {
        SortAlgorithm::Bubble, SortAlgorithm::Insertion, SortAlgorithm::Selection,
        SortAlgorithm::Merge, SortAlgorithm::Quick, SortAlgorithm::Heap
    };

    vector<BenchmarkRow> rows;
    for (SortAlgorithm algorithm : algorithms) {
        BenchmarkRow row;
        row.algorithm = sortAlgorithmName(algorithm);
        if (table.records.size() > 2000 &&
            (algorithm == SortAlgorithm::Bubble || algorithm == SortAlgorithm::Insertion ||
             algorithm == SortAlgorithm::Selection)) {
            row.note = "Skipped (>2,000 records; O(n^2))";
            rows.push_back(move(row));
            continue;
        }
        vector<double> times;
        vector<double> comparisons;
        vector<double> moves;

        for (int run = 0; run < BenchmarkRuns; ++run) {
            vector<size_t> sorted;
            OperationStats stats;
            string error;
            if (!sortRecords(table, columnIndex, algorithm, order, sorted, stats, error)) {
                row.note = error;
                break;
            }
            times.push_back(stats.milliseconds);
            comparisons.push_back(static_cast<double>(stats.comparisons));
            moves.push_back(static_cast<double>(stats.moves));
        }

        row.operationMilliseconds = median(times);
        row.comparisons = static_cast<uint64_t>(median(comparisons));
        row.moves = static_cast<uint64_t>(median(moves));
        rows.push_back(move(row));
    }
    return rows;
}

} // namespace dbx
