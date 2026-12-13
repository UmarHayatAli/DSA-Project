/* Caselaw — front end for the C++ search engine.
   Vanilla JS, hash routing:  #/   #/search?q=..&page=..&similar=1   #/case/<docID>?q=..   #/add
   Talks to the JSON API (api/stats, api/search, api/suggest, api/case/<id>, api/add).
   If the API cannot be reached at start-up, falls back to window.CASELAW_DEMO. */
(function () {
  "use strict";

  /* ------------------------------------------------------------------ utils */
  const $ = (sel, root = document) => root.querySelector(sel);
  const $$ = (sel, root = document) => Array.from(root.querySelectorAll(sel));
  const DEMO = window.CASELAW_DEMO;
  const PAGE_SIZE = 10;
  const reducedMotion = window.matchMedia("(prefers-reduced-motion: reduce)");

  const esc = (s) => String(s == null ? "" : s).replace(/[&<>"']/g, (c) =>
    ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]));
  const fmtInt = (n) => Number(n || 0).toLocaleString("en-US");
  const enc = encodeURIComponent;
  const plural = (n, one, many) => (n === 1 ? one : many);
  const fmtScore = (n) => (typeof n === "number" ? n.toFixed(2) : String(n));
  const wait = (ms) => new Promise((r) => setTimeout(r, ms));

  /** Server snippets are escaped already and contain <mark> only; escape again to be safe,
      without showing "&quot;" as text. Little words ("of") are
      not marked when the query also has real words, so the marks point at what matters. */
  function safeSnippet(s, words) {
    const quiet = words.some((w) => !STOP.has(w));
    return esc(s).replace(/ …$/, "\u00a0…").replace(/&lt;mark&gt;(.*?)&lt;\/mark&gt;/gi, (all, w) =>
      quiet && STOP.has(w.toLowerCase()) ? w : `<mark>${w}</mark>`)
      .replace(/&amp;(amp|lt|gt|quot|#39);/g, "&$1;");
  }

  const MONTHS = ["Jan", "Feb", "March", "April", "May", "June", "July", "Aug", "Sept", "Oct", "Nov", "Dec"];
  /** "1900-06-16" -> "June 16, 1900";  "1880-11-00" -> "Nov 1880";  "1839-00-00" -> "1839" */
  function fmtDate(s) {
    const m = /^(\d{4})-(\d{2})-(\d{2})$/.exec(s || "");
    if (!m) return s ? esc(s) : "Undated";
    const y = m[1], mo = +m[2], d = +m[3];
    if (!mo || mo > 12) return y;
    if (!d) return MONTHS[mo - 1] + " " + y;
    return MONTHS[mo - 1] + " " + d + ", " + y;
  }
  function isoDate(s) {
    const m = /^(\d{4})-(\d{2})-(\d{2})$/.exec(s || "");
    if (!m) return "";
    if (m[2] === "00") return m[1];
    if (m[3] === "00") return m[1] + "-" + m[2];
    return s;
  }
  function courtName(c) {
    if (c === "Supreme") return "Supreme Court of Arkansas";
    if (c === "Appeals") return "Arkansas Court of Appeals";
    return c || "Arkansas court";
  }
  const courtBadge = (c) =>
    `<span class="badge badge--${c === "Appeals" ? "appeals" : "supreme"}">${c === "Appeals" ? "Court of Appeals" : c === "Supreme" ? "Supreme Court" : esc(courtName(c))}</span>`;

  function opinionLabel(type) {
    const t = String(type || "").toLowerCase().replace(/[-_]/g, " ").trim();
    const map = {
      majority: "Majority opinion", dissent: "Dissenting opinion", dissenting: "Dissenting opinion",
      concurrence: "Concurring opinion", concurring: "Concurring opinion",
      "per curiam": "Per curiam", plurality: "Plurality opinion",
      "concurring in part and dissenting in part": "Concurring in part, dissenting in part"
    };
    if (map[t]) return map[t];
    if (!t) return "Opinion";
    return t.charAt(0).toUpperCase() + t.slice(1) + (/opinion/.test(t) ? "" : " opinion");
  }

  /** Case names: italicise the "v." the way law reports do. */
  const caseNameHTML = (t) => esc(t).replace(/ v\. /g, ' <span class="v">v.</span> ');

  const tokenize = (q) =>
    (String(q || "").toLowerCase().match(/[a-z0-9]+/g) || []).filter((w, i, a) => a.indexOf(w) === i);

  /* --------------------------------------------------------------- api layer */
  const state = {
    mode: "probing",           // "live" | "demo"
    stats: null,
    similar: false,            // "Include similar words" is on
    cache: new Map(),          // search responses, key q|similar|page
    topScore: new Map(),       // best score of page 1, key q|similar
    scroll: new Map(),         // scroll position per hash (back/forward)
    hash: null,
    route: null,
    token: 0
  };

  function fetchJSON(path, timeout = 10000) {
    const ctrl = "AbortController" in window ? new AbortController() : null;
    const timer = ctrl ? setTimeout(() => ctrl.abort(), timeout) : 0;
    return fetch(path, { signal: ctrl && ctrl.signal, headers: { Accept: "application/json" }, cache: "no-store" })
      .then((r) => {
        if (!r.ok) { const e = new Error("HTTP " + r.status); e.status = r.status; throw e; }
        return r.json();
      })
      .finally(() => clearTimeout(timer));
  }

  function enterDemo() {
    state.mode = "demo";
    state.stats = DEMO.stats;
    $$(".demo-pill").forEach((el) => { el.hidden = false; });
    hideSimilarUI();
    document.body.classList.add("is-demo");
  }

  function hideSimilarUI() {
    state.similar = false;
    $$("[data-similar-ui]").forEach((el) => { el.hidden = true; });
  }

  // Decide once: real server or demo data.
  const ready = (function probe() {
    if (location.protocol === "file:" || !window.fetch) { enterDemo(); return Promise.resolve(); }
    return fetchJSON("api/stats", 4000)
      .then((s) => {
        if (!s || typeof s.cases !== "number") throw new Error("not the Caselaw API");
        state.mode = "live";
        state.stats = s;
        if (!s.semantic) hideSimilarUI();          // the server has no word vectors
      })
      .catch(enterDemo);
  })();

  const api = {
    async stats() {
      await ready;
      if (state.stats) return state.stats;
      return (state.stats = await fetchJSON("api/stats"));
    },
    queryKey(q, similar) { return q + "\u0000" + (similar ? 1 : 0); },
    cached(q, page, similar) { return state.cache.get(api.queryKey(q, similar) + "\u0000" + page); },
    async search(q, page, similar) {
      await ready;
      const qKey = api.queryKey(q, similar);
      const key = qKey + "\u0000" + page;
      const params = `q=${enc(q)}${similar ? "&semantic=1" : ""}`;
      if (state.cache.has(key)) return state.cache.get(key);
      let data;
      if (state.mode === "demo") {
        await wait(420);                     // let the skeleton breathe, like a real request
        data = DEMO.search(q, page, PAGE_SIZE);
      } else {
        data = await fetchJSON(`api/search?${params}&page=${page}&size=${PAGE_SIZE}`);
      }
      if (!data || !Array.isArray(data.results)) throw new Error("Malformed response");
      state.cache.set(key, data);
      if (page === 1 && data.results.length) state.topScore.set(qKey, data.results[0].score);
      // Page 4 opened directly: match % still compares with the best case of the whole search.
      if (page > 1 && data.results.length && !state.topScore.has(qKey)) {
        try {
          const best = state.mode === "demo" ? DEMO.search(q, 1, 1) : await fetchJSON(`api/search?${params}&page=1&size=1`);
          state.topScore.set(qKey, best.results[0].score);
        } catch (e) { /* keep the top of this page as the reference */ }
      }
      return data;
    },
    async suggest(prefix) {
      await ready;
      if (state.mode === "demo") return DEMO.suggest(prefix);
      try { return await fetchJSON(`api/suggest?q=${enc(prefix)}`, 3000); }
      catch (e) { return { prefix, suggestions: [] }; }   // 404 until autocomplete ships: stay silent
    },
    async getCase(id) {
      await ready;
      if (state.mode === "demo") { await wait(300); return DEMO.getCase(id); }
      return fetchJSON(`api/case/${enc(id)}`);
    },
    /** The similar words a search adds, e.g. ["stole", "stealing"] (to highlight them in a case). */
    async similarWords(q) {
      try { return ((await api.search(q, 1, true)).added || []).map((a) => a.word); }
      catch (e) { return []; }
    },
    /** Add one case. Resolves to the server's answer; rejects with .status and .message. */
    async addCase(body, key) {
      await ready;
      if (state.mode === "demo") throw new Error("The search server is offline, so nothing can be added right now.");
      const headers = { "Content-Type": "application/json" };
      if (key) headers["X-Add-Token"] = key;
      const r = await fetch("api/add", { method: "POST", headers, body: JSON.stringify(body) });
      const data = await r.json().catch(() => ({}));
      if (!r.ok) { const e = new Error(data.error || "HTTP " + r.status); e.status = r.status; throw e; }
      return data;
    }
  };

  /* ------------------------------------------------------------------ routes */
  const searchHref = (q, page) => `#/search?q=${enc(q)}${state.similar ? "&similar=1" : ""}${page > 1 ? "&page=" + page : ""}`;
  const caseHref = (id, q, page) =>
    `#/case/${id}${q ? "?q=" + enc(q) + (state.similar ? "&similar=1" : "") + (page > 1 ? "&page=" + page : "") : ""}`;

  function parseHash() {
    const raw = location.hash.replace(/^#/, "") || "/";
    const i = raw.indexOf("?");
    const path = i < 0 ? raw : raw.slice(0, i);
    const params = new URLSearchParams(i < 0 ? "" : raw.slice(i + 1));
    const q = (params.get("q") || "").trim();
    const page = Math.max(1, parseInt(params.get("page"), 10) || 1);
    const similar = params.get("similar") === "1";
    if (path === "/add") return { name: "add" };
    if (path === "/search") return { name: "search", q, page, similar };
    const m = /^\/case\/(\d+)\/?$/.exec(path);
    if (m) return { name: "case", id: parseInt(m[1], 10), q, page, similar };
    return { name: "home" };
  }

  /* ------------------------------------------------------------- view shell */
  const views = { home: $("#view-home"), search: $("#view-results"), case: $("#view-case"), add: $("#view-add") };
  const topbar = $("#topbar");
  const topInput = $("#q-top");
  const homeInput = $("#q-home");

  function showView(name) {
    Object.keys(views).forEach((k) => { views[k].hidden = k !== name; });
    topbar.hidden = name === "home";
    document.body.classList.toggle("is-home", name === "home");
    if (name !== "case") hideMatchNav();
  }

  function onRoute() {
    if (state.hash !== null) state.scroll.set(state.hash, window.scrollY);
    const prev = state.route;
    const route = parseHash();
    state.hash = location.hash || "#/";
    state.route = route;

    const crossesHero = prev && (prev.name === "home") !== (route.name === "home");
    const go = () => render(route);
    if (crossesHero && document.startViewTransition && !reducedMotion.matches) {
      document.startViewTransition(go);
    } else {
      go();
    }
  }

  function restoreScroll(fallbackTop = 0) {
    const y = state.scroll.get(state.hash);
    window.scrollTo(0, y != null ? y : fallbackTop);
  }

  function render(route) {
    const token = ++state.token;
    if (route.name === "search" || route.q) setSimilar(route.similar);
    if (route.name === "add") return renderAdd();
    if (route.name === "search") return renderResults(route, token);
    if (route.name === "case") return renderCase(route, token);
    return renderHome(token);
  }

  /* ----------------------------------------------------------- similar words */
  const similarInputs = [$("#similar-home"), $("#similar-top")];
  function setSimilar(on) {
    state.similar = !!on && !(state.stats && !state.stats.semantic);
    similarInputs.forEach((el) => { el.checked = state.similar; });
    $$("#example-chips a").forEach((a) => { a.href = searchHref(a.textContent, 1); });
  }
  similarInputs.forEach((el) => el.addEventListener("change", () => {
    setSimilar(el.checked);
    if (state.route.name === "search") location.hash = searchHref(state.route.q, 1);
  }));

  /** "Also searched: stole, stealing (for stolen) · auto, motor (for automobile)" */
  function paintSimilar(data) {
    const el = $("#results-similar");
    const added = (data && data.added) || [];
    el.hidden = !state.similar || !data;
    if (el.hidden) return;
    const groups = new Map();
    added.forEach((a) => groups.set(a.forWord, (groups.get(a.forWord) || []).concat(a.word)));
    el.innerHTML = added.length
      ? "Also searched: " + Array.from(groups, ([word, list]) =>
          `<span>${list.map((w) => `<em>${esc(w)}</em>`).join(", ")} for “${esc(word)}”</span>`).join("")
      : "No similar words were found for this search.";
  }

  /* -------------------------------------------------------------------- home */
  function fillStats(s) {
    $$("[data-stat]").forEach((el) => {
      const k = el.getAttribute("data-stat");
      if (s[k] == null) return;
      el.textContent = /Year$/.test(k) ? String(s[k]) : fmtInt(s[k]);
    });
  }

  function renderHome(token) {
    showView("home");
    document.title = "Caselaw — Search 172 years of Arkansas law";
    homeInput.value = "";
    restoreScroll(0);
    if (window.matchMedia("(pointer: fine)").matches && !state.scroll.has(state.hash)) {
      homeInput.focus({ preventScroll: true });
    }
    api.stats().then((s) => { if (token === state.token) fillStats(s); }).catch(() => {});
  }

  /* ----------------------------------------------------------------- results */
  const resultsBody = $("#results-body");
  const resultsMeta = $("#results-meta");
  const resultsTitle = $("#results-title");
  const pager = $("#pager");

  function skeletonResults() {
    const card = () => `
      <li class="result" aria-hidden="true">
        <span class="sk sk--rank"></span>
        <div>
          <span class="sk sk--title"></span>
          <span class="sk sk--meta"></span>
          <span class="sk sk--line"></span>
          <span class="sk sk--line sk--short"></span>
        </div>
      </li>`;
    return `<ol class="result-list skeleton" aria-label="Loading results">${card() + card() + card() + card() + card()}</ol>`;
  }

  const exampleChips = () =>
    ["negligence", "breach of contract", "habeas corpus", "adverse possession", "workers compensation"]
      .map((q) => `<a class="chip chip--light" href="${searchHref(q, 1)}">${esc(q)}</a>`).join("");

  function quoteList(words) {
    const qd = words.map((w) => `<span class="term">“${esc(w)}”</span>`);
    if (qd.length <= 1) return qd.join("");
    return qd.slice(0, -1).join(", ") + " or " + qd[qd.length - 1];
  }

  function renderResults(route, token) {
    const { q, page, similar } = route;
    if (!q) { location.replace("#/"); return; }

    showView("search");
    topInput.value = q;
    document.title = `“${q}” — Caselaw`;
    resultsTitle.innerHTML = `<q>${esc(q)}</q>`;
    // Focus the heading if the search field the user typed in has just been hidden.
    if (!document.activeElement || document.activeElement === document.body || document.activeElement === homeInput) {
      resultsTitle.focus({ preventScroll: true });
    }

    const cached = api.cached(q, page, similar);
    if (cached) { paintResults(route, cached); restoreScroll(0); return; }

    resultsMeta.textContent = "Searching the reports…";
    paintSimilar(null);
    resultsBody.innerHTML = skeletonResults();
    resultsBody.setAttribute("aria-busy", "true");
    pager.hidden = true;
    window.scrollTo(0, 0);

    api.search(q, page, similar).then(
      (data) => {
        if (token !== state.token) return;
        paintResults(route, data);
        restoreScroll(0);
      },
      (err) => {
        if (token !== state.token) return;
        paintError(route, err);
      }
    );
  }

  function paintResults(route, data) {
    const { q, page } = route;
    resultsBody.removeAttribute("aria-busy");
    const total = data.total || 0;
    const size = data.size || PAGE_SIZE;
    const pages = Math.max(1, Math.ceil(total / size));
    const ms = typeof data.ms === "number" ? data.ms.toFixed(1) : null;
    const words = data.words && data.words.length ? data.words : tokenize(q);
    const unknown = data.unknown || [];

    paintSummary(total, ms, page, pages);
    paintSimilar(data);

    if (!total || !data.results.length) {
      pager.hidden = true;
      resultsBody.innerHTML = emptyState(q, words, unknown, page, pages, total);
      return;
    }

    const top = state.topScore.get(api.queryKey(q, route.similar)) || data.results[0].score || 1;
    const offset = (page - 1) * size;
    const items = data.results.map((r, i) => {
      const rel = Math.max(0.04, Math.min(1, (r.score || 0) / top));
      const pct = Math.round(rel * 100);
      const iso = isoDate(r.date);
      return `
      <li class="result" style="--i:${i}">
        <span class="result__rank" aria-hidden="true">${offset + i + 1}</span>
        <div class="result__body">
          <h2 class="result__title"><a href="${caseHref(r.docID, q, page)}">${caseNameHTML(r.title)}</a></h2>
          ${r.snippet ? `<p class="result__snippet">${safeSnippet(r.snippet, words)}</p>` : ""}
        </div>
        <div class="result__facts">
          <p class="result__meta">
            ${r.citation ? `<span class="cite">${esc(r.citation)}</span>` : ""}
            <time${iso ? ` datetime="${iso}"` : ""}>${fmtDate(r.date)}</time>
            ${courtBadge(r.court)}
          </p>
          <div class="relevance" title="Relevance: ${pct}% of the top result’s score (score ${esc(fmtScore(r.score))})">
            <span class="relevance__value">${pct}% match</span>
            <span class="relevance__track" aria-hidden="true"><span class="relevance__fill" style="--r:${rel.toFixed(3)}"></span></span>
          </div>
        </div>
      </li>`;
    }).join("");
    resultsBody.innerHTML = `<ol class="result-list" start="${offset + 1}">${items}</ol>`;
    paintPager(q, page, pages);
  }

  function emptyState(q, words, unknown, page, pages, total) {
    if (unknown.length) {
      const known = words.filter((w) => unknown.indexOf(w) < 0);
      const without = known.length
        ? `<a class="btn" href="${searchHref(known.join(" "), 1)}">Search without ${unknown.length > 1 ? "them" : "it"}</a>` : "";
      return `
      <div class="state" role="status">
        <span class="state__mark" aria-hidden="true">§</span>
        <h2 class="state__title">No case in the reports contains ${quoteList(unknown)}.</h2>
        <p class="state__text">Every word of a query must appear in a case for it to match, and
          ${unknown.length > 1 ? "these words do" : "this word does"} not occur anywhere in ${fmtInt((state.stats || DEMO.stats).cases)} decisions.
          Check the spelling${known.length ? ", or search without it" : ", or try one of these"}:</p>
        <div class="state__actions">${without}${exampleChips()}</div>
      </div>`;
    }
    if (total > 0 && page > pages) {
      return `
      <div class="state" role="status">
        <span class="state__mark" aria-hidden="true">§</span>
        <h2 class="state__title">There is no page ${fmtInt(page)}.</h2>
        <p class="state__text">This search has ${fmtInt(pages)} ${plural(pages, "page", "pages")} of results.</p>
        <div class="state__actions"><a class="btn" href="${searchHref(q, 1)}">Go to the first page</a></div>
      </div>`;
    }
    const each = words.map((w) => `<a class="chip chip--light" href="${searchHref(w, 1)}">${esc(w)}</a>`).join("");
    return `
      <div class="state" role="status">
        <span class="state__mark" aria-hidden="true">§</span>
        <h2 class="state__title">No single case contains all of these words.</h2>
        <p class="state__text">Each word appears somewhere in the reports, but never together in one decision.
          Try fewer words, or search for one of them on its own:</p>
        <div class="state__actions">${each}</div>
      </div>`;
  }

  function paintError(route, err) {
    resultsBody.removeAttribute("aria-busy");
    pager.hidden = true;
    resultsMeta.textContent = "";
    const offline = !err || !err.status;
    resultsBody.innerHTML = `
      <div class="state" role="alert">
        <span class="state__mark" aria-hidden="true">§</span>
        <h2 class="state__title">The index didn’t answer.</h2>
        <p class="state__text">${offline
          ? "The search server could not be reached. It may be restarting — try again in a moment."
          : `The server returned an error (${esc(err.status)}) for this query. Try again, or rephrase it.`}</p>
        <div class="state__actions">
          <button class="btn" type="button" data-retry>Try again</button>
          <a class="btn btn--ghost" href="#/">Back to the start</a>
        </div>
      </div>`;
    $("[data-retry]", resultsBody).addEventListener("click", () => render(route));
  }

  function paintPager(q, page, pages) {
    if (pages <= 1) { pager.hidden = true; pager.innerHTML = ""; return; }
    const nums = new Set([1, pages, page - 1, page, page + 1]);
    if (page <= 3) { nums.add(2); nums.add(3); nums.add(4); }
    if (page >= pages - 2) { nums.add(pages - 1); nums.add(pages - 2); nums.add(pages - 3); }
    const list = Array.from(nums).filter((n) => n >= 1 && n <= pages).sort((a, b) => a - b);
    let html = page > 1
      ? `<a class="pager__step" href="${searchHref(q, page - 1)}" rel="prev"><svg aria-hidden="true"><use href="#i-back"/></svg>Previous</a>`
      : `<span class="pager__step is-disabled" aria-hidden="true"><svg><use href="#i-back"/></svg>Previous</span>`;
    let last = 0;
    list.forEach((n) => {
      if (n - last > 1) html += `<span class="gap" aria-hidden="true">…</span>`;
      html += `<a class="pager__num" href="${searchHref(q, n)}"${n === page ? ' aria-current="page"' : ""} aria-label="Page ${n}">${fmtInt(n)}</a>`;
      last = n;
    });
    html += page < pages
      ? `<a class="pager__step" href="${searchHref(q, page + 1)}" rel="next">Next<svg aria-hidden="true"><use href="#i-arrow"/></svg></a>`
      : `<span class="pager__step is-disabled" aria-hidden="true">Next<svg><use href="#i-arrow"/></svg></span>`;
    pager.innerHTML = html;
    pager.hidden = false;
  }

  /** The quiet line under the heading: "651 of 54,359 cases · 0.8 ms · page 4 of 66" */
  function paintSummary(total, ms, page, pages) {
    const all = fmtInt((state.stats || DEMO.stats).cases);
    const parts = [total ? `<strong>${fmtInt(total)}</strong> of ${all} cases` : `No match in ${all} cases`];
    if (total && ms) parts.push(`${ms} ms`);
    if (total && pages > 1) parts.push(`page ${fmtInt(page)} of ${fmtInt(pages)}`);
    resultsMeta.innerHTML = parts.map((p) => `<span>${p}</span>`).join("");
  }

  /* ------------------------------------------------------------- case reader */
  const reader = $("#reader");
  const STOP = new Set(["a", "an", "and", "are", "as", "at", "be", "by", "for", "from", "in", "is", "it", "of", "on", "or", "the", "to", "was", "with"]);

  /** Escape plain text and wrap whole-word matches of `re` in <mark>. */
  function highlight(text, re) {
    if (!re) return esc(text);
    let out = "", last = 0, m;
    re.lastIndex = 0;
    while ((m = re.exec(text))) {
      out += esc(text.slice(last, m.index)) + "<mark>" + esc(m[0]) + "</mark>";
      last = m.index + m[0].length;
      if (m[0].length === 0) re.lastIndex++;
    }
    return out + esc(text.slice(last));
  }
  const paragraphs = (text, re) =>
    String(text || "").split(/\n+/).map((p) => p.trim()).filter(Boolean)
      .map((p) => `<p>${highlight(p, re)}</p>`).join("");

  function backLink(route) {
    return route.q
      ? `<a class="backlink" href="${searchHref(route.q, route.page)}"><svg aria-hidden="true"><use href="#i-back"/></svg>Back to results for “${esc(route.q)}”</a>`
      : `<a class="backlink" href="#/"><svg aria-hidden="true"><use href="#i-back"/></svg>Back to search</a>`;
  }

  /** "Hughes, J.," -> "Hughes, J." */
  const tidyAuthor = (a) => String(a || "").trim().replace(/[\s,;:]+$/, "");
  /** Drop a first line that only repeats the author ("Hughes, J.,"). */
  function opinionBody(o) {
    const author = tidyAuthor(o.author).toLowerCase();
    const lines = String(o.text || "").split(/\n+/);
    while (lines.length && !lines[0].trim()) lines.shift();
    if (author && lines.length > 1 && tidyAuthor(lines[0]).toLowerCase() === author) lines.shift();
    return lines.join("\n");
  }
  const HEAD_COLLAPSE_WORDS = 160;
  const wordsIn = (t) => (String(t || "").match(/\S+/g) || []).length;

  function renderCase(route, token) {
    hideMatchNav();
    showView("case");
    topInput.value = route.q || "";
    document.title = "Case " + route.id + " — Caselaw";
    reader.setAttribute("aria-busy", "true");
    reader.innerHTML = `
      ${backLink(route)}
      <div class="case-head" aria-hidden="true">
        <div class="case-head__main">
          <span class="sk" style="width:30%"></span>
          <span class="sk sk--h"></span><span class="sk sk--h2"></span>
        </div>
      </div>
      <div class="case-body" aria-hidden="true">
        <div class="rail"><span class="sk" style="height:220px"></span></div>
        <div class="text">${'<span class="sk sk--line"></span>'.repeat(4)}<span class="sk sk--line sk--short"></span>
          <br>${'<span class="sk sk--line"></span>'.repeat(6)}<span class="sk sk--line sk--short"></span></div>
      </div>`;
    window.scrollTo(0, 0);

    Promise.all([api.getCase(route.id), route.q && route.similar ? api.similarWords(route.q) : []]).then(
      ([c, similar]) => { if (token === state.token) paintCase(route, c, similar); },
      (err) => { if (token === state.token) paintCaseError(route, err); }
    );
  }

  function paintCase(route, c, similar) {
    reader.removeAttribute("aria-busy");
    const title = c.title || c.name || "Untitled case";
    document.title = `${title}${c.citation ? ", " + c.citation : ""} — Caselaw`;

    const words = tokenize(route.q).concat(similar).filter((w) => !STOP.has(w));
    const re = words.length
      ? new RegExp("\\b(?:" + words.map((w) => w.replace(/[^a-z0-9]/g, "")).join("|") + ")\\b", "gi")
      : null;

    const pr = typeof c.pagerank === "number" && c.pagerank >= 0 ? c.pagerank : -1;
    const prPct = pr >= 0 ? Math.floor(pr * 100) : -1;
    const iso = isoDate(c.date);
    const ops = c.opinions || [];
    const opinions = ops.map((o, i) => `
      <section class="opinion" id="op-${i}" aria-label="${esc(opinionLabel(o.type))}">
        <header class="opinion__head">
          <h2 class="opinion__type">${esc(opinionLabel(o.type))}</h2>
          ${tidyAuthor(o.author) ? `<span class="opinion__author">${esc(tidyAuthor(o.author))}</span>` : ""}
        </header>
        <div class="opinion__text">${paragraphs(opinionBody(o), re)}</div>
      </section>`).join("");

    const hmWords = wordsIn(c.headMatter);
    const collapse = hmWords > HEAD_COLLAPSE_WORDS;
    const headmatter = c.headMatter ? `
      <section class="headmatter${collapse ? " is-collapsed" : ""}" id="headmatter" aria-label="Head matter">
        <span class="label">Head matter</span>
        <div class="headmatter__body" id="headmatter-body">${paragraphs(c.headMatter, re)}</div>
        ${collapse ? `<button class="headmatter__toggle" type="button" aria-expanded="false" aria-controls="headmatter-body">
          <span class="headmatter__toggle-text">Show full head matter</span> <small>${fmtInt(hmWords)} words</small>
          <svg aria-hidden="true"><use href="#i-down"/></svg></button>` : ""}
      </section>` : "";

    const contentsItems = [];
    if (c.headMatter) contentsItems.push(`<button class="contents__item" type="button" data-jump="headmatter">Head matter<small>${fmtInt(hmWords)} words</small></button>`);
    ops.forEach((o, i) => contentsItems.push(
      `<button class="contents__item" type="button" data-jump="op-${i}">${esc(opinionLabel(o.type))}${tidyAuthor(o.author) ? " — " + esc(tidyAuthor(o.author)) : ""}</button>`));
    const contents = contentsItems.length > 1
      ? `<nav class="contents" aria-label="In this case"><span class="label">In this case</span>${contentsItems.join("")}</nav>` : "";

    reader.innerHTML = `
      ${backLink(route)}
      <header class="case-head">
        <div class="case-head__main">
          <p class="label"><span aria-hidden="true">§</span>${esc(courtName(c.court))}</p>
          <h1 class="case-title" id="case-title" tabindex="-1">${caseNameHTML(title)}</h1>
          <p class="case-sub">${c.citation ? esc(c.citation) + '<span class="sep" aria-hidden="true">·</span>' : ""}Decided <time${iso ? ` datetime="${iso}"` : ""}>${fmtDate(c.date)}</time></p>
        </div>
      </header>
      <div class="case-body">
        <aside class="rail" aria-label="Case details">
          <div class="rail__inner">
            <dl>
              ${c.citation ? `<div><dt>Citation</dt><dd class="cite">${esc(c.citation)}</dd></div>` : ""}
              <div><dt>Decided</dt><dd>${fmtDate(c.date)}</dd></div>
              <div><dt>Court</dt><dd>${esc(courtName(c.court))}</dd></div>
              ${prPct >= 0 ? `<div><dt>Standing</dt><dd>Cited more than ${prPct}% of cases<span class="pr" aria-hidden="true"><i style="--p:${pr.toFixed(3)}"></i></span></dd></div>` : ""}
              ${c.wordCount ? `<div><dt>Opinion length</dt><dd>${fmtInt(c.wordCount)} words</dd></div>` : ""}
            </dl>
          </div>
        </aside>
        <article class="text">
          ${contents}
          ${headmatter}
          ${opinions || `<p class="state__text">No opinion text is stored for this case.</p>`}
          <p class="fleuron" aria-hidden="true">§ § §</p>
        </article>
      </div>`;

    const toggle = $(".headmatter__toggle", reader);
    if (toggle) toggle.addEventListener("click", () => setHeadmatter(!$("#headmatter").classList.contains("is-collapsed") ? false : true));
    $$("[data-jump]", reader).forEach((b) => b.addEventListener("click", () => {
      const target = document.getElementById(b.getAttribute("data-jump"));
      if (!target) return;
      target.scrollIntoView({ block: "start", behavior: reducedMotion.matches ? "auto" : "smooth" });
      const h = $("h2, .label", target);
      if (h) { h.setAttribute("tabindex", "-1"); h.focus({ preventScroll: true }); }
    }));

    $(".rail__inner", reader).appendChild(matchnav);   // the navigator docks in the sticky rail
    $("#case-title").focus({ preventScroll: true });
    restoreScroll(0);
    setupMatches(words);
  }

  function paintCaseError(route, err) {
    reader.removeAttribute("aria-busy");
    const notFound = err && err.status === 404;
    reader.innerHTML = `
      ${backLink(route)}
      <div class="state" role="alert" style="margin-top:28px">
        <span class="state__mark" aria-hidden="true">§</span>
        <h1 class="state__title" tabindex="-1">${notFound ? `No case with document ID ${esc(route.id)}.` : "This case could not be opened."}</h1>
        <p class="state__text">${notFound
          ? "The link may be mistyped. Document IDs run from 0 to " + fmtInt(((state.stats && state.stats.cases) || 54359) - 1) + "."
          : "The search server could not be reached. It may be restarting — try again in a moment."}</p>
        <div class="state__actions">
          ${notFound ? "" : `<button class="btn" type="button" data-retry>Try again</button>`}
          <a class="btn ${notFound ? "" : "btn--ghost"}" href="#/">Back to the start</a>
        </div>
      </div>`;
    const retry = $("[data-retry]", reader);
    if (retry) retry.addEventListener("click", () => render(route));
  }

  /** Expand (true) or collapse (false) long head matter. */
  function setHeadmatter(expand) {
    const hm = $("#headmatter");
    const btn = hm && $(".headmatter__toggle", hm);
    if (!hm || !btn) return;
    hm.classList.toggle("is-collapsed", !expand);
    btn.setAttribute("aria-expanded", expand ? "true" : "false");
    $(".headmatter__toggle-text", btn).textContent = expand ? "Show less" : "Show full head matter";
    if (!expand && hm.getBoundingClientRect().top < 0) {
      hm.scrollIntoView({ block: "start", behavior: reducedMotion.matches ? "auto" : "smooth" });
    }
  }

  /* -------------------------------------------------------------- add a case */
  const addForm = $("#add-form");
  const addDone = $("#add-done");
  const addSubmit = $("#add-submit");
  const addError = $("#add-error");
  const addField = { name: $("#add-name"), court: $("#add-court"), date: $("#add-date"),
                     cite: $("#add-cite"), text: $("#add-text"), key: $("#add-key") };
  // On the team's own computer the server needs no key (it still may ask: 403 shows the field).
  const isLocal = /^(localhost|127\.0\.0\.1|\[::1\])$/.test(location.hostname);
  $("#add-key-field").hidden = isLocal;

  function renderAdd() {
    showView("add");
    topInput.value = "";
    document.title = "Add a case — Caselaw";
    addForm.hidden = false;
    addDone.innerHTML = "";
    restoreScroll(0);
    $("#add-title").focus({ preventScroll: true });
  }

  function fieldError(name, message) {
    const p = $(`#add-${name}-err`);
    p.textContent = message || "";
    p.hidden = !message;
    addField[name].setAttribute("aria-invalid", message ? "true" : "false");
    return !message;
  }
  ["name", "date", "text", "key"].forEach((n) => addField[n].addEventListener("input", () => fieldError(n, "")));

  addForm.addEventListener("submit", async (e) => {
    e.preventDefault();
    if (addSubmit.disabled) return;
    const v = (n) => addField[n].value.trim();
    addError.hidden = true;
    const ok = [
      fieldError("name", v("name") ? "" : "Enter the name of the case."),
      fieldError("date", addField.date.validity.valid ? "" : "Enter a full date from 1800 on, or leave it empty."),
      fieldError("text", v("text") ? "" : "Enter the text of the decision."),
      fieldError("key", $("#add-key-field").hidden || v("key") ? "" : "Enter the access key.")
    ];
    if (ok.indexOf(false) >= 0) { $('[aria-invalid="true"]', addForm).focus(); return; }

    // The same JSON shape as the dataset (Caselaw Access Project).
    const body = {
      name: v("name"), name_abbreviation: v("name"), decision_date: v("date"),
      court: { name: v("court") },
      citations: v("cite") ? [{ type: "official", cite: v("cite") }] : [],
      casebody: { opinions: [{ type: "majority", author: "", text: v("text") }] }
    };
    addSubmit.disabled = true;
    addSubmit.textContent = "Adding…";
    try {
      const r = await api.addCase(body, v("key"));
      if (!r.added) throw new Error((r.skipped && r.skipped[0]) || "The case was not added.");
      state.cache.clear();                       // old results do not know the new case
      state.topScore.clear();
      if (state.stats) state.stats.cases = r.cases;
      if (state.route.name === "add") paintAdded(body.name, r);
      ["name", "date", "cite", "text"].forEach((n) => { addField[n].value = ""; });
    } catch (err) {
      if (err.status === 403) {
        $("#add-key-field").hidden = false;
        fieldError("key", "This access key is not right.");
        addField.key.focus();
      } else {
        addError.textContent = err.status || !(err instanceof TypeError)
          ? "Not added: " + err.message
          : "The server could not be reached. Search for the case before trying again, so it is not added twice.";
        addError.hidden = false;
      }
    } finally {
      addSubmit.disabled = false;
      addSubmit.textContent = "Add case";
    }
  });

  function paintAdded(name, r) {
    addForm.hidden = true;
    addDone.innerHTML = `
      <div class="state">
        <span class="state__mark" aria-hidden="true">§</span>
        <h2 class="state__title" tabindex="-1">${caseNameHTML(name)} is in the reports.</h2>
        <p class="state__text">Added in ${(r.ms / 1000).toFixed(2)} seconds. The library now holds ${fmtInt(r.cases)} cases, and this one can be searched already.</p>
        <div class="state__actions">
          <a class="btn" href="#/case/${r.firstDocID}">Open the case</a>
          <a class="btn btn--ghost" href="${searchHref(name, 1)}">Search for it</a>
          <button class="btn btn--ghost" type="button" data-another>Add another</button>
        </div>
      </div>`;
    $("[data-another]", addDone).addEventListener("click", () => { renderAdd(); addField.name.focus(); });
    window.scrollTo(0, 0);
    $(".state__title", addDone).focus({ preventScroll: true });
  }

  /* ---------------------------------------------------------- match navigator */
  const matchnav = $("#matchnav");
  const matchCount = $("#matchnav-count");
  const matchPrev = $("#match-prev");
  const matchNext = $("#match-next");
  const matches = { list: [], i: -1, words: [] };

  function hideMatchNav() {
    matchnav.hidden = true;
    if (matchnav.parentNode !== document.body) document.body.appendChild(matchnav);
    document.body.classList.remove("has-matchnav");
    matches.list = []; matches.i = -1;
  }
  function setupMatches(words) {
    matches.list = $$("mark", reader);
    matches.i = -1;
    matches.words = words;
    if (!matches.list.length) { hideMatchNav(); return; }
    matchnav.hidden = false;
    document.body.classList.add("has-matchnav");
    updateMatchCount();
  }
  function updateMatchCount() {
    const n = matches.list.length;
    const label = matches.words.length === 1 ? `<i>${esc(matches.words[0])}</i>` : "query words";
    matchCount.innerHTML = matches.i < 0
      ? `${fmtInt(n)} ${plural(n, "match", "matches")} <span class="muted">for</span> ${label}`
      : `${fmtInt(matches.i + 1)} <span class="muted">of</span> ${fmtInt(n)} <span class="muted">·</span> ${label}`;
  }
  function gotoMatch(delta) {
    const n = matches.list.length;
    if (!n) return;
    if (matches.i >= 0) matches.list[matches.i].classList.remove("is-current");
    matches.i = matches.i < 0 ? (delta > 0 ? 0 : n - 1) : (matches.i + delta + n) % n;
    const el = matches.list[matches.i];
    if (el.closest(".is-collapsed")) setHeadmatter(true);   // a hidden match opens the head matter
    el.classList.add("is-current");
    el.scrollIntoView({ block: "center", behavior: reducedMotion.matches ? "auto" : "smooth" });
    updateMatchCount();
  }
  matchPrev.addEventListener("click", () => gotoMatch(-1));
  matchNext.addEventListener("click", () => gotoMatch(1));

  /* ------------------------------------------------------------ autocomplete */
  function Autocomplete(form, input, list) {
    let items = [], active = -1, seq = 0, timer = 0, prefix = "";
    const LAST = /([A-Za-z0-9]+)$/;

    function open() {
      list.hidden = false;
      input.setAttribute("aria-expanded", "true");
    }
    function close() {
      list.hidden = true;
      input.setAttribute("aria-expanded", "false");
      input.removeAttribute("aria-activedescendant");
      active = -1;
    }
    function paint() {
      list.innerHTML = items.map((s, i) => {
        const w = String(s.word);
        const word = w.toLowerCase().indexOf(prefix) === 0
          ? esc(w.slice(0, prefix.length)) + "<b>" + esc(w.slice(prefix.length)) + "</b>"
          : "<b>" + esc(w) + "</b>";
        return `<li class="ac__opt" role="option" id="${list.id}-${i}" aria-selected="false" data-i="${i}">
          <span class="ac__word">${word}</span>
          <span class="ac__df">in ${fmtInt(s.df)} ${plural(s.df, "case", "cases")}</span></li>`;
      }).join("");
      open();
    }
    function move(i) {
      const opts = $$(".ac__opt", list);
      if (!opts.length) return;
      active = (i + opts.length) % opts.length;
      opts.forEach((o, k) => o.setAttribute("aria-selected", k === active ? "true" : "false"));
      input.setAttribute("aria-activedescendant", opts[active].id);
      opts[active].scrollIntoView({ block: "nearest" });
    }
    function choose(i) {
      const s = items[i];
      if (!s) return;
      input.value = input.value.replace(LAST, "") + s.word + " ";
      close();
      input.focus();
      const end = input.value.length;
      input.setSelectionRange(end, end);
    }
    async function lookup() {
      const m = LAST.exec(input.value);
      prefix = m ? m[1].toLowerCase() : "";
      const mine = ++seq;
      if (!prefix) { items = []; close(); return; }
      let data;
      try { data = await api.suggest(prefix); } catch (e) { data = null; }
      if (mine !== seq) return;                         // a newer keystroke won
      items = (data && Array.isArray(data.suggestions) ? data.suggestions : []).slice(0, 8);
      if (!items.length || document.activeElement !== input) { close(); return; }
      paint();
    }

    input.addEventListener("input", () => { clearTimeout(timer); timer = setTimeout(lookup, 110); });
    input.addEventListener("keydown", (e) => {
      const isOpen = !list.hidden;
      if (e.key === "ArrowDown") {
        e.preventDefault();
        if (!isOpen && items.length) { paint(); move(0); } else move(active + 1);
      } else if (e.key === "ArrowUp") {
        if (!isOpen) return;
        e.preventDefault();
        move(active < 0 ? -1 : active - 1);
      } else if (e.key === "Enter") {
        if (isOpen && active >= 0) { e.preventDefault(); choose(active); }
        else close();
      } else if (e.key === "Escape") {
        if (isOpen) { e.preventDefault(); close(); }
      } else if (e.key === "Tab") {
        close();
      }
    });
    input.addEventListener("blur", () => setTimeout(close, 120));
    list.addEventListener("mousedown", (e) => e.preventDefault());   // keep focus in the field
    list.addEventListener("click", (e) => {
      const li = e.target.closest(".ac__opt");
      if (li) choose(+li.getAttribute("data-i"));
    });
    list.addEventListener("mousemove", (e) => {
      const li = e.target.closest(".ac__opt");
      if (li && +li.getAttribute("data-i") !== active) move(+li.getAttribute("data-i"));
    });

    form.addEventListener("submit", (e) => {
      e.preventDefault();
      close();
      seq++;                                            // drop any pending suggestions
      const q = input.value.trim().replace(/\s+/g, " ");
      if (!q) { input.focus(); return; }
      const href = searchHref(q, 1);
      if (location.hash === href) { state.cache.delete(api.queryKey(q, state.similar) + "\u0000" + 1); render(parseHash()); }
      else location.hash = href;
    });
  }

  Autocomplete($("#search-home"), homeInput, $("#ac-home"));
  Autocomplete($("#search-top"), topInput, $("#ac-top"));

  /* ------------------------------------------------------- global shortcuts */
  document.addEventListener("keydown", (e) => {
    const t = e.target;
    const typing = t && (t.tagName === "INPUT" || t.tagName === "TEXTAREA" || t.tagName === "SELECT" || t.isContentEditable);
    if (typing || e.ctrlKey || e.metaKey || e.altKey) return;
    if (e.key === "/") {
      const input = state.route && state.route.name === "home" ? homeInput : topInput;
      e.preventDefault();
      input.focus();
      input.select();
    } else if ((e.key === "n" || e.key === "N") && !matchnav.hidden) {
      e.preventDefault();
      gotoMatch(e.shiftKey ? -1 : 1);
    }
  });

  /* Shorter hero placeholder on narrow screens. */
  const longPlaceholder = homeInput.getAttribute("placeholder");
  const narrow = window.matchMedia("(max-width: 640px)");
  const syncPlaceholder = () => homeInput.setAttribute("placeholder",
    narrow.matches ? homeInput.getAttribute("data-placeholder-short") : longPlaceholder);
  syncPlaceholder();
  if (narrow.addEventListener) narrow.addEventListener("change", syncPlaceholder);

  /* -------------------------------------------------------------------- boot */
  if ("scrollRestoration" in history) history.scrollRestoration = "manual";
  window.addEventListener("hashchange", onRoute);
  onRoute();
})();
