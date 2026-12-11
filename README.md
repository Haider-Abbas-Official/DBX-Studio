![DBX Studio · Desktop database management and algorithm benchmarking](docs/project-banner.svg)

# DBX Studio

DBX Studio is a Windows desktop app for managing custom `.dbx` databases and exploring how search and sorting algorithms perform on your data. Import an existing dataset or create a database from scratch.

[**Download for Windows x64**](https://github.com/Haider-Abbas-Official/DBX-Studio/releases/latest) · [Screenshots](#screenshots) · [Technology and source](#technology-and-source)

## Quick start

1. Download **DBX Studio App.rar** from the [latest release](https://github.com/Haider-Abbas-Official/DBX-Studio/releases/latest) and extract the full folder.
2. Open **DBX Studio.exe**. On the Welcome page, choose **Save a sample copy** to try the built-in dataset, or **Import Database** to bring your own.
3. Open the resulting `.dbx`. Use **Data Explorer** to browse and edit records, or try the search, sorting, and performance labs.

## How importing works

![Choose a SQLite, JSON, or CSV file, save it as DBX, and work with its records](docs/import-workflow.svg)

## Features

- **Database workspace** · Create and open `.dbx` files, browse recent databases, and see table and record counts.
- **Data Explorer** · Create tables with typed columns, filter rows, and add, edit, or delete records.
- **File import** · Convert SQLite tables, JSON records, or CSV files with headers into a `.dbx` database. Invalid files produce an error and leave any existing destination intact.
- **Search and Sorting Labs** · Try eight search methods and six sorts. Inspect matching records, compare original and sorted views, and see timing and operation counts.
- **Performance Lab** · Generate sample records, compare algorithms on the same data, and see a relative run-time score with color-coded fastest and slowest results.

## Screenshots

### Welcome and dashboard

![DBX Studio Welcome page with create, open, and import actions](docs/screenshots/welcome.png)

![DBX Studio dashboard showing the sample database and its tables](docs/screenshots/dashboard.png)

### Data Explorer and Performance Lab

![Data Explorer showing records from the sample database](docs/screenshots/data-explorer.png)

![Performance Lab with color-coded sorting benchmarks and scores](docs/screenshots/performance-lab.png)

## Technology and source

DBX Studio uses **C++17**, **Qt 6 Widgets**, and its own `.dbx` file format. SQLite import uses Qt SQL with the bundled QSQLITE driver. The [database engine and bundled sample](Source/backend/DBX_Studio_Console) live under `backend/`.

To build from source, open [DatabaseProject.pro](Source/DatabaseProject.pro) in Qt Creator and select a Qt 6 Desktop kit with Qt Widgets, SVG, Concurrent, and SQL.

Created by [Haider Abbas](https://github.com/Haider-Abbas-Official).
