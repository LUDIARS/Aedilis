# Aedilis サーバーの C++ 移行

要件 ID `AE-CPP-BACKEND`。状態: 設計確定 (2026-12-10 neco: 「ポスグレでいく、それ以外推奨で」)。先行事例は Actio の [C++ 移行](../../../Actio/spec/feature/portus-backend.md) (`AT-PORTUS-BACKEND`)。

## 目的

- 常駐プロセスから Node と npm の実行時依存 (Hono・better-sqlite3・paseto・pg) を無くし、待機時メモリと依存脆弱性の対応を減らす。
- LUDIARS の C++ 方針 (Portus + Lorica 必須) に合わせ、外部入力 (写真の Exif、署名トークン、JSON 本文) の境界検査を Lorica で統一する。
- 公開 URL・API・画面・DB のデータは変えない。利用者・GLab・Corpus・Concordia から見た契約は移行前と同じにする。

## 範囲

| 対象 | 扱い |
|---|---|
| `server/` (約 6,600 行、HTTP 約 60 経路) | C++23 に移植する。`cpp/` に置く |
| `public/src/` (画面の TypeScript) | 移植しない。従来どおりセットアップ時に esbuild で `public/*.js` を作り、C++ サーバーが静的配信する |
| `checkin-spike/` | 対象外 (試作。本番経路ではない) |
| `scripts/site/` (セットアップ・データ移行) | セットアップに C++ ビルドを追加する。export/import は DB 形式を変えないため現行のまま使う |
| DB | C++ 版は PostgreSQL だけを扱う。HQ は切り替え前に既存の移行手順 ([データ移行](../setup/postgresql-data-transfer.md)) で SQLite から PostgreSQL へ移す。スキーマとデータの形は変えない |
| Vestigium (ログ) | Portus の構造化ログに置き換える。日次ファイルの形式と置き場所は現行に合わせる |

## 前提部品と置き場所

Aedilis に複製せず、共有部品は Portus / Lorica へ独立 PR で足す (Lorica スキルの方針、Actio と共用)。

| 部品 | 置き場所 | 理由・Aedilis での用途 |
|---|---|---|
| Ed25519 署名検証 | Portus `crypto.hpp` に追加 | PASETO v4.public と会場ゲートウェイの attestation・位置宣言の検証 |
| PASETO v4.public 検証 + 公開鍵の定期取得 | Portus に共通認証部品として追加 | Cernere トークンの検証。Actio の仕様が「Portus の共通認証部品を追加した後に配線」と予定している部品と同じもの |
| PostgreSQL 接続層 (libpq、プール、期限) | Actio `cpp/src/db/postgres_*` を Portus へ移す | Aedilis と Actio で同じ接続方針 (期限・上限・結果不明の扱い) を使う |
| 静的ファイル配信 | Portus `http.hpp` に追加 | `public/` 配下だけを返し、パス逸脱・シンボリックリンク・巨大ファイルを拒否する |
| Augur 契約の C++ 実行時 | Actio `cpp/include/augur` と同じ形 | `augur.contracts.json` の C-1〜 を C++ の述語として観測する |

## 段階

段階 1〜8 は `cpp/` に実装した。コンパイルだけを確かめ、試験は実行していない (実行には人間の許可が要る)。段階 9a 以降は未着手。

移植仕様 (経路・応答・SQL・不変条件) は [cpp-migration/](cpp-migration/README.md)、段階 0 の決定は [stage0-portus.md](cpp-migration/stage0-portus.md) にある。

各段階は独立した Revisor local PR にする。移行中は Node 版が 17502 で稼働し続け、C++ 候補は別の loopback ポートと隔離 DB で検証する。

| 順序 | 変更 | 回帰確認 |
|---|---|---|
| 0 | Portus へ Ed25519・PASETO v4 検証、PostgreSQL 接続層の移設、静的配信を追加 (Portus の PR) | 公式テストベクタでの PASETO 検証、改ざん・期限切れ・別鍵の拒否。Actio 側の接続層テストが移設後も通る |
| 1 | `cpp/` の骨組み: CMake 4.2、C++23、Lorica・Portus 取り込み、起動時の必須 env 検査 (C-1)、`GET /api/health`、`/.well-known/corpus-service.json`、静的配信 | DB 不通時 503・正常時の応答項目が Node 版と一致。必須 env 欠落時に変数名だけを出して停止 |
| 2 | 永続化層: Portus の PostgreSQL 接続層、接続先・ロール・移行受領・必須列の検査 (Node 版の `verifyPostgres` と同じ条件)、書き込みの advisory lock とトランザクション | 必須列は Node 版の SQLite スキーマを PostgreSQL 型 (int8・text・float8) に写した表を C++ に固定して照合する。`AEDILIS_DB_BACKEND=sqlite` や設定不備は起動前に失敗させ、空の DB を作らない |
| 3 | 認証: Cernere PASETO、管理者判定、Cernere project client (起動単位の資格情報)、予約アクセス文脈の HMAC | 既存トークン・期限切れ・別発行者・管理者/一般の成否ごとのステータスと JSON |
| 4 | 施設・予約: `/api/facilities`、`/api/reservations`、`/api/me`、重複検知、`allow_overlap` の権威 | 同一入力を同一初期状態の隔離 DB に流し、応答と更新行を Node 版と照合 |
| 5 | チェックイン: Exif (JPEG・TIFF・HEIC) 解析、GPS 判定、ゲートウェイ登録と attestation、レート制限、通知 (C-2, C-3) | 写真は Lorica の `input_budget` で解析前に上限を課す。壊れた Exif・巨大 IFD・循環オフセットの拒否。写真本体と Exif 位置を保存しないこと |
| 6 | 会議 (日程調整): スコープ付きセッション、PKCE ログイン、回答、確定、outbox、Discord・GLab の引き渡し、会議ページ | セッション発行・失効、回答の作成・編集・削除、outbox の再送で重複送信しないこと |
| 7 | Managed Meet: Google OAuth (開始・完了・コールバック)、スペース作成、トークン保存・更新 | 戻り先の完全一致、state の照合、トークンを応答・ログに出さないこと |
| 8 | GLab 委譲 (予約・会議・Managed Meet の 3 経路) | 委譲スコープの照合、範囲外操作の拒否、本文上限 |
| 9a | HQ の PostgreSQL 化: HQ のローカル PostgreSQL に `aedilis` DB と `aedilis_app` ロールを用意し、既存の export/import で移行して Node 版を `AEDILIS_DB_BACKEND=postgres` で稼働させる (実データ移行は人間の実行許可が必要) | 移行受領の SHA-256 と表ごとの行数・ダイジェスト。予約・会議の参照と作成 |
| 9b | 切り替え: Excubitor catalog の `runtime`・`command`・`build_command` を C++ 版に変更。セットアップは C++ ビルドと画面ビルドを行い、実行時は Node 不要 | HQ と AWS で health・ログイン・予約・チェックイン・会議を実経路で確認 |
| 10 | 切り戻し期間の後、`server/` と Node 実行時依存 (better-sqlite3 を含む) と SQLite の移行元スクリプトを削除 | 画面ビルド用の devDependencies だけが残ること |

各段階の経路の突合は、Node の `server/index.ts` のマウント表と各ルーターを C++ のルート表と照合して本書に追記する。

## 実装境界

- ルートは Portus の `HttpServer`・`RouteDef`・`Reply` を使い、表に書いた経路だけを到達可能にする。CORS は現行 (`origin: *`、GET/POST/PATCH/DELETE/OPTIONS) に合わせる。
- 外部入力は Lorica の `byte_view` で範囲を表し、長さ計算は `checked_add`/`checked_multiply`、リクエストごとに `input_budget` を作り、確保・展開・入れ子処理の前に `consume` する。失敗は 4xx で返し、プロセスを止めない。
- 全ターゲット (内製ライブラリ・SQLite を含む) に `lorica_harden_target_tree` を適用し、ビルド後に `tools/verify_binary.py` で確認する。上限値は `constexpr` または `lorica::sealed_value` にする。
- 業務判断 (重複検知、予約アクセス、参加方針、GPS 判定) は I/O を持たない関数とし、HTTP・DB・外部 HTTP は adapter に分ける (`spec/domains/*.domain.json` の境界に合わせ、src と tests を対で置く)。
- 秘密は Excubitor が注入した env だけから読む。dotenv や独自の秘密取得はしない。接続文字列・トークンを診断に出さない。
- 予約 ID などは UUID v4 (Portus `id.hpp`)。時刻は現行と同じ表記で保存する。

## 切り替えと切り戻し

- 本番への書き込みを二重にしない。候補版は隔離した PostgreSQL DB だけに書く。
- 切り替えは Excubitor 経由で、旧版を止める前に outbox の未送信と書き込み中の要求が無いことを確認する。同じ 17502 で C++ 版を起動し、health・ログイン・予約・チェックイン・会議を確認する。
- 認可差異・読取の欠落・更新の不整合があれば、保管した旧 catalog と旧配布物に戻す。DB 形式は変えないため、PostgreSQL で稼働する旧 Node 版はそのまま読める。

## 受入条件

1. Node の全経路 (マウント表と各ルーター) が C++ のルート表と突合済みで、未移行経路が無い。
2. 各段階の CTest と、Node 版との隔離 DB 上の応答・更新行の照合が人間の許可した範囲で実施され、結果が記録されている。
3. 全ターゲットが Lorica で保護され、`verify_binary.py` を通る。外部入力の解析は `input_budget` 経由。
4. HQ と AWS の両方で、C++ 版が PostgreSQL 上の既存データをそのまま使って稼働している。
5. 稼働中のサービスに Node 実行時が不要で、切り戻し手順と旧配布物が保管されている。

## 決定事項 (2026-12-10)

- DB は PostgreSQL のみ。HQ は段階 9a で PostgreSQL へ移し、C++ 版は SQLite を扱わない。
- 共通部品 (Ed25519・PASETO v4 検証、静的配信) は Portus に追加し、Actio の PostgreSQL 接続層を Portus へ移して共用する。Aedilis の「他リポは触らない」方針の例外として、この 2 リポ (Portus・Actio) への独立 PR に限る。
- 試験 (CTest の実行、隔離 DB での Node 版との照合、HQ/AWS での実経路確認) と HQ の実データ移行は、人間の実行許可を得てから行う。
