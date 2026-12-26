---
type: feature
title: 差分に残った未完成の印の検査 (stub-scan)
service: aiformat
domain: workspace-tools
---

# 差分に残った未完成の印の検査 (stub-scan)

提出前にリポジトリ内で `aiformat-stub-scan [--base <commit>]` を実行する。
[ビルド手順](../../tools/README.md)の ninja-dev なら、ルートから次のように使える。

```sh
tools/build/ninja-dev/apps/stub-scan/aiformat-stub-scan --base origin/main
```

## 比較する範囲

基準は既定で HEAD。--base にはローカルでコミットに解決できる名前か SHA を 1 つ指定する。
fetch はしない。基準から現在の作業ツリーまでの差分をリポジトリ全体で調べる。
ステージ済みと未ステージを合わせた最終状態が対象。新規ファイルは先に git add または git add -N する。
未追跡のままのファイル、git がバイナリと判定したもの、サブモジュールは対象外。
git が改名と認識すれば変更した部分だけを調べる。置換は新しい側が追加行になる。

## 印と除外

対象は拡張子が .c .cc .cpp .cxx .h .hh .hpp .hxx .js .mjs .cjs .jsx .ts .tsx .rs .py
のファイル (大文字小文字を区別)。次のいずれかを含む追加行だけを報告する。

- `//`、`/*`、`#` または行頭の `*` の直後 (空白とタブは可) にある
  `TODO`、`FIXME`、`STUB`。後ろに英数字 (ASCII) や下線が続くものは除く。
- Rust の `todo!`、`unimplemented!` と Python の `raise NotImplementedError`。
  直前に英数字 (ASCII) や下線があるものは除く。raise の後ろは半角空白 1 個。

言語によらず同じ規則で、上に書いた大文字小文字で照合する。行の左から最初の印を 1 件出す。
文字列中の例も該当する。意図した例などは同じ行の末尾に `// stub-scan: ignore` または
`# stub-scan: ignore` を書く (末尾の空白、タブ、CR は無視)。前後の行には効かない。
印のない空実装や複数行に分かれた印は検出できない。

## 結果

標準出力に 1 件 1 行で `src/sample.cpp:12: TODO` のようにリポジトリ相対パス、
変更後の行番号 (1 から)、種別を出す。特殊なパスは git の引用形式を保つ。
マクロの種別は `todo!` / `unimplemented!`、例外は `NotImplementedError`。ソース本文は出さない。

- 0 は所見なし (空差分を含む)。出力なし。
- 1 は所見あり。
- 2 は引数の誤り、基準不明、git の失敗、差分の解析失敗など。標準エラーに理由を出す。
  git の呼び出しごとに 120 秒、出力は標準出力と標準エラーそれぞれ 256 MiB が上限。
