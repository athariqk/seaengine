# SQLite amalgamation

Vendored SQLite amalgamation used by the asset tools (compilation database).

- Version: 3.54.1 (2026-...)
- Source: https://www.sqlite.org/2026/sqlite-amalgamation-3540100.zip
- Files kept: `sqlite3.c`, `sqlite3.h`
- License: public domain. See https://www.sqlite.org/copyright.html

Only `ncore-tools` links this library; it is not part of the engine.
