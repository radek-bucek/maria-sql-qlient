# maria-sql-qlient

A Qt 6 desktop query client for MariaDB and MySQL.
Licensed under [**GPL-2.0-or-later**](LICENSE).

> Not affiliated with or endorsed by MariaDB Foundation, MariaDB Corporation
> Ab, or Oracle Corporation. **MariaDB** is a trademark of MariaDB Corporation
> Ab; **MySQL** is a trademark of Oracle Corporation.

## Features

- **Connection management** — saved connections in a SQLite store; optional
  per-connection password; show-on-hold reveal button next to password fields;
  built-in **Test** in the connection dialog.
- **Tabbed workspace** — each open connection runs in its own top-level tab.
- **Schema browser** (left) — lazy-loaded tree of databases → tables / views /
  procedures / functions → columns. Right-click a database for **Set as
  default DB** (runs `USE …`) or **Delete DB…** (with confirmation). The
  current default DB is bolded. **Refresh** button at the top.
- **Multiple query tabs** per connection with a `+` corner button.
- **Query editor** with:
  - **Ctrl+Enter** = Run (executes selection if any, otherwise the whole text).
  - **Result row limit** spinbox in the toolbar; default 1000, step 100,
    `0` = ∞. The limit is appended as `LIMIT N` only if your SELECT doesn't
    already include one (lex-aware, ignores `LIMIT` inside string literals
    and comments).
  - **Debounced syntax validation** (1 s after the last keystroke): runs
    `PREPARE` against the server. On error the offending span is underlined
    in red and the full error message appears under the editor.
- **Result grid** with right-click context menu:
  - **Copy cell / Copy row / Copy table** (TSV with header).
  - If the SELECT comes from a single table with a primary key visible in
    the result, additional actions appear: **Edit value…**, **Set to NULL**,
    **Delete row…**. Each generates an `UPDATE` / `DELETE` and shows it in a
    preview dialog (editable) before execution. After a successful write the
    user is offered to re-run the original query and refresh the grid.
- **Per-connection query history** (right) grouped by date with a
  **debounced search** (500 ms, AND across whitespace-separated tokens) and
  a clear button that resets the filter instantly. Right-click on a query
  item = **Remove from history**; right-click on a date header = remove the
  whole day (with confirmation).
- **Execution log** at the bottom of each query tab; right-click → **Clear**.
- **Preferences** (Edit → Preferences…, **Ctrl+,**) — fonts for the query
  editor, the result grid, the grid header, and the log; changes propagate
  to all open tabs immediately.
- Configuration persisted via `QSettings` (`~/.config/maria-sql-qlient/`),
  connections and history persisted in a local SQLite file
  (`~/.config/maria-sql-qlient/storage.sqlite`).

## Requirements

Runtime:

- Qt 6 (`qt6-qtbase`, `qt6-qtsvg`)
- Qt 6 MySQL driver plugin (`qt6-qtbase-mysql` on Fedora)

Build-time additionally:

- `cmake >= 3.16`, `gcc-c++` (or any C++17 compiler)
- Qt 6 development packages: `qt6-qtbase-devel`, `qt6-qtsvg-devel`

## Building from source

```bash
cmake -S . -B build
cmake --build build -j$(nproc)
./build/maria-sql-qlient
```

## Building a Fedora RPM

Everything packaging-related lives in `packaging/`:

```
packaging/
├── maria-sql-qlient.spec       # RPM spec
├── maria-sql-qlient.desktop    # Desktop entry (installed by CMake)
└── make-srpm.sh               # one-shot SRPM (and optionally RPM) builder
```

### Build the SRPM

```bash
./packaging/make-srpm.sh
# → ~/rpmbuild/SRPMS/maria-sql-qlient-<version>-1.fc<release>.src.rpm
```

### Build the SRPM **and** the binary RPM in one go

```bash
./packaging/make-srpm.sh --rpm
# → ~/rpmbuild/RPMS/x86_64/maria-sql-qlient-<version>-1.fc<release>.x86_64.rpm
```

### Use a different rpmbuild tree

```bash
RPM_TOPDIR=/var/tmp/rpmbuild ./packaging/make-srpm.sh
```

### Build in a clean Mock chroot

```bash
./packaging/make-srpm.sh
mock -r fedora-43-x86_64 ~/rpmbuild/SRPMS/maria-sql-qlient-*.src.rpm
```

### Install the built RPM

```bash
sudo dnf install ~/rpmbuild/RPMS/x86_64/maria-sql-qlient-*.x86_64.rpm
```

The package installs:

- `/usr/bin/maria-sql-qlient`
- `/usr/share/applications/maria-sql-qlient.desktop`
- `/usr/share/icons/hicolor/scalable/apps/maria-sql-qlient.svg`

## Project layout

```
.
├── CMakeLists.txt
├── src/                # all C++ sources (one class per .h/.cpp pair)
├── resources/          # Qt .qrc + app-icon.svg
└── packaging/          # RPM spec, desktop file, make-srpm.sh
```

Source files of note:

| File | Role |
|---|---|
| `MainWindow` | Top-level window, tab bar, menu bar. |
| `ConnectionsTab` | First tab: list of saved connections + New/Edit/Delete/Connect. |
| `ConnectionDialog` | Connection parameters dialog with `Test` and show-password button. |
| `ConnectionTab` | Per-connection workspace: schema tree │ query tabs │ history. |
| `SchemaTree` | Lazy schema explorer with Refresh + context menu. |
| `QueryWidget` | Query editor + result grid + log; validation, limit, edit ops. |
| `HistoryWidget` | Per-connection history with search + remove. |
| `Settings` / `SettingsDialog` | Font preferences, persisted via QSettings. |
| `Storage` | SQLite-backed connection + history store. |

## Contributors

- [@radek-bucek](https://github.com/radek-bucek) — author and maintainer.
- AI assistance: developed with the help of Claude (Anthropic) via Claude Code,
  used as a tool. I have reviewed and understand every line, and I take full
  responsibility for the code.

## License

**GPL-2.0-or-later** — see [`LICENSE`](LICENSE) for the full text.

```
Copyright (C) 2026 Radek Bucek

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
```

Every source file carries an SPDX identifier (`SPDX-License-Identifier: GPL-2.0-or-later`).
