#ifndef DBX_STORAGE_H
#define DBX_STORAGE_H

#include "Database.h"

#include <string>

namespace dbx {

using namespace std;

// Saves and loads Database objects using the custom .dbx binary format.
class Storage {
public:
    static bool save(const Database& database, string& error);
    static bool load(const string& path, Database& database, string& error);
};

} // namespace dbx

#endif
