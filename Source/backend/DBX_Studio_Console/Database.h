#ifndef DBX_DATABASE_H
#define DBX_DATABASE_H

#include <cstdint>
#include <string>
#include <variant>
#include <vector>

namespace dbx {

using namespace std;

// Data types supported by the DBX database.
enum class DataType : uint8_t {
    Int32 = 1,
    Int64 = 2,
    Double = 3,
    String = 4,
    Boolean = 5
};

// A column value can hold one of the five supported data types.
using Value = variant<int32_t, int64_t, double, string, bool>;

// Describes one column in a table.
struct Column {
    string name;
    DataType type = DataType::String;
};

// One row of data. The internal ID is separate from the user's columns.
struct Record {
    uint64_t id = 0;
    vector<Value> values;
};

// A table contains its schema (columns) and its records.
struct Table {
    string name;
    vector<Column> columns;
    vector<Record> records;
    uint64_t nextRecordId = 1;
};

// A database contains multiple tables and the path of its .dbx file.
struct Database {
    string path;
    vector<Table> tables;
};

const char* dataTypeName(DataType type);
bool parseValue(const string& text, DataType type, Value& value, string& error);
string valueToString(const Value& value);
int compareValues(const Value& left, const Value& right);

Table* findTable(Database& database, const string& name);
const Table* findTable(const Database& database, const string& name);

bool createTable(Database& database, const string& name,
                 const vector<Column>& columns, string& error);
bool deleteTable(Database& database, const string& name, string& error);
bool insertRecord(Table& table, const vector<Value>& values,
                  uint64_t& recordId, string& error);
bool updateRecord(Table& table, uint64_t recordId,
                  const vector<Value>& values, string& error);
bool deleteRecord(Table& table, uint64_t recordId, string& error);

} // namespace dbx

#endif
