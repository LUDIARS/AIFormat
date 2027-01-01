// Domain: declarative-screen
// 画面の宣言の検査。画面は開かない。部品は <script> に写して使う物で export を持たないので、関数の中で読んで取り出す。
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import test from "node:test";

const here = (name) => readFileSync(new URL(name, import.meta.url), "utf8");
const { checkScreens, text, value, holds } = new Function(`${here("screen.js")}\nreturn { checkScreens, text, value, holds };`)();
const { SAMPLE_OPERATIONS } = new Function(`${here("sample-service.js")}\nreturn { SAMPLE_OPERATIONS };`)();
const control = () => JSON.parse(here("cc-control.screen.json"));
const scope = (item, more = {}) => ({ item, $up: {}, $reads: {}, $state: {}, $input: {}, $result: {}, words: { kind: { a: "あ" } }, ...more });

for (const name of ["cc-control", "my-morning"]) {
  test(`${name} の宣言に直す所が無い`, () => assert.deepEqual(checkScreens(JSON.parse(here(`${name}.screen.json`)), SAMPLE_OPERATIONS), []));
}

test("値の印は、道・変換・代わりの道を読む", () => {
  assert.equal(text("{name|or:なし}、{a.b}", scope({ a: { b: 3 } })), "なし、3");
  assert.equal(text("{title??subject}", scope({ title: null, subject: "s" })), "s");
  assert.equal(text("{k|words:kind}{z|words:kind}", scope({ k: "a", z: "z" })), "あz");
  assert.equal(text([{ when: { path: "n", is: 1 }, value: "一" }, "ほか"], scope({ n: 2 })), "ほか");
  assert.equal(text("{constructor}{a.__proto__}", scope({ a: {} })), "");
});

test("全体が 1 つの印なら、型を保って渡す", () => {
  assert.deepEqual(value({ id: "{n}", all: "{list}", note: "n={n}" }, scope({ n: 5, list: [1] })), { id: 5, all: [1], note: "n=5" });
});

test("絞り込みでは、選んでいない条件は絞らない", () => {
  const when = { path: "kind", is: "{$state.kind}" };
  assert.equal(holds(when, scope({ kind: "a" }, { $state: { kind: "" } }), true), true);
  assert.equal(holds(when, scope({ kind: "a" }, { $state: { kind: "b" } }), true), false);
  assert.equal(holds({ path: "n", is: 0 }, scope({ n: 0 })), true);
  assert.equal(holds({ any: [{ path: "n", is: 1 }, { path: "x", empty: true }] }, scope({ n: 0 })), true);
});

// 直す所を 1 つ入れて、その場所が名指しされることを見る
const broken = [
  ["知らない部品", (doc) => { doc.screens[0].body.push({ type: "html", value: "<b>" }); }, /知らない部品 html/],
  ["知らない項目", (doc) => { doc.screens[0].body[0].onclick = "x"; }, /無い項目 onclick/],
  ["一覧に無い操作", (doc) => { doc.screens[0].reads.cards.op = "cards.secret"; }, /cards\.secret/],
  ["読む操作を行う", (doc) => { doc.screens[0].body.push({ type: "action", label: "x", op: "cards.list" }); }, /読む操作/],
  ["書く操作を読む", (doc) => { doc.screens[0].reads.cards.op = "cards.triage"; }, /読む操作の一覧に無い/],
  ["人だけの操作に、サービスの画面の道が無い", (doc) => { doc.screens[0].body.push({ type: "action", label: "x", op: "cards.answer" }); }, /人だけの操作/],
  ["reads に無い名前", (doc) => { doc.screens[0].body[0].value = "{$reads.nothing.x}"; }, /reads に無い nothing/],
  ["words に無い表", (doc) => { doc.screens[0].body[0].value = "{x|words:nothing}"; }, /words に無い nothing/],
  ["知らない変換", (doc) => { doc.screens[0].body[0].value = "{x|eval}"; }, /知らない変換 eval/],
  ["よその画面への道", (doc) => { doc.screens[0].body.push({ type: "link", label: "x", screen: "//evil.example" }); }, /\/ で始まる道/],
  ["色でない値", (doc) => { doc.theme = { bg: "url(https://example.com)" }; }, /theme\.bg/],
  ["読み取りが多すぎる", (doc) => { doc.screens[0].reads = Object.fromEntries(Array.from({ length: 13 }, (_, i) => ["r" + i, { op: "cards.list" }])); }, /12 件まで/],
  ["版が違う", (doc) => { doc.format = "ludiars-screen/2"; }, /format/],
];
for (const [name, change, expected] of broken) {
  test(`断る: ${name}`, () => { const doc = control(); change(doc); assert.match(checkScreens(doc, SAMPLE_OPERATIONS).join("\n"), expected); });
}
