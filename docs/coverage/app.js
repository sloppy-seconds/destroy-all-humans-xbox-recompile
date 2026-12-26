(() => {
  "use strict";

  const payload = window.DAH_COVERAGE;
  if (!payload) {
    document.body.innerHTML = "<p>Coverage data did not load. Generate the site with tools/coverage_dashboard.py.</p>";
    return;
  }

  const rows = payload.functions;
  const byVa = new Map(rows.map(row => [row.va, row]));
  const colors = {
    lifted: "#52606f",
    readable: "#f59e0b",
    "shadow-verified": "#22c55e",
    claimed: "#a78bfa",
    mismatch: "#ef4444",
  };
  const labels = {
    lifted: "Generated C only",
    readable: "Readable, unverified",
    "shadow-verified": "Shadow-verified",
    claimed: "Claimed",
    mismatch: "Mismatch",
  };
  const $ = id => document.getElementById(id);
  const canvas = $("map");
  const ctx = canvas.getContext("2d");
  const tooltip = $("tooltip");
  let selected = null;
  let tiles = [];
  let currentRows = rows;

  const esc = value => String(value ?? "").replace(/[&<>"']/g, character => ({
    "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;",
  })[character]);
  const fmt = value => Number(value || 0).toLocaleString("en-US");
  const stateLabel = state => labels[state] || state;
  const stateColor = state => colors[state] || colors.lifted;
  const formatBytes = value => {
    const n = Number(value || 0);
    if (n >= 1048576) return (n / 1048576).toFixed(2) + " MB";
    if (n >= 1024) return (n / 1024).toFixed(1) + " kB";
    return fmt(n) + " B";
  };
  const regionLabel = address => {
    const start = Math.floor(address / 0x10000) * 0x10000;
    return `0x${start.toString(16).padStart(8, "0").toUpperCase()}–0x${(start + 0xffff).toString(16).padStart(8, "0").toUpperCase()}`;
  };

  function renderSummary() {
    const meta = payload.meta;
    $("generated").textContent = `Generated ${meta.generated}${meta.commit ? ` · ${meta.commit.slice(0, 7)}` : ""}`;
    const cards = [
      ["Lifted routines", fmt(meta.total), `${formatBytes(meta.totalBytes)} of original code`],
      ["Readable C", fmt(meta.readable), "present in the manifest"],
      ["Shadow-verified", fmt(meta.verified), "recorded equivalent runs"],
      ["Written / claimed", `${fmt(meta.written)} / ${fmt(meta.claimed)}`, "work in progress"],
      ["Calls compared", fmt(meta.calls), `${fmt(meta.mismatches)} mismatches recorded`],
    ];
    $("stats").innerHTML = cards.map(([label, value, note]) =>
      `<div class="stat"><strong>${value}</strong><span>${esc(label)}</span><span>${esc(note)}</span></div>`
    ).join("");
    $("legend").innerHTML = Object.keys(labels).map(state =>
      `<span><i style="background:${stateColor(state)}"></i>${esc(stateLabel(state))}</span>`
    ).join("");
  }

  function populateLibraries() {
    const libraries = [...new Set(rows.map(row => row.library))].sort();
    for (const library of libraries) $("library").add(new Option(library, library));
  }

  function filteredRows() {
    const query = $("search").value.trim().toLowerCase();
    const state = $("state").value;
    const library = $("library").value;
    return rows.filter(row => {
      if (state && row.state !== state) return false;
      if (library && row.library !== library) return false;
      if (!query) return true;
      return [row.va, row.name, row.symbol, row.ghidra, row.library, row.section, row.source, row.summary]
        .join(" ").toLowerCase().includes(query);
    });
  }

  // A size-aware binary treemap. Each split consumes the full rectangle, so
  // large functions remain visible without a separate legend or tooltip-only view.
  function squarify(items, x, y, width, height) {
    const pending = items.filter(item => item.size > 0).slice().sort((a, b) => b.size - a.size);
    const output = [];
    function place(list, px, py, pw, ph) {
      if (!list.length || pw <= 0 || ph <= 0) return;
      if (list.length === 1) {
        output.push(Object.assign({}, list[0], { x: px, y: py, w: pw, h: ph }));
        return;
      }
      const total = list.reduce((sum, item) => sum + item.size, 0);
      let cut = 1;
      let best = Infinity;
      let running = 0;
      for (let i = 0; i < list.length - 1; i += 1) {
        running += list[i].size;
        const distance = Math.abs(total / 2 - running);
        if (distance < best) {
          best = distance;
          cut = i + 1;
        } else break;
      }
      const left = list.slice(0, cut);
      const right = list.slice(cut);
      const leftTotal = left.reduce((sum, item) => sum + item.size, 0);
      if (pw >= ph) {
        const split = pw * leftTotal / total;
        place(left, px, py, split, ph);
        place(right, px + split, py, pw - split, ph);
      } else {
        const split = ph * leftTotal / total;
        place(left, px, py, pw, split);
        place(right, px, py + split, pw, ph - split);
      }
    }
    place(pending, x, y, width, height);
    return output;
  }

  function makeLayout(width, height) {
    const mode = $("group").value;
    const items = currentRows.map(row => Object.assign({}, row, { size: Math.max(1, row.bytes) }));
    if (mode === "flat") return { groups: [], tiles: squarify(items, 0, 0, width, height) };

    const groups = new Map();
    for (const item of items) {
      let key;
      let label;
      if (mode === "status") {
        key = item.state;
        label = stateLabel(key);
      } else if (mode === "region") {
        key = Math.floor(item.address / 0x10000);
        label = regionLabel(item.address);
      } else {
        key = item.library;
        label = key;
      }
      if (!groups.has(key)) groups.set(key, { key, label, size: 0, members: [] });
      const group = groups.get(key);
      group.size += item.size;
      group.members.push(item);
    }

    const groupRects = squarify([...groups.values()], 0, 0, width, height);
    const groupDraws = [];
    const result = [];
    for (const group of groupRects) {
      const header = group.w > 100 && group.h > 36 ? 20 : 0;
      const pad = 2;
      const inner = {
        x: group.x + pad,
        y: group.y + pad + header,
        w: Math.max(0, group.w - pad * 2),
        h: Math.max(0, group.h - pad * 2 - header),
      };
      groupDraws.push(Object.assign({}, group, { header }));
      for (const tile of squarify(group.members, inner.x, inner.y, inner.w, inner.h)) {
        result.push(Object.assign({}, tile, { group: group.label }));
      }
    }
    return { groups: groupDraws, tiles: result };
  }

  function draw() {
    const box = canvas.getBoundingClientRect();
    if (!box.width || !box.height) return;
    const dpr = Math.min(window.devicePixelRatio || 1, 2);
    canvas.width = Math.round(box.width * dpr);
    canvas.height = Math.round(box.height * dpr);
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    ctx.clearRect(0, 0, box.width, box.height);
    ctx.fillStyle = "#0b111a";
    ctx.fillRect(0, 0, box.width, box.height);

    const layout = makeLayout(box.width, box.height);
    tiles = layout.tiles;
    for (const group of layout.groups) {
      ctx.fillStyle = "rgba(30, 41, 59, .78)";
      ctx.fillRect(group.x, group.y, group.w, group.h);
      ctx.strokeStyle = "#334155";
      ctx.lineWidth = 1;
      ctx.strokeRect(group.x + .5, group.y + .5, Math.max(0, group.w - 1), Math.max(0, group.h - 1));
      if (group.header) {
        ctx.fillStyle = "#cbd5e1";
        ctx.font = "600 11px ui-monospace, Consolas, monospace";
        ctx.fillText(group.label, group.x + 5, group.y + 14, Math.max(0, group.w - 10));
      }
    }
    for (const tile of tiles) {
      const pad = .6;
      ctx.globalAlpha = tile.state === "lifted" ? .58 : .9;
      ctx.fillStyle = stateColor(tile.state);
      ctx.fillRect(tile.x + pad, tile.y + pad, Math.max(0, tile.w - pad * 2), Math.max(0, tile.h - pad * 2));
      ctx.globalAlpha = 1;
      if (selected && selected.va === tile.va) {
        ctx.strokeStyle = "#fff";
        ctx.lineWidth = 2;
        ctx.strokeRect(tile.x + 1, tile.y + 1, Math.max(0, tile.w - 2), Math.max(0, tile.h - 2));
      }
      if (tile.w > 85 && tile.h > 25) {
        ctx.fillStyle = "rgba(255,255,255,.92)";
        ctx.font = "10px ui-monospace, Consolas, monospace";
        ctx.fillText(tile.name, tile.x + 4, tile.y + 14, Math.max(0, tile.w - 8));
      }
    }
  }

  function tileAt(event) {
    const box = canvas.getBoundingClientRect();
    const x = event.clientX - box.left;
    const y = event.clientY - box.top;
    return tiles.find(tile => x >= tile.x && x <= tile.x + tile.w && y >= tile.y && y <= tile.y + tile.h);
  }

  function evidenceHtml(title, evidence) {
    if (!evidence || !Object.keys(evidence).length) return "";
    const route = evidence.route || "recorded run";
    const windowText = evidence.window_s ? ` · ${fmt(evidence.window_s)} s` : "";
    const date = evidence.date ? ` · ${esc(evidence.date)}` : "";
    const skipped = evidence.skipped !== undefined ? ` · ${fmt(evidence.skipped)} skipped` : "";
    return `<div class="evidence"><p><strong>${esc(title)}</strong></p><p>${esc(route)}${windowText}${date}${skipped}</p><p>${fmt(evidence.calls)} calls · ${fmt(evidence.mismatches)} mismatches</p></div>`;
  }

  function showDetails(row) {
    selected = row;
    const evidence = evidenceHtml("Recorded verification", row.evidence);
    const negative = evidenceHtml("Negative control", row.negative_control);
    $("details").innerHTML = `
      <p class="eyebrow">Selected function</p>
      <h2>${esc(row.name)}</h2>
      <p><span class="badge" style="border-left-color:${stateColor(row.state)}">${esc(stateLabel(row.state))}</span></p>
      <div class="detail-grid">
        <div><strong>0x${esc(row.va)}</strong><span>Xbox address</span></div>
        <div><strong>${formatBytes(row.bytes)}</strong><span>Original size · ${fmt(row.insns)} instructions</span></div>
        <div><strong>${esc(row.library)}</strong><span>${esc(row.section)} section</span></div>
        <div><strong>${esc(row.convention || "unknown")}</strong><span>Calling convention</span></div>
        <div><strong>${fmt(row.calls)}</strong><span>Calls compared</span></div>
        <div><strong>${esc(row.grade || "—")}</strong><span>Readability grade</span></div>
      </div>
      ${row.summary ? `<p>${esc(row.summary)}</p>` : ""}
      <div class="copy-actions">
        <button type="button" class="copy-button" data-copy="0x${esc(row.va)}">Copy address</button>
        <button type="button" class="copy-button" data-copy="${esc(row.source)}">Copy source</button>
      </div>
      <p class="copy-status" id="copyStatus" aria-live="polite"></p>
      ${evidence}${negative}
      <p class="mono">${esc(row.source)}</p>
      ${row.readable_file ? `<p class="mono">Readable: ${esc(row.readable_file)}</p>` : ""}
    `;
    draw();
  }

  async function copyText(button) {
    const status = $("copyStatus");
    try {
      if (typeof navigator === "undefined" || !navigator.clipboard || !navigator.clipboard.writeText) {
        throw new Error("Clipboard unavailable");
      }
      await navigator.clipboard.writeText(button.dataset.copy);
      if (status) status.textContent = "Copied.";
    } catch {
      if (status) status.textContent = "Copy unavailable; select the text manually.";
    }
  }

  function renderLibraries() {
    const libraries = new Map();
    for (const row of rows) {
      if (!libraries.has(row.library)) libraries.set(row.library, { total: 0, states: {} });
      const library = libraries.get(row.library);
      library.total += 1;
      library.states[row.state] = (library.states[row.state] || 0) + 1;
    }
    const names = [...libraries.keys()].sort((a, b) => libraries.get(b).total - libraries.get(a).total);
    $("libraries").innerHTML = names.map(name => {
      const library = libraries.get(name);
      const segments = Object.keys(labels).map(state => {
        const count = library.states[state] || 0;
        if (!count) return "";
        const percent = 100 * count / library.total;
        return `<span style="flex:${percent} 1 0;background:${stateColor(state)}" title="${esc(name)}: ${fmt(count)} ${esc(stateLabel(state))}"></span>`;
      }).join("");
      return `<div class="librow"><div class="name" title="${esc(name)}">${esc(name)}</div><div class="bar">${segments}</div><div class="count">${fmt(library.total)} routines · ${fmt(library.states["shadow-verified"] || 0)} verified</div></div>`;
    }).join("");
  }

  function renderTable() {
    const sorted = currentRows.slice().sort((a, b) => a.address - b.address);
    const visible = sorted.slice(0, 500);
    $("count").textContent = `${fmt(currentRows.length)} routines${currentRows.length > visible.length ? ` · showing first ${fmt(visible.length)}` : ""}`;
    if (!visible.length) {
      $("rows").innerHTML = '<tr><td colspan="7">No routines match these filters.</td></tr>';
      return;
    }
    $("rows").innerHTML = visible.map(row => `
      <tr data-va="${esc(row.va)}">
        <td class="mono">0x${esc(row.va)}</td>
        <td>${esc(row.name)}</td>
        <td>${esc(row.library)}</td>
        <td class="state"><i style="background:${stateColor(row.state)}"></i>${esc(stateLabel(row.state))}</td>
        <td class="mono">${fmt(row.bytes)}</td>
        <td class="mono">${row.calls ? fmt(row.calls) : "—"}</td>
        <td><button type="button" class="row-button" aria-label="Details for ${esc(row.name)}">Details</button></td>
      </tr>`).join("");
  }

  function update() {
    currentRows = filteredRows();
    selected = null;
    renderTable();
    draw();
  }

  canvas.addEventListener("mousemove", event => {
    const row = tileAt(event);
    if (!row) {
      tooltip.hidden = true;
      return;
    }
    tooltip.hidden = false;
    tooltip.textContent = `${row.name} · 0x${row.va} · ${formatBytes(row.bytes)} · ${stateLabel(row.state)}`;
    const box = $("mapWrap").getBoundingClientRect();
    tooltip.style.left = Math.max(0, Math.min(event.clientX - box.left + 12, box.width - 330)) + "px";
    tooltip.style.top = Math.max(0, event.clientY - box.top - 58) + "px";
  });
  canvas.addEventListener("mouseleave", () => { tooltip.hidden = true; });
  canvas.addEventListener("click", event => {
    const row = tileAt(event);
    if (row) showDetails(row);
  });
  $("rows").addEventListener("click", event => {
    const tableRow = event.target.closest("tr[data-va]");
    if (tableRow && byVa.has(tableRow.dataset.va)) showDetails(byVa.get(tableRow.dataset.va));
  });
  $("details").addEventListener("click", event => {
    const copyButton = event.target.closest("button[data-copy]");
    if (copyButton) copyText(copyButton);
  });
  $("clearFilters").addEventListener("click", () => {
    $("search").value = "";
    $("state").value = "";
    $("library").value = "";
    update();
  });
  ["search", "state", "library", "group"].forEach(id => {
    $(id).addEventListener(id === "search" ? "input" : "change", update);
  });
  if (window.ResizeObserver) new ResizeObserver(() => draw()).observe($("mapWrap"));
  else window.addEventListener("resize", draw);

  renderSummary();
  populateLibraries();
  renderLibraries();
  update();
})();
