# データスキーマ規約 (Data Schema)

LUDIARS 全リポジトリ共通の **データの分類・保存先・保護方針の規約**。

各サービス / アプリは、自分が扱う **すべての永続・共有データについて「種類・権威ソース・保存先・保持・
保護区分・キャッシュ可否」を、Cernere のデータスキーマ (CDS) の書式で宣言する**。宣言の正本はリポジトリ直下の
`cernere.data.yaml` で、`spec/data/data-schema.md` はそこから生成する。コード上の取り扱い (secret / 個人データを
ログに出さない等) は [`RULE_CODE.md`](./RULE_CODE.md) §14、認証・個人データの基盤ルールは [`RULE.md`](./RULE.md) §5 を参照。

> この文書は「何を・どこに・どう守って持つか」を **設計時に宣言させる** ための規約。実際の保管禁止ルールの正本は
> [`RULE.md`](./RULE.md) §5。CDS の型・検査・承認の設計の正本は Cernere の
> `spec/plan/2026-12-20-data-schema-governance.md`。

---

## 0. 対象 (書式は全リポ、登録はつながるサービスだけ)

- **LUDIARS の全リポジトリ** が `cernere.data.yaml` を持つ。データを持たないリポ (ライブラリなど) も
  `datasets: []` のファイルを置き、「データを持たない」ことを宣言する (宣言漏れと区別するため)。
- 最上位の `registration` を必ず書く。既定値は無い。

| `registration` | 対象 | Cernere への登録・管理者の承認 | 承認前のデータ |
|---|---|---|---|
| `cernere` | Cernere の managed project を持つサービス | 要る | Cernere がロックアウトする (使えない) |
| `local` | Cernere につながらないリポ (ローカルアプリ・ゲーム・ツール・ライブラリ) | 要らない | 制限なし (検査だけ) |

- `local` のリポも、書く欄・語彙・検査は `cernere` と同じ。違うのは Cernere に登録・承認されないことだけ。
- `local` と名乗りながら Cernere につながっている (Cernere の SDK・project credentials を使う) リポは検査で落とす。
- 後で Cernere につながるリポは、`registration: cernere` に変えて project key を足し、承認に回す。

**宣言しなくてよいのは、ローカルのキャッシュだけ**。ここでいうキャッシュは、永続化しない・他へ共有しない・
寿命があるものに限る。それ以外 (DB の表・オブジェクトストレージ・端末に保存するセーブデータや設定を含む) は宣言する。

## 1. データの種類を分類する (`kind`)

扱う各データ (テーブル / コレクション / ローカルファイル / KVS の鍵の族) を、dataset として次のどれかに分類する。

| 種類 | 定義 | 例 |
|------|------|-----|
| **マスタデータ (`master`)** | 変更頻度が低く参照中心。権威ソース (誰が更新するか) が決まっている | 施設一覧 / 商品マスタ / カリキュラム定義 / ゲームのアセット定義 |
| **ユーザデータ (`user`)** | ユーザの行動・入力に起因して生成・更新される | 予約 / ブックマーク / 日記 / セーブデータ |
| **ログ (`log`)** | 起きたことの記録。追記が中心 | 行動ログ / 監査ログ / 操作履歴 |

- どれとも言い切れないデータは、どれに寄せたかと理由を `description` に書く。
- 全ての dataset に **権威ソース (`authority`)** を書く (例: カリキュラムは Calicula が権威、施設予約は Actio が権威)。

## 2. 保存先と保持を明記する (`storage` / `location` / `retention`)

| 保存先 (`storage`) | 用途 | 備考 |
|--------|------|------|
| **`cernere_project`** | 個人データ・サービスが Cernere に預ける利用者のデータ | `registration: cernere` のサービスだけが使える。氏名 / email / role / 認証トークンなどの個人データは自前 DB に持たず、`id` を FK アンカーとしてのみ保持する ([`RULE.md`](./RULE.md) §5) |
| **`service_db`** | そのサービス固有のドメインデータ (PostgreSQL) | libpq のパラメータ付き SQL / リポジトリ層経由。ORM は使わない ([`RULE_TECH_STACK.md`](./RULE_TECH_STACK.md)「DB アクセスルール」) |
| **`device_local`** | ローカルアプリの端末内のデータ (SQLite / ファイル / セーブデータ) | 端末内に閉じる。同期する場合は経路を `protection_notes` に書く |
| **`object_storage`** | 画像 / 添付 / 大きなバイナリ | 必要なサービスのみ |

- `location` に所在 (表名、バケットと接頭辞、端末内のファイルの種類) を書く。
- `retention` に保持期間 (`until_account_deletion` / `days:<n>` / `indefinite`) を書く。`indefinite` は理由が要る。
- サービス固有で Cernere に存在しないドメインフィールド (例: Schedula の学科、Calendar 連携 nonce) は各サービスの
  `service_db` に保存してよい ([`RULE.md`](./RULE.md) §5.4)。
- 同じデータを複数の場所に持つなら、どれが権威かを `authority` で示す。キャッシュは宣言せず (§0)、
  キャッシュしてよいかを項目ごとの `cache` で示す (§3)。

## 3. 保護区分を判定する (`protection` / `tags` / `cache`)

各項目 (列・フィールド) に **保護区分** を必ず付ける。既定値は無く、付け忘れた CDS は検査で落ちる。

| 区分 | 定義 | 例 |
|---|---|---|
| `public` | 既に公開されているもの、公開してよいと本人が選んだもの | 公開を選んだ自己紹介、施設一覧などのマスタ |
| `internal` | 組織の中で共有してよく、個人・顧客の情報や秘密を含まないもの | 表示テーマ、機能フラグ、集計値 |
| `confidential` | 組織の非公開情報 | 未公開の企画、秘密を含む設定、業務の自由記述 |
| `customer-data` | 顧客・取引先から預かったデータ | 受託案件の資料、預かった顧客の記録・ログ |
| `personal-data` | 個人を識別できる情報 | 学籍番号、学科、所属、連絡先、本人のメモ |

- 順序は `public` < `internal` < `confidential` < `customer-data` < `personal-data`。複数に当たるときは上位を採る。
- 区分だけで扱いが決まらないものに印 (`tags`) を足す。
  - `location`: 位置情報。転送は Tailscale などの閉じた経路に限る。`retention` に日数の上限が要る。
  - `credential`: 認証情報・トークン・鍵。`cernere_project` に置かない。`personal-data` か `confidential` と組み合わせる。
  - `child`: 子どものデータ。保護者の同意の経路が要る。
- 区分ごとの扱い:

| 区分 | キャッシュ (`cache.allowed`) | ログ・エラー | 他サービスへの共有 | AI のタスクへの受け渡し |
|---|---|---|---|---|
| `public` / `internal` | 明示すれば可 (寿命 `max_ttl_sec` を書く) | 出してよい | 管理者の許可で可 | 制限なし |
| `confidential` | 不可 | 出さない ([`RULE_CODE.md`](./RULE_CODE.md) §14) | 管理者の許可で可 | 組織契約のセッションだけ |
| `customer-data` | 不可 | 出さない | 預かり元の範囲だけ | 組織契約のセッションだけ |
| `personal-data` | 不可 | 出さない | 管理者の許可と本人の同意で可 | 組織契約のセッションだけ |

- `confidential` 以上の項目には、区分で決まる扱いに足す対策 (アクセス制御・保管時の暗号化やマスキング・削除の方針)
  を `protection_notes` に書く。
- 区分の定義と扱いは Cernere の公開のデータポリシーと同じ定義から作られる。この表と食い違ったら Cernere の定義が正。

## 4. 書き方・生成・検査

- 正本はリポジトリ直下の `cernere.data.yaml`。書式は Cernere が公開する JSON Schema
  (`@ludiars/cernere-schema`) に従う。C++ など TypeScript 以外のリポも同じ JSON Schema で検査する。
- 下書きは `cernere-schema scan` でコード (migration の SQL・リポジトリ層の SQL など) から作る。人は区分の判断だけをする。
- `spec/data/data-schema.md` は `cernere-schema render` で生成する。手で書き換えない
  ([`FORMAT_SPEC.md`](./FORMAT_SPEC.md) §2 の `data/`)。
- **新規テーブル / カラム / ローカルデータを追加したら、同じ PR で `cernere.data.yaml` を直し、
  `spec/data/data-schema.md` を生成し直す。** DB マイグレーション ([`RULE.md`](./RULE.md) §2) と歩調を合わせる。
- CI (Revisor の登録テスト) で `cernere-schema check` を走らせる。次で落ちる。
  - 書式違反、区分の欠け、`undecided` の残り
  - コードにある永続の表・列が CDS に無い (宣言漏れ)、または CDS にあってコードに無い
  - 区分とキャッシュ指定の矛盾
  - `registration: local` なのに Cernere につながっている
  - (`cernere` のみ) 自動承認の閾値を超えた未承認の差分
- `registration: cernere` のサービスは、CDS の変更を Cernere に提案し、管理者の承認を受ける
  (閾値以下の差分は自動で承認される)。承認されるまで、新しい列は Cernere 上で使えない。
- レビューは [`common/REVIEW_DESIGN.md`](./common/REVIEW_DESIGN.md) / スタイル別の脆弱性・プライバシーレビュー
  (`local-app/REVIEW_PRIVACY_POLICY.md` 等) で、区分の妥当さを確認する (書式と食い違いは CI が見る)。

## 5. 移行

- `@ludiars/cernere-schema` (検査器と CLI) が公開されるまでは、従来どおり `spec/data/data-schema.md`
  (または `spec/data-schema.md`) に手で書いた表
  (`データ名 | 種類 | 権威ソース | 保存先 | 保護区分 | 保護方法`) を正本としてよい。保護区分は「保護要否」の代わりに §3 の 5 段階で書く。
- 公開後は、各リポが `cernere.data.yaml` を足し、手書きの表を生成物に置き換える。
- `registration: cernere` のサービスは、Cernere が承認済みの CDS 以外のデータをロックアウトする施行の前に、
  CDS の登録と承認を済ませる。施行に猶予期間は無い。

---

## なぜ？

- 個人データを各サービスが勝手に持つと、Cernere の opt-out / 削除と整合が取れず
  GDPR 等への対応が崩れる ([`RULE.md`](./RULE.md) §5.5)。
- 「どのデータが保護対象か」を設計時に機械が読める形で宣言させることで、実装・レビュー・運用 (SRE)・
  キャッシュが同じ区分で判断できる。手書きの表は機械が読めず、コードとの食い違いを見つけられなかった。
- 書式を全リポで揃えると、Cernere につながっていなかったリポが後でつながるとき、書き直さずに承認へ回せる。
  一方、Cernere につながらないリポまで登録させると、Cernere が使わない宣言を抱えることになるので、登録はつながるサービスに限る。
- マスタ / ユーザ / ログの分類と権威ソースの明記は、サービス間連携時の二重管理・不整合を防ぐ。
