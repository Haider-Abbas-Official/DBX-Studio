#include "Storage.h"

#include <cmath>
#include <cstring>
#include <fstream>
#include <filesystem>
#include <limits>
#include <set>
#include <sstream>
#include <utility>

using namespace std;

namespace dbx {
namespace {

const uint32_t MAX_TABLES = 10000;
const uint32_t MAX_COLUMNS = 1000;
const uint32_t MAX_STRING_SIZE = 16 * 1024 * 1024;

// Write an integer one byte at a time in little-endian order.
// This keeps the file format the same on different computers.
bool writeNumber(ostream& file, uint64_t value, int byteCount) {
    for (int i = 0; i < byteCount; ++i) {
        char byte = static_cast<char>((value >> (i * 8)) & 0xFF);
        file.put(byte);
    }
    return file.good();
}

// Read a little-endian integer from the file.
bool readNumber(istream& file, uint64_t& value, int byteCount) {
    value = 0;

    for (int i = 0; i < byteCount; ++i) {
        int byte = file.get();
        if (byte == EOF) return false;

        value |= static_cast<uint64_t>(static_cast<unsigned char>(byte)) << (i * 8);
    }

    return true;
}

// Strings are stored as: 4-byte length followed by the text bytes.
bool writeString(ostream& file, const string& text) {
    if (text.size() > MAX_STRING_SIZE || text.size() > numeric_limits<uint32_t>::max()) {
        return false;
    }

    if (!writeNumber(file, static_cast<uint32_t>(text.size()), 4)) return false;
    file.write(text.data(), static_cast<streamsize>(text.size()));
    return file.good();
}

bool readString(istream& file, string& text) {
    uint64_t length = 0;
    if (!readNumber(file, length, 4) || length > MAX_STRING_SIZE) return false;

    text.resize(static_cast<size_t>(length));
    if (length > 0) {
        file.read(&text[0], static_cast<streamsize>(length));
    }

    return file.good();
}

// Convert one record's column values into a sequence of bytes.
bool makeRecordPayload(const Table& table, const Record& record, string& payload) {
    if (record.values.size() != table.columns.size()) return false;

    ostringstream data(ios::out | ios::binary);

    for (size_t i = 0; i < table.columns.size(); ++i) {
        const Value& value = record.values[i];

        switch (table.columns[i].type) {
            case DataType::Int32:
                if (!holds_alternative<int32_t>(value)) return false;
                if (!writeNumber(data, static_cast<uint32_t>(get<int32_t>(value)), 4)) return false;
                break;

            case DataType::Int64:
                if (!holds_alternative<int64_t>(value)) return false;
                if (!writeNumber(data, static_cast<uint64_t>(get<int64_t>(value)), 8)) return false;
                break;

            case DataType::Double: {
                if (!holds_alternative<double>(value)) return false;

                // Copy the double's 8-byte representation without changing it.
                uint64_t bits = 0;
                double number = get<double>(value);
                memcpy(&bits, &number, sizeof(bits));
                if (!writeNumber(data, bits, 8)) return false;
                break;
            }

            case DataType::String:
                if (!holds_alternative<string>(value)) return false;
                if (!writeString(data, get<string>(value))) return false;
                break;

            case DataType::Boolean:
                if (!holds_alternative<bool>(value)) return false;
                if (!writeNumber(data, get<bool>(value) ? 1 : 0, 1)) return false;
                break;
        }
    }

    payload = data.str();
    return payload.size() <= numeric_limits<uint32_t>::max();
}

// Rebuild the column values from a record's saved payload.
bool readRecordPayload(const string& payload, const Table& table, vector<Value>& values) {
    istringstream data(payload, ios::in | ios::binary);
    values.clear();

    for (const Column& column : table.columns) {
        uint64_t raw = 0;

        switch (column.type) {
            case DataType::Int32:
                if (!readNumber(data, raw, 4)) return false;
                values.push_back(static_cast<int32_t>(static_cast<uint32_t>(raw)));
                break;

            case DataType::Int64:
                if (!readNumber(data, raw, 8)) return false;
                values.push_back(static_cast<int64_t>(raw));
                break;

            case DataType::Double: {
                if (!readNumber(data, raw, 8)) return false;

                double number = 0;
                memcpy(&number, &raw, sizeof(number));
                if (!isfinite(number)) return false;

                values.push_back(number);
                break;
            }

            case DataType::String: {
                string text;
                if (!readString(data, text)) return false;
                values.push_back(text);
                break;
            }

            case DataType::Boolean:
                if (!readNumber(data, raw, 1) || raw > 1) return false;
                values.push_back(raw == 1);
                break;

            default:
                return false;
        }
    }

    // The payload must contain exactly the fields described by the schema.
    return data.peek() == EOF;
}

struct TableLocation {
    uint64_t offset = 0;
    uint64_t size = 0;
};

struct TableInfo {
    uint64_t nextRecordId = 1;
    uint64_t recordCount = 0;
    uint64_t dataOffset = 0;
    uint64_t dataSize = 0;
};

} // namespace

// Save the whole database: header, table records, then the catalog.
bool Storage::save(const Database& database, string& error) {
    if (database.path.empty()) {
        error = "Database file path is empty.";
        return false;
    }

    if (database.tables.size() > MAX_TABLES) {
        error = "The database contains too many tables.";
        return false;
    }

    ofstream file(std::filesystem::u8path(database.path), ios::binary | ios::trunc);
    if (!file) {
        error = "Could not create the database file.";
        return false;
    }

    // Header: 4 bytes for DBX1 and 8 bytes for the catalog position.
    file.write("DBX1", 4);
    if (!writeNumber(file, 0, 8)) {
        error = "Could not write the database header.";
        return false;
    }

    vector<TableLocation> locations;

    // Write every table's records and remember where that table starts.
    for (const Table& table : database.tables) {
        streampos tableStart = file.tellp();
        if (tableStart < 0) {
            error = "Could not determine a table data offset.";
            return false;
        }

        for (const Record& record : table.records) {
            string payload;
            if (!makeRecordPayload(table, record, payload)) {
                error = "A record could not be serialized.";
                return false;
            }

            writeNumber(file, record.id, 8);
            writeNumber(file, static_cast<uint32_t>(payload.size()), 4);
            file.write(payload.data(), static_cast<streamsize>(payload.size()));

            if (!file.good()) {
                error = "Could not write table records.";
                return false;
            }
        }

        streampos tableEnd = file.tellp();
        if (tableEnd < tableStart) {
            error = "Could not determine a table data size.";
            return false;
        }

        TableLocation location;
        location.offset = static_cast<uint64_t>(static_cast<streamoff>(tableStart));
        location.size = static_cast<uint64_t>(static_cast<streamoff>(tableEnd - tableStart));
        locations.push_back(location);
    }

    // The catalog is written after all table records.
    streampos catalogPosition = file.tellp();
    if (catalogPosition < 0) {
        error = "Could not determine the catalog position.";
        return false;
    }

    uint64_t catalogOffset = static_cast<uint64_t>(static_cast<streamoff>(catalogPosition));
    if (!writeNumber(file, static_cast<uint32_t>(database.tables.size()), 4)) {
        error = "Could not write the database catalog.";
        return false;
    }

    for (size_t i = 0; i < database.tables.size(); ++i) {
        const Table& table = database.tables[i];

        if (table.columns.size() > MAX_COLUMNS || !writeString(file, table.name) ||
            !writeNumber(file, static_cast<uint32_t>(table.columns.size()), 4)) {
            error = "Could not write table metadata.";
            return false;
        }

        // Store each column's name and one-byte data type ID.
        for (const Column& column : table.columns) {
            if (!writeString(file, column.name) ||
                !writeNumber(file, static_cast<uint8_t>(column.type), 1)) {
                error = "Could not write column metadata.";
                return false;
            }
        }

        writeNumber(file, table.nextRecordId, 8);
        writeNumber(file, static_cast<uint64_t>(table.records.size()), 8);
        writeNumber(file, locations[i].offset, 8);
        writeNumber(file, locations[i].size, 8);

        if (!file.good()) {
            error = "Could not write table catalog information.";
            return false;
        }
    }

    // Return to byte 4 and fill in the catalog offset in the header.
    file.seekp(4, ios::beg);
    if (!writeNumber(file, catalogOffset, 8)) {
        error = "Could not finalize the database header.";
        return false;
    }

    file.flush();
    if (!file.good()) {
        error = "An error occurred while saving the database.";
        return false;
    }

    return true;
}

// Load the catalog first, then use its offsets to load every table's records.
bool Storage::load(const string& path, Database& database, string& error) {
    ifstream file(std::filesystem::u8path(path), ios::binary);
    if (!file) {
        error = "Could not open the database file.";
        return false;
    }

    // Find the total file size so invalid offsets can be rejected.
    file.seekg(0, ios::end);
    streampos endPosition = file.tellg();
    if (endPosition < 12) {
        error = "The file is too small to be a valid DBX database.";
        return false;
    }

    uint64_t fileSize = static_cast<uint64_t>(static_cast<streamoff>(endPosition));
    file.seekg(0, ios::beg);

    char signature[4];
    uint64_t catalogOffset = 0;
    file.read(signature, 4);

    if (!file || string(signature, 4) != "DBX1" || !readNumber(file, catalogOffset, 8)) {
        error = "Invalid database signature or header.";
        return false;
    }

    if (catalogOffset < 12 || catalogOffset >= fileSize) {
        error = "The database catalog offset is invalid.";
        return false;
    }

    // Jump directly to the catalog using the offset stored in the header.
    file.seekg(static_cast<streamoff>(catalogOffset), ios::beg);

    uint64_t tableCount = 0;
    if (!readNumber(file, tableCount, 4) || tableCount > MAX_TABLES) {
        error = "The database catalog is invalid.";
        return false;
    }

    Database loaded;
    loaded.path = path;

    vector<TableInfo> tableInfo;
    set<string> tableNames;

    // Read table names, column definitions and record locations.
    for (uint64_t i = 0; i < tableCount; ++i) {
        Table table;
        uint64_t columnCount = 0;

        if (!readString(file, table.name) || table.name.empty() ||
            tableNames.count(table.name) > 0 || !readNumber(file, columnCount, 4) ||
            columnCount == 0 || columnCount > MAX_COLUMNS) {
            error = "Invalid table metadata in the catalog.";
            return false;
        }
        tableNames.insert(table.name);

        set<string> columnNames;
        for (uint64_t j = 0; j < columnCount; ++j) {
            Column column;
            uint64_t typeId = 0;

            if (!readString(file, column.name) || column.name.empty() ||
                columnNames.count(column.name) > 0 || !readNumber(file, typeId, 1) ||
                typeId < 1 || typeId > 5) {
                error = "Invalid column metadata in the catalog.";
                return false;
            }

            columnNames.insert(column.name);
            column.type = static_cast<DataType>(typeId);
            table.columns.push_back(column);
        }

        TableInfo info;
        if (!readNumber(file, info.nextRecordId, 8) ||
            !readNumber(file, info.recordCount, 8) ||
            !readNumber(file, info.dataOffset, 8) ||
            !readNumber(file, info.dataSize, 8)) {
            error = "Incomplete table metadata in the catalog.";
            return false;
        }

        if (info.nextRecordId == 0 || info.dataOffset < 12 ||
            info.dataOffset > catalogOffset ||
            info.dataSize > catalogOffset - info.dataOffset ||
            info.recordCount > info.dataSize / 12) {
            error = "Invalid table storage information in the catalog.";
            return false;
        }

        loaded.tables.push_back(table);
        tableInfo.push_back(info);
    }

    // Rebuild records for each table using the schema we just loaded.
    for (size_t i = 0; i < loaded.tables.size(); ++i) {
        Table& table = loaded.tables[i];
        const TableInfo& info = tableInfo[i];
        uint64_t sectionEnd = info.dataOffset + info.dataSize;

        file.clear();
        file.seekg(static_cast<streamoff>(info.dataOffset), ios::beg);
        if (!file) {
            error = "Could not locate table records.";
            return false;
        }

        set<uint64_t> recordIds;
        uint64_t largestRecordId = 0;

        for (uint64_t row = 0; row < info.recordCount; ++row) {
            streampos recordStart = file.tellg();
            if (recordStart < 0 || static_cast<uint64_t>(static_cast<streamoff>(recordStart)) > sectionEnd ||
                sectionEnd - static_cast<uint64_t>(static_cast<streamoff>(recordStart)) < 12) {
                error = "A table record is truncated.";
                return false;
            }

            uint64_t recordId = 0;
            uint64_t payloadSize = 0;
            if (!readNumber(file, recordId, 8) || !readNumber(file, payloadSize, 4) ||
                recordId == 0) {
                error = "A table record has an invalid header.";
                return false;
            }

            streampos payloadStart = file.tellg();
            if (payloadStart < 0 ||
                payloadSize > sectionEnd - static_cast<uint64_t>(static_cast<streamoff>(payloadStart))) {
                error = "A table record has an invalid payload size.";
                return false;
            }

            string payload(static_cast<size_t>(payloadSize), '\0');
            if (payloadSize > 0) {
                file.read(&payload[0], static_cast<streamsize>(payloadSize));
            }
            if (!file) {
                error = "A table record is incomplete.";
                return false;
            }

            Record record;
            record.id = recordId;
            if (!readRecordPayload(payload, table, record.values) ||
                recordIds.count(recordId) > 0) {
                error = "A table record contains invalid or duplicate data.";
                return false;
            }

            recordIds.insert(recordId);
            if (recordId > largestRecordId) largestRecordId = recordId;
            table.records.push_back(record);
        }

        streampos actualEnd = file.tellg();
        if (actualEnd < 0 || static_cast<uint64_t>(static_cast<streamoff>(actualEnd)) != sectionEnd ||
            info.nextRecordId <= largestRecordId) {
            error = "The table data block does not match its catalog information.";
            return false;
        }

        table.nextRecordId = info.nextRecordId;
    }

    // Replace the current database only after the entire file passes validation.
    database = move(loaded);
    return true;
}

} // namespace dbx
