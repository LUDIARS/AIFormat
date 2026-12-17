# Cernere 認証実装フォーマット

全 LUDIARS サービスは本フォーマットに従い Cernere 認証を実装する。

- Cernere リポジトリ: https://github.com/LUDIARS/Cernere
- 基盤設計ルール: [RULE.md](./RULE.md)

本書は 2026-12-16 に Cernere の現物 (commit `dce9070`) と照合して書き直した。要求と応答の細部の正本は
Cernere の `spec/` であり、本書は各サービスが守る規則と、正本への入口だけを持つ。本書に Cernere の
wire の写しを増やさない。写しは Cernere の変更に追従できず、廃止された方式を残すことになる。

---

## 1. サービスの認証

サービスが自分自身として認証する経路は次の三つである。利用者の代わりに呼ぶ場合は §2 に従う。

| 用途 | 経路 | token | 宛先の限定 | 有効 | Cernere の正本 |
|---|---|---|---|---|---|
| サービスのサーバが Cernere へ接続する | `POST /api/auth/login` の `grant_type: project_credentials` | project token (HS256 JWT) | 無し | 60 分 | `spec/setup/service-registration.md` §2 |
| 利用者のいないサービス間の呼び出し | `POST /api/auth/service-token` | service token (PASETO v4.public、`kind: "service"`) | `aud` が呼び出し先 | 15 分 | `spec/feature/service-token.md` |
| CLI や API ツール | `POST /api/auth/login` の `grant_type: client_credentials` | Tool JWT (HS256 JWT) | 無し | 60 分 | `spec/interface/auth-flows.md` §4 |

### 1.1 service token

claim は要求の body から受け取らず、Cernere が登録情報から決める。

| claim | 値 |
|---|---|
| `sub` | 認証した呼び出し元の識別子 |
| `aud` | 呼び出し先の識別子 |
| `scope` | 呼び出し元の `service_scopes` 宣言 (管理者が所有する) |

受け側は呼び出し元の名前で分岐せず、署名、`exp`、`aud` が自分であること、endpoint が要求する scope を
照合する。`service_scopes` を宣言していない呼び出し元には発行されない。

### 1.2 Tool JWT

```typescript
{
  tokenType: "tool";
  sub: string;          // tool_client.id
  owner: string;        // 作成者の user_id
  scopes: string[];     // 許可スコープ
  iat: number;          // 発行日時 (Unix timestamp)
  exp: number;          // 有効期限 (Unix timestamp, 発行から60分)
}
```

Tool JWT は宛先を限定する claim を持たない。受け取ったサービスが、そのまま他のサービスに対して使える。
Tool Client を発行する `POST /api/auth/tools` は、2026-12-16 時点の Cernere の server に経路が無い
(`tool_clients` の表と `client_credentials` の login は残っている)。

### 1.3 実装要件

| 要件 | 詳細 |
|------|------|
| シークレット管理 | `client_id` / `client_secret` は Excubitor Vault に登録し、サービス起動時の env 注入で受け取る。Cernere 以外へ送らない |
| token の保持 | 発行された token は呼び出し元の process のメモリにだけ持つ。期限の前に取り直す |
| リトライ | 認証失敗時は指数バックオフで再試行（最大 3 回） |
| 検証 | 受信側サービスは署名、期限、宛先 (`aud` を持つ token)、scope を検証し、要求された操作が許可範囲内か確認する |

---

## 2. 利用者の認証

### 2.1 ログインはパスキーだけ

2026-10-14 から、利用者のログインはパスキー (WebAuthn) だけである。メールアドレスとパスワードの登録・
ログイン、OAuth (Google / GitHub) によるログインは廃止され、入口は `410` と
`{ "error": "login_method_retired", ... }` を返す。OAuth はアカウントの連携にだけ使い、連携の
コールバックは結果の印 (`?linked=github` など) だけを返して token を運ばない。
正本は Cernere `spec/plan/2026-10-14-passkey-only-authentication.md` と `spec/interface/auth-flows.md`。

各サービスは自前のログイン画面、パスワードの保存、OAuth のログインを持たない。

### 2.2 サービスが利用者を受け取る経路

サービスは Cernere の token を browser 経由で受け取らない。受け取るのは一時コードであり、サービスの
backend が Cernere と交換する (Cernere `spec/feature/composite-project-code-binding.md`)。

1. 利用者が Cernere でパスキーの認証を終えると、Cernere は一時コードを発行する。コードは project、
   登録済みの origin、利用者、PKCE (S256) の challenge に束縛され、60 秒で失効し、一回しか使えない。
   コード自体は access token も refresh token も含まない。
2. browser は PKCE の verifier を持ち、コードと一緒にサービスの backend へ渡す。
3. backend は自分の資格情報と verifier を付けて `POST /api/auth/exchange` を呼び、`{ user, projectToken }` を
   受け取る。

`projectToken` は次の token である。

| 項目 | 値 |
|---|---|
| 形式 | PASETO v4.public (Ed25519) |
| `kind` | `"user_for_project"` |
| `aud` | この token を受けるサービスの登録済みの URL |
| ほかの claim | `sub` (利用者 ID)、`projectKey`、`role`、`displayName`、`iat`、`exp`、任意の `jti` |
| 有効 | 15 分 |

Cernere 自身の利用者 access token (HS256 JWT、`tokenType: "user_access"`、15 分、宛先の claim 無し) と
refresh token (30 日、使うたびに更新、再提示を検出すると全セッションを失効) は、Cernere 自身の
frontend のためのものである。他のサービスは受け取らず、保存せず、転送しない。

### 2.3 守る規則

- **access token と refresh token を URL に載せない。** query にも fragment にも載せない。URL で渡して
  よいのは、PKCE に束縛した一回限りの一時コードだけである。
- **長期の資格情報を `localStorage` と `sessionStorage` に置かない。** access token は browser の
  メモリに持ち、長期の資格情報は `HttpOnly` の cookie に置く (Cernere の端末セッション方式は cookie
  `__Host-cernere-device` を使う)。
- **backend は PASETO を自分で検証する。** `/.well-known/cernere-public-key` の公開鍵で署名を確かめ、
  `aud` が自分であることと `kind` を必ず照合する。`aud` が自分でない token を受理しない。
- **署名の検証だけで利用者を受理し続けない。** 各サービスは Cernere との常時セッションを保つ。切れたら、
  その時点で自分の利用者セッションと、利用者に結び付く認可結果と証明をすべて捨て、張り直しても戻さない。
  他のサービスから利用者の証明を受け取ったときは、自分の Cernere とのセッションを通じて、その証明が
  失効していないことを確かめる。自分のセッションが切れている間は確かめられないので、拒否する
  ([`protocol/service-transport.md`](./protocol/service-transport.md)「Cernere との常時セッション」)。
- **受け取った利用者の token を他のサービスへ転送しない。** `aud` が自分なので、転送先では検証に
  通らない。他のサービスへ利用者の権限を委ねるときは、宛先を限定した証明を Cernere に発行させる
  ([`protocol/ux-reference-read-contract.md`](./protocol/ux-reference-read-contract.md)「サービス間の認証と認可」)。
- **MFA を自前で実装しない。** MFA の設定と検証は Cernere の `/api/auth/mfa/*` が持つ。

2026-12-16 時点で、次はこの規則に合っていない。それぞれのリポジトリの task で直す。

| 場所 | 現状 |
|---|---|
| Cernere の frontend の旧方式 | 端末セッション方式が無効のとき、access token と refresh token を `localStorage` に置く。Cernere `spec/plan/commit-plan.md` の C8 が cookie への移行を計画している |
| Cernere `docs/integration_guide.md`、`docs/auth_packages.md` | URL の query の token と `localStorage` を勧める記述が残っている |
| Praeforma の frontend | token を URL の fragment (`#token=`) から取り込み、`localStorage` に置く |

### 2.4 error 応答の形

Cernere の REST の error は `{ "error": "<文字列>" }` であり、機械可読な code があるときは
`{ "error": "<文字列>", "code": "<code>" }` になる。`error` は object にならない。廃止された入口の
`410` と同意が必要なときの `403` は、`error` 自体が code で、ほかの field が付く。

[`protocol/`](./protocol/README.md) の契約を browser 向けに HTTP で運ぶ場合の error envelope は
`{ "error": { "code": ... } }` で、形が異なる。`body.error` を文字列として扱う共通の client を、
契約の応答にそのまま使わない。サービス間の error は JSON ではなく、
[`protocol/service-transport.md`](./protocol/service-transport.md) のバイナリのフレームで返る。

---

## 3. バックエンド認証委譲

各サービスのバックエンドは Cernere に認証を委譲し、自プロジェクト側にユーザーテーブルを持たない。

- 受け取ったトークンは §2.3 のとおり Cernere の公開鍵で検証し、Cernere との常時セッションを通じて
  失効を確かめる。検証できなければ、また確かめられなければ拒否する。開発環境でも、
  ヘッダだけで利用者を名乗れる代替経路は作らない ([`RULE_AI_SECURITY.md`](./RULE_AI_SECURITY.md) §3.0)。
- 利用者の属性 (ロールなど) は Cernere の検証結果から受け取り、自前の DB に複製しない ([`RULE.md`](./RULE.md) §5)。
- C++ のサービスが Cernere へ委譲する手順 (使うライブラリ、キャッシュの扱い) は、ここにはまだ無い。
  2026-12-16 時点で Cernere にも C++ 向けの client は無い。TypeScript 向けの `@cernere/id-cache` + Hono の
  手順は 2026-12-16 に廃止した。

---

## 4. シークレット管理

### 4.1 Excubitor Vault への登録

下表の変数は Excubitor Vault (共有 Vault またはプロジェクト Vault) に登録し、使うサービスに
変数名を紐付ける。Excubitor がサービス起動時に env として注入するため、`.env` ファイルは作らない。
手順の正本は Excubitor `spec/feature/vault.md`。

> 旧方式の `@cernere/env-cli` + Infisical (`npx env-cli setup` / `env`) は 2026-09-30 に Vault へ
> 置き換えた。新規サービスでは使わない。

### 4.2 必須環境変数

| 変数 | 用途 | 必須 |
|------|------|------|
| `CERNERE_URL` | Cernere コアサーバーの URL | はい |
| `TOOL_CLIENT_ID` | サービス認証用 client_id | サービス間接続時 |
| `TOOL_CLIENT_SECRET` | サービス認証用 client_secret | サービス間接続時 |

---

## 5. 実装チェックリスト

### フロントエンド

- [ ] 自前のログイン画面、パスワードの入力、OAuth のログインを持たない
- [ ] access token と refresh token を URL (query、fragment) から受け取らない
- [ ] 長期の資格情報を `localStorage` / `sessionStorage` に置かない
- [ ] PKCE の verifier を browser が持ち、一時コードの交換は backend が行う

### バックエンド

- [ ] 認証を Cernere に委譲し、自前のユーザーテーブルを持たない
- [ ] 検証できないトークンと未認証のリクエストを拒否する
- [ ] PASETO の `aud` が自分であることと `kind` を照合する
- [ ] 受け取った利用者の token を他のサービスへ転送しない
- [ ] Cernere との常時セッションが切れたら、利用者セッションをすべて失効させ、張り直しても戻さない
- [ ] 他のサービスから受け取った利用者の証明の失効を、Cernere とのセッションを通じて確かめる
- [ ] ヘッダだけで利用者を名乗れる開発用の代替経路が無い

### サービス間接続

- [ ] `client_id` / `client_secret` を Excubitor Vault で管理し、Cernere 以外へ送らない
- [ ] token を process のメモリにだけ持ち、期限の前に取り直す
- [ ] 受信側は署名、期限、宛先 (`aud` を持つ token)、scope を検証する
