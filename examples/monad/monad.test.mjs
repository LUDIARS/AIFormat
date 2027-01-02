// Domain: monad
// 画面の無い MONAD の宣言の検査のテスト。
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import test from "node:test";
import { checkFolder, checkMonads, readMonads, shape } from "./check.mjs";

const SAMPLE = new URL("../screen/monad/", import.meta.url).pathname;
const { monads: FILES, outside: OUTSIDE } = readMonads(SAMPLE + "core");
const { operations: LIST } = JSON.parse(readFileSync(SAMPLE + "interface/concordia.operations.json", "utf8"));
const card = (list) => list.find(({ name }) => name === "card");
// 見本を 1 か所だけ変えて検査する
const after = (change) => { const monads = structuredClone(FILES), operations = structuredClone(LIST); change(monads, operations); return checkMonads(monads, operations); };
const refuses = (name, words, change) => test(name, () => { const { wrong } = after(change); assert.ok(wrong.some((line) => line.includes(words)), wrong.join("\n") || "何も断らない"); });

test("見本に直す所が無い", () => { const { wrong, unseen } = checkFolder(SAMPLE); assert.deepEqual([wrong, unseen], [[], []]); });
test("中身を持つ 1 項目と、名前の決まらない組は、構造とみなす", () => {
  const counted = (output) => after((list, ops) => { ops["loops.list"].output = output; delete list.find(({ name }) => name === "loop").substance.at; delete list.find(({ name }) => name === "loop").substance.key; }).wrong;
  const text = { type: "string" };
  for (const output of [{ type: "object", additionalProperties: text }, { type: "object", properties: { rows: { type: "array", items: text } } }, { type: "object", properties: { one: { type: "object", properties: { a: text, b: text } } } }]) assert.deepEqual(counted(output), []);
});
test("操作から MONAD を割り出せる", () => assert.equal(after(() => {}).owner.get("fronts.approve"), "front"));
test("FORMAT_MONAD.md の例が、書式に合う", () => {
  const text = readFileSync(new URL("../../FORMAT_MONAD.md", import.meta.url), "utf8"), example = JSON.parse(text.match(/```json\n([\s\S]*?)```/)[1]);
  assert.deepEqual(shape(example), []);
});

refuses("変数 1 つだけの実体を断る", "変数 1 つだけ", (list, ops) => { ops["cards.list"].output = { type: "object", properties: { count: { type: "integer" } } }; delete card(list).substance.at; });
refuses("並びの中身が変数 1 つだけでも断る", "変数 1 つだけ", (list, ops) => { ops["cards.list"].output.properties.cards.items = { type: "string" }; });
refuses("どの MONAD にも属さない操作を断る", "どの MONAD にも属していない", (list) => { delete card(list).operations["cards.triage"]; });
refuses("2 つに属す操作を断る", "もう card に属している", (list) => { list.find(({ name }) => name === "loop").operations["cards.list"] = {}; });
refuses("一覧に無い操作は、口と文書が要る", "door と spec を書く", (list) => { card(list).operations["cards.close"] = {}; });
refuses("一覧にある操作に、口を重ねて書かない", "書かない", (list) => { card(list).operations["cards.list"].door = "GET /v1/cards"; });
refuses("答えに無い所を断る", "答えに items が無い", (list) => { card(list).substance.at = "items"; });
refuses("1 件に無い key を断る", "key の number が無い", (list) => { card(list).substance.key = "number"; });
refuses("答えに出る語の書き漏れを断る", "答えに出る discarded が states に無い", (list) => { delete card(list).modality.states.discarded; });
refuses("答えに出ない語を断る", "states の lost は答えに出ない", (list) => { card(list).modality.states.lost = "x"; });
refuses("語の決まっていない項目は様相ではない", "様相ではない", (list) => { card(list).modality.at = "summary"; });
refuses("移り方の無い状態を断る", "open への移り方が無い", (list) => { card(list).modality.moves.shift(); });
refuses("ほかの MONAD の操作で移らせない", "この MONAD の操作ではない", (list) => { card(list).modality.moves[1].by = "fronts.stop"; });
refuses("様相にするチェーンは、チェーンで答える操作に限る", "「チェーン」にする", (list) => { delete list.find(({ name }) => name === "delegated-run").operations["delegation.run"].answer; });
refuses("読む操作が無ければ断る", "の操作 cards.all が無い", (list) => { card(list).substance.seen = "cards.all"; });

test("答えの形が一覧に無い時は、断らずに知らせる", () => {
  const { wrong, unseen } = after((list, ops) => { delete ops["loops.list"].output; });
  assert.deepEqual([wrong, unseen.length], [[], 1]);
});
test("形の違う宣言を断る", () => {
  const bad = (change) => { const one = structuredClone(card(FILES)); change(one); return shape(one); };
  assert.deepEqual(shape(OUTSIDE[0]), []);
  assert.ok(bad((one) => { delete one.substance; delete one.modality; }).length, "実体も様相も無い");
  assert.ok(bad((one) => { one.refers = ["session"]; })[0].includes("知らない項目 refers"), "ほかの MONAD を指す項目は無い");
  assert.ok(bad((one) => { delete one.modality.moves[0].why; }).length, "移る訳が無い");
  assert.ok(bad((one) => { one.operations["cards.list"].answer = "すぐ"; }).length, "答え方の語");
  assert.ok(bad((one) => { one.kind = "thing"; }).length);
});
