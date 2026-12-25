#pragma once

#include "library/Library.h"

namespace spritz::library
{
/** Reads the file that rekordbox writes with File > Export Collection in xml format. It is read as a stream,
    because large collections are hundreds of megabytes. Of a damaged file, what comes before the damage counts. */
Result<Collection> readRekordboxXml (const std::string& file, const std::function<bool (double)>& keepGoing = {});
}
