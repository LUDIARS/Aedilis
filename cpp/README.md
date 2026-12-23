# Aedilis C++ サーバー

Node の `server/` を Portus と Lorica の上で C++23 に移す実装。画面 (`public/`)、API、PostgreSQL のデータは変えない。

- 設計と段階: [spec/feature/cpp-migration.md](../spec/feature/cpp-migration.md)
- 経路・応答・SQL の仕様: [spec/feature/cpp-migration/](../spec/feature/cpp-migration/README.md)

切り替え (段階 9b) までは Node 版が本番で動く。この実行ファイルは、まだ Excubitor の catalog に登録していない。

## ビルド

必要なもの: CMake 4.2 以上、clang、OpenSSL 3、libpq、インストール済みの Lorica、Portus の `cpp/`。
コンパイラーは clang だけを使う。Windows は clang-cl (vcvars64 の環境で LLVM と Ninja を PATH に置く)。
Linux は clang 19 以上 (Ubuntu 24.04 の clang 18 では libstdc++ の `std::expected` が使えない)。

```bash
cmake -S cpp -B <build> -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=<clang-cl か clang++> \
  -DCMAKE_PREFIX_PATH=<lorica prefix> -DPORTUS_SOURCE_DIR=<Portus>/cpp
cmake --build <build>
```

Windows で PostgreSQL が見つからないときは `-DPostgreSQL_ROOT="C:/Program Files/PostgreSQL/<版>"` を足す。
Portus には段階 0 の部品 (`portus/http_static.hpp`、`portus/postgres.hpp`、`augur/contract_runtime.hpp`) が要る。無ければ configure で止まる。

`npm run test:cpp` は、一時ディレクトリーで Lorica の導入、ビルド、CTest をまとめて行う。Ninja と clang で組む
(Windows は clang-cl と lld-link、他は `CC`・`CXX`、既定は `clang`・`clang++`)。参照先は次の環境変数で変えられる。

| 変数 | 既定 |
|---|---|
| `LUDIARS_WORKSPACE` | Windows は `E:/Document/Ars`、他は本リポジトリの親 |
| `PORTUS_SOURCE_DIR` | `<workspace>/Portus/cpp` |
| `Lorica_DIR` | 未設定。設定すると導入済みの Lorica を使う |
| `LORICA_SOURCE_DIR` | `<workspace>/Lorica` |
| `PostgreSQL_ROOT` | Windows は `Program Files/PostgreSQL` の最新版 |

CTest は 2 件。

- `aedilis_tests`: 単体試験と、ループバックの HTTP 試験。
- `aedilis_corpus_manifest_parity`: `server/corpus.ts` の出力と C++ の定数を比べる。Node が要る。段階 10 で外す。

## 配置

| 場所 | 内容 |
|---|---|
| `src/main.cpp` | ログを用意して `run_service` を呼ぶ |
| `src/runtime/` | 環境変数の検査、設定、ログ、HTTP の設定、待受と停止、health、静的ファイル、Cernere 接続と会議の通知の開始と停止、Managed Meet の組み立て |
| `src/http/` | Node と同じ形の JSON・テキスト応答、ヘッダーの読み方、外部 JSON の上限、フォーム形式の本文、送信 HTTP の差し替え口 |
| `src/identity/` | Corpus マニフェスト |
| `src/auth/` | Cernere トークンの検証、公開鍵の更新、ログイン必須・管理者限定の経路、`/api/me` |
| `src/booking_access/` | 予約の公開範囲と、GLab が署名した所属の確認 |
| `src/cernere/` | Cernere への接続。プロジェクト WebSocket、Composite (移植元は `LICENSE` と `composite_error.hpp`) |
| `src/facility/` | 施設マスタ (`facilities.json`)、施設キャッシュ、`/api/facilities` |
| `src/reservation/` | 予約の表、入力の検査、表示形、`/api/reservations` |
| `src/checkin/` | 出席の記録。ゲートウェイの署名と登録、GPS と写真 (`exif/`)、Memoria への通知、`/api/checkin*` と `/api/admin/gateways` |
| `src/meetings/` | 会議の作成・回答・確定、会議用のログイン、端末と Discord の本人確認、施設の予約、Discord への通知、`/api/meetings*` と会議ページ |
| `src/meet/` | Managed Meet。Google アカウントの接続、会議室の作成と設定、`/api/meet*` |
| `src/glab/` | GLab 委譲。操作の表、Cernere への確認、施設・予約・会議・Managed Meet の処理への受け渡し、`/api/integrations/glab/*` |
| `src/persistence/` | PostgreSQL の窓口。順番待ち、トランザクション、値の型、エラーの分類、起動時の検査 |
| `contracts/` | Augur 契約の述語 |
| `augur.contracts.json`、`augur.inject.json` | Augur の契約表と注入設定 |
| `tests/` | `src/` と同じ分け方の試験。共通部品は `tests/support/` |

契約の注入結果は次で確認する。`augur-inject:` の印が付いた行は手で直さない。

```bash
node <Augur>/bin/augur.mjs inject check --project cpp
```

## 経路の移行状況

番号は[経路表](../spec/feature/cpp-migration/README.md#21-明示ハンドラ-84-経路)のもの。表に無い経路は 404 になる。

| 番号 | 対象 | 段階 | 状況 |
|---|---|---:|---|
| 1 | `/api/health` | 1 | 実装済み |
| 2 | `/.well-known/corpus-service.json` | 1 | 実装済み |
| 3 | `/` | 1 | 実装済み (`public/index.html`) |
| 4〜8 | 会議ページ | 6 | 実装済み |
| 9 | `/api/me` | 3 | 実装済み |
| 10〜19 | 施設、予約 | 4 | 実装済み |
| 20〜27 | チェックイン、ゲートウェイ | 5 | 実装済み |
| 28〜35 | Managed Meet | 7 | 実装済み |
| 36〜59 | 会議 | 6 | 実装済み |
| 60〜84 | GLab 委譲 | 8 | 実装済み |

静的ファイルは `src/runtime/public_assets.cpp` の表にあるものだけを返す。会議画面の `meetings.*` は、ページと同じ `src/meetings/meeting_pages.cpp` が返す。

## ログインが必要な経路

経路の処理は `auth::AuthenticatedHandler` で書く。呼び出し元を引数で受け取るので、検査を付け忘れると動かない。

```cpp
portus::RouteDef("DELETE", "/api/facilities/{id}", auth::require_auth(tokens, auth::require_admin(handler)));
```

Cernere への接続 (`runtime::CernereServices`) は自分のイベントループとワーカーを持つ。DB を開いた後に始め、HTTP を閉じた後、DB を閉じる前に止める。
Cernere が止まっていてもサービスは起動する。最初の公開鍵が届くまでは、どのトークンも 401 になる。

## データベース

業務の処理は `persistence::SqlSession` だけを使う。Node の `prepare(db, sql).all/get/run` と `transaction(db, work)` に当たる。

```cpp
const std::string owner = database.transact([&](SqlSession& session) {
	session.run("UPDATE reservation SET purpose=? WHERE id=?", {purpose, id});
	return session.get("SELECT owner_user_id FROM reservation WHERE id=?", {id})->text("owner_user_id");
});
```

- SQL は Node と同じく `?` で書く。
- `transact` の中では、渡された `session` を使う。外側の `database` を使うと `std::logic_error` になる。
- 失敗は `DatabaseError` になる。`code()` は Node と同じ文字列 (`SQLITE_CONSTRAINT_UNIQUE` など) を返す。値や SQL は持たない。
- 操作はプロセス内で 1 件ずつ、受け付けた順に動く。書き込みとトランザクションは `pg_advisory_xact_lock(17502, 2)` を取る。

起動時に接続先、スキーマ、データ移行の受領記録を確かめ、合わなければ待ち受けずに止まる。空の DB は作らない。
必要な列の表は `src/persistence/schema_reference.cpp` にある。列を足すときは、この表、移行ツールの `TABLES`、Node のスキーマを同時に変える。

## Node との差分

互換の基準は、状態コード、ヘッダーの意味、JSON の値が同じこと。次は意図して変えた点。

### 起動

| 項目 | Node | C++ |
|---|---|---|
| DB | 未設定なら SQLite | PostgreSQL のみ。`AEDILIS_DB_BACKEND=postgres` と `AEDILIS_DATABASE_URL` が無ければ起動しない |
| `AEDILIS_DATABASE_URL` のクエリ | 検査しない | `host`・`hostaddr`・`port`・`dbname`・`user`・`service` があれば起動しない。libpq が接続先を差し替えるため |
| `AEDILIS_DATABASE_URL` の書き方 | URL として正規化してから比べる | 正規化しない。2 つ目の `@`、`#`、印字できない文字があれば起動しない |
| `AEDILIS_PORT` の不正値 | 待受の時点で例外 | 設定を読む時点で止まる |
| `AEDILIS_ADMIN_IDS` | 件数の上限なし | 10000 件を超えたら起動しない |
| 画面のファイルが無い | 起動し、その経路だけ 302 | 起動しない |
| `CERNERE_BASE_URL` | https とループバックの http | ループバックの http (`localhost`、`127.0.0.1`、`[::1]`) だけ。https は起動しない。Portus の WebSocket クライアントに TLS が無いため |

### HTTP

| 項目 | Node | C++ |
|---|---|---|
| `/api/` 以外の未知のパス | 302 で `/` へ | 404 `404 Not Found` |
| OPTIONS | どのパスでも 204 | 経路表にあるパスだけ 204 |
| 静的ファイルのメソッド | 全メソッドで 200 | GET と HEAD だけ |
| 静的ファイルの範囲 | `public/` 配下の全ファイル (`src/` を含む) | 表にあるビルド済みのファイルだけ |
| パスの `%` 復号 | 静的ファイルは二重に復号 | 1 回だけ |
| 本文の上限 | 経路ごとの上限だけ | 既定 1 MiB。超過は 413 `Payload Too Large`。経路ごとの上限は `body_limits.hpp` |
| 分割転送 (`Transfer-Encoding`) | 受け付ける | 411 |
| 要求の制限時間 | Node の既定 | 120 秒 |

### 認証と Cernere

| 項目 | Node | C++ |
|---|---|---|
| 公開鍵が 1 つも無いとき | 次の取得は 6 時間後 | 60 秒ごとに取り直す。1 つ取れたら 6 時間ごとに戻る |
| base64url と日時の書き方 | 崩れた形も読む | base64url は正規形だけ、日時は ISO 8601 だけ |
| 署名が対象にするパス | URL として正規化してから比べる | 正規化で変わるパス (`/a/../b` など) は拒否する |
| 公開鍵の取得とプロジェクトのサインイン | 制限時間が無く、転送 (3xx) に従う | 公開鍵は 10 秒、サインインは 15 秒で打ち切り、転送に従わない (Composite は Node と同じ) |
| Cernere の応答の大きさ | 上限なし | HTTP は 64 KiB、WebSocket は 1 MiB まで |
| Composite の資格情報 | 会議と GLab で別々に取得 | 1 つを共用する |

### 施設と予約

| 項目 | Node | C++ |
|---|---|---|
| 日時の書き方 | V8 が読める形すべて | ISO 8601 だけ。`2028/01/01` などは、予約の作成と変更では 400、一覧の `from`・`to` では無視 |
| 予約の作成と変更の本文 | 上限なし | 64 KiB。超過は 413 `Payload Too Large` |
| 本文の JSON (全経路) | 上限なし | 深さ 64、値 65536 個まで。超えたら JSON として読めない本文と同じ応答 |
| 施設マスタの大きさ | 上限なし | 1 MiB。超えたら警告を出し、施設なしで起動する |
| 施設マスタを読めないときの警告 | Node の例外の文 | 固定の文。ファイルの中身は出さない |

### チェックイン

| 項目 | Node | C++ |
|---|---|---|
| 写真以外の本文 | 上限なし | 64 KiB。超過は 413 `{"error":"payload_too_large"}` |
| 測位の時刻 `positionAt` | 数値か、V8 が読める日時 | 数値か ISO 8601。他は 400 `invalid_input` |
| 署名された `issuedAt` が整数でないか 2^53 以上 | 2^53 以上の整数は記録され、以後の一覧が 500 になる | 記録せずに 500 |
| Memoria への通知 | 制限時間が無く、転送 (3xx) に従い、同時に何件でも送る | 1 件ずつ順に送る。10 秒で打ち切り、転送に従わない。256 件を超えて待たせない |
| 管理者の一覧に付ける GLab プロフィール | 全員分を一度に Cernere へ聞く | 同時に 16 人まで。始めてから 10 秒を過ぎたら、残りの人は `null` |
| Exif の読み取り | 空の extent を 1 つずつ数えるため、細工した HEIC で長く止まる | まとめて飛ばす。結果は同じ |
| 契約 C-3 (GPS の記録に写真と位置を残さない) | 実行時に観測する | CTest だけで確かめる。観測には記録後の読み取りが 2 回要るため |

### 会議

| 項目 | Node | C++ |
|---|---|---|
| `server/meetings/settings.json` | ビルドに含める | 起動時に読む。無いか値が不正なら起動しない。通知の間隔は 24 時間、試行は 1000 回まで |
| Discord の Bot トークンの変数名 | `settings.json` で選べる | `AEDILIS_DISCORD_BOT_TOKEN` に固定。`settings.json` に別の名前があれば起動しない |
| 表に無いパス (`/api/meetings/...`) | ログインや送信元の検査を先に行う | 検査せずに 404 |
| 通知を有効にするときの Discord 連携の確認 | DB のトランザクションの中で Cernere に聞く (最長 10 秒、他の DB 処理も待つ) | トランザクションの前に聞く。応答は同じ |
| 会議用のログインを使わない作成・回答が断られたとき | 施設キャッシュの更新と、新しく作った本人情報は残る | まとめて取り消す (ログイン中の要求は Node も同じ) |
| DB に保存された候補や会場の JSON | 上限なし | 1 MiB、値 65536 個、深さ 64 まで。超えたら、読めない JSON と同じ 400 |
| Cernere へ送る操作の対象 (`resource`) | URL として正規化したパスとクエリ | 届いたままのパスとクエリ |
| Discord の 429 で `retry_after` が数値でない | その回の送信を中断し、120 秒後にやり直す | 60 秒後にやり直す |
| Discord の DM チャンネル ID | 検査しない | 数字だけ。他は送信失敗として扱う |
| Discord の転送 (3xx) | 従う | 従わず、送信失敗として扱う |
| Discord と Concordia の応答の大きさ | 上限なし | Discord は 256 KiB、Concordia は 16 KiB まで |
| 停止したときに送信中だった通知 | 送信を続ける。DB が先に閉じると結果を記録できない | 打ち切る。試行の回数に数えず、次の起動の後に送り直す |
| ログに出す失敗の名前 | JavaScript の例外名 | `DatabaseError`、`CompositeError`、`FetchError`、`InvalidBookingContext`、`Error` のどれか |

会議用のログイン、要求の回数制限、ログイン途中の状態は、プロセスのメモリーに持つ。再起動すると全員がログインし直す。Node も同じ。

### Managed Meet

| 項目 | Node | C++ |
|---|---|---|
| 表に無いパス (`/api/meet/...`) | ログインや送信元の検査を先に行う | 検査せずに 404 |
| GLab の戻り先 URI | URL として正規化してから比べる | 正規化で変わる書き方 (`..`、符号化が要る文字、末尾の `?`・`#`、`@` など) は許可しない。`scheme://` の形でなければ 400 |
| Google の応答の大きさ | 上限なし | 1 MiB、値 65536 個まで。超えたら 503 |
| Meet の参加者の一覧 | 最後のページまで読む | 100 ページ (1 万人) まで。超えたら 503 |
| Google が返す参加者の名前 | そのまま次の宛先に使う | 会議室の名前と合うか確かめ、合わなければ 503 |
| メールアドレスの比較 | 全文字の大文字と小文字を区別しない | 英字だけ区別しない |
| 認可の開始 | 古い state の削除と新しい state の保存は別々 | 1 つのトランザクション |
| 会議の公開範囲、状態、Meet の読み取り | 文ごとに読む | 1 つのトランザクション |
| 想定外の失敗 (503) | 記録しない | 失敗の名前だけをログに出す。名前は会議と同じ |

Google に会議室の作成を頼んだ後は、利用者の接続が切れても結果を保存する。作成の結果が分からないときは `uncertain` と記録し、作り直さない。Node も同じ。

### GLab 委譲

| 項目 | Node | C++ |
|---|---|---|
| `/api/integrations/glab/meetings/` (末尾の `/`) | 委譲を Cernere で消費してから 403 | 消費せずに 403 |
| 施設 ID の `%` が復号できない | 委譲を消費してから処理に渡す | 消費せずに 403 |
| 本文を読む制限時間 | 15 秒。超えたら 408 | 全経路共通の 120 秒。超えたら応答せずに切断 |
| 408 に置き換えた応答のヘッダー | 元の応答のものが残る | 残さない |
| 会議の処理の失敗 (503) | 記録しない | 失敗の名前だけをログに出す。Managed Meet と Cernere での確認も同じ |

GLab が接続を切るか、委譲の期限 (最長 30 秒) が過ぎると、その要求は続けない。会議の変更は取り消す。Managed Meet は Google の応答を待つので取り消せず、それまでに保存した分は残る。Node も同じ。

### データベース

| 項目 | Node | C++ |
|---|---|---|
| 1 文が返す量 | 上限なし | 1024 行、16 MiB。超えたら `DATABASE_UNAVAILABLE` |
| トランザクション全体の時間 | 上限なし (文ごとに 10 秒) | 60 秒 (文ごとの 10 秒も同じ) |
| 安全整数を超える `int8` | 文を SAVEPOINT まで戻して失敗 | 文の後の変換で失敗。例外を握りつぶさない限り、トランザクションごと戻る |
| 遊休接続が切れたとき | 標準エラーに 1 行出す | 出さない。次に使うときに分かる |

### ログと停止

| 項目 | Node | C++ |
|---|---|---|
| 未捕捉の例外 | 例外とスタックを出す | 例外の型名か、DB エラーの分類と SQLSTATE だけを出す。個人データや秘密をログに残さないため |
| 古いログの掃除 | Vestigium のログ全体 | `ae/` の中だけ |
| 停止時の待ち | 処理中の要求が終わるまで無制限 | 30 秒まで。Windows のコンソール終了・ログオフ・シャットダウンは 3 秒まで |
| DB を閉じるときの待ち | 無制限 | 5 秒まで。超えたら `[aedilis] shutdown cleanup failed` を出して終了コード 1 |
