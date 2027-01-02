// Domain: declarative-screen
// 宣言的UI の検査のテスト。画面は開かない。
import assert from "node:assert/strict";
import { readFileSync, readdirSync } from "node:fs";
import test from "node:test";
import { checkDeclarations, checkFolder, fits, holds, shape, text, value } from "./check.mjs";

const here = (name) => readFileSync(new URL(name, import.meta.url), "utf8");
const FILES = readdirSync(new URL("ui/", import.meta.url)).map((name) => JSON.parse(here("ui/" + name)));
const operations = FILES.find((one) => one.kind === "operations");
// あるまとめと、シーンとパーツの全部の写し
const bundle = (app = "control") => structuredClone(FILES.filter((one) => one.kind === "scene" || one.kind === "part" || one.name === app));
const find = (list, kind, name) => list.find((one) => one.kind === kind && (!name || one.name === name));
const scope = (item, more = {}) => ({ item, $up: {}, $props: {}, $reads: {}, $state: {}, $input: {}, $result: {}, words: { kind: { a: "あ" } }, ...more });

test("見本の宣言に直す所が無く、必須パーツもそろっている", () => assert.deepEqual(checkFolder(new URL("ui/", import.meta.url).pathname), { wrong: [], missing: [] }));

test("値の印は、道・変換・代わりの道を読む", () => {
  assert.equal(text("{name|or:なし}、{a.b}", scope({ a: { b: 3 } })), "なし、3");
  assert.equal(text("{title??subject}", scope({ title: null, subject: "s" })), "s");
  assert.equal(text("{k|words:kind}{z|words:kind}", scope({ k: "a", z: "z" })), "あz");
  assert.equal(text([{ when: { path: "n", is: 1 }, value: "一" }, "ほか"], scope({ n: 2 })), "ほか");
  assert.equal(text("{constructor}{a.__proto__}", scope({ a: {} })), "");
});

test("全体が 1 つの印なら、型を保って渡す", () => {
  assert.deepEqual(value({ id: "{n}", all: "{list}", note: "n={n}", card: "{$item}", of: "{$props.p}" }, scope({ n: 5, list: [1] }, { $props: { p: { a: 1 } } })), { id: 5, all: [1], note: "n=5", card: { n: 5, list: [1] }, of: { a: 1 } });
});

test("num は、文字の数を数にして渡す。数でない文字はそのまま渡す", () => {
  const given = (limit) => value({ limit: "{$state.limit|num}" }, scope({}, { $state: { limit } })).limit;
  assert.deepEqual([given("50"), given("0"), given("x"), given("")], [50, 0, "x", ""]);
});

test("パーツの初めの値に $props を使え、空にできる入力に null を渡せる", () => {
  const list = bundle(), shapes = structuredClone(operations), list_part = find(list, "part", "card-list");
  list_part.state.project = "{$props.project}";
  shapes.operations["cards.triage"].input.properties.minutes = { type: ["integer", "null"], enum: [30, 60, null] };
  find(list, "part", "card-answer").body.push({ type: "action", label: "消す", op: "cards.triage", input: { id: "{$props.card.id}", minutes: null } });
  assert.deepEqual(checkDeclarations(list, shapes).wrong, []);
  assert.deepEqual([...shape(list_part), ...shape(shapes)], []);
});

test("操作の答えで組または null を宣言でき、別の型や足りない欄は断る", () => {
  const shapes = structuredClone(operations);
  const conversation = { type: ["object", "null"], properties: { id: { type: "string" } }, required: ["id"] };
  shapes.operations["cards.list"].output = { type: "object", properties: { conversation }, required: ["conversation"] };
  assert.deepEqual(shape(shapes), []);
  assert.deepEqual(fits(conversation, null), []);
  assert.deepEqual(fits(conversation, { id: "c1" }), []);
  for (const invalid of [[], "c1", 1, true, {}, { id: null }, { id: 1 }]) {
    assert.ok(fits(conversation, invalid).length > 0);
  }
});

test("絞り込みでは、選んでいない条件は絞らない", () => {
  const when = { path: "kind", is: "{$state.kind}" };
  assert.equal(holds(when, scope({ kind: "a" }, { $state: { kind: "" } }), true), true);
  assert.equal(holds(when, scope({ kind: "a" }, { $state: { kind: "b" } }), true), false);
  assert.equal(holds({ path: "n", is: 0 }, scope({ n: 0 })), true);
  assert.equal(holds({ any: [{ path: "n", is: 1 }, { path: "x", empty: true }] }, scope({ n: 0 })), true);
});

// ---- 必須パーツ ----
test("必須パーツが欠けても、断らずに名指しで知らせる", () => {
  const list = bundle(), scene = find(list, "scene", "events");
  scene.body = scene.body.filter((one) => one.part !== "event-sources");
  const { wrong, missing } = checkDeclarations(list, operations);
  assert.deepEqual(wrong, []);
  assert.deepEqual(missing.map(({ scene, part, title }) => [scene, part, title]), [["events", "event-sources", "読めていない出どころ"]]);
});
test("必須パーツは、ほかのパーツの中でも、差し替えた物でもよい", () => {
  // cards の card-answer は card-list の中にあり、my-morning では my-card-link に差し替わっている
  assert.deepEqual(checkDeclarations(bundle("my-morning"), operations), { wrong: [], missing: [] });
});

// ---- 断る物。直す所を 1 つ入れて、その場所が名指しされることを見る ----
const part = (list, name = "card-list") => find(list, "part", name), scene = (list, name = "cards") => find(list, "scene", name), app = (list) => find(list, "app");
const broken = [
  ["知らない要素", (list) => part(list).body.push({ type: "html", value: "<b>" }), /知らない要素 html/, true],
  ["知らない項目", (list) => { part(list).body[0].onclick = "x"; }, /無い項目 onclick/, true],
  ["宣言の知らない項目", (list) => { scene(list).script = "x"; }, /知らない項目 script/, true],
  ["パーツの初めの値に、$props でない印", (list) => { part(list).state.kind = "{$reads.cards.total}"; }, /\$props だけ/],
  ["版が違う", (list) => { app(list).format = "ludiars-screen/1"; }, /format/, true],
  ["知らない種類", (list) => { scene(list).kind = "page"; }, /知らない kind/, true],
  ["色でない値", (list) => { app(list).theme = { bg: "url(https://example.com)" }; }, /theme\.bg/, true],
  ["知らせの中身を変えない受け方", (list) => { scene(list).body[1].on.open = {}; }, /set、go、emit/, true],
  ["よその画面への道", (list) => part(list).body.push({ type: "link", label: "x", screen: "//evil.example" }), /\/ で始まる道/, true],
  ["行き先が 2 つある", (list) => scene(list).body.push({ type: "link", label: "x", go: "card", to: "https://example.com" }), /どれか 1 つ/, true],
  ["形の違う宣言", (list) => { part(list).body[1].sort = 3; }, /読めない形/, true],
  ["一覧に無い操作", (list) => { part(list).reads.cards.op = "cards.secret"; }, /cards\.secret/],
  ["読む操作を行う", (list) => part(list).body.push({ type: "action", label: "x", op: "cards.list" }), /読む操作/],
  ["書く操作を読む", (list) => { part(list).reads.cards.op = "cards.triage"; }, /読む操作の一覧に無い/],
  ["人だけの操作に、サービスの画面の道が無い", (list) => part(list).body.push({ type: "action", label: "x", op: "cards.answer", input: { id: "1", answer: "x" } }), /人だけの操作/],
  ["入力に無い名前", (list) => { part(list).reads.cards.input.status = "open"; }, /入力に無い status/],
  ["入力に入れられない値", (list) => { part(list).reads.cards.input.state = "opened"; }, /入れられない値 opened/],
  ["入力が足りない", (list) => { delete part(list, "card-triage").body[0].body[0].submit.input; }, /入力 id が足りない/],
  ["必須の入力を、空で送れる form", (list) => { delete part(list, "front-register").body[0].body[0].fields[0].required; }, /入力 name が足りない/],
  ["入力に無い選択肢", (list) => part(list, "card-triage").body[0].body[0].fields[0].options.push({ value: "urgent", label: "x" }), /選択肢 urgent/],
  ["reads に無い名前", (list) => { part(list).body[1].title = "{$reads.nothing.x}"; }, /reads に無い nothing/],
  ["props に無い名前", (list) => { part(list).body[1].title = "{$props.nothing}"; }, /props に無い nothing/],
  ["words に無い表", (list) => { part(list).body[1].title = "{x|words:nothing}"; }, /words に無い nothing/],
  ["知らない変換", (list) => { part(list).body[1].title = "{x|eval}"; }, /知らない変換 eval/],
  ["いまの 1 件が無い所の道", (list) => part(list).body.push({ type: "text", value: "{summary}" }), /いまの 1 件が無い所/],
  ["読み取りが多すぎる", (list) => { part(list).reads = { cards: part(list).reads.cards, ...Object.fromEntries(Array.from({ length: 12 }, (_, i) => ["r" + i, { op: "events.list", input: { limit: i + 1 } }])) }; }, /12 件まで/],
  ["シーンが、読む要素を直に置く", (list) => scene(list).body.push({ type: "stat", label: "x", value: "1" }), /シーンには stat を直に置けない/],
  ["無いパーツ", (list) => scene(list).body.push({ type: "part", part: "nothing" }), /無いパーツ nothing/],
  ["無いシーンへ移る", (list) => { scene(list).body[1].on.open.go = "nothing"; }, /無いシーン nothing/],
  ["移った先が受けない値", (list) => { scene(list).body[1].on.open.with.name = "x"; }, /state に無い name/],
  ["渡す値が足りない", (list) => { delete scene(list, "card").body[1].with; }, /渡す id が足りない/],
  ["受けない値を渡す", (list) => { scene(list).body[0].with = { size: "1" }; }, /受けない値 size/],
  ["出さない知らせを待つ", (list) => { scene(list).body[0].on = { open: { go: "card" } }; }, /出さない知らせ/],
  ["知らせの中身が足りない", (list) => { part(list).body[1].body[2].body[0].emit.with = {}; }, /知らせ open の id が足りない/],
  ["パーツが、シーンへ直に移る", (list) => part(list).body.push({ type: "link", label: "x", go: "card" }), /go はシーンの中だけ/],
  ["1 件の中に、読むパーツを置く", (list) => part(list).body[1].body.push({ type: "part", part: "card-count" }), /1 件の中には置けない/],
  ["自分を中に置くパーツ", (list) => part(list, "card-answer").body.push({ type: "part", part: "card-answer", with: { card: "{$props.card}" } }), /自分の中に入っている/],
  ["own のパーツを、ふつうのシーンに置く", (list) => scene(list).body.push({ type: "part", part: "front-list" }), /own の所にだけ/],
  ["差し替えたパーツが、渡す値を受けない", (list) => { app(list).swap = { "card-answer": "card-count" }; }, /受けない値 card/],
  ["差し替えたパーツが、知らせを出さない", (list) => { app(list).swap = { "card-list": "card-count" }; }, /出さない知らせ/],
  ["操作の一覧と契約が違う", (list) => { app(list).contract = "cc-front/2"; }, /合わない/],
];
for (const [name, change, expected, byShape] of broken) {
  test(`断る: ${name}`, () => {
    const list = bundle();
    change(list);
    assert.match(checkDeclarations(list, operations).wrong.join("\n"), expected);
    // 1 つのファイルの中で分かる間違いは、JSON Schema だけでも落ちる
    assert.equal(list.some((one) => shape(one).length > 0), byShape === true);
  });
}

test("操作の一覧の形も JSON Schema で見る", () => {
  const list = structuredClone(operations);
  list.operations["cards.list"].level = "admin";
  assert.match(shape(list).join("\n"), /read、write、human/);
  assert.deepEqual(fits({ type: "integer", minimum: 1 }, 0), ["全体: 1 以上にする"]);
});
