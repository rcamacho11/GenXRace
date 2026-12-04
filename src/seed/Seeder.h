#pragma once

#include <QString>

namespace genxrace {

class DataPaths;

// What genxrace-seed does, apart from reading its command line (see the seeder diagram in the
// design doc):
//   - refuses anything that is not a profile, and the real %LOCALAPPDATA%\GenXRace folder
//   - stops if GenXRace has the profile's genxrace.db open
//   - deletes genxrace.db, -wal, -shm and backups in the profile folder, keeps settings.ini
//   - creates the database and writes the dev data set
class Seeder
{
public:
    enum Result {
        Seeded = 0,
        Failed = 1,  // the database or the data set could not be written
        Refused = 2, // not a profile, or the real data folder
        InUse = 3    // GenXRace has the profile's database open
    };

    // message is what to print: the counts on success, the reason otherwise.
    static Result run(const DataPaths &paths, QString *message);
};

} // namespace genxrace
