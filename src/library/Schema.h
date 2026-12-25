#pragma once

#include <SQLiteCpp/Database.h>
#include <string>

namespace spritz::library
{
/** Opens the file with the settings that every connection needs. */
SQLite::Database connect (const std::string& file, bool readOnly = false);

/** The version of the file, 0 for a new one. */
int schemaVersion (SQLite::Database&);
int newestSchemaVersion();

/** Brings an older or a new file to the newest version, step by step, all or nothing. */
void migrate (SQLite::Database&, int target = 0);           // 0: to the newest
}
