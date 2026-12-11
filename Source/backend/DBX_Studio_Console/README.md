# DBX Studio — Console Edition

A beginner-friendly C++17 console prototype for a custom file-based database and DSA laboratory.

## Open in Qt Creator

1. Extract the project folder.
2. Open `DBX_Studio_Console.pro` using **File → Open File or Project**.
3. Select a Desktop MinGW kit.
4. Build the project.
5. Enable **Projects → Run → Run in Terminal**, then press `Ctrl + R` so the console can accept keyboard input.

The application is console-only for now. It does not use Qt Widgets; Qt Creator is only being used as the IDE and compiler environment.

## Build with CMake

```bash
cmake -S . -B build
cmake --build build --config Release
```

Run the generated `dbx_studio` executable from the build directory. With a multi-configuration generator on Windows, it may be inside `build/Release`.

## Build directly with g++

```bash
g++ -std=c++17 -O2 -Wall -Wextra -pedantic main.cpp Database.cpp Storage.cpp Algorithms.cpp DataStructures.cpp Benchmark.cpp -o dbx_studio
```

## Project files

The project intentionally uses a small number of files:

| File | Responsibility |
|---|---|
| `main.cpp` | Console menus, input and output |
| `Database.h / Database.cpp` | Database, table, column, record and CRUD operations |
| `Storage.h / Storage.cpp` | Reading and writing the custom `.dbx` binary file |
| `Algorithms.h / Algorithms.cpp` | Searching and sorting algorithms |
| `DataStructures.h / DataStructures.cpp` | Hash Table, BST, AVL Tree and Trie |
| `Benchmark.h / Benchmark.cpp` | Sample data generation and performance comparisons |

Header files (`.h`) describe the structures and functions that a module provides. Source files (`.cpp`) contain the actual function code.

## Try the sample database

Open `SampleDatabase.dbx` from the startup menu to explore the example Students and Products tables.

## Features

- Create and open custom `.dbx` database files.
- Create multiple tables with dynamic schemas and five data types: INT32, INT64, DOUBLE, STRING and BOOLEAN.
- Insert, view, update and delete records.
- Search using Linear, Binary, Jump, Interpolation, Hash Table, BST, AVL and Trie prefix search.
- Sort using Bubble, Insertion, Selection, Merge, Quick and Heap Sort.
- Generate sample records and benchmark algorithms.
- Keep record data in memory while the database is open; save the database back to the binary file when requested.

## Simple code style

- The code uses `using namespace std;` so standard-library names are written without repeated `std::` prefixes.
- Comments explain the purpose of each module and the less obvious parts of the code. They are not intended to explain every individual line.
- The project uses C++17 and keeps the console interface separate from the database and algorithm modules. The same engine can later be connected to a Qt Widgets interface.

## File format

The V1 format uses a 12-byte header: the four-byte `DBX1` signature and an eight-byte little-endian catalog offset. Table record blocks are written before the catalog. The catalog stores table schemas, record counters and each table's data-block location. Values are serialized explicitly in little-endian form; strings use a 32-bit length prefix.

The engine loads records into memory when a database is opened. Saving rewrites the file. Index structures are built in memory for each search operation; they are not persisted.

## Important behavior

- Trie search is prefix-based, case-sensitive and supports STRING columns only.
- Interpolation Search supports numeric columns only.
- Binary, Jump and Interpolation Search build a temporary sorted index. Its construction time is shown separately from lookup time.
- Sorting returns record references and does not change the original record order.
- Search and sorting benchmark times are the median of five runs.
- Bubble, Insertion and Selection Sort are skipped by the sorting benchmark above 2,000 records to avoid impractically long quadratic runs. They remain available in the regular Sorting Lab.
- Benchmark timings depend on the computer and compiler; they are intended for comparison on the same machine and dataset.
