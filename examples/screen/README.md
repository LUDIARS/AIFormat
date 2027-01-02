# MONAD の画面の見本と検査

[MONAD の画面](../../FORMAT_SCREEN.md)の記入例、検査、レンダラの見本である。相手のサービスは作り物で、どこにもつながらない。

| ファイル | 中身 |
|---|---|
| [`declarative-ui.schema.json`](./declarative-ui.schema.json) | 宣言 1 つずつの形 (JSON Schema)。エディタや、ほかの言語の検査からも使える |
| [`check.mjs`](./check.mjs) | フォルダごとの検査。`node check.mjs monad --own`。npm の部品は要らない |
| [`declaration.js`](./declaration.js) | 値の印の読み方と、宣言どうし、操作の一覧との食い違いの検査。ブラウザと `check.mjs` が同じ物を使う |
| [`screen.js`](./screen.js) / [`screen.css`](./screen.css) | レンダラと見た目。依存の無い素の JavaScript で書いた。そのまま写しても、好きな言語で作り直してもよい |
| [`monad/screens/`](./monad/screens/) | 画面の宣言。下の表 |
| [`monad/interface/`](./monad/interface/) | [操作の一覧](./monad/interface/concordia.operations.json)の例 (見本が使う分だけ) |
| [`monad/core/`](./monad/core/) | 同じ操作が属す、画面の無い MONAD の宣言。検査は [`examples/monad/`](../monad/README.md) |
| [`sample-service.js`](./sample-service.js) | 偽のサービス。本物につなぐ時は `linkByFront` に替える |
| `index.html` / `sample-page.js` | 上をつないだページ |
| [`screen.test.mjs`](./screen.test.mjs) | 検査のテスト。`node --test examples/screen/screen.test.mjs` |

| 宣言 | 中身 |
|---|---|
| [`control.app.json`](./monad/screens/control.app.json) | Concordia 自身の画面のまとめ。シーンは判断カード、イベントログ、セッション、ループ、個人の画面の承認 |
| [`cards.scene.json`](./monad/screens/cards.scene.json) | 必須パーツと、知らせを受けて別のシーンへ移る例 |
| [`card-list.part.json`](./monad/screens/card-list.part.json) | 読む物、絞り込み、値を受けて知らせを返すパーツの例。中に `card-answer` を置いている |
| [`my-morning.app.json`](./monad/screens/my-morning.app.json) | 個人が作り替えた画面。自分のシーンを足し、`card-answer` を自分のパーツに差し替え、色と言葉を変えた |

このフォルダを静的に配り、`index.html` を開くと動く。上のリンクで、サービス自身の画面、同じ宣言を個人の画面で開いた時、個人が作り替えた画面を
切り替えられる。

## 書き始め方

1. `monad/screens/` から近いシーンとパーツを写し、`monad/interface/` の操作の一覧は自分のサービスの物に替える。
2. `node check.mjs <自分の monad/>` を通す。サービス自身の画面なら `--own` を付ける。
3. 見た目は `index.html` と同じつなぎ方で確かめる。

## 本物との違い

Concordia main (`f19b9791`) に、`control` のシーンとパーツがそのまま入り、`/ui` で動く。設定 `CONCORDIA_DECLARATIVE_UI=1` の時だけ開く。
この時点の置き場は `native/ui/`、口と設定は `spec/feature/declarative-ui.md` にある。見本は次の所が違う。

- 操作の一覧は、見本が使う分だけ。Concordia の物は、操作の表から作った全部が載る。
- 見本では、答えたカードがすぐ一覧から消える。Concordia では、答えを元の所が受け取って片づけるまで残る。
- `my-morning` とそのシーン・パーツは見本にだけある。個人の画面から Concordia につないだ確かめは、まだしていない。

## 本物につなぐ

通信だけの物 (Concordia では `native/examples/custom_frontend/cc-front.js`) と一緒に読み込む。サービス自身の画面のつなぎ方は、Concordia の `native/ui/web/page.js` にある。

```js
openUi({
  root: document.getElementById("root"),
  declarations: JSON.parse(document.getElementById("declarations").textContent),
  own: false,
  home: "https://cc.example.com",
  link: linkByFront(ccFront, { app: "front_…", page: "1", carry }),
});
```
