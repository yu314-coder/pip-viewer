# Pip Viewer Web Build

This folder contains the static web version of Pip Viewer.

Upload these files to any static website host:

- `index.html`
- `app.js`
- `styles.css`

The page queries ClickPy's public ClickHouse endpoint directly from the browser:

```text
https://sql-clickhouse.clickhouse.com/?user=demo
```

No API key is required. The host must serve the files over `http://` or
`https://`; opening `index.html` directly from Finder may work, but a normal web
server is recommended.
