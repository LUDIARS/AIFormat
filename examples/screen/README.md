# 画面の宣言の見本

[画面の宣言フォーマット](../../FORMAT_SCREEN.md)の記入例と、それを描く部品の見本である。相手のサービスは作り物で、どこにもつながらない。

| ファイル | 中身 |
|---|---|
| [`cc-control.screen.json`](./cc-control.screen.json) | Concordia の 5 つの画面 (判断カード、イベントログ、セッション、ループ、個人の画面の承認) の宣言 |
| [`my-morning.screen.json`](./my-morning.screen.json) | 個人が作り替えた画面。急ぎの用件とループだけを出し、色と、自分の部品を 1 つ使う |
| [`screen.js`](./screen.js) / [`screen.css`](./screen.css) | 宣言を調べて描く部品と見た目。依存の無い素の JavaScript で書いた。そのまま写しても、好きな言語で作り直してもよい |
| [`sample-service.js`](./sample-service.js) | 偽のサービス。本物につなぐ時は `linkByFront` に替える |
| `index.html` / `sample-page.js` | 上をつないだページ |
| [`screen.test.mjs`](./screen.test.mjs) | 宣言の検査のテスト。`node --test examples/screen/screen.test.mjs` |

このフォルダを静的に配り、`index.html` を開くと動く。上のリンクで、サービス自身の画面、同じ宣言を個人の画面で開いた時、個人が作り替えた画面を
切り替えられる。

## 本物との違い

項目の名前は Concordia main (`db0edb02`) の答えに合わせた。次は、まだ Concordia に無い。

- `cards.list` の `answer` (答えられるかと、答え方)。今は画面が、カードの出所の名前から決めている。
- `fronts.*`、`connections.*`、`drafts.*` の操作名。口は `/v1/admin/fronts` にあるが、操作の一覧に載っていない。
- サービス自身の画面のための画面の口。今ある口は、個人の画面のためだけにある。

## 本物につなぐ

通信だけの部品 (Concordia では `native/examples/custom_frontend/cc-front.js`) と一緒に読み込む。

```js
openScreens({
  root: document.getElementById("root"),
  doc: JSON.parse(document.getElementById("doc").textContent),
  own: false,
  home: "https://cc.example.com",
  link: linkByFront(ccFront, { app: "front_…", page: "1", carry }),
});
```
