// Domain: monad
// 画面の無い MONAD の宣言 (FORMAT_MONAD.md §5) を検査する。見つかった所を 1 行ずつ出し、直す所があれば 1 で終わる。
//   node check.mjs <サービスの monad/>
// monad/core/ の宣言を、monad/interface/ の操作の一覧と突き合わせる。画面の宣言は examples/screen/check.mjs が見る。
import { existsSync, readFileSync, readdirSync } from "node:fs";
import { join } from "node:path";
import { pathToFileURL } from "node:url";
import { fits } from "../screen/check.mjs";

export const SCHEMA = JSON.parse(readFileSync(new URL("monad.schema.json", import.meta.url), "utf8"));
export const shape = (one) => (["monad", "outside"].includes(one?.kind) ? fits({ $ref: "#/$defs/" + one.kind }, one, "", SCHEMA) : ["全体: kind は monad outside のどちらか"]);

const isList = (shape) => [shape?.type].flat().includes("array");
const one = (shape) => (isList(shape) ? one(shape.items) : shape);
// 答えの形の中を、道でたどる。並びは 1 件の形に置き換える。無ければ undefined
const walk = (shape, path) => (path ? path.split(".") : []).reduce((at, name) => one(at?.properties?.[name]), one(shape));
const isOpen = (shape) => shape && !shape.type && !shape.properties; // 形を決めていない所
const isHeld = (shape) => Boolean(shape.properties || shape.additionalProperties || isList(shape)); // 中身を持つ組、名前の決まらない組、並び
// 変数 1 つだけの物か。中身を持つ組と並びは、1 項目でも構造とみなす
export const isLone = (shape) => { const fields = Object.values(shape?.properties ?? {}); return !shape?.additionalProperties && (!fields.length || (fields.length === 1 && !isHeld(fields[0]))); };

// monads は宣言の並び、operations は操作の一覧の operations。答えの形 (output) の無い操作は確かめられないので unseen に出す
export function checkMonads(monads, operations) {
  const wrong = [], unseen = [], owner = new Map(), names = new Set();
  for (const monad of monads) {
    const say = (what) => wrong.push(`${monad.name}: ${what}`);
    const own = (op) => Object.hasOwn(monad.operations, op);
    const known = (op, where) => Object.hasOwn(operations, op) || own(op) || (say(`${where} の操作 ${op} が無い`), false);
    // 答えの形をたどれた時だけ、その所を返す
    const seen = (op, path, where) => {
      if (!known(op, where)) return null;
      if (!operations[op]?.output) { unseen.push(`${monad.name}: ${op} の答えの形が一覧に無く、${where} を確かめられない`); return null; }
      const found = walk(operations[op].output, path);
      if (!found) say(`${where}: ${op} の答えに ${path} が無い`);
      return found ?? null;
    };
    if (names.has(monad.name)) say("同じ名前の宣言が 2 つある");
    names.add(monad.name);
    for (const [op, { door, spec }] of Object.entries(monad.operations)) {
      const listed = Object.hasOwn(operations, op);
      if (owner.has(op)) say(`操作 ${op} は、もう ${owner.get(op)} に属している`);
      owner.set(op, monad.name);
      if (listed && (door || spec)) say(`操作 ${op} は一覧にあるので、door と spec を書かない`);
      if (!listed && !(door && spec)) say(`操作 ${op} は一覧に無いので、door と spec を書く`);
    }
    const { substance, modality } = monad;
    const thing = substance && seen(substance.seen, substance.at, "substance");
    if (thing && !isOpen(thing)) {
      if (isLone(thing)) say("substance が変数 1 つだけ。それを項目に持つ MONAD に入れる");
      if (substance.key && !walk(thing, substance.key)) say(`substance: 1 件に key の ${substance.key} が無い`);
    }
    if (modality?.chain) {
      if (!own(modality.chain)) say(`modality: ${modality.chain} は、この MONAD の操作ではない`);
      else if (monad.operations[modality.chain].answer !== "チェーン") say(`modality: ${modality.chain} の answer を「チェーン」にする`);
    } else if (modality) {
      const states = Object.keys(modality.states);
      if (!modality.seen && !substance) say("modality: 実体が無いので、状態を読む操作 seen を書く");
      if (states.length < 2) say("modality: 状態が 2 つ以上無い物は様相ではない");
      const field = modality.seen ? seen(modality.seen, modality.at, "modality") : thing && !isOpen(thing) ? walk(thing, modality.at) ?? (say(`modality: 実体に ${modality.at} が無い`), null) : null;
      if (field && !field.enum) say(`modality: ${modality.at} は語が決まっていないので様相ではない`);
      else if (field) {
        const told = field.enum.filter((word) => word !== null);
        for (const word of told) if (!states.includes(String(word))) say(`modality: 答えに出る ${word} が states に無い`);
        for (const word of states) if (!told.map(String).includes(word)) say(`modality: states の ${word} は答えに出ない`);
      }
      for (const { from = [], to, by } of modality.moves) {
        for (const word of [...from, to]) if (!states.includes(word)) say(`modality: moves の ${word} が states に無い`);
        if (by && !own(by)) say(`modality: by の ${by} は、この MONAD の操作ではない`);
      }
      for (const word of states) if (!modality.moves.some((move) => move.to === word)) say(`modality: ${word} への移り方が無い`);
    }
  }
  for (const op of Object.keys(operations)) if (!owner.has(op)) wrong.push(`操作 ${op} が、どの MONAD にも属していない`);
  return { wrong, unseen, owner };
}

export function readMonads(folder) {
  const wrong = [], read = [];
  for (const file of existsSync(folder) ? readdirSync(folder).filter((name) => /\.(monad|outside)\.json$/.test(name)).sort() : []) {
    try {
      const text = readFileSync(join(folder, file), "utf8"), declared = JSON.parse(text);
      if (text.charCodeAt(0) === 0xfeff) wrong.push(`${file}: BOM を付けない`);
      if (file !== `${declared.name}.${declared.kind}.json`) wrong.push(`${file}: ファイル名を ${declared.name}.${declared.kind}.json にする`);
      wrong.push(...shape(declared).map((line) => `${file} ${line}`));
      read.push(declared);
    } catch (error) { wrong.push(`${file}: JSON として読めない (${error.message})`); }
  }
  return { wrong, monads: read.filter(({ kind }) => kind === "monad"), outside: read.filter(({ kind }) => kind === "outside") };
}

export function checkFolder(folder) {
  const { wrong, monads } = readMonads(join(folder, "core")), place = join(folder, "interface");
  const lists = (existsSync(place) ? readdirSync(place) : []).filter((name) => name.endsWith(".operations.json")).map((name) => JSON.parse(readFileSync(join(place, name), "utf8")).operations);
  if (!monads.length) wrong.push("core/ に MONAD の宣言 (*.monad.json) が無い");
  return wrong.length ? { wrong, unseen: [], owner: new Map() } : checkMonads(monads, Object.assign({}, ...lists));
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  if (process.argv.length !== 3) { console.error("使い方: node check.mjs <サービスの monad/>"); process.exit(2); }
  const { wrong, unseen } = checkFolder(process.argv[2]);
  for (const line of wrong) console.log(`直す: ${line}`);
  for (const line of unseen) console.log(`知らせ: ${line}`);
  if (!wrong.length) console.log("直す所はありません。");
  process.exitCode = wrong.length ? 1 : 0;
}
