#include "Database.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <limits>
#include <sstream>

using namespace std;

namespace dbx {
namespace {

// Remove spaces from the beginning and end of a string.
string trim(const string& text) {
    size_t first = text.find_first_not_of(" \t\r\n");
    if (first == string::npos) return "";

    size_t last = text.find_last_not_of(" \t\r\n");
    return text.substr(first, last - first + 1);
}

// Check that a Value contains the same type defined by its column.
bool valueHasCorrectType(const Value& value, DataType type) {
    switch (type) {
        case DataType::Int32:   return holds_alternative<int32_t>(value);
        case DataType::Int64:   return holds_alternative<int64_t>(value);
        case DataType::Double:  return holds_alternative<double>(value);
        case DataType::String:  return holds_alternative<string>(value);
        case DataType::Boolean: return holds_alternative<bool>(value);
    }
    return false;
}

// Validate all values before inserting or updating a record.
bool validValues(const Table& table, const vector<Value>& values, string& error) {
    if (values.size() != table.columns.size()) {
        error = "The number of values does not match the table schema.";
        return false;
    }

    for (size_t i = 0; i < values.size(); ++i) {
        if (!valueHasCorrectType(values[i], table.columns[i].type)) {
            error = "Wrong data type for column '" + table.columns[i].name + "'.";
            return false;
        }
    }

    return true;
}

} // namespace

const char* dataTypeName(DataType type) {
    switch (type) {
        case DataType::Int32:   return "INT32";
        case DataType::Int64:   return "INT64";
        case DataType::Double:  return "DOUBLE";
        case DataType::String:  return "STRING";
        case DataType::Boolean: return "BOOLEAN";
    }
    return "UNKNOWN";
}

// Convert text entered by the user into the selected C++ data type.
bool parseValue(const string& text, DataType type, Value& value, string& error) {
    string input = trim(text);

    try {
        size_t used = 0;

        switch (type) {
            case DataType::Int32: {
                long long number = stoll(input, &used);
                if (used != input.size() ||
                    number < numeric_limits<int32_t>::min() ||
                    number > numeric_limits<int32_t>::max()) {
                    error = "Enter a valid 32-bit integer.";
                    return false;
                }

                value = static_cast<int32_t>(number);
                return true;
            }

            case DataType::Int64: {
                long long number = stoll(input, &used);
                if (used != input.size()) {
                    error = "Enter a valid 64-bit integer.";
                    return false;
                }

                value = static_cast<int64_t>(number);
                return true;
            }

            case DataType::Double: {
                double number = stod(input, &used);
                if (used != input.size() || !isfinite(number)) {
                    error = "Enter a valid number.";
                    return false;
                }

                value = number;
                return true;
            }

            case DataType::String:
                value = text;
                return true;

            case DataType::Boolean: {
                for (char& character : input) {
                    character = static_cast<char>(tolower(static_cast<unsigned char>(character)));
                }

                if (input == "true" || input == "1" || input == "yes") {
                    value = true;
                    return true;
                }

                if (input == "false" || input == "0" || input == "no") {
                    value = false;
                    return true;
                }

                error = "Enter true/false (or 1/0).";
                return false;
            }
        }
    } catch (...) {
        error = "The entered value is not valid for this data type.";
        return false;
    }

    error = "Unsupported data type.";
    return false;
}

// Convert a stored value into text so it can be displayed in the console.
string valueToString(const Value& value) {
    if (holds_alternative<int32_t>(value)) return to_string(get<int32_t>(value));
    if (holds_alternative<int64_t>(value)) return to_string(get<int64_t>(value));
    if (holds_alternative<double>(value)) {
        ostringstream output;
        output.precision(12);
        output << get<double>(value);
        return output.str();
    }
    if (holds_alternative<string>(value)) return get<string>(value);
    return get<bool>(value) ? "true" : "false";
}

// Compare two values. Returns -1, 0 or 1.
int compareValues(const Value& left, const Value& right) {
    // Values from the same column should always have matching types.
    if (left.index() != right.index()) return 0;

    if (holds_alternative<int32_t>(left)) {
        int32_t a = get<int32_t>(left);
        int32_t b = get<int32_t>(right);
        return (a < b) ? -1 : (a > b ? 1 : 0);
    }

    if (holds_alternative<int64_t>(left)) {
        int64_t a = get<int64_t>(left);
        int64_t b = get<int64_t>(right);
        return (a < b) ? -1 : (a > b ? 1 : 0);
    }

    if (holds_alternative<double>(left)) {
        double a = get<double>(left);
        double b = get<double>(right);
        return (a < b) ? -1 : (a > b ? 1 : 0);
    }

    if (holds_alternative<string>(left)) {
        const string& a = get<string>(left);
        const string& b = get<string>(right);
        return (a < b) ? -1 : (a > b ? 1 : 0);
    }

    bool a = get<bool>(left);
    bool b = get<bool>(right);
    return (a == b) ? 0 : (a ? 1 : -1);
}

Table* findTable(Database& database, const string& name) {
    for (Table& table : database.tables) {
        if (table.name == name) return &table;
    }
    return nullptr;
}

const Table* findTable(const Database& database, const string& name) {
    for (const Table& table : database.tables) {
        if (table.name == name) return &table;
    }
    return nullptr;
}

// Create a table after checking its name and column definitions.
bool createTable(Database& database, const string& name,
                 const vector<Column>& columns, string& error) {
    if (trim(name).empty()) {
        error = "Table name cannot be empty.";
        return false;
    }

    if (findTable(database, name)) {
        error = "A table with that name already exists.";
        return false;
    }

    if (columns.empty()) {
        error = "A table must contain at least one column.";
        return false;
    }

    for (size_t i = 0; i < columns.size(); ++i) {
        if (trim(columns[i].name).empty()) {
            error = "Column names cannot be empty.";
            return false;
        }

        // Column names must be unique inside the same table.
        for (size_t j = 0; j < i; ++j) {
            if (columns[i].name == columns[j].name) {
                error = "Column names must be unique.";
                return false;
            }
        }
    }

    Table newTable;
    newTable.name = name;
    newTable.columns = columns;
    database.tables.push_back(newTable);
    return true;
}

bool deleteTable(Database& database, const string& name, string& error) {
    for (size_t i = 0; i < database.tables.size(); ++i) {
        if (database.tables[i].name == name) {
            database.tables.erase(database.tables.begin() + i);
            return true;
        }
    }

    error = "Table not found.";
    return false;
}

bool insertRecord(Table& table, const vector<Value>& values,
                  uint64_t& recordId, string& error) {
    if (!validValues(table, values, error)) return false;

    if (table.nextRecordId == 0 || table.nextRecordId == numeric_limits<uint64_t>::max()) {
        error = "No more record IDs are available.";
        return false;
    }

    recordId = table.nextRecordId;
    table.nextRecordId++;

    Record newRecord;
    newRecord.id = recordId;
    newRecord.values = values;
    table.records.push_back(newRecord);
    return true;
}

bool updateRecord(Table& table, uint64_t recordId,
                  const vector<Value>& values, string& error) {
    if (!validValues(table, values, error)) return false;

    for (Record& record : table.records) {
        if (record.id == recordId) {
            record.values = values;
            return true;
        }
    }

    error = "Record ID not found.";
    return false;
}

bool deleteRecord(Table& table, uint64_t recordId, string& error) {
    for (size_t i = 0; i < table.records.size(); ++i) {
        if (table.records[i].id == recordId) {
            table.records.erase(table.records.begin() + i);
            return true;
        }
    }

    error = "Record ID not found.";
    return false;
}

} // namespace dbx
