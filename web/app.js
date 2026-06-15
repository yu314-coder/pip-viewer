const form = document.querySelector("#tracker-form");
const statusBox = document.querySelector("#status");
const runButton = document.querySelector("#run");
const fullHistory = document.querySelector("#full-history");
const startDate = document.querySelector("#start-date");
const endDate = document.querySelector("#end-date");
const authorForm = document.querySelector("#author-form");
const authorQuery = document.querySelector("#author-query");
const authorLimit = document.querySelector("#author-limit");

const formatNumber = new Intl.NumberFormat();

function setStatus(message, type = "") {
  statusBox.className = `status ${type}`.trim();
  statusBox.textContent = message;
}

function setBusy(isBusy) {
  runButton.disabled = isBusy;
  runButton.textContent = isBusy ? "Analyzing..." : "Analyze";
}

function applyFullHistoryState() {
  const disabled = fullHistory.checked;
  startDate.disabled = disabled;
  endDate.disabled = disabled;
}

function renderBars(targetId, rows) {
  const target = document.querySelector(targetId);
  target.innerHTML = "";
  const visible = rows.slice(0, 12);
  const max = visible.length ? visible[0].downloads : 0;

  if (!visible.length) {
    target.innerHTML = '<div class="empty">No data</div>';
    return;
  }

  for (const row of visible) {
    const percent = max ? Math.max((row.downloads / max) * 100, 2) : 0;
    const item = document.createElement("div");
    item.className = "bar-row";
    item.innerHTML = `
      <div class="bar-meta">
        <span title="${escapeHtml(row.name)}">${escapeHtml(row.name)}</span>
        <span>${formatNumber.format(row.downloads)}</span>
      </div>
      <div class="bar"><i style="width:${percent}%"></i></div>
    `;
    target.appendChild(item);
  }
}

function renderTable(rows) {
  const target = document.querySelector("#matrix");
  target.innerHTML = "";

  for (const row of rows) {
    const tr = document.createElement("tr");
    tr.innerHTML = `
      <td>${escapeHtml(row.country)}</td>
      <td>${escapeHtml(row.packageVersion)}</td>
      <td>${escapeHtml(row.pythonVersion)}</td>
      <td>${formatNumber.format(row.downloads)}</td>
    `;
    target.appendChild(tr);
  }
}

function renderAuthors(rows) {
  const target = document.querySelector("#author-list");
  target.innerHTML = "";
  if (!rows.length) {
    target.innerHTML = '<div class="empty">No authors found</div>';
    return;
  }

  for (const row of rows) {
    const button = document.createElement("button");
    button.type = "button";
    button.className = "author-item";
    button.innerHTML = `
      <strong title="${escapeHtml(row.name)}">${escapeHtml(row.name)}</strong>
      <span>${formatNumber.format(Number(row.projectCount || 0))} projects · ${formatNumber.format(Number(row.downloads || 0))} downloads</span>
      <span>Latest upload ${escapeHtml(row.latestUpload || "Unknown")}</span>
    `;
    button.addEventListener("click", () => loadAuthorDetails(row.name, button));
    target.appendChild(button);
  }
}

function renderAuthorProjects(author, rows) {
  document.querySelector("#author-title").textContent = `${author} Packages`;
  const target = document.querySelector("#author-projects");
  target.innerHTML = "";
  if (!rows.length) {
    target.innerHTML = '<tr><td colspan="6">No packages found for this author</td></tr>';
    return;
  }

  for (const row of rows) {
    const tr = document.createElement("tr");
    const packageName = escapeHtml(row.name || "");
    const homePage = row.homePage ? escapeHtml(row.homePage) : "";
    tr.innerHTML = `
      <td>${homePage ? `<a href="${homePage}">${packageName}</a>` : packageName}</td>
      <td class="muted-cell">${escapeHtml(row.summary || "")}</td>
      <td>${escapeHtml(row.latestVersion || "")}<br><span class="small">${escapeHtml(row.latestUpload || "")}</span></td>
      <td>${escapeHtml(row.requiresPython || "")}</td>
      <td>${formatNumber.format(Number(row.downloads || 0))}</td>
      <td>${formatNumber.format(Number(row.fileCount || 0))}</td>
    `;
    target.appendChild(tr);
  }
}

async function callNative(name, ...args) {
  const fn = window[name];
  if (typeof fn !== "function") {
    throw new Error("Native webview bridge is not available. Run the compiled app, not the HTML file directly.");
  }
  const raw = await fn(...args);
  return typeof raw === "string" ? JSON.parse(raw) : raw;
}

function renderDownloadChart(rows) {
  const svg = document.querySelector("#download-chart");
  const empty = document.querySelector("#chart-empty");
  const range = document.querySelector("#chart-range");
  svg.innerHTML = "";

  if (!rows.length) {
    empty.style.display = "grid";
    range.textContent = "";
    return;
  }

  empty.style.display = "none";
  range.textContent = `${rows[0].date} to ${rows[rows.length - 1].date}`;

  const width = 900;
  const height = 260;
  const pad = { top: 18, right: 24, bottom: 36, left: 78 };
  const plotWidth = width - pad.left - pad.right;
  const plotHeight = height - pad.top - pad.bottom;
  const maxDownloads = Math.max(...rows.map((row) => row.downloads), 1);
  const minDownloads = Math.min(...rows.map((row) => row.downloads));
  const yFloor = rows.length > 1 && minDownloads !== maxDownloads ? minDownloads : 0;
  const ySpan = Math.max(maxDownloads - yFloor, 1);

  const xFor = (index) =>
    pad.left + (rows.length === 1 ? plotWidth / 2 : (index / (rows.length - 1)) * plotWidth);
  const yFor = (downloads) =>
    pad.top + plotHeight - ((downloads - yFloor) / ySpan) * plotHeight;

  for (let i = 0; i <= 4; i += 1) {
    const y = pad.top + (plotHeight / 4) * i;
    const value = Math.round(maxDownloads - (ySpan / 4) * i);
    svg.appendChild(svgEl("line", {
      x1: pad.left,
      y1: y,
      x2: width - pad.right,
      y2: y,
      class: "chart-grid",
    }));
    svg.appendChild(svgEl("text", {
      x: pad.left - 10,
      y: y + 4,
      "text-anchor": "end",
      class: "chart-label",
    }, compactNumber(value)));
  }

  svg.appendChild(svgEl("line", {
    x1: pad.left,
    y1: pad.top + plotHeight,
    x2: width - pad.right,
    y2: pad.top + plotHeight,
    class: "chart-axis",
  }));
  svg.appendChild(svgEl("line", {
    x1: pad.left,
    y1: pad.top,
    x2: pad.left,
    y2: pad.top + plotHeight,
    class: "chart-axis",
  }));

  const points = rows.map((row, index) => `${xFor(index)},${yFor(row.downloads)}`);
  const area = [
    `${pad.left},${pad.top + plotHeight}`,
    ...points,
    `${width - pad.right},${pad.top + plotHeight}`,
  ].join(" ");

  svg.appendChild(svgEl("polygon", { points: area, class: "chart-area" }));
  svg.appendChild(svgEl("polyline", { points: points.join(" "), class: "chart-line" }));

  const markers = rows.length <= 45 ? rows : [rows[0], rows[Math.floor(rows.length / 2)], rows[rows.length - 1]];
  for (const row of markers) {
    const index = rows.indexOf(row);
    const x = xFor(index);
    const y = yFor(row.downloads);
    svg.appendChild(svgEl("circle", {
      cx: x,
      cy: y,
      r: rows.length <= 45 ? 4 : 5,
      class: "chart-point",
    }));
    svg.appendChild(svgEl("title", {}, `${row.date}: ${formatNumber.format(row.downloads)}`));
  }

  const labelIndexes = rows.length < 3
    ? rows.map((_, index) => index)
    : [0, Math.floor((rows.length - 1) / 2), rows.length - 1];
  for (const index of labelIndexes) {
    svg.appendChild(svgEl("text", {
      x: xFor(index),
      y: height - 10,
      "text-anchor": index === 0 ? "start" : index === rows.length - 1 ? "end" : "middle",
      class: "chart-label",
    }, rows[index].date));
  }
}

function svgEl(name, attrs = {}, text = "") {
  const el = document.createElementNS("http://www.w3.org/2000/svg", name);
  for (const [key, value] of Object.entries(attrs)) {
    el.setAttribute(key, value);
  }
  if (text) {
    el.textContent = text;
  }
  return el;
}

function compactNumber(value) {
  return Intl.NumberFormat(undefined, {
    notation: "compact",
    maximumFractionDigits: 1,
  }).format(value);
}

function renderResult(data) {
  document.querySelector("#total-downloads").textContent = formatNumber.format(
    data.totalDownloads,
  );
  document.querySelector("#country-count").textContent = formatNumber.format(
    data.countries.length,
  );
  document.querySelector("#version-count").textContent = formatNumber.format(
    data.packageVersions.length,
  );
  document.querySelector("#python-count").textContent = formatNumber.format(
    data.pythonVersions.length,
  );
  renderBars("#countries", data.countries);
  renderBars("#package-versions", data.packageVersions);
  renderBars("#python-versions", data.pythonVersions);
  renderDownloadChart(data.dailyDownloads);
  renderTable(data.matrix);
}

function escapeHtml(value) {
  return String(value)
    .replaceAll("&", "&amp;")
    .replaceAll("<", "&lt;")
    .replaceAll(">", "&gt;")
    .replaceAll('"', "&quot;")
    .replaceAll("'", "&#039;");
}

async function loadDefaults() {
  try {
    const result = await callNative("nativeDefaults");
    if (!result.ok) {
      setStatus(result.error || "Could not load defaults.", "error");
      return;
    }
    startDate.value = result.data.startDate;
    endDate.value = result.data.endDate;
    setStatus(`Ready. Source: ${result.data.source}; runtime: ${result.data.runtime}`);
  } catch (error) {
    setStatus(error.message || String(error), "error");
  }
}

fullHistory.addEventListener("change", applyFullHistoryState);

form.addEventListener("submit", async (event) => {
  event.preventDefault();

  const payload = {
    package: document.querySelector("#package").value,
    startDate: startDate.value,
    endDate: endDate.value,
    fullHistory: fullHistory.checked,
    limit: document.querySelector("#limit").value,
  };

  setBusy(true);
  setStatus("Querying public ClickPy data. Full-history queries can take a while.");

  try {
    const result = await callNative("nativeAnalyze", JSON.stringify(payload));
    if (!result.ok) {
      const message = [result.error, result.hint].filter(Boolean).join(" ");
      setStatus(message, "error");
      return;
    }
    renderResult(result.data);
    setStatus(`Loaded ${payload.package} download data.`, "ok");
  } catch (error) {
    setStatus(error.message || String(error), "error");
  } finally {
    setBusy(false);
  }
});

authorForm.addEventListener("submit", async (event) => {
  event.preventDefault();
  setBusy(true);
  setStatus("Searching authors.");
  try {
    const result = await callNative("nativeSearchAuthors", authorQuery.value, authorLimit.value);
    if (!result.ok) {
      setStatus([result.error, result.hint].filter(Boolean).join(" "), "error");
      return;
    }
    renderAuthors(result.data.authors);
    setStatus(`Loaded ${result.data.authors.length} author matches.`, "ok");
  } catch (error) {
    setStatus(error.message || String(error), "error");
  } finally {
    setBusy(false);
  }
});

async function loadAuthorDetails(author, selectedButton) {
  for (const item of document.querySelectorAll(".author-item")) {
    item.classList.remove("active");
  }
  selectedButton.classList.add("active");
  setBusy(true);
  setStatus(`Loading packages for ${author}.`);
  try {
    const result = await callNative("nativeAuthorDetails", author, authorLimit.value);
    if (!result.ok) {
      setStatus([result.error, result.hint].filter(Boolean).join(" "), "error");
      return;
    }
    renderAuthorProjects(result.data.author, result.data.projects);
    setStatus(`Loaded ${result.data.projects.length} packages for ${author}.`, "ok");
  } catch (error) {
    setStatus(error.message || String(error), "error");
  } finally {
    setBusy(false);
  }
}

loadDefaults();
