// Domain: declarative-screen
// 画面の宣言 (FORMAT_SCREEN.md、ludiars-screen/1) を描く部品の見本。依存は無い。そのまま写して使ってよい。
//   const view = openScreens({ root, doc, link, own, home, parts });
// 守っている事: 値は文字としてだけ置く (HTML にしない)・式を実行しない・読み直しても入力中の文と開いた折りたたみを保つ・
// 操作は requestId を付けて 1 回だけにする・人だけの操作は、サービス自身の画面でなければリンクに替える。
"use strict";

const SCREEN_FORMAT = "ludiars-screen/1";
const MAX_READS = 12;

// ---- 値 ----
// 道の頭。$ の付かない道は、いまの 1 件を指す
const ROOTS = ["$reads", "$state", "$input", "$result", "$up"];
const walk = (value, path) => path.split(".").reduce((at, name) => (at !== null && typeof at === "object" && Object.hasOwn(at, name) ? at[name] : undefined), value);
const blank = (value) => value === undefined || value === null || value === "" || (Array.isArray(value) && value.length === 0);
function at(path, scope) {
  const [head, ...rest] = path.split(".");
  if (!head.startsWith("$")) return walk(scope.item, path);
  return rest.length ? walk(scope[head], rest.join(".")) : scope[head];
}
const clock = (options) => (value) => {
  const date = new Date(value);
  return Number.isNaN(date.getTime()) ? String(value) : new Intl.DateTimeFormat("ja-JP", options).format(date);
};
const DAY = { month: "numeric", day: "numeric" }, TIME = { hour: "numeric", minute: "2-digit" };
function span(ms) {
  const minutes = Math.max(0, Math.floor(ms / 60000));
  return minutes < 1 ? "1 分未満" : minutes < 60 ? `${minutes} 分` : minutes < 2880 ? `${Math.floor(minutes / 60)} 時間` : `${Math.floor(minutes / 1440)} 日`;
}
const FILTERS = {
  datetime: clock({ ...DAY, ...TIME }), date: clock({ ...DAY, weekday: "short" }), time: clock(TIME),
  ago: (value) => span(Date.now() - new Date(value).getTime()),
  seconds: (value) => Number(value) * 1000,
  number: (value) => new Intl.NumberFormat("ja-JP").format(Number(value)),
  count: (value) => (Array.isArray(value) ? value.length : 0),
  join: (value, by = "、") => (Array.isArray(value) ? value.join(by) : String(value)),
  json: (value) => JSON.stringify(value, null, 2),
  truncate: (value, size = "40") => { const all = [...String(value)]; return all.length > Number(size) ? all.slice(0, Number(size)).join("") + "…" : String(value); },
  or: (value) => value,
  words: (value, table, scope) => scope.words[table]?.[value] ?? value,
};
// 空の値をそのまま渡す変換。ほかの変換は、空なら何もしない
const TAKES_BLANK = new Set(["or", "count", "words"]);
const HOLE = /\{([^{}]+)\}/g;
function hole(text, scope) {
  const [paths, ...filters] = text.split("|").map((part) => part.trim());
  let value;
  for (const path of paths.split("??")) {
    value = at(path.trim(), scope);
    if (!blank(value)) break;
  }
  for (const filter of filters) {
    const cut = filter.indexOf(":"), name = cut < 0 ? filter : filter.slice(0, cut), more = cut < 0 ? undefined : filter.slice(cut + 1);
    if (name === "or") { if (blank(value)) value = more ?? ""; continue; }
    if (blank(value) && !TAKES_BLANK.has(name)) continue;
    value = FILTERS[name](value, more, scope);
  }
  return value;
}
// 場合分け ([{ when, value }, …, "どれでもない時"]) を 1 つに決める
const choose = (spec, scope) => (Array.isArray(spec) ? choose(spec.find((one) => typeof one === "string" || holds(one.when, scope))?.value ?? spec.find((one) => typeof one === "string") ?? "", scope) : spec);
function text(spec, scope) {
  const found = choose(spec, scope);
  return String(found ?? "").replace(HOLE, (_, inside) => { const value = hole(inside, scope); return blank(value) ? "" : typeof value === "object" ? JSON.stringify(value) : String(value); });
}
// 全体が 1 つの {…} なら、数や配列のまま渡す
function value(spec, scope) {
  if (Array.isArray(spec)) return spec.map((one) => value(one, scope));
  if (spec !== null && typeof spec === "object") return Object.fromEntries(Object.entries(spec).map(([name, one]) => [name, value(one, scope)]));
  if (typeof spec !== "string") return spec;
  const whole = /^\{([^{}]+)\}$/.exec(spec);
  return whole ? hole(whole[1], scope) : text(spec, scope);
}
// 条件。配列は全部、any はどれか。picking (一覧の絞り込み) では、比べる相手が空なら絞らない
function holds(when, scope, picking = false) {
  if (when === undefined) return true;
  if (Array.isArray(when)) return when.every((one) => holds(one, scope, picking));
  if (when.any) return when.any.some((one) => holds(one, scope, picking));
  const found = at(when.path, scope);
  if ("empty" in when) return blank(found) === when.empty;
  const against = value(when.is ?? when.not ?? when.in ?? when.notIn ?? when.has, scope);
  if (picking && blank(against)) return true;
  if ("is" in when) return found === against || String(found ?? "") === String(against ?? "");
  if ("not" in when) return String(found ?? "") !== String(against ?? "");
  if ("in" in when) return against.includes(found);
  if ("notIn" in when) return !against.includes(found);
  return String(found ?? "").toLowerCase().includes(String(against).toLowerCase());
}

// ---- 検査 ----
// 描く前に全部を調べる。operations は { 操作名: "read" | "write" | "human" }。渡さなければ、操作があるかは見ない
const TEXT = "text", BODY = "body", WHEN = "when";
const PARTS = {
  text: { value: TEXT, tone: "tone" },
  stat: { label: TEXT, value: TEXT, tone: "tone" },
  list: { from: "from", key: "path", where: WHEN, sort: "sort", group: "group", limit: "number", empty: TEXT, title: TEXT, badges: "badges", lines: "lines", body: BODY },
  table: { from: "from", key: "path", where: WHEN, sort: "sort", limit: "number", empty: TEXT, columns: "rows" },
  detail: { rows: "rows" },
  steps: { from: "from", label: TEXT, at: TEXT },
  section: { title: TEXT, body: BODY },
  grid: { columns: "number", body: BODY },
  row: { body: BODY },
  fold: { title: TEXT, body: BODY },
  filter: { state: "state", label: TEXT, as: "as", options: "options", optionsFrom: "optionsFrom", all: TEXT },
  action: { label: TEXT, op: "act", input: "input", look: "look", confirm: TEXT, done: TEXT, show: BODY, screen: "screen" },
  form: { title: TEXT, fields: "fields", submit: "submit" },
  link: { label: TEXT, screen: "screen", to: TEXT },
  custom: { part: "part", with: "input" },
};
const NEEDS = { text: ["value"], stat: ["label", "value"], list: ["from", "key", "title"], table: ["from", "key", "columns"], detail: ["rows"], steps: ["from", "label", "at"], section: ["body"], grid: ["columns", "body"], row: ["body"], fold: ["title", "body"], filter: ["state", "label"], action: ["label", "op"], form: ["fields", "submit"], link: ["label"], custom: ["part"] };
const INPUTS = ["text", "textarea", "number", "select", "checks", "checkbox", "datetime", "date"];
const TONES = ["plain", "soft", "good", "warn", "bad", "accent"], LOOKS = ["plain", "main", "danger"];
const FIELD_KEYS = ["name", "label", "input", "required", "max", "value", "options", "optionsFrom", "hint", "when", "blank"];

function checkScreens(doc, operations) {
  const wrong = [];
  const say = (where, what) => wrong.push(`${where}: ${what}`);
  const only = (where, thing, names) => { for (const name of Object.keys(thing)) if (!names.includes(name)) say(where, `知らない項目 ${name}`); };
  const words = doc.words ?? {};
  let screen = { reads: {}, state: {} };
  const path = (where, one) => {
    const [head, name] = one.split(".");
    if (!/^(\$?[A-Za-z0-9_-]+)(\.[A-Za-z0-9_-]+)*$/.test(one)) return say(where, `道の書き方が違う: ${one}`);
    if (head.startsWith("$") && !ROOTS.includes(head)) say(where, `知らない頭 ${head}`);
    if (head === "$reads" && name && !Object.hasOwn(screen.reads ?? {}, name)) say(where, `reads に無い ${name}`);
    if (head === "$state" && name && !Object.hasOwn(screen.state ?? {}, name)) say(where, `state に無い ${name}`);
  };
  const template = (where, one) => {
    if (typeof one !== "string") return;
    for (const [, inside] of one.matchAll(HOLE)) {
      const [paths, ...filters] = inside.split("|").map((part) => part.trim());
      for (const part of paths.split("??")) path(where, part.trim());
      for (const filter of filters) {
        const [name, more] = filter.split(":");
        if (!Object.hasOwn(FILTERS, name)) say(where, `知らない変換 ${name}`);
        else if (name === "words" && !Object.hasOwn(words, more)) say(where, `words に無い ${more}`);
      }
    }
    if (/[{}]/.test(one.replace(HOLE, ""))) say(where, "波かっこが閉じていない");
  };
  const texts = (where, one) => {
    if (typeof one === "string") return template(where, one);
    if (!Array.isArray(one)) return say(where, "文字か、場合分けの並びにする");
    one.forEach((each, i) => { if (typeof each === "string") template(where, each); else { only(`${where}[${i}]`, each, ["when", "value", "tone"]); when(where, each.when); texts(where, each.value); } });
  };
  const when = (where, one) => {
    if (one === undefined) return;
    if (Array.isArray(one)) return one.forEach((each) => when(where, each));
    if (one.any) return one.any.forEach((each) => when(where, each));
    const how = ["is", "not", "in", "notIn", "has", "empty"].filter((name) => name in one);
    only(where, one, ["path", "is", "not", "in", "notIn", "has", "empty"]);
    if (typeof one.path !== "string") return say(where, "条件に path が無い");
    path(where, one.path);
    if (how.length !== 1) say(where, "条件の比べ方は 1 つだけ書く");
    for (const name of how) [one[name]].flat().forEach((each) => template(where, each));
  };
  const deep = (where, one) => { if (typeof one === "string") template(where, one); else if (one !== null && typeof one === "object") Object.entries(one).forEach(([name, each]) => deep(`${where}.${name}`, each)); };
  const from = (where, one) => [one].flat().forEach((each) => path(where, each));
  const options = (where, one) => one.forEach((each) => { if (typeof each.value !== "string" || typeof each.label !== "string") say(where, "選択肢は value と label の文字"); });
  const optionsFrom = (where, one) => { only(where, one, ["from", "value", "label"]); from(where, one.from); template(where, one.value); if (one.label) template(where, one.label); };
  const act = (where, op, one) => {
    const level = operations?.[op];
    if (!operations) return;
    if (!level) return say(where, `操作の一覧に無い ${op}`);
    if (level === "read") say(where, `${op} は読む操作。reads に書く`);
    if (level === "human" && !one.screen && !screen.own) say(where, `${op} は人だけの操作。サービスの画面の道 (screen) を書く`);
  };
  const CHECKS = {
    text: texts, act: (where, one) => { if (!/^[a-z][a-z0-9-]*(\.[a-z0-9-]+)+$/.test(one)) say(where, "操作名は「対象.動作」"); }, number: (where, one) => { if (!Number.isInteger(one) || one < 1) say(where, "1 以上の整数にする"); }, path, from, when, input: deep,
    tone: (where, one) => { if (!TONES.includes(one)) template(where, one); if (!TONES.includes(one) && !/\{/.test(one)) say(where, `知らない調子 ${one}`); },
    look: (where, one) => { if (!LOOKS.includes(one)) say(where, `知らない見せ方 ${one}`); },
    as: (where, one) => { if (!["buttons", "select", "text"].includes(one)) say(where, `知らない形 ${one}`); },
    state: (where, one) => { if (!Object.hasOwn(screen.state ?? {}, one)) say(where, `state に無い ${one}`); },
    screen: (where, one) => { template(where, one); if (!/^\/(?!\/)/.test(one)) say(where, "screen は / で始まる道"); },
    part: (where, one) => { if (!/^[a-z][a-z0-9-]*$/.test(one)) say(where, "部品の名前は小文字と数字と -"); },
    sort: (where, one) => one.forEach((each) => { only(where, each, ["by", "order", "down"]); path(where, each.by); }),
    group: (where, one) => { only(where, one, ["by", "title", "order", "tone"]); template(where, one.by); texts(where, one.title); },
    badges: (where, one) => one.forEach((each, i) => { only(`${where}[${i}]`, each, ["value", "tone", "when"]); texts(where, each.value); when(where, each.when); if (each.tone) CHECKS.tone(where, each.tone); }),
    lines: (where, one) => one.forEach((each, i) => { if (typeof each === "string") return template(where, each); only(`${where}[${i}]`, each, ["value", "tone", "when"]); texts(where, each.value); when(where, each.when); if (each.tone) CHECKS.tone(where, each.tone); }),
    rows: (where, one) => one.forEach((each, i) => { only(`${where}[${i}]`, each, ["label", "value", "when"]); texts(where, each.label); texts(where, each.value); when(where, each.when); }),
    options, optionsFrom,
    fields: (where, one) => {
      const seen = new Set();
      one.forEach((each, i) => {
        const here = `${where}[${i}]`;
        only(here, each, FIELD_KEYS);
        if (!each.name || seen.has(each.name)) say(here, "name が無いか、重なっている");
        seen.add(each.name);
        if (!each.label) say(here, "label が無い");
        if (!INPUTS.includes(each.input)) say(here, `知らない入力 ${each.input}`);
        if (["select", "checks"].includes(each.input) && !each.options && !each.optionsFrom) say(here, "選択肢が無い");
        if (each.options) options(here, each.options);
        if (each.optionsFrom) optionsFrom(here, each.optionsFrom);
        when(here, each.when); deep(here, each.value); texts(here, each.label ?? ""); texts(here, each.hint ?? "");
      });
    },
    submit: (where, one) => part(where, { type: "action", ...one }),
    body: (where, one) => body(where, one),
  };
  function part(where, one) {
    const keys = PARTS[one?.type];
    if (!keys) return say(where, `知らない部品 ${one?.type}`);
    for (const name of NEEDS[one.type]) if (one[name] === undefined) say(where, `${one.type} に ${name} が無い`);
    for (const [name, each] of Object.entries(one)) {
      if (name === "type") continue;
      if (name === "when") when(`${where}.when`, each);
      else if (!keys[name]) say(where, `${one.type} に無い項目 ${name}`);
      else CHECKS[keys[name]](`${where}.${name}`, each);
    }
    if (one.type === "action") act(where, one.op, one);
    if (one.type === "link" && !one.screen === !one.to) say(where, "link は screen か to のどちらか 1 つ");
    if (one.type === "filter" && one.as !== "text" && !one.options && !one.optionsFrom) say(where, "選択肢が無い");
  }
  function body(where, one) {
    if (!Array.isArray(one)) return say(where, "部品の並びにする");
    one.forEach((each, i) => part(`${where}[${i}]`, each));
  }

  only("宣言", doc, ["format", "service", "contract", "title", "words", "screens", "theme"]);
  if (doc.format !== SCREEN_FORMAT) say("format", `${SCREEN_FORMAT} ではない`);
  for (const name of ["service", "contract", "title"]) if (typeof doc[name] !== "string" || !doc[name]) say(name, "無い");
  for (const [name, each] of Object.entries(doc.theme ?? {})) if (!/^(bg|bg-surface|bg-surface-2|text|text-muted|border|accent|accent-hover|on-accent|green|orange|red|radius|radius-sm)$/.test(name) || !/^(#[0-9a-fA-F]{3,8}|[0-9.]+(px|rem)|light-dark\(#[0-9a-fA-F]{3,8}, ?#[0-9a-fA-F]{3,8}\))$/.test(each)) say(`theme.${name}`, "名前か値が使えない");
  const ids = new Set();
  for (const one of Array.isArray(doc.screens) && doc.screens.length ? doc.screens : (say("screens", "1 つ以上要る"), [])) {
    screen = one;
    const where = `screens.${one.id}`;
    only(where, one, ["id", "title", "about", "own", "reads", "state", "body"]);
    if (!/^[a-z][a-z0-9-]*$/.test(one.id ?? "") || ids.has(one.id)) say(where, "id は小文字と数字と - で、重ねない");
    ids.add(one.id);
    if (!one.title) say(where, "title が無い");
    const reads = Object.entries(one.reads ?? {});
    if (reads.length > MAX_READS) say(where, `読み取りは ${MAX_READS} 件まで`);
    for (const [key, read] of reads) {
      const here = `${where}.reads.${key}`;
      if (!/^[A-Za-z0-9_]+$/.test(key)) say(here, "名前は英数字と _");
      only(here, read, ["op", "input", "follow"]);
      if (operations && operations[read.op] !== "read") say(here, `読む操作の一覧に無い ${read.op}`);
      if (read.follow) { only(`${here}.follow`, read.follow, ["items", "id", "send", "next", "continued", "more", "keep"]); for (const name of ["items", "id", "send", "next", "continued"]) if (!read.follow[name]) say(here, `follow に ${name} が無い`); }
      deep(here, read.input ?? {});
    }
    for (const [name, first] of Object.entries(one.state ?? {})) if (typeof first !== "string") say(`${where}.state.${name}`, "初めの値は文字にする");
    body(`${where}.body`, one.body);
  }
  return wrong;
}

// ---- 描く ----
function el(tag, more, ...inside) {
  const out = document.createElement(tag);
  for (const [name, one] of Object.entries(more ?? {})) {
    if (one === undefined || one === false || one === null) continue;
    if (name.startsWith("on")) out[name] = one;
    else if (name === "value" || name === "checked") out[name] = one;
    else out.setAttribute(name, one === true ? "" : one);
  }
  out.append(...inside.flat(9).filter((one) => one !== undefined && one !== null && one !== false && one !== ""));
  return out;
}
const EVENTS = ["onclick", "oninput", "onchange", "onsubmit", "ontoggle"];
// 今ある木を、新しい木に合わせて直す。同じ物は動かさないので、焦点と変換中の文字が残る
function morph(was, now) {
  if (was.nodeType !== now.nodeType || was.nodeName !== now.nodeName || was.dataset?.k !== now.dataset?.k) return was.replaceWith(now);
  if (was.nodeType !== Node.ELEMENT_NODE) { if (was.data !== now.data) was.data = now.data; return; }
  if (was.dataset.part && was.dataset.sig === now.dataset.sig) return;
  for (const { name } of [...was.attributes]) if (!now.hasAttribute(name)) was.removeAttribute(name);
  for (const { name, value: one } of now.attributes) if (was.getAttribute(name) !== one) was.setAttribute(name, one);
  for (const name of EVENTS) was[name] = now[name];
  const keyed = new Map([...was.children].filter((one) => one.dataset.k).map((one) => [one.dataset.k, one]));
  let here = was.firstChild;
  for (const one of [...now.childNodes]) {
    const key = one.dataset?.k, old = key ? keyed.get(key) : here && !here.dataset?.k ? here : null;
    if (!old) { was.insertBefore(one, here); continue; }
    if (old === here) here = here.nextSibling; else was.insertBefore(old, here);
    morph(old, one);
  }
  while (here) { const next = here.nextSibling; here.remove(); here = next; }
  if ("value" in now && /^(INPUT|TEXTAREA|SELECT)$/.test(was.nodeName) && was.value !== now.value) was.value = now.value;
  if ("checked" in now && was.checked !== now.checked) was.checked = now.checked;
}

// crypto.randomUUID は https と localhost でしか使えないので、手元の別の機械から http で開いた画面のために自分で作る
const newId = () => { const bytes = crypto.getRandomValues(new Uint8Array(16)); bytes[6] = bytes[6] & 15 | 64; bytes[8] = bytes[8] & 63 | 128; return [...bytes].map((one) => one.toString(16).padStart(2, "0")).join("").replace(/^(.{8})(.{4})(.{4})(.{4})/, "$1-$2-$3-$4-"); };
const SAID = {
  unreachable: "届いたか分かりません。同じ内容でもう一度押しても、2 度は行われません。", unknown: "行われたか分かりません。元の様子を確かめてください。", in_progress: "まだ行っている途中です。", not_connected: "つながっていません。つながってから、もう一度押してください。",
  grant_missing: "この画面には許されていません。", operation_not_listed: "この画面からは行えません。", too_fast: "続けて押し過ぎました。少し待ってください。",
  front_waiting: "管理者の承認を待っています。", front_stopped: "管理者がこの画面を止めています。", front_not_registered: "登録されていない画面です。", contract_not_supported: "サービスと画面の版が合いません。", unauthorized: "ログインが切れています。",
  answer_too_large: "答えが大きすぎて読めません。",
};

// link は「つなぎ」: link({ onData, onState }) → { want(reads), act(op, input, requestId), sync(), start(), stop() }
// own はサービス自身の画面か。home は、そのサービスの画面の https の頭 (own でない時のリンクに使う)
function openScreens({ root, doc, link, own = false, home = "", parts = {}, operations }) {
  const wrong = checkScreens(doc, operations);
  if (wrong.length) { root.replaceChildren(el("div", { class: "ui" }, el("h1", {}, "画面の宣言に直す所があります"), el("ul", {}, wrong.map((one) => el("li", {}, one))))); return { wrong, stop() {} }; }
  const said = { ...SAID, ...doc.words?.errors };
  const data = {}, failed = {}, states = {}, memory = new Map();
  for (const one of doc.screens) { states[one.id] = { ...one.state }; }
  let screen = doc.screens.find((one) => "#" + one.id === location.hash) ?? doc.screens[0];
  let hello = null, status = { state: "connecting" }, trees = null, port = null, hunting = false;
  const keep = (key, make) => { if (!memory.has(key)) memory.set(key, make()); return memory.get(key); };
  const nameOf = (one, key) => one.id + "-" + key;
  const allowed = (op) => Boolean(hello) && [...(hello.writes ?? []), ...(own ? hello.humans ?? [] : [])].includes(op);
  const scope = () => ({ item: {}, $up: {}, $reads: Object.fromEntries(Object.keys(screen.reads ?? {}).map((key) => [key, data[nameOf(screen, key)]])), $state: states[screen.id], $input: {}, $result: {}, words: doc.words ?? {} });
  const safe = (to) => { if (/^\/(?!\/)/.test(to)) return own ? to : home ? home + to : ""; try { const url = new URL(to); return url.protocol === "https:" ? url.href : ""; } catch { return ""; } };
  const away = (label, to) => { const href = safe(to); return href && el("a", { class: "ui-link", href, ...(href.startsWith("/") ? {} : { target: "_blank", rel: "noreferrer" }) }, label, !href.startsWith("/") && !(home && href.startsWith(home + "/")) && el("span", { class: "ui-soft" }, ` (${new URL(href).host})`)); };

  // 読み取りの様子。元が $reads の部品だけが使う
  function lack(from) {
    const keys = [from].flat().filter((one) => one.startsWith("$reads.")).map((one) => one.split(".")[1]);
    const bad = keys.find((key) => failed[nameOf(screen, key)]);
    if (bad) { const error = failed[nameOf(screen, bad)]; return el("p", { class: "ui-note", "data-tone": "warn" }, `読めません: ${said[error] ?? error}`); }
    return keys.some((key) => data[nameOf(screen, key)] === undefined) ? el("p", { class: "ui-soft" }, "読んでいます。") : null;
  }
  const rows = (one, here) => {
    let out = [one.from].flat().flatMap((path) => at(path, here) ?? []).filter((item) => holds(one.where, { ...here, $up: here.item, item }, true));
    for (const { by, order, down } of [...(one.sort ?? [])].reverse()) {
      const rank = (item) => { const found = walk(item, by); return order ? (order.indexOf(found) + 1 || order.length + 1) : found ?? ""; };
      out = out.map((item) => [rank(item), item]).sort(([a], [b]) => (a < b ? -1 : a > b ? 1 : 0) * (down ? -1 : 1)).map(([, item]) => item);
    }
    return out.slice(0, one.limit ?? 200);
  };
  const choices = (one, here) => {
    const seen = new Map((one.options ?? []).map((each) => [each.value, each.label]));
    for (const item of one.optionsFrom ? [one.optionsFrom.from].flat().flatMap((path) => at(path, here) ?? []) : []) {
      const mine = typeof item === "object" ? { ...here, item } : { ...here, item: { value: item } }, key = text(one.optionsFrom.value, mine);
      if (key) seen.set(key, one.optionsFrom.label ? text(one.optionsFrom.label, mine) : key);
    }
    return [...seen];
  };
  const tone = (one, here) => { const found = one ? text(one, here) : ""; return TONES.includes(found) ? found : undefined; };
  const badge = (one, here) => holds(one.when, here) && el("span", { class: "ui-badge", "data-tone": tone(one.tone, here) }, text(one.value, here));
  const lineOf = (one, here) => { const spec = typeof one === "string" ? { value: one } : one; const said = holds(spec.when, here) && text(spec.value, here); return said && el("p", { class: "ui-line", "data-tone": tone(spec.tone ?? "soft", here) }, said); };

  // 操作。values は form の中身
  async function run(one, here, mine, values) {
    const input = { ...values, ...value(one.input ?? {}, here) }, same = one.op + JSON.stringify(input);
    for (const name of Object.keys(input)) if (input[name] === undefined) delete input[name];
    if (mine.same !== same) Object.assign(mine, { same, id: newId() });
    Object.assign(mine, { busy: true, asking: false, error: "", done: "" });
    draw();
    const told = await port.act(one.op, input, mine.id);
    mine.busy = false;
    if (told.error) { mine.error = said[told.error] ?? (told.message || `できませんでした (${told.error})`); if (!["unreachable", "in_progress"].includes(told.error)) mine.same = null; draw(); return false; }
    Object.assign(mine, { same: null, done: text(one.done ?? "済みました。", { ...here, $result: told }), result: told });
    draw();
    return true;
  }
  function action(one, here, key, values, ready = true, after = () => {}) {
    const label = text(one.label, here);
    if (!allowed(one.op)) {
      if (!hello) return el("button", { type: "button", class: "ui-button", disabled: true }, label);
      const to = one.screen && !own && away(`${label} (サービスの画面を開く)`, text(one.screen, here));
      return to || el("span", { class: "ui-soft" }, `${label}: ${said.operation_not_listed}`);
    }
    const mine = keep(key + "!", () => ({}));
    const go = () => void run(one, here, mine, values?.()).then((ok) => ok && after());
    // 確かめる文が空になる時は、確かめずに行う
    const asks = () => text(one.confirm ?? "", { ...here, $input: values?.() ?? {} });
    return el("div", { class: "ui-act" },
      mine.asking
        ? el("div", { class: "ui-ask", role: "group", "aria-label": "確かめ" }, el("p", {}, asks()), el("button", { type: "button", class: "ui-button", "data-look": one.look === "danger" ? "danger" : "main", onclick: go }, label), el("button", { type: "button", class: "ui-button", onclick: () => { mine.asking = false; draw(); } }, "やめる"))
        : el("button", { type: values ? "submit" : "button", class: "ui-button", "data-look": one.look, disabled: mine.busy || !ready, onclick: values ? undefined : () => { if (asks()) { mine.asking = true; draw(); } else go(); } }, mine.busy ? "行っています" : label),
      el("p", { class: "ui-note", role: "status", "data-tone": mine.error ? "bad" : "good", hidden: !mine.error && !mine.done }, mine.error || mine.done),
      mine.done && one.show && body(one.show, { ...here, $result: mine.result }, key + "/show"));
  }
  const toInput = (input, found) => {
    if (input === "checks") return Array.isArray(found) ? found : [];
    if (input === "checkbox") return found === true;
    if (blank(found)) return "";
    if (input !== "datetime" && input !== "date") return String(found);
    const date = new Date(found), local = new Date(date.getTime() - date.getTimezoneOffset() * 60000);
    return Number.isNaN(date.getTime()) ? "" : local.toISOString().slice(0, input === "date" ? 10 : 16);
  };
  const fromInput = (field, kept) => {
    if (field.input === "checkbox" || field.input === "checks") return kept;
    if (kept.trim() === "") return "blank" in field ? field.blank : undefined;
    return field.input === "number" ? Number(kept) : field.input === "datetime" ? new Date(kept).toISOString() : kept.trim();
  };
  function form(one, here, key) {
    const mine = keep(key, () => ({ typed: {} }));
    const kept = (field) => mine.typed[field.name] ?? toInput(field.input, value(field.value ?? "", here));
    const inside = () => ({ ...here, $input: Object.fromEntries(one.fields.map((field) => [field.name, kept(field)])) });
    const shown = () => { const now = inside(); return one.fields.filter((field) => holds(field.when, now)); };
    const values = () => Object.fromEntries(shown().map((field) => [field.name, fromInput(field, kept(field))]).filter(([, each]) => each !== undefined));
    const ready = shown().every((field) => !field.required || !(blank(kept(field)) || kept(field) === false || (typeof kept(field) === "string" && !kept(field).trim())));
    const set = (field, each) => { mine.typed[field.name] = each; mine.sent = false; draw(); };
    const box = (field) => {
      const id = `f-${key}-${field.name}`.replace(/[^\w-]/g, "_"), now = kept(field);
      const common = { id, name: field.name, required: field.required, maxlength: field.max };
      const hint = field.hint && el("span", { class: "ui-soft" }, text(field.hint, here)), label = text(field.label, here);
      if (field.input === "checkbox") return el("label", { class: "ui-check" }, el("input", { type: "checkbox", id, checked: now, onchange: (event) => set(field, event.target.checked) }), label, hint);
      if (field.input === "checks") return el("fieldset", { class: "ui-checks" }, el("legend", {}, label), hint, choices(field, here).map(([each, name]) => el("label", { class: "ui-check", "data-k": each }, el("input", { type: "checkbox", value: each, checked: now.includes(each), onchange: (event) => set(field, event.target.checked ? [...now, each] : now.filter((old) => old !== each)) }), name)));
      const input = field.input === "textarea" ? el("textarea", { ...common, rows: 3, value: now, oninput: (event) => set(field, event.target.value) })
        : field.input === "select" ? el("select", { ...common, onchange: (event) => set(field, event.target.value) }, (!field.required || now === "") && el("option", { value: "" }, "選んでください"), choices(field, here).map(([each, name]) => el("option", { value: each }, name)))
          : el("input", { ...common, type: field.input === "datetime" ? "datetime-local" : field.input, value: now, oninput: (event) => set(field, event.target.value) });
      if (field.input === "select") input.value = now;
      return el("label", { class: "ui-field", for: id }, label, input, hint);
    };
    const submit = one.submit;
    // 送った物は、読み直して新しい値が届くまで見せておく (onState で消す)
    const sent = () => { mine.sent = true; };
    // ここから送れない form は、欄を出さずにリンクだけにする
    if (hello && !allowed(submit.op)) return el("div", {}, action(submit, here, key + "/submit"));
    return el("form", { class: "ui-form", onsubmit: (event) => { event.preventDefault(); const at = keep(key + "/submit!", () => ({})); if (!allowed(submit.op) || at.busy || !ready) return; const go = () => void run(submit, inside(), at, values()).then((ok) => ok && sent()); if (submit.confirm && !at.asking) { at.asking = true; draw(); } else go(); } },
      one.title && el("h3", {}, text(one.title, here)), shown().map((field) => el("div", { "data-k": field.name }, box(field))), action(submit, inside(), key + "/submit", values, ready, sent));
  }

  const DRAW = {
    text: (one, here) => el("p", { class: "ui-text", "data-tone": tone(one.tone, here) }, text(one.value, here)),
    stat: (one, here) => el("p", { class: "ui-stat", "data-tone": tone(one.tone, here) }, el("b", {}, text(one.value, here)), el("span", {}, text(one.label, here))),
    section: (one, here, key) => el("section", { class: "ui-section" }, one.title && el("h2", {}, text(one.title, here)), body(one.body, here, key)),
    grid: (one, here, key) => el("div", { class: "ui-grid", style: `--columns:${one.columns}` }, body(one.body, here, key)),
    row: (one, here, key) => el("div", { class: "ui-row" }, body(one.body, here, key)),
    fold: (one, here, key) => { const mine = keep(key, () => ({ open: false })); return el("details", { class: "ui-fold", open: mine.open, ontoggle: (event) => { if (mine.open !== event.target.open) { mine.open = event.target.open; draw(); } } }, el("summary", {}, text(one.title, here)), mine.open && body(one.body, here, key)); },
    detail: (one, here) => el("dl", { class: "ui-detail" }, one.rows.filter((row) => holds(row.when, here)).map((row) => [el("dt", {}, text(row.label, here)), el("dd", {}, text(row.value, here) || "なし")])),
    steps: (one, here) => { const now = Number(text(one.at, here) || -1); return el("ol", { class: "ui-steps" }, (at(one.from, here) ?? []).map((item, i) => el("li", { class: i < now ? "past" : i === now ? "here" : undefined, "aria-current": i === now ? "step" : undefined }, text(one.label, { ...here, $up: here.item, item })))); },
    list: (one, here, key) => {
      const missing = lack(one.from);
      if (missing) return missing;
      const found = rows(one, here);
      if (!found.length) return el("p", { class: "ui-soft" }, text(one.empty ?? "ありません。", here));
      const card = (item) => {
        const mine = { ...here, $up: here.item, item }, id = String(walk(item, one.key));
        return el("li", { class: "ui-item", "data-k": id }, el("div", { class: "ui-head" }, el("h3", {}, text(one.title, mine)), (one.badges ?? []).map((each) => badge(each, mine))), (one.lines ?? []).map((each) => lineOf(each, mine)), one.body && body(one.body, mine, `${key}/${id}`));
      };
      if (!one.group) return el("ul", { class: "ui-list" }, found.map(card));
      const groups = new Map((one.group.order ?? []).map((each) => [each, []]));
      for (const item of found) { const name = text(one.group.by, { ...here, $up: here.item, item }); if (!groups.has(name)) groups.set(name, []); groups.get(name).push(item); }
      return el("div", { class: "ui-groups" }, [...groups].filter(([, items]) => items.length).map(([name, items]) => el("section", { "data-k": name }, el("h3", { class: "ui-group" }, text(one.group.title, { ...here, $up: here.item, item: { ...items[0], group: name, size: items.length } })), el("ul", { class: "ui-list" }, items.map(card)))));
    },
    table: (one, here) => {
      const missing = lack(one.from);
      if (missing) return missing;
      const found = rows(one, here);
      if (!found.length) return el("p", { class: "ui-soft" }, text(one.empty ?? "ありません。", here));
      return el("div", { class: "ui-scroll", tabindex: "0", role: "region", "aria-label": "表" }, el("table", {}, el("thead", {}, el("tr", {}, one.columns.map((column) => el("th", { scope: "col" }, text(column.label, here))))), el("tbody", {}, found.map((item) => el("tr", { "data-k": String(walk(item, one.key)) }, one.columns.map((column) => el("td", {}, text(column.value, { ...here, $up: here.item, item }))))))));
    },
    filter: (one, here, key) => {
      const now = states[screen.id][one.state], set = (each) => { states[screen.id][one.state] = each; draw(); };
      if (one.as === "text") return el("label", { class: "ui-field" }, text(one.label, here), el("input", { type: "search", value: now, oninput: (event) => set(event.target.value) }));
      const all = [...(one.all ? [["", text(one.all, here)]] : []), ...choices(one, here)];
      if (one.as === "select") { const box = el("select", { onchange: (event) => set(event.target.value) }, all.map(([each, label]) => el("option", { value: each }, label))); box.value = now; return el("label", { class: "ui-field" }, text(one.label, here), box); }
      return el("div", { class: "ui-filter", role: "group", "aria-label": text(one.label, here) }, all.map(([each, label]) => el("button", { type: "button", class: "ui-button", "data-k": "=" + each, "aria-pressed": String(each === now), onclick: () => set(each) }, label)));
    },
    action, form,
    link: (one, here) => away(text(one.label, here), text(one.screen ?? one.to, here)),
    custom: (one, here) => { const given = value(one.with ?? {}, here), sig = JSON.stringify(given); return parts[one.part] ? el("div", { "data-part": one.part, "data-sig": sig }, parts[one.part](given, { el })) : el("p", { class: "ui-note", "data-tone": "warn" }, `部品 ${one.part} がありません。`); },
  };
  function body(list, here, key) {
    return list.map((one, i) => { const made = holds(one.when, here) && DRAW[one.type](one, here, `${key}/${i}`); return made && el("div", { class: "ui-part", "data-type": one.type, "data-k": "#" + i }, made); });
  }
  const STATUS = { connecting: () => "つないでいます", live: () => `${FILTERS.time(status.at ?? Date.now())} に確かめました`, waiting: () => "切れています。自動でつなぎ直します", refused: () => said[status.error] ?? `サービスがこの画面を断りました (${status.error})` };
  function draw() {
    const closed = screen.own && !own;
    const now = el("div", { class: "ui", style: Object.entries(doc.theme ?? {}).map(([name, one]) => `--${name}:${one}`).join(";") || undefined },
      el("header", { class: "ui-top" }, el("h1", {}, doc.title), el("p", { class: "ui-soft", role: "status", "data-tone": ["waiting", "refused"].includes(status.state) ? "bad" : undefined }, STATUS[status.state]())),
      doc.screens.length > 1 && el("nav", { class: "ui-menu", "aria-label": "画面" }, doc.screens.map((one) => el("a", { href: "#" + one.id, "data-k": one.id, "aria-current": one === screen ? "page" : undefined }, one.title))),
      el("main", { "data-k": screen.id }, screen.about && el("p", { class: "ui-soft" }, screen.about), closed ? el("p", { class: "ui-note", "data-tone": "warn" }, "この画面は、サービスの画面でだけ開けます。") : body(screen.body, scope(), screen.id)));
    if (trees) morph(trees, now); else root.replaceChildren(trees = now);
    trees = root.firstChild;
  }

  // ---- 読む ----
  const reads = () => (screen.own && !own ? [] : Object.entries(screen.reads ?? {}).map(([key, read]) => { const name = nameOf(screen, key), after = read.follow && memory.get("after:" + name); return { key: name, op: read.op, ...(read.input || after ? { input: { ...value(read.input ?? {}, scope()), ...(after ? { [read.follow.send]: after } : {}) } } : {}) }; }));
  function take(name, told) {
    const one = doc.screens.find((each) => name.startsWith(each.id + "-") && Object.hasOwn(each.reads ?? {}, name.slice(each.id.length + 1)));
    const follow = one?.reads[name.slice(one.id.length + 1)].follow;
    if (!follow) { data[name] = told; return; }
    // 続きだけを受ける読み取り。続かない時 (前の分が消えた) は、持っている分を捨てる
    const before = told[follow.continued] === false ? [] : data[name]?.[follow.items] ?? [], fresh = new Set(told[follow.items].map((item) => item[follow.id]));
    data[name] = { ...told, [follow.items]: [...told[follow.items], ...before.filter((item) => !fresh.has(item[follow.id]))].slice(0, follow.keep ?? 500) };
    memory.set("after:" + name, told[follow.next]);
    if (follow.more && told[follow.more]) hunting = true;
  }
  async function turn(first = false) {
    screen = doc.screens.find((one) => "#" + one.id === location.hash) ?? doc.screens[0];
    port.want(reads());
    draw();
    if (first) return port.start();
    // 前の読み取りの途中で替えた時は、終わってからもう 1 回だけ頼む
    const ready = () => reads().every(({ key }) => data[key] !== undefined || failed[key]);
    if (!ready()) { await port.sync(); if (!ready()) await port.sync(); }
  }
  port = link({
    onData: (name, told, one) => { if (told) { delete failed[name]; take(name, told); } else failed[name] = one?.error ?? "unknown"; },
    onState: (told) => { status = told; if (told.hello) hello = told.hello; if (told.state === "live") for (const one of memory.values()) if (one.sent) Object.assign(one, { typed: {}, sent: false }); port.want(reads()); draw(); if (told.state === "live" && hunting) { hunting = false; setTimeout(() => void port.sync()); } },
  });
  const onHash = () => void turn();
  addEventListener("hashchange", onHash);
  void turn(true);
  return { wrong, draw, sync: () => port.sync(), stop() { removeEventListener("hashchange", onHash); port.stop(); } };
}

// 契約が cc-front/1 と同じ形のサービスへつなぐ。front は、そのサービスが配る ccFront (通信だけの部品)
const linkByFront = (front, options) => ({ onData, onState }) => {
  const reads = [], made = front({ ...options, reads, onData, onState });
  return { want(next) { reads.splice(0, reads.length, ...next); }, act: made.act, sync: made.sync, start: made.start, stop: made.stop };
};
