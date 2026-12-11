#include "Algorithms.h"
#include "Benchmark.h"
#include "Database.h"
#include "Storage.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numeric>
#include <sstream>
#include <utility>
#include <string>
#include <vector>

using namespace std;

namespace {

using namespace dbx;

bool inputClosed = false;

// Read a complete line so names and text values can contain spaces.
string readLine(const string& prompt) {
    cout << prompt;
    string input;
    if (!getline(cin, input)) {
        inputClosed = true;
        return {};
    }
    return input;
}

string trim(const string& text) {
    const auto first = text.find_first_not_of(" \t\r\n");
    if (first == string::npos) return {};
    const auto last = text.find_last_not_of(" \t\r\n");
    return text.substr(first, last - first + 1);
}

// Keep asking until the user enters a number inside the allowed range.
int readInt(const string& prompt, int minimum, int maximum) {
    while (!inputClosed) {
        const string input = trim(readLine(prompt));
        try {
            size_t used = 0;
            const long long value = stoll(input, &used);
            if (used == input.size() && value >= minimum && value <= maximum) {
                return static_cast<int>(value);
            }
        } catch (...) {
        }
        if (!inputClosed) cout << "Please enter a number from " << minimum << " to " << maximum << ".\n";
    }
    return minimum;
}

uint64_t readUInt64(const string& prompt) {
    while (!inputClosed) {
        const string input = trim(readLine(prompt));
        try {
            size_t used = 0;
            if (!input.empty() && input.front() != '-') {
                const unsigned long long value = stoull(input, &used);
                if (used == input.size()) return static_cast<uint64_t>(value);
            }
        } catch (...) {
        }
        if (!inputClosed) cout << "Please enter a valid positive whole number.\n";
    }
    return 0;
}

bool askYesNo(const string& prompt) {
    while (!inputClosed) {
        string answer = trim(readLine(prompt));
        transform(answer.begin(), answer.end(), answer.begin(),
                       [](unsigned char ch) { return static_cast<char>(tolower(ch)); });
        if (answer == "y" || answer == "yes") return true;
        if (answer == "n" || answer == "no") return false;
        if (!inputClosed) cout << "Enter Y or N.\n";
    }
    return false;
}

void printLine(char character = '-', int width = 68) {
    cout << string(static_cast<size_t>(width), character) << '\n';
}

void printTitle(const string& title) {
    cout << "\n========== " << title << " ==========\n";
}

string databasePath(string path) {
    path = trim(path);
    string extension = path.size() >= 4 ? path.substr(path.size() - 4) : "";
    transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char ch) { return static_cast<char>(tolower(ch)); });
    if (extension != ".dbx") path += ".dbx";
    return path;
}

bool saveDatabase(const Database& database) {
    string error;
    if (!Storage::save(database, error)) {
        cout << "Save failed: " << error << '\n';
        return false;
    }
    cout << "Database saved successfully.\n";
    return true;
}

bool confirmClose(Database& database, bool& dirty) {
    if (!dirty) return true;
    printLine();
    cout << "There are unsaved changes.\n";
    cout << "1. Save changes\n2. Discard changes\n0. Cancel\n";
    const int choice = readInt("Select: ", 0, 2);
    if (choice == 0) return false;
    if (choice == 1) {
        if (!saveDatabase(database)) return false;
    }
    dirty = false;
    return true;
}

// Display the available tables and let the user choose one.
Table* chooseTable(Database& database) {
    if (database.tables.empty()) {
        cout << "There are no tables in this database yet.\n";
        return nullptr;
    }

    cout << "\nAvailable tables:\n";
    for (size_t i = 0; i < database.tables.size(); ++i) {
        const Table& table = database.tables[i];
        cout << "  " << i + 1 << ". " << table.name << " ("
                  << table.records.size() << " records, " << table.columns.size() << " columns)\n";
    }
    const int choice = readInt("Select table (0 to cancel): ", 0,
                               static_cast<int>(database.tables.size()));
    if (choice == 0) return nullptr;
    return &database.tables[static_cast<size_t>(choice - 1)];
}

size_t chooseColumn(const Table& table) {
    cout << "\nColumns in " << table.name << ":\n";
    for (size_t i = 0; i < table.columns.size(); ++i) {
        cout << "  " << i + 1 << ". " << table.columns[i].name
                  << " (" << dataTypeName(table.columns[i].type) << ")\n";
    }
    return static_cast<size_t>(readInt("Select column: ", 1,
                                static_cast<int>(table.columns.size())) - 1);
}

DataType chooseDataType() {
    cout << "  1. INT32\n  2. INT64\n  3. DOUBLE\n  4. STRING\n  5. BOOLEAN\n";
    return static_cast<DataType>(readInt("Select data type: ", 1, 5));
}

// Ask for values using the selected table's column names and data types.
vector<Value> readRecordValues(const Table& table) {
    vector<Value> values;
    values.reserve(table.columns.size());
    for (const Column& column : table.columns) {
        while (!inputClosed) {
            const string text = readLine("Enter " + column.name + " (" +
                                              dataTypeName(column.type) + "): ");
            Value value;
            string error;
            if (parseValue(text, column.type, value, error)) {
                values.push_back(move(value));
                break;
            }
            if (!inputClosed) cout << error << '\n';
        }
    }
    return values;
}

bool readSearchValue(const Column& column, Value& value) {
    while (!inputClosed) {
        const string prompt = column.type == DataType::String
            ? "Enter search value or prefix: " : "Enter search value: ";
        const string text = readLine(prompt);
        string error;
        if (parseValue(text, column.type, value, error)) return true;
        if (!inputClosed) cout << error << '\n';
    }
    return false;
}

string fitCell(const string& value, size_t width) {
    if (value.size() <= width) return value;
    if (width <= 3) return value.substr(0, width);
    return value.substr(0, width - 3) + "...";
}

// Display records. If selected positions are supplied, only display those rows.
void printRecords(const Table& table, const vector<size_t>* selected = nullptr) {
    const size_t count = selected ? selected->size() : table.records.size();
    if (count == 0) {
        cout << "No records to display.\n";
        return;
    }

    vector<size_t> widths(table.columns.size());
    for (size_t i = 0; i < table.columns.size(); ++i) {
        widths[i] = min<size_t>(18, max<size_t>(8, table.columns[i].name.size()));
    }
    const size_t shown = min<size_t>(count, 50);
    for (size_t row = 0; row < shown; ++row) {
        const size_t index = selected ? (*selected)[row] : row;
        if (index >= table.records.size()) continue;
        for (size_t col = 0; col < table.columns.size(); ++col) {
            widths[col] = min<size_t>(18, max(widths[col],
                valueToString(table.records[index].values[col]).size()));
        }
    }

    cout << '\n' << left << setw(8) << "RecID" << " | ";
    for (size_t col = 0; col < table.columns.size(); ++col) {
        cout << setw(static_cast<int>(widths[col])) << fitCell(table.columns[col].name, widths[col]);
        if (col + 1 < table.columns.size()) cout << " | ";
    }
    cout << '\n';
    printLine('-', 10 + static_cast<int>(table.columns.size()) * 3 +
                    static_cast<int>(accumulate(widths.begin(), widths.end(), size_t{0})));

    for (size_t row = 0; row < shown; ++row) {
        const size_t index = selected ? (*selected)[row] : row;
        if (index >= table.records.size()) continue;
        const Record& record = table.records[index];
        cout << left << setw(8) << record.id << " | ";
        for (size_t col = 0; col < table.columns.size(); ++col) {
            cout << setw(static_cast<int>(widths[col]))
                      << fitCell(valueToString(record.values[col]), widths[col]);
            if (col + 1 < table.columns.size()) cout << " | ";
        }
        cout << '\n';
    }
    if (count > shown) cout << "... and " << count - shown << " more records.\n";
    cout << "Showing " << shown << " of " << count << " records.\n";
}

void showTableStructure(const Table& table) {
    printTitle("TABLE STRUCTURE");
    cout << "Table: " << table.name << "\nColumns: " << table.columns.size()
              << "\nRecords: " << table.records.size() << '\n';
    printLine();
    for (const Column& column : table.columns) {
        cout << left << setw(24) << column.name
                  << dataTypeName(column.type) << '\n';
    }
}

// Menu for creating, listing, inspecting and deleting tables.
void tableManagement(Database& database, bool& dirty) {
    while (!inputClosed) {
        printTitle("TABLE MANAGEMENT");
        cout << "1. Create New Table\n2. View All Tables\n3. View Table Structure\n"
                     "4. Delete Table\n0. Back to Main Menu\n";
        const int choice = readInt("Select: ", 0, 4);
        if (choice == 0 || inputClosed) return;

        if (choice == 1) {
            const string name = trim(readLine("Enter table name: "));
            const int count = readInt("How many columns? ", 1, 64);
            vector<Column> columns;
            for (int i = 0; i < count && !inputClosed; ++i) {
                cout << "\nColumn " << i + 1 << '\n';
                Column column;
                column.name = trim(readLine("Column name: "));
                column.type = chooseDataType();
                columns.push_back(move(column));
            }
            if (inputClosed) return;
            string error;
            if (createTable(database, name, columns, error)) {
                dirty = true;
                cout << "Table '" << name << "' created successfully.\n";
            } else {
                cout << "Could not create table: " << error << '\n';
            }
        } else if (choice == 2) {
            if (database.tables.empty()) cout << "No tables found.\n";
            for (const Table& table : database.tables) {
                cout << "- " << table.name << " | " << table.columns.size()
                          << " columns | " << table.records.size() << " records\n";
            }
        } else if (choice == 3) {
            Table* table = chooseTable(database);
            if (table) showTableStructure(*table);
        } else if (choice == 4) {
            Table* table = chooseTable(database);
            if (table && askYesNo("Delete table '" + table->name + "'? (Y/N): ")) {
                const string name = table->name;
                string error;
                if (deleteTable(database, name, error)) {
                    dirty = true;
                    cout << "Table deleted.\n";
                } else {
                    cout << error << '\n';
                }
            }
        }
    }
}

// Menu for inserting, viewing, updating and deleting records.
void recordManagement(Database& database, bool& dirty) {
    Table* table = chooseTable(database);
    if (!table || inputClosed) return;

    while (!inputClosed) {
        printTitle("RECORD MANAGEMENT - " + table->name);
        cout << "1. Insert Record\n2. View All Records\n3. Update Record\n"
                     "4. Delete Record\n0. Back to Main Menu\n";
        const int choice = readInt("Select: ", 0, 4);
        if (choice == 0 || inputClosed) return;

        if (choice == 1) {
            const vector<Value> values = readRecordValues(*table);
            if (inputClosed) return;
            uint64_t id = 0;
            string error;
            if (insertRecord(*table, values, id, error)) {
                dirty = true;
                cout << "Record inserted. Internal Record ID: " << id << '\n';
            } else {
                cout << error << '\n';
            }
        } else if (choice == 2) {
            printRecords(*table);
        } else if (choice == 3) {
            const uint64_t id = readUInt64("Enter internal Record ID to update: ");
            if (id == 0 || inputClosed) continue;
            const vector<Value> values = readRecordValues(*table);
            if (inputClosed) return;
            string error;
            if (updateRecord(*table, id, values, error)) {
                dirty = true;
                cout << "Record updated.\n";
            } else {
                cout << error << '\n';
            }
        } else if (choice == 4) {
            const uint64_t id = readUInt64("Enter internal Record ID to delete: ");
            if (id == 0 || inputClosed) continue;
            if (!askYesNo("Delete record " + to_string(id) + "? (Y/N): ")) continue;
            string error;
            if (deleteRecord(*table, id, error)) {
                dirty = true;
                cout << "Record deleted.\n";
            } else {
                cout << error << '\n';
            }
        }
    }
}

SearchAlgorithm chooseSearchAlgorithm() {
    printTitle("SEARCH ALGORITHMS");
    cout << "1. Linear Search\n2. Binary Search\n3. Jump Search\n"
                 "4. Interpolation Search\n5. Hash Table Search\n6. BST Search\n"
                 "7. AVL Tree Search\n8. Trie Prefix Search\n";
    return static_cast<SearchAlgorithm>(readInt("Select algorithm: ", 1, 8) - 1);
}

SortAlgorithm chooseSortAlgorithm() {
    printTitle("SORTING ALGORITHMS");
    cout << "1. Bubble Sort\n2. Insertion Sort\n3. Selection Sort\n"
                 "4. Merge Sort\n5. Quick Sort\n6. Heap Sort\n";
    return static_cast<SortAlgorithm>(readInt("Select algorithm: ", 1, 6) - 1);
}

// Run one selected searching algorithm on a selected table column.
void searchLab(Database& database) {
    Table* table = chooseTable(database);
    if (!table || inputClosed) return;
    const size_t column = chooseColumn(*table);
    const SearchAlgorithm algorithm = chooseSearchAlgorithm();
    if (inputClosed) return;

    Value query;
    if (!readSearchValue(table->columns[column], query)) return;

    SearchResult result;
    string error;
    if (!searchRecords(*table, column, query, algorithm, result, error)) {
        cout << "Search unavailable: " << error << '\n';
        return;
    }

    printTitle("SEARCH RESULTS");
    cout << "Algorithm: " << searchAlgorithmName(algorithm) << '\n';
    cout << "Matches: " << result.recordIndices.size() << '\n';
    if (algorithm == SearchAlgorithm::Trie) cout << "Match type: Prefix\n";
    printRecords(*table, &result.recordIndices);
    printLine();
    cout << fixed << setprecision(4)
              << "Index/build time: " << result.stats.buildMilliseconds << " ms\n"
              << "Search time:      " << result.stats.milliseconds << " ms\n"
              << "Comparisons:      " << result.stats.comparisons << '\n';
    if (result.stats.buildComparisons > 0) {
        cout << "Build comparisons: " << result.stats.buildComparisons << '\n';
    }
}

// Sort record positions and display the records in the new order.
void sortingLab(Database& database) {
    Table* table = chooseTable(database);
    if (!table || inputClosed) return;
    const size_t column = chooseColumn(*table);
    const SortAlgorithm algorithm = chooseSortAlgorithm();
    const bool quadratic = algorithm == SortAlgorithm::Bubble ||
                           algorithm == SortAlgorithm::Insertion ||
                           algorithm == SortAlgorithm::Selection;
    if (quadratic && table->records.size() > 2000 &&
        !askYesNo("This O(n^2) algorithm may be slow on this table. Continue? (Y/N): ")) {
        return;
    }
    cout << "\n1. Ascending\n2. Descending\n";
    const SortOrder order = readInt("Select order: ", 1, 2) == 1
        ? SortOrder::Ascending : SortOrder::Descending;
    if (inputClosed) return;

    vector<size_t> sorted;
    OperationStats stats;
    string error;
    if (!sortRecords(*table, column, algorithm, order, sorted, stats, error)) {
        cout << error << '\n';
        return;
    }

    printTitle("SORTING RESULTS");
    cout << "Algorithm: " << sortAlgorithmName(algorithm) << '\n';
    printRecords(*table, &sorted);
    printLine();
    cout << fixed << setprecision(4)
              << "Execution time: " << stats.milliseconds << " ms\n"
              << "Comparisons:    " << stats.comparisons << '\n'
              << "Moves:          " << stats.moves << '\n'
              << "Original database order was not changed.\n";
}

void printSearchBenchmarks(const vector<BenchmarkRow>& rows) {
    printTitle("SEARCH BENCHMARK RESULTS");
    cout << left << setw(21) << "Algorithm" << right
              << setw(11) << "Build(ms)" << setw(11) << "Search(ms)"
              << setw(11) << "BuildCmp" << setw(11) << "SearchCmp"
              << setw(8) << "Matches" << '\n';
    printLine('-', 73);
    for (const BenchmarkRow& row : rows) {
        cout << left << setw(21) << row.algorithm;
        if (!row.note.empty()) {
            cout << "  " << row.note << '\n';
            continue;
        }
        cout << right << fixed << setprecision(4)
                  << setw(11) << row.buildMilliseconds
                  << setw(11) << row.operationMilliseconds
                  << setw(11) << row.buildComparisons
                  << setw(11) << row.comparisons
                  << setw(8) << row.matches << '\n';
    }
    cout << "Build time and comparisons are shown separately from lookup.\n";
}

void printSortBenchmarks(const vector<BenchmarkRow>& rows) {
    printTitle("SORTING BENCHMARK RESULTS");
    cout << left << setw(20) << "Algorithm" << right
              << setw(14) << "Time (ms)" << setw(15) << "Comparisons"
              << setw(12) << "Moves" << '\n';
    printLine('-', 62);
    for (const BenchmarkRow& row : rows) {
        cout << left << setw(20) << row.algorithm;
        if (!row.note.empty()) {
            cout << "  " << row.note << '\n';
            continue;
        }
        cout << right << fixed << setprecision(4)
                  << setw(14) << row.operationMilliseconds
                  << setw(15) << row.comparisons
                  << setw(12) << row.moves << '\n';
    }
    cout << "Times are the median of 5 runs. O(n^2) sorts are skipped above 2,000 records.\n";
}

// Generate test records and compare algorithm performance.
void performanceLab(Database& database, bool& dirty) {
    while (!inputClosed) {
        printTitle("PERFORMANCE LAB");
        cout << "1. Generate Sample Records\n2. Benchmark Searching Algorithms\n"
                     "3. Benchmark Sorting Algorithms\n0. Back to Main Menu\n";
        const int choice = readInt("Select: ", 0, 3);
        if (choice == 0 || inputClosed) return;

        if (choice == 1) {
            Table* table = chooseTable(database);
            if (!table || inputClosed) continue;
            const int count = readInt("How many records to generate (1-1000000)? ", 1, 1000000);
            if (inputClosed) return;
            string error;
            if (Benchmark::generateRecords(*table, static_cast<size_t>(count), error)) {
                dirty = true;
                cout << count << " sample records added to '" << table->name << "'.\n";
            } else {
                cout << error << '\n';
            }
        } else if (choice == 2) {
            Table* table = chooseTable(database);
            if (!table || inputClosed) continue;
            const size_t column = chooseColumn(*table);
            Value query;
            if (!readSearchValue(table->columns[column], query)) return;
            cout << "Running each supported search algorithm 5 times...\n";
            printSearchBenchmarks(Benchmark::search(*table, column, query));
        } else if (choice == 3) {
            Table* table = chooseTable(database);
            if (!table || inputClosed) continue;
            const size_t column = chooseColumn(*table);
            cout << "\n1. Ascending\n2. Descending\n";
            const SortOrder order = readInt("Select order: ", 1, 2) == 1
                ? SortOrder::Ascending : SortOrder::Descending;
            if (inputClosed) return;
            cout << "Running sorting benchmarks 5 times each...\n";
            printSortBenchmarks(Benchmark::sorting(*table, column, order));
        }
    }
}

// Display general information about the currently opened database.
void databaseInformation(const Database& database) {
    printTitle("DATABASE INFORMATION");
    size_t totalRecords = 0;
    for (const Table& table : database.tables) totalRecords += table.records.size();

    error_code error;
    const auto fileSize = filesystem::exists(database.path, error)
        ? filesystem::file_size(database.path, error) : 0;

    cout << "File: " << database.path << '\n'
              << "Tables: " << database.tables.size() << '\n'
              << "Records: " << totalRecords << '\n'
              << "File size: " << fileSize << " bytes\n";
    printLine();
    if (database.tables.empty()) cout << "No tables created yet.\n";
    for (const Table& table : database.tables) {
        cout << table.name << " | " << table.columns.size() << " columns | "
                  << table.records.size() << " records\n";
    }
}

// Main menu shown after a database has been created or opened.
void databaseMenu(Database& database, bool& dirty) {
    while (!inputClosed) {
        printTitle("DBX STUDIO - " + filesystem::path(database.path).filename().string());
        cout << "1. Table Management\n2. Record Management\n3. Search Lab\n"
                     "4. Sorting Lab\n5. Performance Lab\n6. Database Information\n"
                     "7. Save Database\n0. Close Database\n";
        const int choice = readInt("Select: ", 0, 7);
        if (inputClosed) return;

        switch (choice) {
            case 1: tableManagement(database, dirty); break;
            case 2: recordManagement(database, dirty); break;
            case 3: searchLab(database); break;
            case 4: sortingLab(database); break;
            case 5: performanceLab(database, dirty); break;
            case 6: databaseInformation(database); break;
            case 7:
                if (saveDatabase(database)) dirty = false;
                break;
            case 0:
                if (confirmClose(database, dirty)) return;
                break;
        }
    }
}

// Create a new empty database file.
bool createDatabase(Database& database) {
    string path = databasePath(readLine("Enter database file name/path: "));
    if (inputClosed || path == ".dbx") return false;
    error_code filesystemError;
    if (filesystem::exists(path, filesystemError) &&
        !askYesNo("File already exists. Overwrite it? (Y/N): ")) {
        return false;
    }

    Database created;
    created.path = path;
    string error;
    if (!Storage::save(created, error)) {
        cout << "Could not create database: " << error << '\n';
        return false;
    }
    database = move(created);
    cout << "Database created successfully: " << path << '\n';
    return true;
}

// Open an existing .dbx file and load its tables into memory.
bool openDatabase(Database& database) {
    const string path = databasePath(readLine("Enter database file path: "));
    if (inputClosed || path == ".dbx") return false;
    string error;
    if (!Storage::load(path, database, error)) {
        cout << "Could not open database: " << error << '\n';
        return false;
    }
    cout << "Database opened successfully.\n";
    return true;
}

} // namespace

int main() {
    cout << "============================================================\n"
                 "                        DBX STUDIO\n"
                 "             Custom Database & DSA Laboratory\n"
                 "============================================================\n";

    while (!inputClosed) {
        printTitle("STARTUP MENU");
        cout << "1. Create New Database\n2. Open Existing Database\n0. Exit\n";
        const int choice = readInt("Select: ", 0, 2);
        if (choice == 0 || inputClosed) break;

        Database database;
        bool opened = false;
        if (choice == 1) opened = createDatabase(database);
        else if (choice == 2) opened = openDatabase(database);

        if (opened) {
            bool dirty = false;
            databaseMenu(database, dirty);
            if (inputClosed && dirty) saveDatabase(database);
        }
    }

    cout << "\nThank you for using DBX Studio!\n";
    return 0;
}
