#pragma once

#include "Database.h"
#include <QString>

// Returns an empty message on success. The destination is written atomically.
QString convertDatabase(const QString &source, const QString &destination);
