# 画面の無い MONAD の検査

[MONAD](../../FORMAT_MONAD.md) §5 の宣言 (`*.monad.json`) の検査である。npm の部品は要らない。

| ファイル | 中身 |
|---|---|
| [`monad.schema.json`](./monad.schema.json) | 宣言 1 つずつの形 (JSON Schema)。エディタや、ほかの言語の検査からも使える |
| [`check.mjs`](./check.mjs) | 操作の一覧との突き合わせまで見る検査。`node check.mjs <サービスの monad/>` |
| [`monad.test.mjs`](./monad.test.mjs) | 検査のテスト。`node --test examples/monad/monad.test.mjs` |

見本の宣言は、画面の見本と同じ 1 つの作り物のサービスとして [`examples/screen/monad/`](../screen/monad/) に置く。

| 宣言 | 何の例か |
|---|---|
| [`card`](../screen/monad/core/card.monad.json) | 実体と様相の両方を持つデータオブジェクト |
| [`event-log`](../screen/monad/core/event-log.monad.json) | 実体だけの物。足されるだけなので様相は無い |
| [`session`](../screen/monad/core/session.monad.json) | 外から動かせず、サービスの中で状態が移る物 |
| [`front`](../screen/monad/core/front.monad.json) / [`front-connection`](../screen/monad/core/front-connection.monad.json) / [`front-draft`](../screen/monad/core/front-draft.monad.json) | 1 つの答えに 3 つの MONAD の実体が並び、別々に変わる例 |
| [`delegated-run`](../screen/monad/core/delegated-run.monad.json) | 機能。様相は、動いている仕事 (SFPC) の状態 |
| [`concordia.outside.json`](../screen/monad/core/concordia.outside.json) | 外向きの口のうち、MONAD にしない物と理由 |

答えの形 (`output`) が操作の一覧に無い操作は、`at` と `key` と `states` を確かめられないので「知らせ」に出す。

`check.mjs` は [`examples/screen/check.mjs`](../screen/check.mjs) の JSON Schema の読み手を使う。写す時は 2 つとも写し、読み込む道を直す。
