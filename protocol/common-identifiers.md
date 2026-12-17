---
title: 共通のサービスコードと認証タイプ
type: interface
service: aiformat
domain: service-protocol
---

# 共通のサービスコードと認証タイプ

複数のサービスで使う識別子の意味と、採用を確認した値をここに記録する。
各サービスはこの表を参照し、自分に固有の設定と手順を自分のリポジトリで管理する。

## サービスコード

[死活応答の `service`](../RULE_SRE.md#21-契約) には、実行中のサービスに対応する
`excubitor.catalog.yaml` の `services[].code` を文字列のまま使う。
[定義元は各サービスのリポジトリ](https://github.com/LUDIARS/Excubitor/blob/9cc4eb1f6644f54c9b11f412987abdc8775fec87/catalog/FRAGMENTS.md#L3-L5)である。
一つのリポジトリが複数のサービスを定義する場合も、対象の行の値を使う。
リポジトリ名やプロジェクトの略称から生成しない。

次の表は公開の定義で照合したサービスの抜粋である。リンクは確認した版の定義を指す。
運用時の検索には各サービスの現行の定義を使う。表にない値を空きとみなさない。

| サービスコード | 定義元 |
|---|---|
| `anatomia` | [Anatomia](https://github.com/LUDIARS/Anatomia/blob/620406f9594abff511be297022c77a56921372cf/excubitor.catalog.yaml#L3) |
| `cernere` | [Cernere](https://github.com/LUDIARS/Cernere/blob/dce9070d0306c0e60385aaf9a5ad560a7946f532/excubitor.catalog.yaml#L7) |
| `concordia` | [Concordia](https://github.com/LUDIARS/Concordia/blob/fe73e5501aedf879672cc5a655052bfd7ae3a8ed/excubitor.catalog.yaml#L31) |
| `excubitor` | [Excubitor](https://github.com/LUDIARS/Excubitor/blob/9cc4eb1f6644f54c9b11f412987abdc8775fec87/excubitor.catalog.yaml#L57) |
| `lictor` | [Lictor](https://github.com/LUDIARS/Lictor/blob/291dec34b46fc6c83a08837d23ecc3f0cf11a748/excubitor.catalog.yaml#L9) |
| `praeforma` | [Praeforma](https://github.com/LUDIARS/Praeforma/blob/36509cab0c6e1fb1030d55974c75cf5bb9127ad2/excubitor.catalog.yaml#L3) |
| `revisor` | [Revisor](https://github.com/LUDIARS/Revisor/blob/5def65e3073743441fda9f944da76d86e9b571bf/excubitor.catalog.yaml#L4) |

複数の定義元で同じコードが衝突した場合は、[Excubitor の規則](https://github.com/LUDIARS/Excubitor/blob/9cc4eb1f6644f54c9b11f412987abdc8775fec87/catalog/FRAGMENTS.md#L48)
に従ってそのコードを除外する。サービスコードの一致だけで呼び出し元を認証しない。

## 認証タイプ

[認証書式](../FORMAT_AUTH.md) にある資格を、署名対象に含まれる識別子で区別する。
表のリンクは Cernere の発行処理を指す。識別には形式、フィールド名、値の組を使う。

| 形式 | フィールド | 値 | 用途 |
|---|---|---|---|
| JWT | `tokenType` | [`project`](https://github.com/LUDIARS/Cernere/blob/dce9070d0306c0e60385aaf9a5ad560a7946f532/native/src/app/auth_http.cpp#L129) | サービス自身が Cernere に接続する |
| JWT | `tokenType` | [`tool`](https://github.com/LUDIARS/Cernere/blob/dce9070d0306c0e60385aaf9a5ad560a7946f532/native/src/app/auth_http.cpp#L119) | CLI や API ツールが自身として認証する |
| JWT | `tokenType` | [`user_access`](https://github.com/LUDIARS/Cernere/blob/dce9070d0306c0e60385aaf9a5ad560a7946f532/native/src/app/auth_http.cpp#L772) | Cernere 自身の利用者がアクセスする。他サービスへ渡さない |
| PASETO v4.public | `kind` | [`service`](https://github.com/LUDIARS/Cernere/blob/dce9070d0306c0e60385aaf9a5ad560a7946f532/native/src/app/auth_http.cpp#L414) | 利用者を伴わないサービス間呼び出し。宛先と必要な権限を照合する |
| PASETO v4.public | `kind` | [`user_for_project`](https://github.com/LUDIARS/Cernere/blob/dce9070d0306c0e60385aaf9a5ad560a7946f532/server/src/auth/paseto.ts#L208) | 利用者が対象サービスを使う。別のサービスへの委譲に使わない |

発行要求の `grant_type`、応答の `tokenType`、署名対象の識別子を区別する。
たとえば [検証応答の `user`](https://github.com/LUDIARS/Cernere/blob/dce9070d0306c0e60385aaf9a5ad560a7946f532/native/src/app/auth_http.cpp#L329) を JWT の `tokenType` として扱わない。
受け手は用途に合う資格だけを受け付け、[認証書式](../FORMAT_AUTH.md) に従って
署名、期限、宛先や権限を検証する。識別子だけで許可しない。

## 登録と変更

- 共通基盤で複数のサービスが使う値を採用・採番したときは、用途、値の型、確定した値、根拠の版を AIFormat に記録する。
- 追記前に同じ種類の既存値と照合する。重複、意味の食い違い、採用の根拠がない値は登録せず、定義元で確認する。
- [契約・操作・エラー番号](README.md#番号の割り当て) は既存の台帳で管理する。これらの番号からサービスコードや認証タイプを導出しない。
- この表は [サービス間 transport](service-transport.md#未確定) の資格の選定や、フレームへのフィールド追加、数値の割り当てを行わない。
