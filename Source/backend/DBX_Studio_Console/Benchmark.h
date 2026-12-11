#ifndef DBX_BENCHMARK_H
#define DBX_BENCHMARK_H

#include "Algorithms.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace dbx {

using namespace std;

// One row of benchmark results, ready to be displayed by the interface.
struct BenchmarkRow {
    string algorithm;
    double buildMilliseconds = 0.0;
    double operationMilliseconds = 0.0;
    uint64_t comparisons = 0;
    uint64_t buildComparisons = 0;
    uint64_t moves = 0;
    size_t matches = 0;
    string note;
};

// Creates test data and compares the performance of the algorithms.
class Benchmark {
public:
    static bool generateRecords(Table& table, size_t count, string& error);
    static vector<BenchmarkRow> search(const Table& table, size_t columnIndex,
                                            const Value& query);
    static vector<BenchmarkRow> sorting(const Table& table, size_t columnIndex,
                                             SortOrder order);
};

} // namespace dbx

#endif
