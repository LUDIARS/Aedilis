# C++ 移行 移植仕様 — runtime 領域

親設計: [C++ 移行](../cpp-migration.md) (`AE-CPP-BACKEND`)。本書は「起動・配線・横断 HTTP 振る舞い・永続化基盤・ログ・正本スキーマ」を、TypeScript を読まずに同じ挙動を再現できる粒度で固定する。対象のソースは local main `5289e15` と同内容。

前提 (決定済み): C++ 版は PostgreSQL のみを扱い SQLite を持たない。Ed25519・PASETO v4.public 検証と静的配信は Portus の共通部品、PostgreSQL 接続層は Actio `cpp/src/db/postgres_*` を Portus へ移したものを使う。`public/src` は移植せず、esbuild が作る `public/*.js` を C++ サーバーが静的配信する。

本書の記法: 識別子・パス・SQL・JSON キー・状態コード・エラー文字列は原文のまま書く。「Node 版」は現行の `server/` を指す。

---

## 1. 対象ファイル一覧

| ファイル | 行数 | 所属ドメイン (`spec/domains/*.domain.json`) | 役割 |
|---|---:|---|---|
| `server/bootstrap.ts` | 13 | service-runtime | ログ導入 → 必須 env 検査 → `index.ts` 読込 |
| `server/index.ts` | 205 | service-runtime | env 解決、DB 起動、マウント表、CORS、health、corpus、静的配信、404、停止処理 |
| `server/lib/env-bootstrap.ts` | 21 | persistence (`server/lib/` 規則) | `assertRequiredEnv` (C-1) |
| `server/lib/database-bootstrap.ts` | 46 | persistence | `openRuntimeDatabase` / `verifyPostgres` |
| `server/persistence/database.ts` | 70 | **未所属** (どの membership にも一致しない) | `prepare` / `transaction` の共通窓口 |
| `server/persistence/postgres.ts` | 109 | **未所属** | `PostgresDatabase` (プール・トランザクション・エラー分類) |
| `server/persistence/queue.ts` | 12 | **未所属** | `ConnectionQueue` (直列化) |
| `server/persistence/sql-parameters.ts` | 28 | **未所属** | `postgresParameters` (`?` → `$n`) |
| `server/lib/contract-runtime.ts` | 187 | persistence | Augur 契約の観測記録 (`contracts.jsonl`) |
| `server/lib/contract-observer.ts` | 11 | persistence | 上記の型付け薄皮 |
| `server/lib/async-collection.ts` | 5 | persistence | `filterAsync` |
| `server/corpus.ts` | 266 | identity-access | Corpus サービスマニフェスト |
| `server/meetings/pages.ts` | 35 | meeting-scheduling | 会議ページの HTML 配信・旧 URL リダイレクト (index.ts が `/` にマウント) |
| `contracts/startup-env.contract.ts` | 18 | **未所属** | C-1 の述語 |
| `package.json` | 40 | なし | 版 `0.2.0`、起動・ビルドスクリプト、依存 |
| `excubitor.catalog.yaml` | 54 | なし | Excubitor のサービス定義 |
| `excubitor.bootstrap.json` | 9 | なし | setup / export / import の入口 |
| `scripts/site/setup.mjs` | 21 | service-runtime | 導入時の依存準備とビルド |
| `lib/vestigium` (submodule, 固定 commit `802e231602706a0e1d42eafefbd9cb828ed1edb5`) | — | persistence (`lib/` 規則) | ログの書式と置き場所だけを本書で扱う |

ドメイン境界の欠落: `server/persistence/*` と `contracts/*` はどの domain の membership にも一致しない。C++ 版では `cpp/src/persistence/` を persistence ドメインへ、`contracts/` 相当 (C-1 の述語) を service-runtime へ明示的に入れる membership 追加を段階 1 の PR に含める。

本領域を呼ぶ・本領域から呼ばれる箇所 (server/ と test/ を検索して確認):

- `prepare` / `transaction` / `isPostgres`: `server/db.ts`、`server/booking-access/policy.ts`、`server/meetings/*`、`server/meet/*`、`server/glab/meeting-target.ts`、`server/routes/reservations.ts` など全業務層。
- DB エラーコードの消費者: `server/db.ts:371` (`code === 'SQLITE_CONSTRAINT_UNIQUE'` → `'duplicate'`)、`server/db.ts:414` (`code?.startsWith('SQLITE_CONSTRAINT')` → `'duplicate'`)。ほかに分類コードを読む箇所は無い。
- `isPostgres` による分岐: `server/meetings/repository.ts:20` (回答の並び順を PG では `id`、SQLite では `rowid`)、各 `migrate*`/`ensureBookingAccessSchema` (PG では何もしない)。
- `filterAsync`: `server/routes/reservations.ts:74`、`:92`。
- `contract` (contract-observer): `server/meetings/scoped-sessions.ts:122-123` (C-6 / C-5)。
- `corpusManifest.version`: `/api/health` の `version`。GLab のサービス状況表示と `public/src/checkin.ts:193` (`defaultGatewayUrl`) が `/api/health` を読む。
- テスト: `test/env-bootstrap.test.ts`、`test/async-database.test.ts`、`test/postgres-database.test.ts`、`test/postgres-meeting-response.test.ts`、`test/meeting-pages.test.ts`、`test/routes.test.ts` (404 のみ)、`test/setup-logging.test.mjs`、`test/data-transfer.test.mjs` (スキーマ写像)。

---

## 2. 経路表

### 2.1 起動シーケンス (経路が生える前の手順)

Node 版の順序。C++ 版も同じ順序と同じ失敗条件で止める。

1. ログ導入 (`installVestigium({ serviceCode: 'ae', captureConsole: true, pinoTransport: false })`)。以後の標準出力・標準エラーへの出力はすべてログファイルにも書く (§7.6)。
2. `assertRequiredEnv(process.env)` (§7.1)。失敗時は例外がトップレベルに抜け、Node は例外 (スタック付き) を標準エラーへ出して終了コード 1 で止まる。この時点では DB・HTTP・外部通信を一切始めていない。
3. `index.ts` の読込:
   1. `ROOT = resolve('.')` (カレントディレクトリ。Excubitor は checkout root を cwd にする)。
   2. `PORT = Number(process.env.AEDILIS_PORT ?? 17502)`。Excubitor は topology で `AEDILIS_PORT=17502` を注入する。
   3. `DATA_DIR` / `DB_PATH` / `FACILITIES_PATH` を解決 (§6)。
   4. `requireEnv('CERNERE_BASE_URL')`、`requireEnv('AEDILIS_PUBLIC_URL')`、`requireEnv('CERNERE_PROJECT_CLIENT_ID')`、`requireEnv('CERNERE_PROJECT_CLIENT_SECRET')`。値は trim 済みで使う。未設定時は `[aedilis] ${name} が未設定です。 Excubitor の環境変数注入設定を確認してください。` を標準エラーに出して `exit(1)` (手順 2 が同じ条件で先に止めるため実際には到達しない)。
   5. `AEDILIS_ADMIN_IDS` を `,` で分割・trim・空要素除去した集合にする。
   6. `meetingConfig(AUDIENCE, CERNERE_BASE_URL)` → `requireMeetingAuthConfig(...)` (meetings 領域。例外で起動停止。文言は meetings 領域の仕様書)。
   7. `openRuntimeDatabase(DB_PATH, process.env)` (§3.4)。失敗は例外で起動停止。
   8. `migrateMeetings(db)`、`migrateMeet(db)` — PG では何もしない。
   9. `startAuth(...)` (identity 領域。公開鍵の即時取得 + 6 時間毎更新タイマー)。
   10. `createCernereProjectClient(...)` → `.start()` (非同期接続。失敗しても起動は続く)。
   11. `startMeetingOutbox(db, client, meetings)` (meetings 領域。15000 ms 周期)。
   12. `new LocalFacilitySource(FACILITIES_PATH)`、`new CernereComposite({ cernereUrl, projectKey: 'aedilis', clientId, clientSecret })`。
   13. ルート登録 (§2.2) → 待受 (§2.9)。

### 2.2 マウント表 (登録順 = 照合順)

Node 版 (Hono) は登録順に一致する処理を並べ、応答を返した時点で打ち切る。ミドルウェア (`use`) は `next()` で後続へ進む。C++ のルート表はこの順序と同じ結果になるように並べる。

| 順 | メソッド | パス (完全形) | 処理 | 担当領域 |
|---:|---|---|---|---|
| 1 | 全 | `*` | CORS ミドルウェア (§2.3) | runtime |
| 2 | GET | `/api/health` | ヘルス (§2.4) | runtime |
| 3 | GET | `/.well-known/corpus-service.json` | マニフェスト (§2.5) | runtime |
| 4 | — | `/api/me` | `makeMeRouter(db)` | facility / identity |
| 5 | — | `/api/meet` | `managedMeetRoutes(db, client, meetConfig(AUDIENCE))` | meeting-scheduling (meet) |
| 6 | — | `/api/meetings` | `makeMeetingRouter(db, meetings, client, facilitySource)` | meeting-scheduling |
| 7 | — | `/api/integrations/glab/meetings` | `makeGlabMeetingTarget(...)` | glab-delegation |
| 8 | — | `/api/integrations/glab/meet` | `makeGlabManagedMeetTarget(...)` | glab-delegation |
| 9 | — | `/api/integrations/glab` | `makeGlabReservationTarget(...)` (未分類の操作は全て 403) | glab-delegation |
| 10 | — | `/api/facilities` | `makeFacilityRouter(db, facilitySource)` | facility-reservation |
| 11 | — | `/api/reservations` | `makeReservationRouter(db, facilitySource)` | facility-reservation |
| 12 | — | `/api` | `makeCheckinRouter(db, client)` (`/api/checkin/*`、`/api/admin/gateways`) | attendance-checkin |
| 13 | 全 | `/checkin.html`、`/checkin.js` | `Cache-Control: no-store` を付けて次へ (§2.7) | runtime |
| 14 | — | `/` | `meetingPages()` (§2.6) | runtime (所属は meeting-scheduling) |
| 15 | 全 (OPTIONS 以外) | `/*` | 静的配信 `root: './public'` (§2.7) | runtime |
| 16 | GET | `/` | `./public/index.html` (15 が先に返すため実際には到達しない) | runtime |
| 17 | 全 | (どれにも一致しない) | notFound (§2.8) | runtime |
| — | 全 | (未捕捉例外) | 既定エラー処理 (§2.8) | runtime |

順序の制約: 7・8 を 9 より先に置く (9 の catch-all が 7・8 の操作を奪わないため)。12 の `/api` マウントは `use('*')` を持たないので、他の `/api/*` に影響しない。

経路の厳密一致: Node 版は末尾スラッシュを区別する (strict)。`/api/health/` は 2 に一致せず、静的配信も外れて 17 の JSON 404 になる。`//` を含むパスも別物として扱う。C++ も同じにする (§10.2 の Portus 不足 3)。

HEAD: Hono は HEAD を GET として処理し本文を捨てる。状態コードとヘッダーは GET と同じ。C++ も GET 経路を HEAD で引けるようにする。

### 2.3 CORS (全要求)

`cors({ origin: '*', allowMethods: ['GET', 'POST', 'PATCH', 'DELETE', 'OPTIONS'] })` を全パスの先頭に置く。

- OPTIONS 以外の全応答 (404・302・500・静的ファイルを含む) に `Access-Control-Allow-Origin: *` を付ける。`Origin` ヘッダーの有無は問わない。`Vary: Origin` は付けない。`Access-Control-Allow-Credentials`、`Access-Control-Expose-Headers` は付けない。
- **OPTIONS はパスを問わず必ずここで終わる** (どのルーターにも到達しない):
  - 状態 `204`、本文なし。`Content-Length` と `Content-Type` は消す。
  - `Access-Control-Allow-Origin: *`
  - `Access-Control-Allow-Methods: GET,POST,PATCH,DELETE,OPTIONS`
  - 要求に `Access-Control-Request-Headers` があれば、その値を `,` で分割して各要素を trim し `,` で連結した値を `Access-Control-Allow-Headers` に入れ、`Vary: Access-Control-Request-Headers` を追加する。無ければどちらも付けない。
  - `Access-Control-Max-Age` は付けない。
- 認証の有無は見ない。

### 2.4 `GET /api/health`

- 認証: なし。本文・クエリ・クッキーは読まない。
- 処理: DB に `SELECT 1 AS healthy` を 1 回発行する (トランザクション外の読み取り、advisory lock なし、§3.2 の直列キューに並ぶ)。
- 成功時 `200`、`Content-Type: application/json`、本文 (キー順固定、空白なし):

  ```json
  {"ok":true,"service":"aedilis","version":"0.2.0","port":17502,"databaseBackend":"postgres","defaultGatewayUrl":null}
  ```

  - `version`: `corpusManifest.version` (現在 `"0.2.0"`。package.json ではなくマニフェストの値)。
  - `port`: 設定値 `PORT` (数値)。実際に待ち受けたポートではない (`AEDILIS_PORT=0` なら `0`)。
  - `databaseBackend`: C++ 版は常に `"postgres"`。
  - `defaultGatewayUrl`: `AEDILIS_DEFAULT_GATEWAY_URL` を trim した文字列。未設定・空白のみなら `null`。
- DB 失敗時 (接続 5 秒超過、文実行 10 秒超過、接続断、いかなる DB 例外も) `503`、本文:

  ```json
  {"ok":false,"service":"aedilis","version":"0.2.0","databaseBackend":"postgres"}
  ```

  `port` と `defaultGatewayUrl` は含めない。
- 例外はこの経路内で捕まえ、ログには出さない。
- 注意: 直列キュー (§3.2) のため、長いトランザクションの実行中は health も待たされる。Excubitor の死活は TCP (30 秒間隔) なので health の遅延で再起動はされない。

### 2.5 `GET /.well-known/corpus-service.json`

- 認証: なし。入力は読まない。
- `200`、`Content-Type: application/json`。本文は付録 B のバイト列 (固定)。動的な値は無い。

### 2.6 会議ページ (`meetingPages()`、`/` にマウント)

UUID 判定: `^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$` を**大文字小文字無視**で照合する。

ヘッダー付与 (ミドルウェア、全メソッド): パスが `/meetings`、`/meetings/`、`/meetings.html`、`/meeting/*`、`/meetings.js`、`/meetings.css`、`/meetings-controls.css` のいずれかなら、後続の応答 (リダイレクト・404 テキスト・静的ファイル・最終的な notFound を含む) に次を付ける:

```
Referrer-Policy: no-referrer
X-Frame-Options: DENY
X-Content-Type-Options: nosniff
Cache-Control: no-store
```

`/meeting/*` は `/meeting/<任意>` と `/meeting/<任意>/<任意>...` に一致する (Hono の挙動では `/meeting` 自体にも一致する)。`/meetings.js` 等の一致はクエリを無視する。

| メソッド | パス | 条件 | 応答 |
|---|---|---|---|
| GET | `/meeting/:id` | `:id` が UUID | `./public/meetings.html` を静的配信と同じ形で返す (§2.7)。ファイルが無ければ次へ進み、最終的に §2.8 の 302 |
| GET | `/meeting/:id` | UUID でない | `404`、`Content-Type: text/plain; charset=UTF-8`、本文 `会議URLが不正です` |
| GET | `/meeting/:id/` | UUID | `308`、`Location: /meeting/<id>` (受け取った大文字小文字のまま)、本文なし |
| GET | `/meeting/:id/` | UUID でない | `404`、本文 `会議URLが不正です` |
| GET | `/meetings` | クエリ `meeting` が空でなく UUID | `308`、`Location: /meeting/<meeting>` |
| GET | `/meetings` | `meeting` が空でなく UUID でない | `404`、本文 `会議URLが不正です` |
| GET | `/meetings` | `meeting` が無い・空文字 | `./public/meetings.html` を返す |
| GET | `/meetings.html` と `/meetings/` | `meeting` が空でなく UUID でない | `404`、本文 `会議URLが不正です` |
| GET | 同上 | `meeting` が UUID | `308`、`Location: /meeting/<meeting>` |
| GET | 同上 | `meeting` が無い・空文字 | `308`、`Location: /meetings` |

- `:id` は 1 セグメント (スラッシュを含まない)。パーセント符号は Hono が `decodeURI` 相当で復号した後に照合する。
- クエリ `meeting` は最初の出現を使い、`+` を空白、`%xx` を復号した値で判定する (`decodeURIComponent` 相当。不正な `%` 列は元の文字列のまま)。
- `Location` は検証済みの ASCII 値をそのまま入れる。

### 2.7 静的配信 (`/*`、`root: './public'`)

対象は cwd 相対の `./public` 配下 (実行時の配置: 版管理済みの `index.html`、`checkin.html`、`meetings.html`、`style.css`、`meetings.css`、`meetings-controls.css`、`manifest.webmanifest`、`favicon.ico`、`favicon.svg`、`apple-touch-icon.png`、esbuild 生成の `app.js`、`checkin.js`、`meetings.js` と各 `.map`、および `src/` 配下の TypeScript 原本)。

ファイル名の決定 (`@hono/node-server` 2.1.1 の `serveStatic`):

1. `filename` = 要求パスを `decodeURI` で復号したもの (失敗時は `%xx` の並びごとに復号を試み、失敗した並びは残す)。Hono が既に一度 `decodeURI` 済みのパスにもう一度掛けるため、実質二重復号になる (`/%2561pp.js` → `/app.js`)。
2. `filename` が次の正規表現に一致すれば配信しない (次へ進む): `(?:^|[\/\\])\.{1,2}(?:$|[\/\\])|[\/\\]{2,}|\\` (`.`・`..` セグメント、連続スラッシュ、バックスラッシュ)。`.well-known` のようなドット始まりの名前は拒否されない。
3. `path = join('./public', filename)`。ディレクトリなら `path/index.html` に置き換える (`/` → `public/index.html`)。
4. `stat` できなければ次へ進む (最終的に §2.8)。
5. `Content-Type`: 拡張子 (`/\.([a-zA-Z0-9]+?)$/`、小文字化) を次の表で引く。無ければ `application/octet-stream`。

   | 拡張子 | Content-Type |
   |---|---|
   | html, htm | `text/html; charset=utf-8` |
   | css | `text/css; charset=utf-8` |
   | js, mjs | `text/javascript; charset=utf-8` |
   | map, json | `application/json` |
   | svg | `image/svg+xml; charset=utf-8` |
   | png | `image/png` |
   | ico | `image/x-icon` |
   | webmanifest | `application/manifest+json` |
   | ts | `video/mp2t` |
   | txt | `text/plain; charset=utf-8` |
   | その他 | hono `utils/mime` の表に従う (jpg/jpeg `image/jpeg`、gif `image/gif`、webp `image/webp`、woff2 `font/woff2`、wasm `application/wasm` 等) |

6. `Last-Modified`: ファイル mtime の HTTP 日付 (`toUTCString()` 形式、例 `Thu, 10 Dec 2026 01:02:03 GMT`)。
7. メソッドが HEAD: `200`、`Content-Length: <size>`、本文なし。
8. `Range` ヘッダー無し: `200`、`Content-Length: <size>`、本文はファイル全体 (ストリーム)。
9. `Range` あり: `Accept-Ranges: bytes` を付ける。`^(?:bytes=)?(?!-$)(\d*)-(\d*)$` で解釈 (解釈不能なら `0-` 扱い)。サイズ 0、`start >= size`、`start > end`、末尾指定長 0 は `416` + `Content-Range: bytes */<size>`、本文なし。それ以外は `206` + `Content-Range: bytes <start>-<end>/<size>` + `Content-Length: <end-start+1>`。末尾指定 `-N` は `max(size-N,0)` から末尾まで。
10. 事前圧縮版 (`.br` 等) は使わない (`precompressed` 未指定)。
11. メソッドは問わない: `POST /index.html` も `200` でファイルを返す (OPTIONS だけは §2.3 が先に 204 で返す)。

`/checkin.html`・`/checkin.js` (クエリ不問) は静的応答に `Cache-Control: no-store` が付く。`/checkin.js.map` には付かない。

### 2.8 notFound と既定エラー処理

どの経路も応答しなかった場合:

- `new URL(c.req.url).pathname` (**復号前**のパス) が `/api/` で始まる: `404`、`Content-Type: application/json`、本文 `{"error":"not_found"}`。
- それ以外 (`/api` ちょうどを含む): `302`、`Location: /`、本文なし。

未捕捉例外 (onError を持たないルーター — 本領域、`/api/me`、`/api/facilities`、`/api/checkin` 系 — で投げられたもの): `500`、`Content-Type: text/plain; charset=UTF-8`、本文 `Internal Server Error`。例外は `console.error(err)` でログ (標準エラー + Vestigium の `error`) に出る。C++ 版では例外の型名と分類コードだけを出し、メッセージ・スタックに秘密や個人データが入り得る経路では出さない (§10.4)。

不正な要求 (Host ヘッダー欠落、`/` で始まらない要求対象、不正な Host 値): `@hono/node-server` が `400`・本文なしを返す。

### 2.9 待受

- `serve({ fetch, port: PORT })`。ホスト指定なし = 全インターフェース (`::`、IPv4 併用)。C++ も全インターフェースで待ち受ける (Portus `listen` の既定 `127.0.0.1` は使わない)。
- 待受後に次の 8 行を `console.log` (= 標準出力 + ログファイル `info`) へ出す。`${...}` は値:

  ```
  [aedilis] listening on http://localhost:${実ポート}
  [aedilis] data dir: ${DATA_DIR}
  [aedilis] database backend: postgres
  [aedilis] facilities: ${FACILITIES_PATH}
  [aedilis] cernere: ${CERNERE_BASE_URL}
  [aedilis] audience: ${AUDIENCE}
  [aedilis] admin user ids: ${ADMIN_IDS の件数}
  [aedilis] cernere project client: starting (client_id=${CERNERE_PROJECT_CLIENT_ID})
  ```

- Node の HTTP 既定: ヘッダー上限 16 KiB (超過は 431)、keep-alive 5 秒。全体の本文上限は無く、経路ごとの上限だけがある (meetings 131072、meet 8192、GPS 写真 `10*1024*1024 + 64*1024` = 10551296)。

### 2.10 停止

`SIGTERM` と `SIGINT` に一度だけ反応する (`process.once`。二度目の信号は既定動作で即終了)。処理は 1 回限り:

1. `stopMeetingOutbox()` (周期タイマー停止)
2. `glabComposite.dispose()`
3. `meetingRouter.dispose()` (scoped sessions の close と composite の dispose)
4. `cernereProjectClient.close()` (再接続タイマー停止、保留要求を `CernereProjectClient closed` で失敗させ WS を閉じる)
5. HTTP サーバーの close (新規受付を止め、処理中の要求の完了を待つ)
6. DB の close (直列キューを流し切ってからプールを閉じる)

いずれかが失敗したら `[aedilis] shutdown cleanup failed` を標準エラーに出し終了コード 1。成功時はイベントループが空になって終了コード 0 で終わる (明示の `exit` はしない)。C++ 版は Windows (HQ) で `CTRL_C_EVENT`/`CTRL_BREAK_EVENT`/`CTRL_CLOSE_EVENT` も同じ手順に繋ぐ。

---

## 3. 永続化

### 3.1 DB 窓口の API (業務層が使う形)

Node 版の業務層は次の 3 つだけを使う。C++ 版でも同じ意味の窓口を persistence に置き、業務層はこれ以外で DB に触らない。

| Node | 意味 | C++ 版 (推奨名) |
|---|---|---|
| `prepare(db, sql).all(...values)` | 全行 | `Database::all(sql, params)` |
| `prepare(db, sql).get(...values)` | `all(...)[0]` (LIMIT は足さない。全行を取得して先頭を返す) | `Database::get(sql, params)` → `std::optional<Row>` |
| `prepare(db, sql).run(...values)` | 変更行数 `{ changes }` (`rowCount ?? 0`) | `Database::run(sql, params)` → `changes` |
| `transaction(db, work)(...args)` | `work` を 1 トランザクションで実行 | `Database::transact(work)` |

### 3.2 直列化と トランザクションの規約 (PostgreSQL)

プロセスに 1 本の FIFO キュー `operations` があり、**トランザクション外の全文とすべてのトップレベル トランザクション**はこのキューに 1 件ずつ並ぶ。つまりプロセス内で DB 操作は同時に 1 つしか走らない (プール上限 4 でも同時使用は 1)。「無関係な要求が進行中のトランザクションに割り込まない」ことが仕様 ([AWS PostgreSQL runtime](../../setup/aws-postgresql-runtime.md))。C++ 版はワーカースレッドが複数でも、DB 窓口で同じ FIFO 直列化をする (公平でない `std::mutex` ではなく受付順の待ち行列)。

| 呼び出し | 文脈 | 発行する SQL の順 |
|---|---|---|
| `all` / `get` | トランザクション外 | キュー待ち → プールの任意の接続で autocommit 実行 (BEGIN なし、advisory lock なし) |
| `run` | トランザクション外 | `transact` で包む (下段) — 単発の書き込みも advisory lock を取る |
| `transact` | トップレベル | キュー待ち → 接続取得 → `BEGIN` → `SELECT pg_advisory_xact_lock(17502, 2)` → work → `COMMIT` → 接続返却 |
| 文 (`all`/`get`/`run`) | トランザクション内 | トランザクション内の文キューで直列化 → `SAVEPOINT aedilis_statement_<n>` → 文 → `RELEASE SAVEPOINT aedilis_statement_<n>`。文が失敗したら `ROLLBACK TO SAVEPOINT aedilis_statement_<n>` → `RELEASE SAVEPOINT aedilis_statement_<n>` → 分類済みエラーを投げる |
| `transact` | トランザクション内 (入れ子) | `SAVEPOINT aedilis_nested_<n>` → work → `RELEASE SAVEPOINT aedilis_nested_<n>`。work が失敗したら `ROLLBACK TO SAVEPOINT aedilis_nested_<n>` → `RELEASE SAVEPOINT aedilis_nested_<n>` → **元の例外をそのまま**投げる |

- `<n>` はトップレベル トランザクションごとに 0 から始まる 1 本のカウンタで、`aedilis_statement_` と `aedilis_nested_` で共用する (例: `aedilis_statement_0`、`aedilis_nested_1`、`aedilis_statement_2`)。
- トップレベルの失敗処理: 例外が出たら `ROLLBACK` を試み (失敗は無視)、接続を返却して投げ直す。投げる例外は、work の実行中に出たものなら**そのまま** (業務例外や既に分類済みの DB エラー)、接続取得・`BEGIN`・advisory lock・`COMMIT` で出たものなら §3.3 で分類したもの。
- PG 側の外部キーは `DEFERRABLE INITIALLY DEFERRED` (付録 A) なので、外部キー違反は文ではなく `COMMIT` で出て `SQLITE_CONSTRAINT_FOREIGNKEY` に分類される。
- advisory lock は `(17502, 2)` の 2 引数 int4 形式。データ移行 (`scripts/site/postgres-transfer.mjs`) は `(17502, 1)` を使う。lock 待ちは `statement_timeout` (10 秒) で打ち切られ `DATABASE_UNAVAILABLE` になる。
- `close()`: キューを流し切ってからプールを閉じる。

### 3.3 エラーの分類

PG のエラーは詳細 (`detail`・値・SQL) を捨て、メッセージ `Database operation failed` と次のコードだけを持つ例外にする。

| SQLSTATE | `code` |
|---|---|
| `23505` | `SQLITE_CONSTRAINT_UNIQUE` |
| `23503` | `SQLITE_CONSTRAINT_FOREIGNKEY` |
| `23514` | `SQLITE_CONSTRAINT_CHECK` |
| `23502` | `SQLITE_CONSTRAINT_NOTNULL` |
| それ以外・SQLSTATE 無し (接続断、タイムアウト `57014`、型変換失敗、`?` 変換失敗を含む) | `DATABASE_UNAVAILABLE` |

業務層は `code === 'SQLITE_CONSTRAINT_UNIQUE'` と `code.startsWith('SQLITE_CONSTRAINT')` だけを使う。C++ でも同じ文字列定数を保つ (業務側の比較を変えないため)。

### 3.4 接続設定と型

- プール: 最大 4、接続取得待ち 5000 ms、遊休切断 30000 ms、`statement_timeout` 10000 ms (接続開始パラメータ)、`application_name` `aedilis`。プールの背景エラーは `[aedilis] PostgreSQL background connection unavailable` を標準エラーへ (接続文字列は出さない)。
- 結果の型 (Node `pg` の既定 + 上書き):
  - `int8` (OID 20): 数値にする。`Number.isSafeInteger` でない (絶対値 > 2^53−1) なら `Database integer exceeds supported range` で失敗 → `DATABASE_UNAVAILABLE`。
  - `int4`/`int2`: 数値。`float8`: 数値 (`parseFloat`)。`text`: 文字列。`bool`: 真偽。`numeric`: **文字列**。`json`/`jsonb`: 解析済みオブジェクト。NULL: `null`。
  - C++ は列の型 OID と列名を結果から得て同じ表現を作る (§10.2 の Portus 不足)。
- 束縛値: Node は JS の値を文字列化して送る (数値は `String(n)`、`null` は NULL)。C++ は整数を 10 進、浮動小数を最短往復表記で送る。
- SQL のプレースホルダ: 業務層の SQL は SQLite 形式の `?` で書かれている。実行直前に `postgresParameters` (§7.3) で `$1..$n` に変換する。

### 3.5 起動時の DB 検査 (`openRuntimeDatabase` / `verifyPostgres`)

C++ 版の手順 (Node 版の PostgreSQL 分岐と同じ。SQLite 分岐は無い):

1. `AEDILIS_DB_BACKEND` を trim、空なら `sqlite` とみなす。`postgres` 以外は起動停止 (§7.1 の C++ 決定)。
2. `AEDILIS_DATABASE_URL` を URL として解釈。解釈できない・空: `AEDILIS_DATABASE_URL is required for the PostgreSQL backend`。
3. 次のすべてを満たさなければ `Ae PostgreSQL connection must use the approved local database and role`:
   - スキーム `postgres:` または `postgresql:`
   - ホスト名がちょうど `localhost`、`127.0.0.1`、`[::1]` のいずれか (WHATWG URL の非特別スキームでは大文字小文字を保存するので、`LOCALHOST` は不一致。C++ も小文字化せずに比較する)
   - パスがちょうど `/aedilis`
   - ユーザー名を `decodeURIComponent` した値がちょうど `aedilis_app`
   - ポート・パスワード・クエリは検査しない。
4. プールを作り、`verifyPostgres` を実行。失敗したらプールを閉じて例外を投げ直す (起動停止)。
5. `verifyPostgres`:
   1. `SELECT current_database() AS database, current_user AS role` (トランザクション外)。1 行目の `database` が `aedilis`、`role` が `aedilis_app` でなければ `Ae PostgreSQL database or role does not match the approved target`。
   2. `run` で次の DDL を実行する (advisory lock 付きトランザクション内)。**C++ 版の実行時に発行する唯一の DDL**:

      ```sql
      CREATE TABLE IF NOT EXISTS meeting_glab_handoff (
        meeting_id TEXT PRIMARY KEY REFERENCES meeting_poll(id), snapshot_json TEXT NOT NULL
      )
      ```

      (`meeting_poll` が無ければ `DATABASE_UNAVAILABLE` で停止。)
   3. `SELECT table_name,column_name,udt_name FROM information_schema.columns WHERE table_schema='public'` を取得し、付録 A.2 の 130 組 `(table_name, column_name, udt_name)` が**すべて存在する**ことを確かめる。1 つでも欠ければ `Ae PostgreSQL schema is incomplete; apply the approved service migration before starting`。余分な表・列、列順、NOT NULL・既定値・制約・索引は照合しない。(Node 版は SQLite のメモリ DB に現行スキーマを作り `PRAGMA table_info` を `INTEGER→int8`、`TEXT→text`、`REAL→float8` に写して照合する。C++ 版はその結果を `constexpr` 表として固定する。表名が `^[a-z_]+$` でなければ `Invalid service-owned schema identifier` — 固定表なので C++ では静的検査に置き換える。)
   4. `SELECT artifact_sha256 FROM aedilis_transfer_receipt LIMIT 1`。行が無い、または値が `^[a-f0-9]{64}$` に一致しなければ `Ae PostgreSQL data transfer receipt is missing`。表そのものが無い場合は DB エラー (`Database operation failed`) で停止する。
6. 起動後、スキーマの作成・変更 (`CREATE`/`ALTER`) はしない。空の DB を作らない。SQLite へ戻らない。

### 3.6 移行受領表 (データ移行が作る)

`scripts/site/postgres-transfer.mjs` が同じトランザクションで作る (実行時は読むだけ):

```sql
CREATE TABLE IF NOT EXISTS public.aedilis_transfer_receipt (artifact_sha256 TEXT PRIMARY KEY, imported_at TEXT NOT NULL, source_created_at TEXT NOT NULL, verification_json TEXT NOT NULL);
```

### 3.7 本領域が所有する SQL (全文)

| 文 | 用途 |
|---|---|
| `SELECT 1 AS healthy` | health |
| `SELECT current_database() AS database, current_user AS role` | 起動検査 |
| `CREATE TABLE IF NOT EXISTS meeting_glab_handoff (\n  meeting_id TEXT PRIMARY KEY REFERENCES meeting_poll(id), snapshot_json TEXT NOT NULL\n)` | 起動検査 |
| `SELECT table_name,column_name,udt_name FROM information_schema.columns WHERE table_schema='public'` | 起動検査 |
| `SELECT artifact_sha256 FROM aedilis_transfer_receipt LIMIT 1` | 起動検査 |
| `BEGIN` / `COMMIT` / `ROLLBACK` | トランザクション |
| `SELECT pg_advisory_xact_lock(17502, 2)` | トランザクション |
| `SAVEPOINT aedilis_statement_<n>` / `RELEASE SAVEPOINT aedilis_statement_<n>` / `ROLLBACK TO SAVEPOINT aedilis_statement_<n>` | 文ごと |
| `SAVEPOINT aedilis_nested_<n>` / `RELEASE SAVEPOINT aedilis_nested_<n>` / `ROLLBACK TO SAVEPOINT aedilis_nested_<n>` | 入れ子 |

正本スキーマ (全 21 表の DDL と照合表) は付録 A。

---

## 4. 外部呼び出しとバックグラウンド処理

本領域自身の外向き HTTP は無い。DB (libpq) とファイル (ログ) だけ。起動・停止で寿命を管理する周期処理は次のとおり (中身は各担当領域の仕様書)。

| 処理 | 開始 | 周期 | 停止 | 担当 |
|---|---|---|---|---|
| Cernere 公開鍵の取得 | `startAuth` で即時 1 回 | 6 時間 (`unref`) | 停止処理なし (プロセス終了で消える) | identity |
| Cernere project WS 接続 | `cernereProjectClient.start()` | 切断・失敗時に固定間隔で再接続 (`unref`) | `close()` | identity |
| 会議 outbox | `startMeetingOutbox` | `notificationIntervalMs` = 15000 ms (`unref`) | 返り値の停止関数 | meeting-scheduling |
| Vestigium 保持期間の掃除 | ログ導入時に即時 1 回 | 1 時間 (`unref`) | なし | runtime (§7.6) |
| PG プールの遊休切断 | — | 30000 ms | `close()` | runtime |

C++ 版はこれらを `EventLoop` のタイマーで持ち、§2.10 の順で止める。公開鍵の更新タイマーも停止手順に加える (Node 版は止めていないが `unref` なので終了を妨げない。C++ では明示停止しないとループが終わらない)。

---

## 5. 暗号・乱数

本領域は暗号処理を持たない。

- 移行受領の `artifact_sha256` は形式検査 (`^[a-f0-9]{64}$`、小文字 16 進 64 字) だけで、再計算しない。
- 乱数・ID 生成は無い (予約 ID 等は各領域)。
- 秘密値 (`CERNERE_PROJECT_CLIENT_SECRET`、`AEDILIS_DATABASE_URL` のパスワード) をログ・応答・例外メッセージに入れない。`client_id` は起動ログに出る (§2.9。§10.4 で扱いを決める)。

---

## 6. 環境変数

### 6.1 本領域が読むもの

| 変数 | 必須 | 既定 | 検証・扱い |
|---|---|---|---|
| `CERNERE_BASE_URL` | 必須 | — | trim 後に空なら起動停止 (C-1)。値は trim して使う |
| `AEDILIS_PUBLIC_URL` | 必須 | — | 同上。JWT の audience と meetings の公開 URL |
| `CERNERE_PROJECT_CLIENT_ID` | 必須 | — | 同上。Excubitor が起動ごとに Cernere から発行して注入 |
| `CERNERE_PROJECT_CLIENT_SECRET` | 必須 | — | 同上 |
| `AEDILIS_DB_BACKEND` | — | `sqlite` (trim 後に空なら既定) | Node: `sqlite`/`postgres` 以外は `[bootstrap] Unsupported AEDILIS_DB_BACKEND`。C++: `postgres` 以外を拒否 (§7.1) |
| `AEDILIS_DATABASE_URL` | PG 時必須 | — | trim 後に空なら `[bootstrap] Missing required environment: AEDILIS_DATABASE_URL`。内容は §3.5 |
| `AEDILIS_PORT` | — | `17502` (未設定のときだけ) | `Number(値)`。空文字は `0` (空きポート)、数値でなければ `NaN` (Node は待受で失敗)。Excubitor の topology が `AEDILIS_PORT` を注入する |
| `AEDILIS_DATA` | — | `<cwd>/data` | 空白のみは既定扱い。`resolve` で絶対化。Node は SQLite の置き場。C++ では起動ログの `data dir:` にだけ使う |
| `AEDILIS_FACILITIES` | — | `<cwd>/facilities.json` | 空白のみは既定扱い。`resolve` で絶対化。`LocalFacilitySource` に渡す |
| `AEDILIS_ADMIN_IDS` | — | 空 | `,` 区切り、各要素 trim、空要素除去、重複は集合で 1 つ |
| `AEDILIS_DEFAULT_GATEWAY_URL` | — | `null` | trim 後に空なら `null`。health でそのまま返す (形式検査なし) |
| `VESTIGIUM_LOGS_DIR` | — | `<cwd>/logs` | Vestigium: trim 後に空でなければ `path.resolve(値)`。contract-runtime: 空文字でなければ**trim も resolve もせず**そのまま |
| `AUGUR_CONTRACT_LOG_RETENTION_DAYS` | — | `7` | 未設定・空白は既定。`Number(値)` が 0 以上の整数でなければ既定 |

### 6.2 他領域が読むもの (起動時に評価され、例外で起動停止し得る)

`AEDILIS_DISCORD_HANDOFF_ENABLED`、`CONCORDIA_URL`、`AEDILIS_DISCORD_GUILD_ID`、`AEDILIS_DISCORD_ENABLED`、`AEDILIS_DISCORD_BOT_TOKEN` (`settings.json` の `discordBotTokenSecret`)、`AEDILIS_CERNERE_PUBLIC_URL`、`AEDILIS_GOOGLE_CLIENT_ID`、`AEDILIS_GOOGLE_CLIENT_SECRET` (meetings)、`AEDILIS_MEET_GLAB_REDIRECT_URIS` / `AEDILIS_MEET_EXTERNAL_REDIRECT_URIS` (meet)。要求時に読むもの: `GLAB_AEDILIS_CONTEXT_SECRET` (glab / booking-access)、`MEMORIA_WEBHOOK_URL`、`CHECKIN_MIN_ASSURANCE`、`CHECKIN_PASSKEY_STREAK_WARN` (checkin)。

### 6.3 注入されるが読まないもの

Excubitor は `CORPUS_ADMIN_IDS` (launch credential と同時)、`AEDILIS_URL`/`AEDILIS_BASE_URL` (provides)、他サービスの `<CODE>_URL`/`<CODE>_PORT` を注入する。Aedilis はこれらを読まない。C++ 版も読まない。

### 6.4 規則

- 秘密は Excubitor が注入した env からだけ読む。`.env` を読まない (Portus `load_env` を呼ばない)。
- 「未設定」と「空文字」を区別する必要がある (`AEDILIS_PORT`)。

---

## 7. 純粋関数と不変条件

### 7.1 必須 env 検査 (`assertRequiredEnv`、C-1)

入力: env の写し (読み取りのみ。変更しない)。

1. `REQUIRED_KEYS = ['CERNERE_BASE_URL', 'AEDILIS_PUBLIC_URL', 'CERNERE_PROJECT_CLIENT_ID', 'CERNERE_PROJECT_CLIENT_SECRET']` の順に、値が未設定または trim 後に空のものを集める。
2. 1 件以上あれば `[bootstrap] Missing required environment: ` + 名前を `, ` で連結した文字列で失敗 (値は含めない)。
3. `backend = AEDILIS_DB_BACKEND.trim() || 'sqlite'`。`sqlite`/`postgres` 以外は `[bootstrap] Unsupported AEDILIS_DB_BACKEND`。
4. `postgres` で `AEDILIS_DATABASE_URL` が未設定・空白なら `[bootstrap] Missing required environment: AEDILIS_DATABASE_URL`。
5. `AEDILIS_ADMIN_IDS` は任意。旧資格情報 (`INFISICAL_CLIENT_ID` 等) は代わりにならない。

C++ 版の決定 (推奨): 1–2 を `assert_required_env` (C-1 の対象、既存テストをそのまま再現)、3–4 を `assert_database_env` に分け、この順で呼ぶ。`assert_database_env` は `postgres` 以外 (未設定 = `sqlite` を含む) を既存文言 `[bootstrap] Unsupported AEDILIS_DB_BACKEND` で拒否する。どちらの失敗も DB・HTTP・外部通信の開始前に、文言だけを標準エラーへ出して終了コード 1。

### 7.2 DB 接続文字列の検査

§3.5 手順 2–3 を `validate_database_url(std::string_view) -> result` として純粋関数にする。不正な `%` 列で `decodeURIComponent` が失敗した場合、Node 版は `URI malformed` の未捕捉例外で起動停止する。C++ 版は同じく起動停止とし、文言は `Ae PostgreSQL connection must use the approved local database and role` に寄せる (要決定。秘密を含む URL 断片は出さない)。

### 7.3 `postgresParameters(sql)` (`?` → `$n`)

1 文字ずつ走査し:

- `'` または `"` で始まる区間: 同じ引用符で閉じるまでそのまま写す。同じ引用符が 2 つ続くものはエスケープとして写して続行。閉じなければ `Invalid SQL literal`。
- `--`: 行末 (`\n` の手前) までそのまま写し、`\n` があればそれも写す。
- `/*`: 次の `*/` までそのまま写す (入れ子なし)。閉じなければ `Invalid SQL comment`。
- それ以外の `?`: `$` + 1 始まりの通し番号。
- その他の文字: そのまま。

扱わないもの (現行 SQL に存在しない): ドル引用 `$$`、`E'...'` のバックスラッシュエスケープ、jsonb の `?` 演算子。C++ 版は SQL を `$n` で直接書いてもよいが、Node 版の SQL 文字列を移す段階 (4〜8) の突合のためにこの関数を同じ挙動で持つ。

### 7.4 `filterAsync(items, predicate)`

全要素について述語を評価し (Node は並行に開始するが DB が直列なので結果は逐次と同じ)、述語の結果が厳密に `true` の要素だけを元の順で返す。どれかの述語が例外なら全体が最初の例外で失敗する。C++: `filter_visible(items, pred)`、逐次評価、例外はそのまま伝播。

### 7.5 notFound の分岐

`is_api_path(raw_path) = raw_path.starts_with("/api/")` (復号前)。真なら JSON 404、偽なら `302 /`。

### 7.6 ログ (Vestigium 互換)

C++ 版は Vestigium を Portus の構造化ログで置き換えるが、ファイルの置き場所と 1 行の形式は現行と同じにする (Excubitor の file-tail と Concordia の reader が読む)。

- 置き場所: `<logsDir>/ae/<YYYY-MM-DD>.jsonl`。`logsDir` は §6.1 の `VESTIGIUM_LOGS_DIR` 規則。日付は**UTC**。ファイルは追記 (`a`)、UTF-8。UTC の日付が変わった最初の書き込みで新しいファイルへ切り替える。`ae` は `^[a-z0-9][a-z0-9_-]{0,63}$` を満たすサービスコード。
- 1 行: `JSON.stringify` + `\n`。キー順 `ts`、`level`、`service`、`channel`、`msg`、`pid`、(`ctx`)。`ctx` は値が無ければキーごと省く (標準出力の取り込みでは常に無い)。

  ```json
  {"ts":1765328523456,"level":"info","service":"ae","channel":"app","msg":"[aedilis] listening on http://localhost:17502","pid":12345}
  ```

  - `ts`: エポックミリ秒 (整数)。
  - `level`: `trace`/`debug`/`info`/`warn`/`error`/`fatal` のいずれか。
  - `channel`: `console.warn`/`console.error` 由来は `stderr`、`console.log`/`info`/`debug`/`trace` 由来は `app`。
  - レベル対応: `log`→`info`、`info`→`info`、`warn`→`warn`、`error`→`error`、`debug`→`debug`、`trace`→`trace`。
  - `msg`: 引数が文字列 1 つならそのまま。複数引数は文字列以外を `util.inspect(depth 4, breakLength 200)` 相当で文字列化して空白で連結。UTF-8 で 65536 バイトを超える場合は先頭 65504 バイト (UTF-8 の途中で切れた文字は U+FFFD) + `…(truncated <元のバイト数−65504>)`。
  - `pid`: プロセス ID。
- 二重出力: ファイルに書いたうえで、元の標準出力 (`app`) / 標準エラー (`stderr`) にも同じ文字列を出す。
- 書き込み失敗は投げない (`[vestigium] write failed: <理由>` を標準エラーへ出して続行)。
- 保持期間: 14 日。起動時に 1 回、以後 1 時間ごと。`<logsDir>` 直下の**全サブディレクトリ**を対象に、名前が `^(\d{4})-(\d{2})-(\d{2})\.jsonl(\.gz)?$` のファイルのうち、当日 (UTC) 始まりのものを残し、日付 < (UTC 当日 0 時 − 14 日) のものを削除する。C++ 版は `ae/` だけを対象にする (他サービスのログを消さない。§10.4)。
- ログに秘密値 (トークン、接続文字列、写真、本文の生データ) を入れない。

### 7.7 Augur 契約の観測記録 (`contracts.jsonl`)

C++ 版は Actio `cpp/include/augur/contract_runtime.hpp` と同じ形を使う。書式:

- 置き場所: `<VESTIGIUM_LOGS_DIR または <cwd>/logs>/contracts.jsonl` (ディレクトリが無ければ作る)。
- 1 行: `{"time":"<書込時刻 ISO>","msg":"<種別>","ctx":{"contract":"C-6","id":"418fa5f1","where":"server/meetings/scoped-sessions.ts:98","observed_at":"<呼出時刻 ISO>","phase":"ok"}}` + `\n`。ISO は `YYYY-MM-DDTHH:mm:ss.sssZ` (UTC)。
  - `msg`/`phase`/`reason`: 成功 `contract observed` + `phase:"ok"` (reason なし)。違反 `contract violated` + `phase:"pre"|"post"` + `reason` (述語が返した文字列、真偽 false なら `predicate failed`)。述語の例外 `contract predicate threw` + `phase` + `reason:"pre predicate threw"|"post predicate threw"`。`ctx` のキー順は `contract`、`id`、`where`、`observed_at`、`phase`、`reason`。
  - 事前条件違反があったときは成功行を書かない。引数と結果は記録しない。
- 日次退避: 日付境界は **JST (UTC+9)**。プロセスごと・日ごとに最初の書き込みで、アクティブファイルの mtime の JST 日付が今日より前なら `archive/.contracts-<日>.<pid>.<ms>.part` へ rename (他プロセスが先に動かしたら ENOENT で無視)、`archive/contracts-<日>.jsonl` へハードリンク (既にあれば内容を追記)、`.part` を削除。その後 `archive/` 内で `^\.?contracts-(\d{4}-\d{2}-\d{2})(?:\..*)?\.(?:jsonl|part)$` に一致し日付 < (今日 − 保持日数) のものを削除。ENOENT 以外の失敗は次の書き込みで再試行。
- いかなる失敗も観測対象の処理を変えない (握りつぶす)。

### 7.8 不変条件 (まとめ)

- 必須 env が欠けたら DB・HTTP・外部通信を始めない。
- PG 起動検査に失敗したら待ち受けない。実行時の DDL は `meeting_glab_handoff` の `CREATE TABLE IF NOT EXISTS` だけ。
- プロセス内の DB 操作は受付順に 1 つずつ。書き込みは必ず `pg_advisory_xact_lock(17502, 2)` の下で行う。
- DB エラーは分類コードと固定メッセージだけを外へ出す。
- OPTIONS は常に 204 (CORS)。全応答に `Access-Control-Allow-Origin: *`。C++ は表にあるパスだけ 204 ([D-3](stage0-portus.md))。
- `/api/` 配下の未定義経路は JSON 404、それ以外は `/` への 302。C++ は 302 の代わりに 404 (D-3)。

---

## 8. Augur 契約

`augur.contracts.json` のうち本領域に関わるもの:

| ID | 基準 (原文) | 対象 | 述語モジュール | Node 版の実行時観測 |
|---|---|---|---|---|
| C-1 | `C-1 assertRequiredEnv(env): 必須4変数が非空なら成功し、不足時は変数名のみのエラーで停止する。管理者IDは任意` | `server/lib/env-bootstrap.ts` の `assertRequiredEnv` | `contracts/startup-env.contract.ts` | **なし** (`augur.inject.json` の対象は `server/meetings/scoped-sessions.ts` だけ。C-1 はテストでのみ評価) |

C-1 の述語 (C++ へ移す):

- `post(_, env)`: 4 変数すべてが trim 後に空でなければ `true`。
- `postThrow(error, env)`: 欠落変数の一覧が 1 件以上あり、かつ `error` のメッセージがちょうど `[bootstrap] Missing required environment: ` + 欠落名を `, ` で連結したもの、のときだけ `true`。

C++ 版: `assert_required_env` を述語付きで観測する (成功時は `contracts.jsonl` へ `contract observed`)。失敗時はプロセスが止まるため、失敗の観測は CTest で行う。`assert_database_env` は C-1 の対象外 (C-1 の `postThrow` は 4 変数が揃っている場合に常に `false` を返すため、対象に含めると誤った違反になる)。

本領域は C-5・C-6 (meetings) の記録基盤 (§7.7) も提供する。C-2〜C-4 (checkin) は Node 版では実行時観測されていない。

---

## 9. 既存テストが固定している振る舞い (CTest に移すもの)

### 9.1 `test/env-bootstrap.test.ts` (C-1)

完全な env: `CERNERE_BASE_URL='https://cernere.example'`、`AEDILIS_PUBLIC_URL='https://aedilis.example'`、`CERNERE_PROJECT_CLIENT_ID='test-client'`、`CERNERE_PROJECT_CLIENT_SECRET='test-secret'`。

1. 完全な env (管理者 ID なし、凍結) → 例外なし。`post(undefined, env) === true`。env は変わらない。
2. 各キー × 値 {未設定, `''`, `' \t\n'`} → `[bootstrap] Missing required environment: <KEY>` で失敗。`postThrow(Error(同文), env) === true`。(12 ケース)
3. `{ CERNERE_PROJECT_CLIENT_SECRET: 'private-test-value' }` だけ → `[bootstrap] Missing required environment: CERNERE_BASE_URL, AEDILIS_PUBLIC_URL, CERNERE_PROJECT_CLIENT_ID`。
4. `{ INFISICAL_CLIENT_ID: 'legacy', INFISICAL_CLIENT_SECRET: 'legacy' }` → `Missing required environment:` を含む失敗。
5. `post(undefined, {}) === false`、`postThrow(Error('unexpected failure'), complete) === false`、`postThrow(Error('private-test-value'), {}) === false`。

C++ では 1 を `assert_required_env` に対して再現する (§7.1 の分割により `AEDILIS_DB_BACKEND` 無しでも通る)。

### 9.2 `test/async-database.test.ts`

トランザクション (Node は SQLite で検証。C++ は PG 窓口に対して同じ意味を検証する):

1. `fixture(id TEXT PRIMARY KEY, value TEXT NOT NULL)`。トランザクション内で `('first','committed')` を挿入して await で止めている間に発行した無関係な `SELECT value FROM fixture` は完了しない。トランザクション完了後に `[{ value: 'committed' }]` を返す。
2. 挿入後に await を挟んで業務例外 `domain rejection` → 例外がそのまま出る。表は空。その後の挿入 `('second','retained')` は成功し `SELECT id` は `[{ id: 'second' }]`。
3. 外側で `('outer','retained')`、入れ子で `('nested','rolled back')` 後に `nested rejection` → 入れ子の例外は外へ出るが外側は続行。結果 `[{ id: 'outer' }]`。

`postgresParameters`:

4. 入力 ``SELECT '?' AS "?", 'it''s ?' WHERE id=? -- ?\n AND name=? /* ? */`` → ``SELECT '?' AS "?", 'it''s ?' WHERE id=$1 -- ?\n AND name=$2 /* ? */``。
5. ``SELECT 'unterminated ?`` → `Invalid SQL literal`。

起動検査:

6. `{ AEDILIS_DB_BACKEND: 'postgres' }` (URL なし) → `AEDILIS_DATABASE_URL` を含む失敗。
7. `{ AEDILIS_DB_BACKEND: 'invalid' }` → `Unsupported` を含む失敗。
8. `{ AEDILIS_DB_BACKEND: 'postgres', AEDILIS_DATABASE_URL: 'postgresql://other@127.0.0.1/cernere' }` → `approved local database` を含む失敗 (接続前)。

### 9.3 `test/postgres-database.test.ts` (PG 接続層をモックした手順検証)

1. トランザクション内で `INSERT INTO fixture VALUES (?)` ('first') → await → `SELECT value FROM fixture WHERE id=?` ('first')。接続取得はちょうど 1 回、プール直の問い合わせは 0 回。発行列に `SELECT pg_advisory_xact_lock(17502, 2)` と `INSERT INTO fixture VALUES ($1)` を含み、最後の 2 つが `COMMIT`、接続返却。
2. INSERT が SQLSTATE `23505` (detail に `private row values`、message `private user data`) で失敗 → 例外は `{ code: 'SQLITE_CONSTRAINT_UNIQUE', message: 'Database operation failed' }`。発行列に `ROLLBACK TO SAVEPOINT aedilis_statement_` で始まるものがあり、続く `SELECT value FROM fixture` は `{ value: 'retained' }`。`COMMIT` を含み、どの記録にも `private` を含まない。
3. 挿入後に業務例外 `domain rejection` → そのまま出る。最後の 2 つが `ROLLBACK`、接続返却。`COMMIT` を含まない。

### 9.4 `test/postgres-meeting-response.test.ts` (meetings 所有、PG 境界)

PG では回答一覧の SQL に `rowid` を含めない (含めると SQLSTATE `42703`)。SQL は `FROM meeting_response WHERE meeting_id = $1` を含み、`existing-meeting` で 2 行 (`answer-one`、`answer-two`) をそのまま返し、別の会議では `[]`。

### 9.5 `test/meeting-pages.test.ts`

`id = '7395f8d0-a6b6-4c44-808b-24e3073dc777'`。

1. `GET /meeting/<id>` → `200`、`referrer-policy: no-referrer`、本文に `response-default-online` と `/meetings.js?v=20260924-calendar-2` を含む (`public/meetings.html` の内容)。
2. `/meetings.js`、`/meetings.css`、`/meetings-controls.css` (各 `?v=20260924-calendar-2`) → `200`、`cache-control: no-store` (ヘッダーは外側の静的配信の応答にも付く)。
3. `/meetings?meeting=<id>`、`/meetings.html?meeting=<id>`、`/meetings/?meeting=<id>`、`/meeting/<id>/` → いずれも `308`、`location: /meeting/<id>`。
4. `GET /meeting/not-an-id` → `404`。`GET /meetings?meeting=https://example.com` → `404`。

### 9.6 `test/routes.test.ts`

未認証 401 の検査は各領域。本領域に関わるのは `GET /api/nonexistent` → `404` (テスト用アプリは index.ts の notFound を持たないので状態だけを固定。本番の本文は `{"error":"not_found"}`)。

### 9.7 `test/setup-logging.test.mjs` (setup)

1. submodule を deinit した冷えた checkout で `prepareLoggingSubmodule` を 2 回 → 固定 commit の内容 (`package.json` の `name` が `fixture`) が出て、`git status --porcelain` は空。
2. 追跡ファイルを編集済み → `modified tracked files` で失敗し、編集は残る。
3. 別 commit に進んだ submodule → `pinned commit` で失敗し、HEAD は動かない。
4. 段階が例外 `private-credential-value` で失敗 → 例外は伝播。`.local/aedilis-setup.jsonl` に秘密は無く、`outcome` は `['started', 'failed']`。

### 9.8 `test/data-transfer.test.mjs` (移行ツール。C++ 化しないが正本スキーマの写像を固定)

`INTEGER` の 64 ビット値は文字列 `'9223372036854775806'` で保持、`ON DELETE CASCADE` を保持、`UNIQUE(meeting_id,owner_id)` は一意索引になる、CHECK `online_allowed IN (0,1)` を保持、`json_valid(online_json)` は `(online_json::jsonb IS NOT NULL)` に写す、未知の述語は `unsupported_predicate`、`meet_oauth_state` に行があれば `site_credentials_require_separate_migration`、生成 SQL は `BEGIN;` で始まり対象検査 (`target_not_empty`、`current_database() <> 'aedilis'`) が `CREATE TABLE` より前、`EXCEPT ALL` が表数 × 2、`SET CONSTRAINTS ALL IMMEDIATE` → 受領挿入 → `COMMIT;` → `SELECT json_build_object` の順。

### 9.9 テストが無い振る舞い (C++ で新たに CTest を足す)

`/api/health` の 200/503 本文、マニフェストのバイト一致 (付録 B)、OPTIONS 204 とヘッダー、全応答の `Access-Control-Allow-Origin`、notFound の JSON 404 / 302、末尾スラッシュの厳密一致、静的配信 (Content-Type、`Last-Modified`、HEAD、Range 206/416、`..`・`//`・`\` の拒否、`/checkin.*` の `no-store`)、§3.5 の各失敗文言、Vestigium 行の形式と UTF-8 切り詰め、`contracts.jsonl` の行形式と JST 退避。

---

## 10. C++ 移植メモ

### 10.1 使う Portus / Lorica の部品

- Portus: `HttpServer`・`RouteDef`・`Reply`・`EventLoop` (経路と待受)、`Json` (挿入順を保つ)、`log.hpp` (下記の追加後)、`db.hpp` + Actio から移す PG 接続層、`env.hpp` (下記の追加後)。
- Lorica: 全ターゲットに `lorica_harden_target_tree`。上限値 (`max_header_bytes` 16384、静的ファイルの最大サイズ、ログ 1 行 65536、本文上限) は `constexpr`。要求ごとに `lorica::input_budget`。範囲は `lorica::byte_view`、長さ計算は `lorica::checked_add`/`checked_multiply`。
- Augur: Actio `cpp/include/augur/contract_runtime.hpp` と同じ形 (§7.7)。

### 10.2 Portus の不足 (具体)

1. `http.hpp`/`src/http/server.cpp:333`: 経路が一致しないと `text("not found.", 404)` を**ミドルウェアを通さずに**返す。Aedilis は (a) 全応答への CORS ヘッダー、(b) `/api/` の JSON 404 と他の `302 /`、(c) 静的配信への引き継ぎが要る。`HttpServerOptions` に「未一致時の処理 (ミドルウェアを通す)」を足す。
2. 同上: OPTIONS の事前応答をパスを問わず返す手段が無い (ミドルウェアは一致後にしか走らない)。経路照合前に走るミドルウェア、または未一致時処理で OPTIONS を扱えるようにする。
3. `src/http/router.cpp` `split_path`: 空セグメントを捨てるため `/meeting/{id}` と `/meeting/{id}/`、`/meetings` と `/meetings/`、`/api/health` と `/api/health/`、`//api//health` が同じ経路に一致する。厳密一致 (末尾スラッシュ・空セグメントを区別) の指定を足す。
4. `Router::match` はメソッドの完全一致のみで、HEAD が GET 経路に一致しない (`respond()` の `head_only` は使われない)。HEAD → GET の引き当てを足す。
5. ワイルドカード / 前方一致の経路が無い (`/meeting/*` のヘッダー付与、`/*` の静的配信)。
6. 静的配信が無い (設計で `http.hpp` に追加予定)。§2.7 の仕様 (root 閉じ込め、`.`/`..`/`//`/`\` 拒否、シンボリックリンク拒否、サイズ上限、MIME 表、`Last-Modified`、`Content-Length`、Range 206/416、HEAD、ディレクトリ → `index.html`) を満たす API にする。
7. `src/http/reply.cpp`: `json()` は `application/json; charset=utf-8`、`text()` は `text/plain; charset=utf-8`。Node 版は `application/json` と `text/plain; charset=UTF-8`。ヘッダー値を明示指定できる (既定を上書きできる) 形にするか、Aedilis 側で `Reply(status, body, headers)` を直接組む。
8. `HttpServer::listen(port, host = "127.0.0.1")`: 全インターフェース (`::` + IPv4) での待受に対応しているか確認が要る。
9. `HttpServerOptions::max_body_bytes` (既定 1 MiB) は全経路共通で、本文を読み切ってからハンドラへ渡す。Aedilis は経路別の上限と経路別の 413 本文 (`{"error":"入力が大きすぎます"}`、`{"error":"photo_invalid"}`、meet の既定) が要る。全体上限は最大の 10551296 以上にし、経路別上限を `RouteDef::meta` で宣言して本文受信中に打ち切れるようにする。
10. `src/core/json.cpp`: (a) `\b`・`\f` を `\u0008`・`\u000c` で出し、0x7F を `\u007f` にする (JS は `\b`・`\f`、0x7F は生)。(b) 整数でない数を `%.17g` で出す (`0.1` → `0.10000000000000001`、JS は `0.1`)。JS の `Number.prototype.toString` と同じ最短往復表記 + 指数表記規則 (1e21 以上、1e-7 未満) が要る。float8 列 (`gps_checkin_photo.distance_m` 等) の応答で差が出る。
11. `log.hpp`: `DailyFileSink` は `<dir>/<prefix>-YYYY-MM-DD.log` に `{"time","level","scope","msg",...}` を書き、Vestigium (`<logsDir>/ae/YYYY-MM-DD.jsonl`、`{"ts","level","service","channel","msg","pid"}`、UTC 日付、`trace`/`fatal` 段階、64 KiB 切り詰め、保持掃除) と互換が無い。Vestigium 互換 sink を足す。
12. `env.hpp`: `get_env` は未設定と空文字を区別できない。`std::optional<std::string>` を返す取得関数を足す。
13. `url.hpp` `parse_url`: ホストを小文字化し IPv6 の `[]` を外すため、§3.5 の比較 (WHATWG 非特別スキームの大文字保存、`[::1]` との一致、ユーザー名の `decodeURIComponent`、パス完全一致) に使えない。DB URL 用の厳密な解析を Aedilis 側に持つか、Portus に非特別スキームの解析を足す。
14. `db.hpp` + 移設する Actio PG 層: (a) Actio `postgres_connection.cpp` は拒否された文をすべて `std::runtime_error("PostgreSQL statement rejected")` にして SQLSTATE を捨てる。SQLSTATE (少なくとも `23505`/`23503`/`23514`/`23502`) を持つ例外型が要る。(b) `DbRow` は文字列だけで列名・型 OID を持たない。`SELECT *` の結果をそのまま JSON にする経路があるため `PQfname`/`PQftype` を結果に含める。(c) `application_name=aedilis` の接続パラメータ。(d) プール方針 (容量 4、取得 5 s、遊休 30 s、文 10 s) を Aedilis から指定できること。(e) `db_max_rows = 1024` と `max_rows` 超過時の例外: Node 版は行数無制限 (予約・出席の一覧は履歴が増えると 1024 を超え得る)。経路ごとの上限か分割取得の方針が要る。`db_max_params = 64` も同様に確認する。(f) SAVEPOINT は通常の `query` で発行できるが、失敗後 (`PQTRANS_INERROR`) に `ROLLBACK TO SAVEPOINT` を通す動作を CTest で固定する。
15. プロセス内の受付順直列化 (§3.2) は Aedilis 固有として `cpp/src/persistence/` に置く (Portus には足さない)。トランザクション文脈は暗黙の thread_local ではなく、明示の文脈オブジェクトで渡す (業務層がトランザクション内で別スレッドに処理を投げても入れ子判定が崩れないように)。
16. Augur C++ 実行時: Portus は `src/paging/augur/contract_runtime.hpp` を非公開で持つだけ。Actio `cpp/include/augur` を写すか、Portus の公開ヘッダーにする。
17. 信号処理: `SIGTERM`/`SIGINT`、Windows のコンソール制御イベントを `EventLoop` に渡す部品が Portus にあるか確認が要る (無ければ Aedilis 側に置く)。

### 10.3 外部入力の境界 (Lorica)

| 入力 | 扱い |
|---|---|
| 要求行・ヘッダー | Portus の 16 KiB 上限 (431)。追加の上限は不要 |
| パス (静的配信・会議ページ・notFound) | `byte_view` で範囲を表し、復号後の長さを `checked_add` で計算。`%` 復号は 1 回 (下の決定事項)、復号失敗は「次へ進む」(§2.7) |
| クエリ `meeting` | 最初の出現だけを `input_budget` で長さを課して復号。UUID 判定は 36 バイト固定なので、それを超えたら判定前に不一致 |
| `Access-Control-Request-Headers` | `,` 分割の要素数を `input_budget` の elements で制限 (ヘッダー上限内で十分だが、分割で確保する前に consume) |
| 静的ファイル | サイズ上限を `constexpr` で置き、`stat` の大きさが上限を超えたら 404 扱い (Node 版は無制限。現行ファイルは数百 KiB 以下)。Range の `start`/`end` は `checked_subtract`/`checked_add` で計算 |
| env 値 | `AEDILIS_ADMIN_IDS` の分割要素数、`AEDILIS_DATABASE_URL` の長さを `input_budget` で制限。値をログに出さない |
| DB 結果 | 移設する PG 層の `byte_view`/`input_budget` (列・行・バイト上限) をそのまま使う |
| ログ 1 行 | 65536 バイト切り詰めを `checked_size` で計算。UTF-8 境界で切れた文字は U+FFFD |

### 10.4 リスク・未決事項

1. **`AEDILIS_DB_BACKEND` 未設定の扱い**: Node 版は未設定 = `sqlite`。C++ 版は未設定も `[bootstrap] Unsupported AEDILIS_DB_BACKEND` で拒否する案 (§7.1)。切り替え時 (段階 9b) に catalog の `env:` へ `AEDILIS_DB_BACKEND: postgres` を明記する必要がある。HQ は現在 SQLite (catalog に指定なし)、AWS は site override で `postgres`。
2. **AWS PG の実スキーマ**: 2026-10-13 の移行時点で 18 表 ([AWS PostgreSQL runtime](../../setup/aws-postgresql-runtime.md))。現行の照合は 21 表 130 列。`meeting_glab_handoff` は起動時に作られるが、`meet_group_organizer`・`meet_external_space`・`meeting_discord_respondent` などがその後の追加なら、Node 版・C++ 版とも起動検査に失敗する。実 DB の照合 (読み取りのみ) を人間の許可を得て段階 2 の前に行う。
3. **新規拠点の PG 初期化手段**: PG の表は SQLite からの移行ツールでしか作られない。段階 10 で SQLite 移行元スクリプトを消すと、新規拠点で PG を作る手順が無くなる。付録 A.3 の DDL と受領の作り方を、承認済みの追加移行として別途用意する必要がある。
4. **直列化の崩れ**: C++ のワーカー 4 本が DB に並行に触ると、Node 版の「進行中トランザクションに無関係な要求が入らない」性質が変わる (PG の隔離で読み取り結果は大きく変わらないが、順序と advisory lock の待ちが変わる)。§3.2 の FIFO 直列化を必須とする。
5. **静的配信の公開範囲**: Node 版は `public/src/*.ts` (`video/mp2t`) と `*.js.map` も返し、OPTIONS 以外の全メソッドで 200 を返す。設計の「表に書いた経路だけを到達可能」と矛盾する。推奨: GET/HEAD のみ、`public/` 直下の版管理済みファイル + esbuild 生成物 (+ `.map`) に限定し、`src/` を返さない。互換の差として記録する。
6. **二重復号**: Node 版は静的配信でパスを実質 2 回復号する。推奨: 1 回だけ厳密に復号し、`%25` を含む要求は Node 版と結果が変わり得ることを記録する。
7. **全体の本文上限**: Node 版は経路別上限の無い経路で本文無制限。C++ 版は全体上限 10551296 を課すため、それを超える本文は経路にかかわらず 413 になる (挙動差だが受け入れ側に安全な差)。
8. **health の `port`**: 設定値を返す。C++ も設定値 (実待受ポートではない) を返す。
9. **`client_id` の起動ログ**: Node 版は `[aedilis] cernere project client: starting (client_id=...)` を出す。秘密ではないが起動単位の資格情報の識別子。推奨: 行は残し、値は出す (互換)。設計の「トークンを診断に出さない」と抵触するなら `client_id=<redacted>` に変える (要判断)。
10. **既定エラー処理のログ**: Node 版は `console.error(err)` で例外全体 (スタック付き) をログに出す。C++ 版は型名と分類コードのみ。
11. **Vestigium 掃除の範囲**: Node 版は `logsDir` の全サブディレクトリ (他サービスのログ) も 14 日で消す。C++ 版は `ae/` のみに限る (他サービスの保持期間は各サービスの責務)。
12. **Windows の停止**: Excubitor は Windows で Job 外の窓無しコンソールで起動する。C++ 版はコンソール制御イベントで §2.10 を行い、未処理の outbox と処理中要求の完了を待つ (切り替え条件)。
13. **`meeting_glab_handoff` の DDL**: 起動ごとに発行するため `aedilis_app` に `public` スキーマの CREATE 権限が要る (表が既にあっても権限検査が先)。移行で作った所有者なので現状は満たす。
14. **`/meeting` 自体へのヘッダー**: Hono の `/meeting/*` は `/meeting` にも一致するとみなしているが、Hono の版で差があり得る。`/meeting` は 302 `/` になるだけなので影響は小さい。C++ は `/meeting` にもヘッダーを付ける。
15. **setup の変更 (段階 9b)**: `setup.mjs` の段階名 (`logging-checkout`、`logging-install`、`logging-build`、`logging-prune`、`application-install`、`application-build`、`application-prune`) と診断 `.local/aedilis-setup.jsonl` (`{"at":"<ISO>","stage":"<名>","outcome":"started|succeeded|failed"}`、ディレクトリ 0700、ファイル 0600 追記、env 値・子出力を書かない) は保つ。C++ ビルド段階 (例 `native-configure`、`native-build`) を追加し、画面ビルドは `npm ci --include=dev` → `npm run build:web` → `npm prune --omit=dev` を残す。Vestigium submodule は Node 版を消す段階 10 まで残す。
16. **catalog (段階 9b)**: `runtime: node`、`command: node dist/server/bootstrap.js`、`build_command: node scripts/site/setup.mjs` を C++ 版へ変える。`port: 17502`、`health: { type: tcp, interval_sec: 30 }`、`required_env: [CERNERE_BASE_URL]`、`provides`、`requires_secret`、`cernere_launch_credentials: { target_project: aedilis }`、`depends_on: [cernere, concordia]`、`autostart: false`、`allow_hot_reload: false`、`env:` (`AEDILIS_PUBLIC_URL: https://ae.ai-run-do.com`、`AEDILIS_CERNERE_PUBLIC_URL: https://cr.ai-run-do.com`、`AEDILIS_MEET_GLAB_REDIRECT_URIS: http://localhost:5187/api/x/facility/meet/oauth/callback,https://glab.ai-run-do.com/api/x/facility/meet/oauth/callback`、`AEDILIS_DISCORD_HANDOFF_ENABLED: "true"`、`AEDILIS_DISCORD_GUILD_ID: "1136199339417534606"`) は維持する。`excubitor.bootstrap.json` (`{"version":1,"service":"aedilis","setup":"scripts/site/setup.mjs","data":{"export":"scripts/site/export-data.mjs","import":"scripts/site/import-data.mjs"}}`) は変えない。
17. **package.json**: 段階 10 で `dependencies` (`@hono/node-server`、`@ludiars/vestigium`、`better-sqlite3`、`hono`、`paseto`、`pg`) を外し、画面ビルド用 (`esbuild`、`typescript`、`@simplewebauthn/browser`) だけを残す。`version` `0.2.0` とマニフェストの `version` は別管理 (health はマニフェストの値)。

### 10.5 推奨するファイル配置 (SRP)

`cpp/src/runtime/`: `env_bootstrap.{hpp,cpp}` (§7.1)、`database_url.{hpp,cpp}` (§7.2)、`startup.{hpp,cpp}` (§2.1 の順序)、`shutdown.{hpp,cpp}` (§2.10)、`cors.{hpp,cpp}`、`health_route.{hpp,cpp}`、`corpus_manifest.{hpp,cpp}` (付録 B の定数)、`meeting_pages.{hpp,cpp}`、`static_files.{hpp,cpp}` (Portus 追加後は薄い設定のみ)、`not_found.{hpp,cpp}`、`vestigium_sink.{hpp,cpp}` (Portus 追加前の暫定)。

`cpp/src/persistence/`: `sql_parameters.{hpp,cpp}` (§7.3)、`database.{hpp,cpp}` (§3.1–3.2 の窓口と直列キュー)、`db_error.{hpp,cpp}` (§3.3)、`value_codec.{hpp,cpp}` (§3.4 の型)、`schema_reference.{hpp,cpp}` (付録 A.2 の照合表)、`postgres_verify.{hpp,cpp}` (§3.5)。

`cpp/tests/` に上記と対の CTest を置く (§9)。

---

## 付録 A. 正本 PostgreSQL スキーマ

出典: `server/db.ts` (`openDb`)、`server/meetings/schema.ts` (`migrateMeetings`)、`server/meetings/discord-respondent.ts` (`migrateDiscordRespondents`)、`server/meetings/glab-handoff-state.ts` (`GLAB_HANDOFF_SCHEMA`)、`server/meet/schema.ts` (`migrateMeet`)、`server/booking-access/policy.ts` (`ensureBookingAccessSchema`)。チェックイン表 (`gateway_registry`、`attendance`、`checkin_event_summary`、`gps_checkin_photo`) は `server/db.ts` にある。型の写像は `verifyPostgres` と移行ツールで共通: `INTEGER` → `BIGINT` (udt `int8`)、`TEXT` → `TEXT` (udt `text`)、`REAL` → `DOUBLE PRECISION` (udt `float8`)。

### A.1 表と列 (新規作成時の列順)

`PK` = 主キー、`NN` = NOT NULL、`FK` = 外部キー (PG では `ON UPDATE NO ACTION DEFERRABLE INITIALLY DEFERRED`)。

| 表 | 列 (型 udt, 制約, 既定) |
|---|---|
| `facility_cache` | `facility_id` text PK; `display_name` text NN; `source` text NN; `allow_overlap` int8 NN DEFAULT 0; `raw_json` text NN; `fetched_at` int8 NN |
| `reservation` | `id` text PK; `facility_id` text NN; `owner_user_id` text NN; `start_at` int8 NN; `end_at` int8 NN; `purpose` text NN DEFAULT ''; `state` text NN DEFAULT 'confirmed'; `created_at` int8 NN; `updated_at` int8 NN |
| `user_display_cache` | `user_id` text PK; `name` text NN; `updated_at` int8 NN |
| `gateway_registry` | `lan_id` text PK; `public_key_pem` text NN; `facility_id` text NN; `label` text NN DEFAULT ''; `token_hash` text NN DEFAULT ''; `created_at` int8 NN |
| `attendance` | `id` text PK; `user_id` text NN; `facility_id` text NN; `lan_id` text NN; `checked_in_at` int8 NN; `reservation_id` text; `nonce` text NN; `method` text NN DEFAULT 'passkey'; `assurance` text NN DEFAULT 'medium'; `created_at` int8 NN |
| `checkin_event_summary` | `id` text PK; `lan_id` text NN; `counts_json` text NN; `received_at` int8 NN |
| `gps_checkin_photo` | `photo_sha256` text PK; `user_id` text NN; `exif_taken_at` int8 NN; `result` text NN; `distance_m` float8 NN; `attendance_id` text; `created_at` int8 NN |
| `meeting_identity` | `id` text PK; `user_id` text; `notify` int8 NN DEFAULT 0; `created_at` int8 NN |
| `meeting_device` | `id` text PK; `owner_id` text NN FK→`meeting_identity(id)` ON DELETE NO ACTION; `salt` text NN; `digest` text NN; `expires_at` int8 NN |
| `meeting_poll` | `id` text PK; `owner_id` text NN FK→`meeting_identity(id)` NO ACTION; `title` text NN; `description` text NN; `organizer_name` text NN; `slots_json` text NN; `venues_json` text NN; `state` text NN DEFAULT 'open'; `selected_slot` text; `revision` int8 NN DEFAULT 1; `created_at` int8 NN; `updated_at` int8 NN; `online_allowed` int8 NN DEFAULT 0 CHECK (online_allowed IN (0,1)); `guest_responses` int8 NN DEFAULT 1 CHECK (guest_responses IN (0,1)) |
| `meeting_response` | `id` text PK; `meeting_id` text NN FK→`meeting_poll(id)` ON DELETE CASCADE; `owner_id` text NN FK→`meeting_identity(id)` NO ACTION; `name` text NN; `comment` text NN; `topic` text NN; `answers_json` text NN; `revision` int8 NN DEFAULT 1; `default_online` int8 NN DEFAULT 0 CHECK (default_online IN (0,1)); `online_json` text NN DEFAULT '{}' CHECK ((online_json::jsonb IS NOT NULL)); UNIQUE(`meeting_id`,`owner_id`) |
| `meeting_outbox` | `id` text PK; `meeting_id` text NN FK→`meeting_poll(id)` ON DELETE CASCADE; `recipient_id` text NN FK→`meeting_identity(id)` NO ACTION; `event` text NN; `status` text NN DEFAULT 'pending'; `attempts` int8 NN DEFAULT 0; `due_at` int8 NN; `last_error` text; `message_id` text; `created_at` int8 NN |
| `meeting_glab_handoff` | `meeting_id` text PK FK→`meeting_poll(id)` NO ACTION; `snapshot_json` text NN |
| `meeting_discord_respondent` | `meeting_id` text NN FK→`meeting_poll(id)` ON DELETE CASCADE; `discord_user_id` text NN; `guild_id` text NN; `display_name` text NN; `owner_id` text NN UNIQUE FK→`meeting_identity(id)` NO ACTION; PK(`meeting_id`,`guild_id`,`discord_user_id`) |
| `meet_organizer` | `singleton` int8 PK CHECK (singleton=1); `user_id` text NN |
| `meet_group_organizer` | `group_kind` text NN; `group_id` text NN; `user_id` text NN; `updated_at` int8 NN; PK(`group_kind`,`group_id`) |
| `meet_oauth_state` | `state_hash` text PK; `user_id` text NN; `mode` text NN; `verifier` text NN; `expires_at` int8 NN; `return_path` text NN |
| `meet_external_space` | `source` text NN; `resource_id` text NN; `organizer_id` text NN; `creator_id` text NN; `space_name` text; `meeting_uri` text; `status` text NN; `updated_at` int8 NN; PK(`source`,`resource_id`) |
| `meeting_meet` | `meeting_id` text PK FK→`meeting_poll(id)` NO ACTION; `organizer_id` text NN; `creator_id` text NN; `space_name` text; `meeting_uri` text; `status` text NN; `updated_at` int8 NN |
| `booking_audience` | `resource_type` text NN CHECK (resource_type IN ('reservation','meeting')); `resource_id` text NN; `visibility` text NN CHECK (visibility IN ('public','internal','private')); `group_kind` text CHECK (group_kind IN ('organization','team')); `group_id` text; `group_name` text; PK(`resource_type`,`resource_id`); CHECK (visibility != 'internal' OR (group_kind IS NOT NULL AND group_id IS NOT NULL)) |
| `meeting_facility_reservation` | `meeting_id` text PK; `reservation_id` text NN UNIQUE |

索引 (名前は SQLite の正本どおり。UNIQUE 制約は移行時に `<表>_transfer_unique_<n>` という一意索引になる。`<n>` は SQLite の `PRAGMA index_list` から主キー索引を除いた並びの 0 始まり位置):

| 表 | 索引 |
|---|---|
| `reservation` | `reservation_facility_time` (`facility_id`,`start_at`,`end_at`) WHERE state != 'cancelled'; `reservation_owner` (`owner_user_id`) |
| `attendance` | UNIQUE `attendance_nonce` (`nonce`); `attendance_user` (`user_id`,`checked_in_at`) |
| `checkin_event_summary` | `checkin_event_summary_gateway` (`lan_id`,`received_at`) |
| `gps_checkin_photo` | UNIQUE `gps_checkin_photo_user_taken` (`user_id`,`exif_taken_at`) |
| `meeting_identity` | `meeting_identity_user` (`user_id`) |
| `meeting_poll` | `meeting_poll_owner` (`owner_id`) |
| `meeting_response` | `meeting_response_owner` (`owner_id`); UNIQUE `meeting_response_transfer_unique_1` (`meeting_id`,`owner_id`) (通常 `_1`。HQ 実 DB で確認) |
| `meeting_outbox` | `meeting_outbox_due` (`status`,`due_at`) |
| `meeting_discord_respondent` | UNIQUE `meeting_discord_respondent_transfer_unique_0` (`owner_id`) |
| `meeting_facility_reservation` | UNIQUE `meeting_facility_reservation_transfer_unique_0` (`reservation_id`) |

SQLite の後付け列 (`ALTER TABLE ... ADD COLUMN`): `gateway_registry.token_hash` (`TEXT NOT NULL DEFAULT ''`)、`attendance.method` (`TEXT NOT NULL DEFAULT 'passkey'`)、`attendance.assurance` (`TEXT NOT NULL DEFAULT 'medium'`)、`meeting_poll.online_allowed`、`meeting_poll.guest_responses`、`meeting_response.default_online`、`meeting_response.online_json`。古い DB から移した PG では、これらの列が表の末尾に並ぶ。照合は列順を見ないので影響しない。

移行受領表 `aedilis_transfer_receipt` (§3.6) は照合表に含めず、存在と値の形式だけを見る。

### A.2 起動時照合表 (C++ に `constexpr` で固定する 130 組)

形式: `表: 列 udt, ...`。すべて `table_schema='public'`。

```
facility_cache: facility_id text, display_name text, source text, allow_overlap int8, raw_json text, fetched_at int8
reservation: id text, facility_id text, owner_user_id text, start_at int8, end_at int8, purpose text, state text, created_at int8, updated_at int8
user_display_cache: user_id text, name text, updated_at int8
gateway_registry: lan_id text, public_key_pem text, facility_id text, label text, token_hash text, created_at int8
attendance: id text, user_id text, facility_id text, lan_id text, checked_in_at int8, reservation_id text, nonce text, method text, assurance text, created_at int8
checkin_event_summary: id text, lan_id text, counts_json text, received_at int8
gps_checkin_photo: photo_sha256 text, user_id text, exif_taken_at int8, result text, distance_m float8, attendance_id text, created_at int8
meeting_identity: id text, user_id text, notify int8, created_at int8
meeting_device: id text, owner_id text, salt text, digest text, expires_at int8
meeting_poll: id text, owner_id text, title text, description text, organizer_name text, slots_json text, venues_json text, state text, selected_slot text, revision int8, created_at int8, updated_at int8, online_allowed int8, guest_responses int8
meeting_response: id text, meeting_id text, owner_id text, name text, comment text, topic text, answers_json text, revision int8, default_online int8, online_json text
meeting_outbox: id text, meeting_id text, recipient_id text, event text, status text, attempts int8, due_at int8, last_error text, message_id text, created_at int8
meeting_glab_handoff: meeting_id text, snapshot_json text
meeting_discord_respondent: meeting_id text, discord_user_id text, guild_id text, display_name text, owner_id text
meet_organizer: singleton int8, user_id text
meet_group_organizer: group_kind text, group_id text, user_id text, updated_at int8
meet_oauth_state: state_hash text, user_id text, mode text, verifier text, expires_at int8, return_path text
meet_external_space: source text, resource_id text, organizer_id text, creator_id text, space_name text, meeting_uri text, status text, updated_at int8
meeting_meet: meeting_id text, organizer_id text, creator_id text, space_name text, meeting_uri text, status text, updated_at int8
booking_audience: resource_type text, resource_id text, visibility text, group_kind text, group_id text, group_name text
meeting_facility_reservation: meeting_id text, reservation_id text
```

表数 21、列数 130 (6+9+3+6+10+4+7+4+5+14+10+10+2+5+2+4+6+8+7+6+2)。表の集合は移行ツールの `TABLES` (`scripts/site/transfer-format.mjs`) と一致する。

スキーマ変更時の規則: 列を足すときは、Node 版が残る間は SQLite の `ALTER ADD COLUMN` と PG の承認済み追加移行を同時に出し、この表と `TABLES` を同じ PR で更新する。

### A.3 正本 DDL (新規 SQLite スキーマから移行ツールが生成する形)

移行ツールの `createTable` と同じ規則で書いたもの。新規拠点の初期化手段を作る場合 (§10.4-3) の基準にする。依存順。

```sql
CREATE TABLE IF NOT EXISTS public."attendance" ("id" TEXT,"user_id" TEXT NOT NULL,"facility_id" TEXT NOT NULL,"lan_id" TEXT NOT NULL,"checked_in_at" BIGINT NOT NULL,"reservation_id" TEXT,"nonce" TEXT NOT NULL,"method" TEXT NOT NULL DEFAULT 'passkey',"assurance" TEXT NOT NULL DEFAULT 'medium',"created_at" BIGINT NOT NULL,PRIMARY KEY ("id"));
CREATE INDEX IF NOT EXISTS "attendance_user" ON public."attendance" ("user_id","checked_in_at");
CREATE UNIQUE INDEX IF NOT EXISTS "attendance_nonce" ON public."attendance" ("nonce");
CREATE TABLE IF NOT EXISTS public."booking_audience" ("resource_type" TEXT NOT NULL,"resource_id" TEXT NOT NULL,"visibility" TEXT NOT NULL,"group_kind" TEXT,"group_id" TEXT,"group_name" TEXT,PRIMARY KEY ("resource_type","resource_id"),CHECK (resource_type IN ('reservation','meeting')),CHECK (visibility IN ('public','internal','private')),CHECK (group_kind IN ('organization','team')),CHECK (visibility != 'internal' OR (group_kind IS NOT NULL AND group_id IS NOT NULL)));
CREATE TABLE IF NOT EXISTS public."checkin_event_summary" ("id" TEXT,"lan_id" TEXT NOT NULL,"counts_json" TEXT NOT NULL,"received_at" BIGINT NOT NULL,PRIMARY KEY ("id"));
CREATE INDEX IF NOT EXISTS "checkin_event_summary_gateway" ON public."checkin_event_summary" ("lan_id","received_at");
CREATE TABLE IF NOT EXISTS public."facility_cache" ("facility_id" TEXT,"display_name" TEXT NOT NULL,"source" TEXT NOT NULL,"allow_overlap" BIGINT NOT NULL DEFAULT 0,"raw_json" TEXT NOT NULL,"fetched_at" BIGINT NOT NULL,PRIMARY KEY ("facility_id"));
CREATE TABLE IF NOT EXISTS public."gateway_registry" ("lan_id" TEXT,"public_key_pem" TEXT NOT NULL,"facility_id" TEXT NOT NULL,"label" TEXT NOT NULL DEFAULT '',"token_hash" TEXT NOT NULL DEFAULT '',"created_at" BIGINT NOT NULL,PRIMARY KEY ("lan_id"));
CREATE TABLE IF NOT EXISTS public."gps_checkin_photo" ("photo_sha256" TEXT,"user_id" TEXT NOT NULL,"exif_taken_at" BIGINT NOT NULL,"result" TEXT NOT NULL,"distance_m" DOUBLE PRECISION NOT NULL,"attendance_id" TEXT,"created_at" BIGINT NOT NULL,PRIMARY KEY ("photo_sha256"));
CREATE UNIQUE INDEX IF NOT EXISTS "gps_checkin_photo_user_taken" ON public."gps_checkin_photo" ("user_id","exif_taken_at");
CREATE TABLE IF NOT EXISTS public."meet_external_space" ("source" TEXT NOT NULL,"resource_id" TEXT NOT NULL,"organizer_id" TEXT NOT NULL,"creator_id" TEXT NOT NULL,"space_name" TEXT,"meeting_uri" TEXT,"status" TEXT NOT NULL,"updated_at" BIGINT NOT NULL,PRIMARY KEY ("source","resource_id"));
CREATE TABLE IF NOT EXISTS public."meet_group_organizer" ("group_kind" TEXT NOT NULL,"group_id" TEXT NOT NULL,"user_id" TEXT NOT NULL,"updated_at" BIGINT NOT NULL,PRIMARY KEY ("group_kind","group_id"));
CREATE TABLE IF NOT EXISTS public."meet_oauth_state" ("state_hash" TEXT,"user_id" TEXT NOT NULL,"mode" TEXT NOT NULL,"verifier" TEXT NOT NULL,"expires_at" BIGINT NOT NULL,"return_path" TEXT NOT NULL,PRIMARY KEY ("state_hash"));
CREATE TABLE IF NOT EXISTS public."meet_organizer" ("singleton" BIGINT,"user_id" TEXT NOT NULL,PRIMARY KEY ("singleton"),CHECK (singleton=1));
CREATE TABLE IF NOT EXISTS public."meeting_facility_reservation" ("meeting_id" TEXT,"reservation_id" TEXT NOT NULL,PRIMARY KEY ("meeting_id"));
CREATE UNIQUE INDEX IF NOT EXISTS "meeting_facility_reservation_transfer_unique_0" ON public."meeting_facility_reservation" ("reservation_id");
CREATE TABLE IF NOT EXISTS public."meeting_identity" ("id" TEXT,"user_id" TEXT,"notify" BIGINT NOT NULL DEFAULT 0,"created_at" BIGINT NOT NULL,PRIMARY KEY ("id"));
CREATE INDEX IF NOT EXISTS "meeting_identity_user" ON public."meeting_identity" ("user_id");
CREATE TABLE IF NOT EXISTS public."meeting_device" ("id" TEXT,"owner_id" TEXT NOT NULL,"salt" TEXT NOT NULL,"digest" TEXT NOT NULL,"expires_at" BIGINT NOT NULL,PRIMARY KEY ("id"),FOREIGN KEY ("owner_id") REFERENCES public."meeting_identity" ("id") ON DELETE NO ACTION ON UPDATE NO ACTION DEFERRABLE INITIALLY DEFERRED);
CREATE TABLE IF NOT EXISTS public."meeting_poll" ("id" TEXT,"owner_id" TEXT NOT NULL,"title" TEXT NOT NULL,"description" TEXT NOT NULL,"organizer_name" TEXT NOT NULL,"slots_json" TEXT NOT NULL,"venues_json" TEXT NOT NULL,"state" TEXT NOT NULL DEFAULT 'open',"selected_slot" TEXT,"revision" BIGINT NOT NULL DEFAULT 1,"created_at" BIGINT NOT NULL,"updated_at" BIGINT NOT NULL,"online_allowed" BIGINT NOT NULL DEFAULT 0,"guest_responses" BIGINT NOT NULL DEFAULT 1,PRIMARY KEY ("id"),CHECK (online_allowed IN (0,1)),CHECK (guest_responses IN (0,1)),FOREIGN KEY ("owner_id") REFERENCES public."meeting_identity" ("id") ON DELETE NO ACTION ON UPDATE NO ACTION DEFERRABLE INITIALLY DEFERRED);
CREATE INDEX IF NOT EXISTS "meeting_poll_owner" ON public."meeting_poll" ("owner_id");
CREATE TABLE IF NOT EXISTS public."meeting_discord_respondent" ("meeting_id" TEXT NOT NULL,"discord_user_id" TEXT NOT NULL,"guild_id" TEXT NOT NULL,"display_name" TEXT NOT NULL,"owner_id" TEXT NOT NULL,PRIMARY KEY ("meeting_id","guild_id","discord_user_id"),FOREIGN KEY ("owner_id") REFERENCES public."meeting_identity" ("id") ON DELETE NO ACTION ON UPDATE NO ACTION DEFERRABLE INITIALLY DEFERRED,FOREIGN KEY ("meeting_id") REFERENCES public."meeting_poll" ("id") ON DELETE CASCADE ON UPDATE NO ACTION DEFERRABLE INITIALLY DEFERRED);
CREATE UNIQUE INDEX IF NOT EXISTS "meeting_discord_respondent_transfer_unique_0" ON public."meeting_discord_respondent" ("owner_id");
CREATE TABLE IF NOT EXISTS public."meeting_glab_handoff" ("meeting_id" TEXT,"snapshot_json" TEXT NOT NULL,PRIMARY KEY ("meeting_id"),FOREIGN KEY ("meeting_id") REFERENCES public."meeting_poll" ("id") ON DELETE NO ACTION ON UPDATE NO ACTION DEFERRABLE INITIALLY DEFERRED);
CREATE TABLE IF NOT EXISTS public."meeting_meet" ("meeting_id" TEXT,"organizer_id" TEXT NOT NULL,"creator_id" TEXT NOT NULL,"space_name" TEXT,"meeting_uri" TEXT,"status" TEXT NOT NULL,"updated_at" BIGINT NOT NULL,PRIMARY KEY ("meeting_id"),FOREIGN KEY ("meeting_id") REFERENCES public."meeting_poll" ("id") ON DELETE NO ACTION ON UPDATE NO ACTION DEFERRABLE INITIALLY DEFERRED);
CREATE TABLE IF NOT EXISTS public."meeting_outbox" ("id" TEXT,"meeting_id" TEXT NOT NULL,"recipient_id" TEXT NOT NULL,"event" TEXT NOT NULL,"status" TEXT NOT NULL DEFAULT 'pending',"attempts" BIGINT NOT NULL DEFAULT 0,"due_at" BIGINT NOT NULL,"last_error" TEXT,"message_id" TEXT,"created_at" BIGINT NOT NULL,PRIMARY KEY ("id"),FOREIGN KEY ("recipient_id") REFERENCES public."meeting_identity" ("id") ON DELETE NO ACTION ON UPDATE NO ACTION DEFERRABLE INITIALLY DEFERRED,FOREIGN KEY ("meeting_id") REFERENCES public."meeting_poll" ("id") ON DELETE CASCADE ON UPDATE NO ACTION DEFERRABLE INITIALLY DEFERRED);
CREATE INDEX IF NOT EXISTS "meeting_outbox_due" ON public."meeting_outbox" ("status","due_at");
CREATE TABLE IF NOT EXISTS public."meeting_response" ("id" TEXT,"meeting_id" TEXT NOT NULL,"owner_id" TEXT NOT NULL,"name" TEXT NOT NULL,"comment" TEXT NOT NULL,"topic" TEXT NOT NULL,"answers_json" TEXT NOT NULL,"revision" BIGINT NOT NULL DEFAULT 1,"default_online" BIGINT NOT NULL DEFAULT 0,"online_json" TEXT NOT NULL DEFAULT '{}',PRIMARY KEY ("id"),CHECK (default_online IN (0,1)),CHECK ((online_json::jsonb IS NOT NULL)),FOREIGN KEY ("owner_id") REFERENCES public."meeting_identity" ("id") ON DELETE NO ACTION ON UPDATE NO ACTION DEFERRABLE INITIALLY DEFERRED,FOREIGN KEY ("meeting_id") REFERENCES public."meeting_poll" ("id") ON DELETE CASCADE ON UPDATE NO ACTION DEFERRABLE INITIALLY DEFERRED);
CREATE INDEX IF NOT EXISTS "meeting_response_owner" ON public."meeting_response" ("owner_id");
CREATE UNIQUE INDEX IF NOT EXISTS "meeting_response_transfer_unique_1" ON public."meeting_response" ("meeting_id","owner_id");
CREATE TABLE IF NOT EXISTS public."reservation" ("id" TEXT,"facility_id" TEXT NOT NULL,"owner_user_id" TEXT NOT NULL,"start_at" BIGINT NOT NULL,"end_at" BIGINT NOT NULL,"purpose" TEXT NOT NULL DEFAULT '',"state" TEXT NOT NULL DEFAULT 'confirmed',"created_at" BIGINT NOT NULL,"updated_at" BIGINT NOT NULL,PRIMARY KEY ("id"));
CREATE INDEX IF NOT EXISTS "reservation_owner" ON public."reservation" ("owner_user_id");
CREATE INDEX IF NOT EXISTS "reservation_facility_time" ON public."reservation" ("facility_id","start_at","end_at") WHERE state != 'cancelled';
CREATE TABLE IF NOT EXISTS public."user_display_cache" ("user_id" TEXT,"name" TEXT NOT NULL,"updated_at" BIGINT NOT NULL,PRIMARY KEY ("user_id"));
```

外部キー句の並び、`_transfer_unique_<n>` の番号、索引の並びは SQLite の PRAGMA の順に依存する (照合対象外)。

---

## 付録 B. `/.well-known/corpus-service.json` の本文 (バイト一致)

UTF-8、空白なし、末尾改行なし。`–` は U+2013 (E2 80 93)、`📅` は U+1F4C5 (F0 9F 93 85)、その他の空白・括弧・`?` は ASCII。日本語・絵文字は `\u` エスケープせず生のまま出す。

```json
{"service":"aedilis","displayName":"Aedilis 施設予約","version":"0.2.0","corpusApi":2,"health":"/api/health","auth":"cernere-project-token","cernereProjectKey":"aedilis","data":[{"id":"facilities","path":"/api/facilities","scope":"local","title":"施設"},{"id":"reservations","path":"/api/reservations","scope":"local","title":"予約"},{"id":"reservation","path":"/api/reservations/:id","scope":"local","title":"予約 (個別)"},{"id":"facility-overlap","path":"/api/facilities/:id/overlap","scope":"local","title":"施設 重複可設定"}],"panels":[{"id":"reservations","kind":"declarative","title":"施設予約","icon":"📅","ui":{"descriptorVersion":1,"title":"施設予約","sections":[{"title":"新規予約","components":[{"type":"form","submit":{"dataId":"reservations","method":"POST","success":"予約しました"},"fields":[{"name":"facilityId","label":"施設","input":"select","required":true,"optionsSource":"facilities","optionsPath":"items","optionLabel":"name","optionValue":"id","optionDetail":[{"label":"場所","value":"{location}"},{"label":"定員","value":"{capacity}"}]},{"name":"startAt","label":"開始","input":"datetime","required":true},{"name":"endAt","label":"終了","input":"datetime","required":true},{"name":"purpose","label":"目的","input":"text","maxLength":200}]}]},{"title":"予約一覧","components":[{"type":"list","dataSource":"reservations","itemsPath":"items","itemKey":"id","empty":"予約はありません","item":{"title":"{facility_name}","subtitle":"{start_at|datetime}–{end_at|time}","body":"{purpose}","meta":"{owner_display_name}","actions":[{"label":"キャンセル","dataId":"reservation","method":"DELETE","params":{"id":"{id}"},"confirm":"この予約をキャンセルしますか?","success":"キャンセルしました"}],"edit":{"dataId":"reservation","method":"PATCH","params":{"id":"{id}"},"success":"更新しました","fields":[{"name":"startAt","label":"開始","input":"datetime","required":true},{"name":"endAt","label":"終了","input":"datetime","required":true},{"name":"purpose","label":"目的","input":"text","maxLength":200}]}}}]},{"title":"施設一覧","components":[{"type":"table","dataSource":"facilities","itemsPath":"items","columns":[{"header":"施設","value":"{name}"},{"header":"場所","value":"{location}"},{"header":"定員","value":"{capacity}"}],"rowActions":[{"label":"重複可","kind":"toggle","state":"{allowOverlap}","dataId":"facility-overlap","method":"POST","params":{"id":"{id}"},"body":{"allowOverlap":"{toggled}"},"requires":"admin"}]}]}]}}]}
```

C++ 版はこの文字列を定数として埋め込み、CTest で `server/corpus.ts` の `JSON.stringify(corpusManifest)` と一致することを確かめる (Node 版が残る間の照合)。`version` を変えるときは health の `version` も同じ値になる。
