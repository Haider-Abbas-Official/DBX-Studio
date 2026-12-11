#include "DatabaseImport.h"
#include "Storage.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QStringDecoder>
#include <QTemporaryDir>
#include <QUuid>
#include <algorithm>
#include <cmath>
#include <optional>
#include <stdexcept>

namespace {
using namespace dbx;
using Cell = std::optional<Value>;
using Row = std::vector<Cell>;
constexpr size_t MaxCellBytes = 16 * 1024 * 1024;
constexpr size_t MaxImportBytes = 128 * 1024 * 1024;
constexpr size_t MaxFields = 2000000;

[[noreturn]] void fail(const QString &message) {
    throw std::runtime_error(message.toStdString());
}

struct Import {
    Database db;
    size_t fields = 0;
    size_t bytes = 0;

    void addRow(std::vector<Row> &rows, Row row) {
        fields += row.size();
        if (fields > MaxFields) fail("This import exceeds two million fields. Split it into smaller files.");
        for (const auto &cell : row) {
            if (!cell) continue;
            const auto *text = std::get_if<std::string>(&*cell);
            if (!text) continue;
            if (text->size() > MaxCellBytes) fail("A text value exceeds the DBX limit of 16 MiB.");
            bytes += text->size();
            if (bytes > MaxImportBytes) fail("This import contains more than 128 MiB of text.");
        }
        rows.push_back(std::move(row));
    }

    void addTable(const QString &name, const QStringList &headers, std::vector<Row> &rows) {
        if (headers.isEmpty() || headers.size() > 1000)
            fail(QString("Table %1 must have 1 to 1,000 columns.").arg(name));
        if (db.tables.size() == 10000) fail("DBX supports up to 10,000 tables.");
        std::vector<Column> columns;
        for (qsizetype col = 0; col < headers.size(); ++col) {
            std::optional<DataType> type;
            for (const auto &row : rows) {
                const auto &cell = row[col];
                if (!cell) { type = DataType::String; break; }
                auto kind = static_cast<DataType>(cell->index() + 1);
                // DBX uses one type per column. Keep mixed values as text.
                if (type && *type != kind) { type = DataType::String; break; }
                type = kind;
            }
            auto header = headers[col].toStdString();
            if (header.size() > MaxCellBytes) fail("A column name exceeds the DBX size limit.");
            columns.push_back({std::move(header), type.value_or(DataType::String)});
        }
        if (size_t(name.toUtf8().size()) > MaxCellBytes) fail("A table name exceeds the DBX size limit.");
        std::string error;
        if (!createTable(db, name.toStdString(), columns, error))
            fail(QString("%1: %2").arg(name, QString::fromStdString(error)));
        auto &table = db.tables.back();
        table.records.reserve(rows.size());
        std::vector<Value> values;
        values.reserve(columns.size());
        for (auto &row : rows) {
            values.clear();
            for (size_t col = 0; col < row.size(); ++col) {
                auto &cell = row[col];
                if (!cell) values.emplace_back(std::string());
                else if (columns[col].type != DataType::String || std::holds_alternative<std::string>(*cell))
                    values.push_back(std::move(*cell));
                else if (auto number = std::get_if<double>(&*cell))
                    values.emplace_back(QString::number(*number, 'g', 17).toStdString());
                else values.emplace_back(valueToString(*cell));
            }
            uint64_t id;
            if (!insertRecord(table, values, id, error)) fail(QString::fromStdString(error));
        }
    }
};

Value finiteNumber(double number) {
    if (!std::isfinite(number)) fail("A non-finite number cannot be saved in DBX.");
    return number;
}

Cell csvValue(const QString &text) {
    static const QRegularExpression integer("^[+-]?(0|[1-9][0-9]*)$");
    static const QRegularExpression decimal("^[+-]?(?:(?:0|[1-9][0-9]*)\\.[0-9]+(?:[eE][+-]?[0-9]+)?|(?:0|[1-9][0-9]*)[eE][+-]?[0-9]+)$");
    bool ok = false;
    if (integer.match(text).hasMatch()) {
        auto number = text.toLongLong(&ok);
        if (ok) return Value(int64_t(number));
    } else if (decimal.match(text).hasMatch()) {
        auto number = text.toDouble(&ok);
        if (ok && std::isfinite(number)) return Value(number);
    } else if (text.compare("true", Qt::CaseInsensitive) == 0) return Value(true);
    else if (text.compare("false", Qt::CaseInsensitive) == 0) return Value(false);
    return Value(text.toStdString());
}

void readCsv(const QByteArray &data, const QString &name, Import &result) {
    QStringDecoder decoder(QStringDecoder::Utf8, QStringConverter::Flag::Stateless);
    const QString text = decoder(data);
    if (decoder.hasError() || text.contains(QChar::Null)) fail("CSV must be valid UTF-8 text.");
    enum class State { Start, Plain, Quoted, Closed };
    State state = State::Start;
    QString field;
    QStringList headers, fields;
    std::vector<Row> rows;
    qsizetype record = 1;
    auto invalid = [&](const QString &message) { fail(QString("CSV record %1: %2").arg(record).arg(message)); };
    auto endField = [&] {
        fields.append(std::move(field));
        field.clear();
        state = State::Start;
        if (fields.size() > 1000) invalid("more than 1,000 columns.");
    };
    auto endRecord = [&] {
        if (state == State::Start && fields.isEmpty()) { ++record; return; }
        endField();
        if (headers.isEmpty()) {
            for (auto &header : fields) header = header.trimmed();
            headers = fields;
        } else {
            if (fields.size() != headers.size())
                invalid(QString("expected %1 fields, found %2.").arg(headers.size()).arg(fields.size()));
            Row row;
            for (const auto &value : fields) row.emplace_back(Value(value.toStdString()));
            result.addRow(rows, std::move(row));
        }
        fields.clear();
        ++record;
    };

    for (qsizetype i = 0; i < text.size(); ++i) {
        const auto ch = text[i];
        if (state == State::Quoted) {
            if (ch != '"') field += ch;
            else if (i + 1 < text.size() && text[i+1] == '"') { field += ch; ++i; }
            else state = State::Closed;
        } else if (ch == ',') endField();
        else if (ch == '\n' || ch == '\r') {
            if (ch == '\r' && i + 1 < text.size() && text[i+1] == '\n') ++i;
            endRecord();
        } else if (state == State::Closed) invalid("unexpected character after a closing quote.");
        else if (ch == '"') {
            if (state != State::Start) invalid("unexpected quote in an unquoted field.");
            state = State::Quoted;
        } else {
            field += ch;
            state = State::Plain;
        }
    }
    if (state == State::Quoted) invalid("quoted field was never closed.");
    if (state != State::Start || !fields.isEmpty()) endRecord();
    if (headers.isEmpty()) fail("The CSV file needs a header row with column names.");
    if (!rows.empty()){
        for (qsizetype col = 0; col < headers.size(); ++col){
            auto parse = [col](const Row &row) {
                return csvValue(QString::fromStdString(std::get<std::string>(*row[col])));
            };
            const auto kind = parse(rows.front())->index();
            if (kind == Value(std::string()).index()) continue;
            const bool uniform = std::all_of(rows.begin(), rows.end(), [&](const Row &row) {
                return parse(row)->index() == kind;
            });
            if (uniform) for (auto &row : rows) row[col] = parse(row);
        }
    }
    result.addTable(name, headers, rows);
}

Cell jsonValue(const QJsonValue &value) {
    switch (value.type()) {
    case QJsonValue::Null:
    case QJsonValue::Undefined: return {};
    case QJsonValue::Bool: return Value(value.toBool());
    case QJsonValue::String: return Value(value.toString().toStdString());
    case QJsonValue::Double: {
        const auto number = value.toVariant();
        if (number.typeId() == QMetaType::LongLong) return Value(int64_t(number.toLongLong()));
        return finiteNumber(number.toDouble());
    }
    case QJsonValue::Array: return Value(QJsonDocument(value.toArray()).toJson(QJsonDocument::Compact).toStdString());
    case QJsonValue::Object: return Value(QJsonDocument(value.toObject()).toJson(QJsonDocument::Compact).toStdString());
    }
    return {};
}

void jsonTable(const QString &name, const QJsonArray &records, Import &result) {
    QSet<QString> keys;
    for (const auto &record : records) {
        if (!record.isObject()) fail(QString("JSON table %1 must contain objects.").arg(name));
        const auto object = record.toObject();
        for (auto key = object.constBegin(); key != object.constEnd(); ++key) keys.insert(key.key());
        if (keys.size() > 1000) fail(QString("JSON table %1 has more than 1,000 columns.").arg(name));
    }
    if (keys.isEmpty()) fail(QString("JSON table %1 has no fields from which to infer columns.").arg(name));
    auto headers = keys.values();
    headers.sort();
    std::vector<Row> rows;
    for (const auto &record : records) {
        auto object = record.toObject();
        Row row;
        for (const auto &key : headers) row.push_back(jsonValue(object.value(key)));
        result.addRow(rows, std::move(row));
    }
    result.addTable(name, headers, rows);
}

void readJson(const QByteArray &data, const QString &name, Import &result) {
    QJsonParseError error;
    const auto doc = QJsonDocument::fromJson(data, &error);
    if (error.error != QJsonParseError::NoError)
        fail(QString("JSON error at byte %1: %2").arg(error.offset).arg(error.errorString()));
    if (doc.isArray()) { jsonTable(name, doc.array(), result); return; }
    const auto object = doc.object();
    bool namedTables = !object.isEmpty();
    for (auto item = object.constBegin(); item != object.constEnd(); ++item)
        namedTables &= item.value().isArray();
    if (namedTables) {
        for (auto item = object.constBegin(); item != object.constEnd(); ++item)
            jsonTable(item.key(), item.value().toArray(), result);
    } else jsonTable(name, QJsonArray{object}, result);
}

QString quotedSql(QString name) {
    return '"' + name.replace("\"", "\"\"") + '"';
}

void querySql(QSqlQuery &query, const QString &sql) {
    if (!query.exec(sql)) fail(query.lastError().text());
}

Cell sqlValue(const QVariant &value) {
    if (value.isNull()) return {};
    switch (value.typeId()) {
    case QMetaType::Int:
    case QMetaType::LongLong: return Value(int64_t(value.toLongLong()));
    case QMetaType::Double: return finiteNumber(value.toDouble());
    case QMetaType::QByteArray: return Value("base64:" + value.toByteArray().toBase64().toStdString());
    default: return Value(value.toString().toStdString());
    }
}

void readSqlite(const QString &path, Import &result) {
    struct Connection {
        QString name = QUuid::createUuid().toString();
        ~Connection() { QSqlDatabase::removeDatabase(name); }
    } connection;
    auto db = QSqlDatabase::addDatabase("QSQLITE", connection.name);
    db.setConnectOptions("QSQLITE_OPEN_READONLY;QSQLITE_BUSY_TIMEOUT=1500");
    db.setDatabaseName(path);
    if (!db.open() || !db.transaction()) fail("SQLite: " + db.lastError().text());

    QSqlQuery query(db);
    querySql(query, "PRAGMA main.integrity_check(1)");
    if (!query.next() || query.value(0).toString() != "ok")
        fail("SQLite integrity check failed: " + (query.isValid() ? query.value(0).toString() : query.lastError().text()));
    query.finish();

    querySql(query, "PRAGMA main.table_list");
    QStringList tables;
    while (query.next()) {
        const auto name = query.value(1).toString();
        if (query.value(2).toString() == "table" && !name.startsWith("sqlite_")) tables << name;
    }
    if (query.lastError().isValid()) fail(query.lastError().text());
    if (tables.isEmpty()) fail("The SQLite file has no ordinary user tables to import.");
    tables.sort();
    for (const auto &name : tables) {
        query.setForwardOnly(true);
        querySql(query, "SELECT * FROM main." + quotedSql(name));
        QStringList headers;
        const auto record = query.record();
        if (record.count() > 1000) fail(QString("Table %1 has more than 1,000 columns.").arg(name));
        for (int col = 0; col < record.count(); ++col) headers << record.fieldName(col);
        std::vector<Row> rows;
        while (query.next()) {
            Row row;
            for (int col = 0; col < headers.size(); ++col) row.push_back(sqlValue(query.value(col)));
            result.addRow(rows, std::move(row));
        }
        if (query.lastError().isValid()) fail(query.lastError().text());
        result.addTable(name, headers, rows);
    }
}

void writeDbx(Database &db, const QString &destination) {
    QTemporaryDir temp;
    if (!temp.isValid()) fail("Could not create a temporary directory for conversion.");
    const auto stage = temp.filePath("import.dbx");
    db.path = stage.toStdString();
    std::string error;
    if (!Storage::save(db, error)) fail(QString::fromStdString(error));

    QFile input(stage);
    if (!input.open(QIODevice::ReadOnly)) fail(input.errorString());
    QSaveFile output(destination);
    if (!output.open(QIODevice::WriteOnly)) fail(output.errorString());
    while (!input.atEnd()) {
        const auto block = input.read(65536);
        if (block.isEmpty()) fail("Could not read the staged DBX file.");
        if (output.write(block) != block.size()) fail(output.errorString());
    }
    if (!output.commit()) fail(output.errorString());
}
}

QString convertDatabase(const QString &source, const QString &destination) {
    try {
        Import result;
        const QFileInfo info(source);
        const auto suffix = info.suffix().toLower();
        if (!info.isFile()) fail("The selected source file does not exist.");
        if (info.canonicalFilePath() == QFileInfo(destination).canonicalFilePath())
            fail("Choose a different file for the DBX output.");
        if (suffix == "json" || suffix == "csv") {
            QFile file(source);
            if (!file.open(QIODevice::ReadOnly)) fail(file.errorString());
            auto data = file.read(MaxImportBytes + 1);
            if (file.error() != QFileDevice::NoError) fail(file.errorString());
            if (size_t(data.size()) > MaxImportBytes) fail("CSV and JSON files must be at most 128 MiB.");
            if (suffix == "json") readJson(data, info.completeBaseName(), result);
            else readCsv(data, info.completeBaseName(), result);
        } else if (suffix == "sqlite" || suffix == "sqlite3" || suffix == "db")
            readSqlite(source, result);
        else fail("Choose a SQLite, JSON, or CSV file.");
        writeDbx(result.db, destination);
        return {};
    } catch (const std::bad_alloc &) {
        return "There is not enough memory to import this file. Try splitting it into smaller files.";
    } catch (const std::exception &error) {
        return QString::fromUtf8(error.what());
    }
}
