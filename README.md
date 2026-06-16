# Pip Viewer

Pip Viewer is a small macOS desktop app for exploring public PyPI package
download data. It is written in C++ with [`webview.h`](https://github.com/webview/webview)
and uses a local HTML/CSS/JavaScript interface.

The app queries the public ClickPy ClickHouse dataset directly. No API key,
Google Cloud project, BigQuery account, or PyPI token is required.

The same interface can also run as a static website because the ClickPy endpoint
allows browser requests.

## Features

- Track package downloads by country.
- Break downloads down by package version and Python version.
- Draw a daily download graph for the selected date range.
- Search PyPI authors.
- Select an author and list their packages with summary, latest version,
  Python requirement, homepage, file count, upload date, and total downloads.
- Build either a command-line launched binary or a macOS `.app` bundle.

## Requirements

- macOS 11 or newer.
- Xcode Command Line Tools with a C++17 compiler.
- `make`
- `libcurl` available to the system linker.

Install Xcode Command Line Tools if needed:

```bash
xcode-select --install
```

## Build

Build the native executable:

```bash
make
```

Build the macOS app bundle:

```bash
make app
```

This creates:

```text
PyPI Download Tracker.app
```

## Run

Run the executable:

```bash
./pypi_tracker
```

Open the app bundle:

```bash
open "PyPI Download Tracker.app"
```

Use the web version by uploading the static files from `pip-viewer-web/` to any
static website host:

```text
pip-viewer-web/index.html
pip-viewer-web/app.js
pip-viewer-web/styles.css
```

## Test

Run the built-in smoke test:

```bash
./pypi_tracker --self-test
```

The self-test performs live read-only queries against the public ClickPy
endpoint, so it requires internet access.

## Data Source

Pip Viewer uses ClickPy's public ClickHouse-backed PyPI dataset:

- Dataset project: <https://github.com/ClickHouse/clickpy>
- Query endpoint: `https://sql-clickhouse.clickhouse.com/?user=demo`

Large all-history queries can take a while because they scan more public
download data. Prefer a date range for faster results.

## Repository Notes

Generated binaries, `.app` bundles, local virtual environments, and unrelated
workspace experiments are intentionally ignored by git. The repository is meant
to contain source code and web assets only.

The vendored `webview.h` header is generated from the upstream `webview`
project and retains its upstream license text in the header.
