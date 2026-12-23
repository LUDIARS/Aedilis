# チェックイン (checkin) 領域の C++ 移植仕様

親文書: [Aedilis サーバーの C++ 移行](../cpp-migration.md) (`AE-CPP-BACKEND`) の段階 5。関連: [Portus の不足](lib-portus.md) (G 番号)、[Lorica](lib-lorica.md) (L 番号)、[認証](auth.md)。

- 正本のソースはローカル main `5289e15` と同じ内容の `E:/Document/Ars/Aedilis-docs-cpp-migration-design`。依存は `package-lock.json` の `hono` 4.13.5、`@hono/node-server` 2.1.1、`pg` 8.23.1。
- C++ 版は PostgreSQL だけを扱うため、本書の「Node 版の挙動」は **`AEDILIS_DB_BACKEND=postgres` で動く Node 版** の挙動を基準にする。SQLite でしか起きない差 (型親和性など) は扱わない。
- 文中の SQL はソースの文字列そのまま (`?` は `server/persistence/sql-parameters.ts` の `postgresParameters` が `$1`,`$2`… に置換して PostgreSQL へ送る)。
- 本書で「500」と書いた応答は Hono 既定のエラーハンドラが返す `500` `text/plain; charset=UTF-8` の本文 `Internal Server Error` (サーバーログに例外を `console.error`)。

---

## 1. 対象ファイル一覧

| ファイル | 行数 | 所属ドメイン (`spec/domains/*.domain.json`) | 役割 |
|---|---|---|---|
| `server/checkin/attestation.ts` | 148 | attendance-checkin, checkin-gateway | attestation の base64url 符号化・復号、Ed25519 検証、PEM 検査、署名付き JSON の汎用検証 |
| `server/checkin/exif/heic.ts` | 127 | checkin-gateway | HEIC (ISOBMFF) の Exif item から TIFF を切り出す |
| `server/checkin/exif/index.ts` | 38 | checkin-gateway | 写真の Exif 読み取り入口、マジックバイト判定、撮影時刻の epoch ms 化 |
| `server/checkin/exif/jpeg.ts` | 32 | checkin-gateway | JPEG APP1 (`Exif\0\0`) から TIFF を切り出す |
| `server/checkin/exif/tiff.ts` | 127 | checkin-gateway | TIFF/Exif IFD の最小パーサ |
| `server/checkin/gateway-token.ts` | 23 | attendance-checkin, checkin-gateway | ゲートウェイトークンの発行・ハッシュ・Bearer 抽出・定数時間比較 |
| `server/checkin/geo.ts` | 17 | attendance-checkin, checkin-gateway | haversine 距離 |
| `server/checkin/gps-input.ts` | 77 | attendance-checkin, checkin-gateway | GPS チェックインの multipart 入力検査 (G3 検証 1) |
| `server/checkin/gps-service.ts` | 157 | attendance-checkin, checkin-gateway | GPS チェックインの判定と記録 (G3 検証 2〜7) |
| `server/checkin/location-statement.ts` | 46 | attendance-checkin, checkin-gateway | 位置の宣言 (G1) の decode・検証 |
| `server/checkin/notify.ts` | 50 | attendance-checkin, checkin-gateway | Memoria (relay) への出席 webhook |
| `server/checkin/rate-limit.ts` | 29 | attendance-checkin, checkin-gateway | 利用者単位スライディングウィンドウ |
| `server/checkin/service.ts` | 132 | attendance-checkin, checkin-gateway | attestation 検証と出席記録のオーケストレーション |
| `server/routes/checkin.ts` | 206 | attendance-checkin | HTTP ルーター (`/api` にマウント) |
| `contracts/checkin-purpose.contract.ts` | 19 | (どのドメインにも属さない) | Augur C-2 の述語 |
| `contracts/gps-checkin.contract.ts` | 29 | (どのドメインにも属さない) | Augur C-3 の述語 |
| `contracts/location-purpose.contract.ts` | 14 | (どのドメインにも属さない) | Augur C-4 の述語 |

本領域から呼ぶ・本領域を呼ぶ周辺 (別文書の担当だが、本領域の再現に要る範囲を本書に書き写した):

| ファイル | 接点 | 所属ドメイン |
|---|---|---|
| `server/db.ts` (521 行) | チェックイン 4 表の DDL と 12 関数 (`upsertGateway` `getGatewayByTokenHash` `getGateway` `listGateways` `insertAttendance` `isGpsPhotoReused` `insertGpsCheckinPhoto` `insertCheckinEventSummary` `getAttendancePolicySummary` `listAttendanceForUser` `listAttendance` `findMatchingReservation`) | attendance-checkin, persistence |
| `server/index.ts` | `app.route('/api', makeCheckinRouter(db, cernereProjectClient))` (162 行)、`/checkin.html` `/checkin.js` への `Cache-Control: no-store` (165〜168 行)、`AEDILIS_DEFAULT_GATEWAY_URL` を `/api/health` の `defaultGatewayUrl` で配る (125〜126 行) | service-runtime |
| `server/auth.ts` | `requireAuth` `requireAdmin` `getIdentity` | identity-access |
| `server/persistence/database.ts` `postgres.ts` `queue.ts` `sql-parameters.ts` | `prepare` `transaction`、PostgreSQL の SAVEPOINT・advisory lock・SQLSTATE 写像 | (どのドメインにも属さない) |
| `server/lib/cernere-project-client.ts` | `VantanUserProfile`、`getVantanUserProfile` (管理者一覧の enrich) | persistence (パターン `server/lib/**`) |
| `server/lib/contract-runtime.ts` `contract-observer.ts` | Augur の観測実行時 (C-2〜C-4 は現状未織り込み。8 章) | persistence |
| `public/src/checkin.ts` | `GET /api/checkin/mine`、`GET /api/health` を呼ぶ PWA (移植しない) | web-frontend |
| `scripts/site/transfer-format.mjs` | 移行対象表にチェックイン 4 表を含む。`gateway_registry` に行があると `site_credentials_require_separate_migration` で移行を拒否 | service-runtime |
| `test/checkin.test.ts` (195)、`test/checkin-gateway-routes.test.ts` (66) | 9 章 | attendance-checkin |
| `test/exif.test.ts` (68)、`test/gps-checkin.test.ts` (159)、`test/gps-checkin-route.test.ts` (133)、`test/fixtures/photo-exif.ts` (172)、`test/routes.test.ts` (68 のうち 5 経路) | 9 章 | (どのドメインにも属さない) |

ドメイン宣言の穴 (移植時に C++ 側の宣言で埋めることを推奨): `server/checkin/exif/*.ts` は attendance-checkin のパターン `server/checkin/[^/]+\.ts$` に入らない。`contracts/*.contract.ts`・`server/persistence/*`・`test/exif.test.ts`・`test/gps-checkin*.test.ts`・`test/fixtures/photo-exif.ts` はどのドメインにも属さない。

---

## 2. 経路表

### 2.0 全経路に共通

- マウント: `makeCheckinRouter` は `/api` にマウントされ、内部で `/checkin/*` と `/admin/gateways` を定義する。他のルーター (`/api/me` `/api/meet` `/api/meetings` `/api/integrations/glab/...` `/api/facilities` `/api/reservations`) と経路・`use('*')` は重ならない。
- CORS (`server/index.ts`): 全要求に `cors({ origin: '*', allowMethods: ['GET','POST','PATCH','DELETE','OPTIONS'] })`。全応答に `Access-Control-Allow-Origin: *`。`OPTIONS` は経路の有無に関係なく `204` (本文なし) で、`Access-Control-Allow-Methods: GET,POST,PATCH,DELETE,OPTIONS`、要求に `Access-Control-Request-Headers` があればその値をカンマで分けて前後空白を除いて `,` で連結した `Access-Control-Allow-Headers` と `Vary: Access-Control-Request-Headers` を付ける (Portus G3)。
- 一致しない要求: メソッド違い (例 `GET /api/checkin/verify`)・末尾 `/` 付き (Hono の strict ルーティング、例 `/api/checkin/`)・未定義パスは静的配信 (`./public` 配下に該当ファイル無し) を経て `404` `{"error":"not_found"}` (Portus G2)。`405` は返さない。
- `HEAD` は `GET` の経路で処理し本文を返さない (Hono の既定。Portus G11)。`HEAD /api/checkin/mine` は認証・DB 読み取りまで実行する。
- 本文 (JSON) の読み方: Hono の `c.req.json()` は `Content-Type` を見ずに本文を UTF-8 で復号 (先頭 BOM は除去、不正な UTF-8 は U+FFFD に置換) して `JSON.parse` する。失敗は各経路で `null` 扱い。GPS 以外の経路に **本文上限は無い** (Node 版)。
- 例外 (DB 失敗など) は 500。cookie の設定・削除、リダイレクトは本領域に無い。
- 応答の `Content-Type` は `c.json` が `application/json`。

認証ミドルウェア (`server/auth.ts`、詳細は [auth.md](auth.md)):

| ミドルウェア | 拒否 |
|---|---|
| `requireAuth` | トークン無し → `401` `{"error":"unauthorized"}`、検証失敗 → `401` `{"error":"invalid_token"}` |
| `requireAdmin` | 識別子なし → `401` `{"error":"unauthorized"}`、管理者でない → `403` `{"error":"admin_required"}` |

トークンは `Authorization` が (大小無視で) `bearer ` で始まれば 8 文字目以降 (`h.slice(7).trim()`) を trim、そうでなければ cookie `cernere_token` を `/(?:^|;\s*)cernere_token=([^;]+)/` で取り `decodeURIComponent` (不正な `%` 列は例外 → 500)。

### 2.1 経路一覧

| # | メソッド | 完全パス | ミドルウェア (順) | 本文上限 |
|---|---|---|---|---|
| R1 | POST | `/api/checkin/verify` | cors → `requireAuth` | なし |
| R2 | POST | `/api/checkin/gps` | cors → `requireAuth` → レート制限 → `bodyLimit(10551296)` | 10,551,296 バイト |
| R3 | POST | `/api/checkin/gateway-verify` | cors → (ハンドラ内でゲートウェイトークン検査) | なし |
| R4 | POST | `/api/checkin/events-summary` | cors → (ハンドラ内でゲートウェイトークン検査) | なし |
| R5 | GET | `/api/checkin/mine` | cors → `requireAuth` | — |
| R6 | GET | `/api/checkin` | cors → `requireAuth` → `requireAdmin` | — |
| R7 | POST | `/api/admin/gateways` | cors → `requireAuth` → `requireAdmin` | なし |
| R8 | GET | `/api/admin/gateways` | cors → `requireAuth` → `requireAdmin` | — |

関連する静的経路 (本表の対象外、[lib-portus.md](lib-portus.md) G1): `/checkin.html` と `/checkin.js` の応答に `Cache-Control: no-store`。

### 2.2 R1 `POST /api/checkin/verify` (利用者本人の browser 経路)

入力: JSON 本文 `{ "attestation": string }`。`attestation` は非空文字列であること。長さ上限なし (Node 版)。

処理: 本文を解析し、`body` が falsy (`null` `false` `0` `""` や解析失敗) か `typeof body.attestation !== 'string'` か空文字列なら拒否。通れば `processCheckin(db, attestation, { subjectUserId: <認証済み userId> })` (7.4)。

| 状態 | 本文 |
|---|---|
| 200 | `{"ok":true,"attendanceId":"<uuid>","matchedReservation":"<予約 id>"}` または `"matchedReservation":null` |
| 400 | `{"error":"bad_request","code":"ATTESTATION_REQUIRED"}` |
| 400 | `{"error":"attestation_malformed","code":"ATTESTATION_MALFORMED"}` |
| 400 | `{"error":"unknown_gateway","code":"UNKNOWN_GATEWAY"}` |
| 400 | `{"error":"attestation_invalid","code":"ATTESTATION_INVALID"}` |
| 400 | `{"error":"attestation_stale","code":"ATTESTATION_STALE"}` |
| 403 | `{"error":"purpose_mismatch","code":"PURPOSE_MISMATCH"}` |
| 403 | `{"error":"gateway_facility_mismatch","code":"GATEWAY_FACILITY_MISMATCH"}` |
| 403 | `{"error":"subject_mismatch","code":"SUBJECT_MISMATCH"}` |
| 403 | `{"error":"assurance_too_low","code":"ASSURANCE_TOO_LOW"}` |
| 409 | `{"error":"replay_detected","code":"REPLAY_DETECTED"}` |
| 401 | 2.0 の `requireAuth` |
| 500 | DB 失敗など (7.4 の数値の注意を参照) |

`GATEWAY_MISMATCH` はこの経路では起きない (`gatewayLanId` を渡さない)。

### 2.3 R2 `POST /api/checkin/gps` (GPS + 写真、GLAB が利用者トークンのまま中継)

ミドルウェアの順と拒否:

1. `requireAuth` (2.0)。
2. レート制限: `gpsRateLimiter.tryConsume(<userId>)` が `false` なら `429` `{"error":"rate_limited"}`。上限 5 回 / 60000 ms (`GPS_RATE_LIMIT = { limit: 5, windowMs: 60000 }`)、プロセス内メモリ (7.10)。本文の受信・検査より前に数えるので、形式不正の要求も 1 回に数える。
3. `bodyLimit({ maxSize: 10551296 })` (`MAX_PHOTO_BYTES + 64 * 1024` = 10,485,760 + 65,536):
   - 本文ストリームが無い要求はそのまま通す。
   - `Content-Length` があり `Transfer-Encoding` が無い: `parseInt(Content-Length, 10) > 10551296` なら本文を読まずに `413` `{"error":"photo_invalid"}`。
   - それ以外 (chunked): 本文を全部メモリへ読み、累計が 10,551,296 を超えた時点で `413` `{"error":"photo_invalid"}`。
4. ハンドラ: `c.req.parseBody()`。`Content-Type` の media type (`;` より前を trim して小文字化) が `multipart/form-data` か `application/x-www-form-urlencoded` のときだけ解析し、それ以外は空オブジェクト。解析で例外 (境界なし・壊れた multipart など) → `400` `{"error":"invalid_input"}`。同名欄が複数あれば **最後の値** を使う (Hono 4.13.5 `convertFormDataToBodyData` の `form[key] = value`)。名前が `[]` で終わる欄は配列になる (本経路の欄名は該当しない)。
5. `parseGpsCheckinForm` (7.6) → 失敗は `{"error":"invalid_input"}` か `{"error":"photo_invalid"}` を 400。
6. `processGpsCheckin(db, input, userId)` (7.7) → 失敗は `{"error":"<code>"}` を `GPS_ERROR_STATUS[code]` の状態で返す。
7. 成功 `200` `{"ok":true,"attendanceId":"<uuid>"}` (`matchedReservation` と `distanceM` は応答に含めない)。

入力 (multipart/form-data):

| 欄 | 種別 | 検査 (詳細 7.6) |
|---|---|---|
| `locationStatement` | 文字列欄 | trim 後に非空 |
| `lat` | 文字列欄 | JS `Number()` で有限、`-90 <= lat <= 90` |
| `lon` | 文字列欄 | JS `Number()` で有限、`-180 <= lon <= 180` |
| `accuracyM` | 文字列欄 | JS `Number()` で有限、`> 0` |
| `positionAt` | 文字列欄 | JS `Number()` で有限、または `Date.parse` で有限 (epoch ms) |
| `photo` | ファイル欄 (`filename` 付きの部分) | 型 `image/jpeg` か `image/heic` (大小無視)、0 < サイズ <= 10,485,760、マジックバイト一致 |

`GPS_ERROR_STATUS` (`server/checkin/gps-service.ts`):

| code | 状態 |
|---|---|
| `invalid_input` | 400 |
| `statement_invalid` | 400 |
| `unknown_gateway` | 400 |
| `facility_mismatch` | 403 |
| `statement_stale` | 400 |
| `accuracy_too_low` | 400 |
| `out_of_range` | 403 |
| `photo_invalid` | 400 (`bodyLimit` 由来だけ 413) |
| `exif_missing` | 400 |
| `exif_time_out_of_window` | 400 |
| `exif_location_out_of_range` | 403 |
| `photo_reused` | 409 |
| `rate_limited` | 429 |

`application/x-www-form-urlencoded` の本文はファイル欄を持てないので、必ず `400` `{"error":"invalid_input"}` になる。写真はメモリ上で検証して捨て、保存・ログ出力しない。

### 2.4 R3 `POST /api/checkin/gateway-verify` (kiosk/Ostiarius 直送)

1. `authorizedGateway(db, Authorization)` (7.11): ヘッダが `^Bearer ([A-Za-z0-9_-]{32,})$` に完全一致しない、またはハッシュ一致のゲートウェイが無い → `401` `{"error":"unauthorized","code":"GATEWAY_TOKEN_REQUIRED"}`。
2. 本文は R1 と同じ検査 → `400` `{"error":"bad_request","code":"ATTESTATION_REQUIRED"}`。
3. `processCheckin(db, attestation, { gatewayLanId: <トークンのゲートウェイの lan_id> })`。

応答は R1 と同じ表から `SUBJECT_MISMATCH` を除き、`403` `{"error":"gateway_mismatch","code":"GATEWAY_MISMATCH"}` を加えたもの。成功 `200` `{"ok":true,"attendanceId":"<uuid>","matchedReservation":<string|null>}`。

### 2.5 R4 `POST /api/checkin/events-summary` (Ostiarius outbox の件数だけ)

1. R3 と同じゲートウェイトークン検査 → `401` `{"error":"unauthorized","code":"GATEWAY_TOKEN_REQUIRED"}`。
2. 本文 `{ "counts": { <任意の文字列キー>: <数値> } }`。`body` が falsy、または `counts` が `isCountSummary` (7.12) を満たさない → `400` `{"error":"bad_request","code":"COUNTS_REQUIRED"}`。空オブジェクト `{}` は受理。キー数・キー長の上限なし (Node 版)。
3. `insertCheckinEventSummary(db, { lanId: gateway.lan_id, counts, receivedAt: Date.now() })` → `200` `{"ok":true,"summaryId":"<uuid>"}`。

### 2.6 R5 `GET /api/checkin/mine`

`listAttendanceForUser(db, userId)` → `200` `{"items":[<attendance 行>, ...]}`。行の形は 3.3 (`SELECT *` の全列、表の列順)。最大 200 件、`checked_in_at` 降順。

### 2.7 R6 `GET /api/checkin` (管理者の出席一覧)

クエリ (Hono の `c.req.query`: 同名キーは **最初の出現** を使う、`+` は空白、`%XX` を復号し不正な列は復号できる部分だけ復号して残す):

| キー | 解釈 |
|---|---|
| `facility` | 値が空文字列か無ければ絞り込みなし。あれば `facility_id = ?` |
| `from` | `numQuery`: 無ければなし。`Number(value)` が有限なら `checked_in_at >= ?`。`?from=` (空) は `Number('') = 0` で `>= 0` になる |
| `to` | 同上で `checked_in_at < ?` |

`from` / `to` が整数でない・int8 の範囲外・`1e21` 以上 (JS の文字列化が指数表記になる) の値は PostgreSQL が int8 として受け付けず 500 (7.14)。

処理: `listAttendance` (最大 500 件) → 行の `user_id` の重複を除いた集合ごとに `vantanProfiles.getVantanUserProfile(userId)` を並列に呼ぶ (4.2。失敗は warn して `null`) → `getAttendancePolicySummary(db, CHECKIN_PASSKEY_STREAK_WARN)` (7.13)。

`200` 本文:

```json
{"items":[{<attendance 行の全列>,"vantanProfile":{"departmentName":"...","grade":1,"name":"...","desiredJob":null}}],
 "policy":{"staffOverrideCount":0,"passkeyOnlyStreakUsers":[{"userId":"...","days":5}]}}
```

`vantanProfile` は取得できなければ `null`。キー順は行の列 → `vantanProfile`、`policy` は `staffOverrideCount` → `passkeyOnlyStreakUsers`。

### 2.8 R7 `POST /api/admin/gateways` (ゲートウェイ登録・更新)

本文 `{ "lanId": string, "publicKeyPem": string, "facilityId": string, "label"?: string }`。

| 条件 (この順) | 応答 |
|---|---|
| 本文が falsy (解析失敗・`null` など) | `400` `{"error":"bad_json"}` |
| `lanId` `publicKeyPem` `facilityId` のどれかが非空文字列でない | `400` `{"error":"bad_request","code":"lanId/publicKeyPem/facilityId required"}` |
| `isValidPublicKeyPem(publicKeyPem)` が偽 (7.2) | `400` `{"error":"bad_request","code":"INVALID_PUBLIC_KEY"}` |
| 成功 | `200` `{"gateway":{"lan_id":"...","public_key_pem":"...","facility_id":"...","label":"...","created_at":<ms>},"gatewayToken":"<43 文字>"}` |

- `label` は文字列ならそのまま、それ以外 (欠落・数値・`null`) は `''`。trim・長さ上限・`facilityId` の実在確認は無い。PEM は加工せず保存する。
- 新しいトークン `issueGatewayToken()` を毎回発行し、そのハッシュで `token_hash` を上書きする (同じ `lanId` の再登録で旧トークンは無効になる)。平文トークンはこの応答でだけ返す。
- `gateway` は `upsertGateway` が返した行から `token_hash` を除いたもの。キー順は `lan_id` `public_key_pem` `facility_id` `label` `created_at` (`token_hash` が表のどの位置にあってもこの順になる)。

### 2.9 R8 `GET /api/admin/gateways`

`200` `{"items":[<token_hash を除いた gateway_registry 行>, ...]}`。`ORDER BY created_at` (同値の順は不定)、件数上限なし。

---

## 3. 永続化

### 3.1 表 (チェックイン領域が持つ 4 表と、読むだけの 1 表)

SQLite 版の DDL (`server/db.ts` `openDb`) が正本で、PostgreSQL の表はデータ移行 (`scripts/site/postgres-transfer.mjs`) がこれを写して作る。C++ 版は DDL を発行しない (段階 2 の必須列検査で存在と型だけ確かめる)。

SQLite の正本:

```sql
CREATE TABLE IF NOT EXISTS gateway_registry (
  lan_id         TEXT PRIMARY KEY,
  public_key_pem TEXT NOT NULL,
  facility_id    TEXT NOT NULL,
  label          TEXT NOT NULL DEFAULT '',
  token_hash     TEXT NOT NULL DEFAULT '',
  created_at     INTEGER NOT NULL
);

CREATE TABLE IF NOT EXISTS attendance (
  id             TEXT PRIMARY KEY,
  user_id        TEXT NOT NULL,
  facility_id    TEXT NOT NULL,
  lan_id         TEXT NOT NULL,
  checked_in_at  INTEGER NOT NULL,
  reservation_id TEXT,
  nonce          TEXT NOT NULL,
  method         TEXT NOT NULL DEFAULT 'passkey',
  assurance      TEXT NOT NULL DEFAULT 'medium',
  created_at     INTEGER NOT NULL
);
CREATE UNIQUE INDEX IF NOT EXISTS attendance_nonce ON attendance(nonce);
CREATE INDEX IF NOT EXISTS attendance_user ON attendance(user_id, checked_in_at);

CREATE TABLE IF NOT EXISTS checkin_event_summary (
  id           TEXT PRIMARY KEY,
  lan_id       TEXT NOT NULL,
  counts_json  TEXT NOT NULL,
  received_at  INTEGER NOT NULL
);
CREATE INDEX IF NOT EXISTS checkin_event_summary_gateway
  ON checkin_event_summary(lan_id, received_at);

CREATE TABLE IF NOT EXISTS gps_checkin_photo (
  photo_sha256  TEXT PRIMARY KEY,
  user_id       TEXT NOT NULL,
  exif_taken_at INTEGER NOT NULL,
  result        TEXT NOT NULL,
  distance_m    REAL NOT NULL,
  attendance_id TEXT,
  created_at    INTEGER NOT NULL
);
CREATE UNIQUE INDEX IF NOT EXISTS gps_checkin_photo_user_taken
  ON gps_checkin_photo(user_id, exif_taken_at);
```

後付け列 (既存 DB 向け、`addColumnIfMissing` が `PRAGMA table_info` を見て無ければ発行):

```sql
ALTER TABLE gateway_registry ADD COLUMN token_hash TEXT NOT NULL DEFAULT ''
ALTER TABLE attendance ADD COLUMN method TEXT NOT NULL DEFAULT 'passkey'
ALTER TABLE attendance ADD COLUMN assurance TEXT NOT NULL DEFAULT 'medium'
```

PostgreSQL 上の形 (移行が生成する。型は `INTEGER`→`BIGINT`、`REAL`→`DOUBLE PRECISION`、`TEXT`→`TEXT`。`TEXT PRIMARY KEY` は SQLite の `notnull=0` のため列に `NOT NULL` は付かず `PRIMARY KEY (...)` で暗黙に非 NULL):

```sql
CREATE TABLE IF NOT EXISTS public."gateway_registry" ("lan_id" TEXT,"public_key_pem" TEXT NOT NULL,"facility_id" TEXT NOT NULL,"label" TEXT NOT NULL DEFAULT '',"token_hash" TEXT NOT NULL DEFAULT '',"created_at" BIGINT NOT NULL,PRIMARY KEY ("lan_id"));
CREATE TABLE IF NOT EXISTS public."attendance" ("id" TEXT,"user_id" TEXT NOT NULL,"facility_id" TEXT NOT NULL,"lan_id" TEXT NOT NULL,"checked_in_at" BIGINT NOT NULL,"reservation_id" TEXT,"nonce" TEXT NOT NULL,"method" TEXT NOT NULL DEFAULT 'passkey',"assurance" TEXT NOT NULL DEFAULT 'medium',"created_at" BIGINT NOT NULL,PRIMARY KEY ("id"));
CREATE UNIQUE INDEX IF NOT EXISTS "attendance_nonce" ON public."attendance" ("nonce");
CREATE INDEX IF NOT EXISTS "attendance_user" ON public."attendance" ("user_id","checked_in_at");
CREATE TABLE IF NOT EXISTS public."checkin_event_summary" ("id" TEXT,"lan_id" TEXT NOT NULL,"counts_json" TEXT NOT NULL,"received_at" BIGINT NOT NULL,PRIMARY KEY ("id"));
CREATE INDEX IF NOT EXISTS "checkin_event_summary_gateway" ON public."checkin_event_summary" ("lan_id","received_at");
CREATE TABLE IF NOT EXISTS public."gps_checkin_photo" ("photo_sha256" TEXT,"user_id" TEXT NOT NULL,"exif_taken_at" BIGINT NOT NULL,"result" TEXT NOT NULL,"distance_m" DOUBLE PRECISION NOT NULL,"attendance_id" TEXT,"created_at" BIGINT NOT NULL,PRIMARY KEY ("photo_sha256"));
CREATE UNIQUE INDEX IF NOT EXISTS "gps_checkin_photo_user_taken" ON public."gps_checkin_photo" ("user_id","exif_taken_at");
```

注意:

- **列順はサイトで異なりうる**。移行元 SQLite が後付け列の前から存在した場合、PostgreSQL の列順は `attendance` が `id,user_id,facility_id,lan_id,checked_in_at,reservation_id,nonce,created_at,method,assurance`、`gateway_registry` が `lan_id,public_key_pem,facility_id,label,created_at,token_hash` になる。Node 版は `SELECT *` の列順で JSON のキーを並べるため、R5・R6 の行のキー順はサイト依存 (10.4 の推奨)。
- 外部キー・CHECK は無い。`gateway_registry.token_hash` に索引は無い (全件走査。表は小さい)。
- 段階 2 の必須列検査 (Node 版 `verifyPostgres` と同条件) でこの 4 表が満たすべき `information_schema.columns.udt_name`:

| 表 | 列: udt_name |
|---|---|
| `gateway_registry` | `lan_id`: text, `public_key_pem`: text, `facility_id`: text, `label`: text, `token_hash`: text, `created_at`: int8 |
| `attendance` | `id`: text, `user_id`: text, `facility_id`: text, `lan_id`: text, `checked_in_at`: int8, `reservation_id`: text, `nonce`: text, `method`: text, `assurance`: text, `created_at`: int8 |
| `checkin_event_summary` | `id`: text, `lan_id`: text, `counts_json`: text, `received_at`: int8 |
| `gps_checkin_photo` | `photo_sha256`: text, `user_id`: text, `exif_taken_at`: int8, `result`: text, `distance_m`: float8, `attendance_id`: text, `created_at`: int8 |

- 読むだけの表: `reservation` (`findMatchingReservation`。所有は facility-reservation)。
- サイト間のデータ移行は `gateway_registry` に行があると拒否する (`site_credentials_require_separate_migration`)。移行先ではゲートウェイを登録し直す (トークンも再発行)。

### 3.2 SQL 文 (ソースそのまま)

| 関数 | SQL | 引数 |
|---|---|---|
| `getGateway` | `SELECT * FROM gateway_registry WHERE lan_id = ?` | lanId |
| `getGatewayByTokenHash` | `SELECT * FROM gateway_registry WHERE token_hash = ?` | 64 桁小文字 hex |
| `listGateways` | `SELECT * FROM gateway_registry ORDER BY created_at` | — |
| `upsertGateway` | 下記 | lanId, publicKeyPem, facilityId, label ?? '', tokenHash, Date.now() |
| `insertAttendance` | 下記 INSERT の後に `SELECT * FROM attendance WHERE id = ?` | 下記 |
| `isGpsPhotoReused` | `SELECT 1 AS found FROM gps_checkin_photo WHERE photo_sha256 = ? OR (user_id = ? AND exif_taken_at = ?) LIMIT 1` (改行と字下げはソースのまま) | photoSha256, userId, exifTakenAt |
| `insertGpsCheckinPhoto` | 下記 | 下記 |
| `insertCheckinEventSummary` | `INSERT INTO checkin_event_summary (id, lan_id, counts_json, received_at) VALUES (?, ?, ?, ?)` の後に `SELECT * FROM checkin_event_summary WHERE id = ?` | randomUUID(), lanId, `JSON.stringify(counts)`, receivedAt |
| `getAttendancePolicySummary` | `SELECT COUNT(*) AS count FROM attendance WHERE method = 'staff_override'` と `SELECT user_id, checked_in_at, method FROM attendance ORDER BY user_id, checked_in_at DESC` (全件) | — |
| `listAttendanceForUser` | `SELECT * FROM attendance WHERE user_id = ? ORDER BY checked_in_at DESC LIMIT 200` | userId |
| `listAttendance` | 動的 (下記) | — |
| `findMatchingReservation` | 下記 | userId, facilityId, checkedInAt, checkedInAt |

```sql
-- upsertGateway
INSERT INTO gateway_registry (lan_id, public_key_pem, facility_id, label, token_hash, created_at)
     VALUES (?, ?, ?, ?, ?, ?)
     ON CONFLICT(lan_id) DO UPDATE SET
       public_key_pem = excluded.public_key_pem,
       facility_id    = excluded.facility_id,
       label          = excluded.label,
       token_hash     = excluded.token_hash
-- 続けて getGateway(lanId) で行を返す (created_at は初回の値が残る)

-- insertAttendance (id = randomUUID()、method 既定 'passkey'、assurance 既定 'medium'、created_at = Date.now())
INSERT INTO attendance
         (id, user_id, facility_id, lan_id, checked_in_at, reservation_id, nonce, method, assurance, created_at)
       VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)

-- insertGpsCheckinPhoto (created_at = Date.now())
INSERT INTO gps_checkin_photo
         (photo_sha256, user_id, exif_taken_at, result, distance_m, attendance_id, created_at)
       VALUES (?, ?, ?, ?, ?, ?, ?)

-- findMatchingReservation
SELECT * FROM reservation
         WHERE owner_user_id = ?
           AND facility_id = ?
           AND state = 'confirmed'
           AND start_at <= ?
           AND end_at > ?
         ORDER BY start_at DESC
         LIMIT 1

-- listAttendance: where は '1 = 1' から始め、条件を ' AND ' で連結
SELECT * FROM attendance WHERE 1 = 1 [AND facility_id = ?] [AND checked_in_at >= ?] [AND checked_in_at < ?]
       ORDER BY checked_in_at DESC LIMIT 500
```

`listAttendance` の条件は `facilityId` が truthy、`from` / `to` が `number` 型のときだけ足す (順は facility → from → to)。

### 3.3 行の JSON 化 (Node + pg)

- `TEXT` → 文字列、`NULL` → `null`、`BIGINT` (oid 20) → JS 数値。値が `Number.isSafeInteger` を外れると pg の型変換で例外 `Database integer exceeds supported range` → 500。`DOUBLE PRECISION` → JS 数値。`COUNT(*)` も int8 なので数値。
- JSON のキーは `SELECT *` が返す列順 (3.1 の注意)。
- `attendance` 行の例 (正本の列順): `{"id":"…","user_id":"…","facility_id":"…","lan_id":"…","checked_in_at":1759626000000,"reservation_id":null,"nonce":"…","method":"passkey","assurance":"medium","created_at":1759626000123}`。

### 3.4 書き込みの形 (トランザクション・ロック・重複)

Node 版 PostgreSQL 層 (`server/persistence/postgres.ts`) の実際の動き:

- 全 DB 操作 (読み取りを含む) はプロセス内で 1 本の待ち行列 (`ConnectionQueue`) に直列化される。プールは `max: 4`、`connectionTimeoutMillis: 5000`、`idleTimeoutMillis: 30000`、`statement_timeout: 10000`、`application_name: 'aedilis'`。
- トランザクション外の書き込み (`prepare(...).run`) は 1 文ごとに `BEGIN` → `SELECT pg_advisory_xact_lock(17502, 2)` → `SAVEPOINT aedilis_statement_0` → 文 → `RELEASE SAVEPOINT …` → `COMMIT`。
- トランザクション内の各文は `SAVEPOINT aedilis_statement_<n>` で包み、失敗した文だけ巻き戻してトランザクションは続行できる。
- PostgreSQL の SQLSTATE `23505` は `code: 'SQLITE_CONSTRAINT_UNIQUE'`、`23503`→`SQLITE_CONSTRAINT_FOREIGNKEY`、`23514`→`SQLITE_CONSTRAINT_CHECK`、`23502`→`SQLITE_CONSTRAINT_NOTNULL`、他は `DATABASE_UNAVAILABLE` の `Error('Database operation failed')` に置き換える。
- `insertAttendance` は `code === 'SQLITE_CONSTRAINT_UNIQUE'` を `'duplicate'` にする (主キー `id` か `attendance_nonce` の衝突)。`insertGpsCheckinPhoto` は `code` が `SQLITE_CONSTRAINT` で始まれば `'duplicate'` (主キー `photo_sha256` か `gps_checkin_photo_user_taken` の衝突)。

経路ごとの書き込み:

| 経路 | 書き込み | トランザクション |
|---|---|---|
| R1・R3 | `insertAttendance` (1 文。上記の自動トランザクション + advisory lock)、続く `SELECT *` は別の自動コミット | 予約照合・挿入は別々 (原子性は `attendance_nonce` の UNIQUE に依存) |
| R2 | `transaction(db, …)` 内で `insertAttendance` → `SELECT * FROM attendance WHERE id = ?` → `insertGpsCheckinPhoto` | 1 トランザクション。`BEGIN` → `pg_advisory_xact_lock(17502, 2)` → 3 文 (各 SAVEPOINT) → `COMMIT`。attendance が `'duplicate'` なら何も書かずに `COMMIT` して `photo_reused`。写真行が `'duplicate'` なら `PhotoReusedRace` を投げて `ROLLBACK` (attendance も消える) して `photo_reused` |
| R4 | `insertCheckinEventSummary` の INSERT (自動トランザクション)、続く SELECT は別 | — |
| R7 | `upsertGateway` の INSERT … ON CONFLICT (自動トランザクション)、続く SELECT は別 | — |

冪等性・重複:

- attestation の再送は `nonce` の UNIQUE で 409 `REPLAY_DETECTED`。GPS の `nonce` は `gps:<写真の sha256 hex>`。
- GPS の写真の使い回しは、事前検査 `isGpsPhotoReused` (SHA-256 一致、または同一利用者 × 同一 `exif_taken_at`) と、記録時の UNIQUE (`photo_sha256` 主キー、`(user_id, exif_taken_at)`) の二重で `photo_reused`。
- 同日・同施設の重複出席は制限しない (CONTRACTS §6)。
- `events-summary` は冪等でない (同じ本文の再送は別行)。

### 3.5 C++ での推奨 SQL (結果を変えない置き換え)

- 重複検出は SQLSTATE に頼らず `INSERT … ON CONFLICT DO NOTHING RETURNING id` にする (Portus の DB 層は SQLSTATE を分類しない。G19)。衝突対象は Node 版で `'duplicate'` になる制約と同じ集合 (主キー + UNIQUE 索引) なので結果は同じ。SAVEPOINT も不要になる。
  - R1・R3: `INSERT INTO attendance (id, user_id, facility_id, lan_id, checked_in_at, reservation_id, nonce, method, assurance, created_at) VALUES ($1,…,$10) ON CONFLICT DO NOTHING RETURNING id`。0 行なら 409。応答に要るのは `id` だけ。
  - R2: `BEGIN` → `SELECT pg_advisory_xact_lock(17502, 2)` → 上記 attendance の INSERT (0 行なら `COMMIT` して `photo_reused`) → `INSERT INTO gps_checkin_photo (photo_sha256, user_id, exif_taken_at, result, distance_m, attendance_id, created_at) VALUES ($1,…,$7) ON CONFLICT DO NOTHING RETURNING photo_sha256` (0 行なら `ROLLBACK` して `photo_reused`) → `COMMIT`。
  - トランザクション外の単発の書き込み (R1・R3・R4・R7) も、Node 版と同じく `BEGIN` → `pg_advisory_xact_lock(17502, 2)` → 文 → `COMMIT` で包む (サイト内の他プロセスとの直列化の約束を保つ)。
- `SELECT *` は使わず列を明示し、JSON のキー順は起動時に `information_schema.columns` を `ordinal_position` 順で読んで決める (10.4)。
- `getAttendancePolicySummary` は全行を読むため Portus の `db_max_rows = 1024` を超えうる。集計を SQL へ移す (7.13 に等価な SQL)。
- `listGateways` は件数無制限。`db_max_rows` を超える場合に備え、keyset で分割して読むか上限を明示する (実運用は数件)。

---

## 4. 外部呼び出し・背景処理

### 4.1 出席 webhook (`notifyAttendance`、`server/checkin/notify.ts`)

- 呼ばれる時点: R1・R3 の記録成功後 (`checkedInAt` = attestation の `issuedAt`)、R2 の `COMMIT` 後 (`checkedInAt` = サーバー受理時刻 `now`)。応答を待たない (fire-and-forget)。
- 宛先: env `MEMORIA_WEBHOOK_URL` を呼び出しのたびに読み、trim。未設定・空白だけなら送らない。運用上は Memoria を直接ではなく Imperativus / Legatus relay の出席エンドポイントを指す (コードは宛先を強制しない)。
- 要求: `POST <url>`、ヘッダ `content-type: application/json`、本文 (キー順固定):

```json
{"type":"attendance.checked_in","userId":"<sub>","facilityId":"<facility>","checkedInAt":1759626000000,"reservationId":"<id>|null","source":"aedilis"}
```

- 応答: 2xx 以外は `console.warn("[checkin] memoria webhook non-2xx: <status>")`。例外 (接続失敗・URL 不正) は `console.warn("[checkin] memoria webhook failed: <message>")`。応答本文は読まない。再送なし、タイムアウトの指定なし (undici の既定)。リダイレクトは fetch の既定で追従する (301/302/303 は POST が GET に変わる)。出席記録の成否には影響しない。
- 個人データは `userId` だけ。

C++ への指示: Portus の `fetch` (net.hpp) は同期でリダイレクトに従わない。応答経路を塞がないよう、上限付きの送信待ち行列 + 専用ワーカー (G17) で送る。推奨: タイムアウト 10000 ms、リダイレクトは追わずに warn (Node 版との差。relay の URL はリダイレクトしない前提)、URL はログに出さない (Node 版は URL 解析失敗時のメッセージに URL が入りうる)。停止時に未送信を待たない点は Node 版と同じでよい。

### 4.2 Cernere project WS による学生プロフィール取得 (R6 の enrich)

- `CernereProjectClient.getVantanUserProfile(userId)`: 接続済みの WS へ `{"type":"module_request","request_id":"aedilis-<Date.now()>-<連番>","module":"managed_project","action":"get_user_data","payload":{"userId":"<id>","targetProjectKey":"glab","columns":["department_name","grade","name","desired_job"]}}` を送り、`module_response` の `payload` を待つ (既定 10000 ms で `cernere module_request timed out: managed_project.get_user_data`)。未接続なら即座に `cernere project WS is not connected`。`userId` が空白なら `getVantanUserProfile: userId is required`。
- 変換 `translateVantanProfile`: 4 列が全部 `null`/欠落なら `null`。それ以外は `departmentName` = 文字列なら値・他は `''`、`name` 同様、`desiredJob` = 文字列なら値・他は `null`、`grade` = 数値ならそのまま、空でない文字列で `Number()` が有限ならその数値、他は `0`。
- R6 は失敗ごとに `console.warn("[aedilis] vantan_user profile lookup failed for <userId>: <message>")` を出して当該利用者を `null` にし、一覧自体は返す。最大 500 行の一意な利用者分を同時に投げる。
- WS の接続・再接続 (5000 ms 固定間隔)・ログインは identity 領域 ([auth.md](auth.md)、G13)。本領域は「失敗しても一覧を返す」契約だけを持つ。

### 4.3 背景処理

本領域にタイマー・周期処理は無い。レート制限の掃除は `tryConsume` の中で同期的に行う (7.10)。

---

## 5. 暗号・乱数

| 用途 | Node 版 | 鍵・形式 | C++ (Portus) |
|---|---|---|---|
| attestation・位置の宣言の署名検証 | `crypto.verify(null, Buffer.from(body), key, b64urlDecode(sig))` | Ed25519 (pure)。鍵は `gateway_registry.public_key_pem` を `createPublicKey({ key, format: 'pem' })`。メッセージは **base64url 文字列のまま** の第 1 区間の UTF-8 バイト列 (復号後の JSON ではない)。署名は第 2 区間を 7.1 の寛容復号で得た 64 バイト | G4: `ed25519_verify` と PEM 読み込みを追加 |
| 登録時の鍵検査 | `createPublicKey(...).asymmetricKeyType === 'ed25519'` | 同上 | G4 |
| ゲートウェイトークン発行 | `randomBytes(32).toString('base64url')` | 32 バイト CSPRNG → パディングなし base64url 43 文字 | `base64url_encode(random_bytes(32))` |
| トークンの保存形 | `createHash('sha256').update(token, 'utf8').digest('hex')` | 64 桁小文字 hex | `hex(sha256(token))` |
| トークン比較 | `Buffer.from(hex,'hex')` 同士を長さ一致 + `timingSafeEqual` | DB の等値検索で既に一致した行に対して行う (実質常に真) | G6: 定数時間比較 (`CRYPTO_memcmp`) |
| 写真の識別 | `createHash('sha256').update(bytes).digest('hex')` | 写真全バイト (最大 10 MiB) | `hex(sha256(bytes))` |
| 行 ID | `randomUUID()` | UUID v4 小文字 | Portus `uuidv4()` (id.hpp) |
| 利用者トークン | PASETO v4.public (`server/auth.ts`) | — | [auth.md](auth.md)、G5 |

`createPublicKey` の受理範囲 (Node が OpenSSL を呼ぶ順): (1) PEM `PUBLIC KEY` (SPKI)、(2) `RSA PUBLIC KEY` (PKCS#1)、(3) `CERTIFICATE` (X.509 から公開鍵)、(4) 以上が無ければ秘密鍵 PEM (`PRIVATE KEY` 等、パスフレーズ無し) を読んで公開鍵を導出。暗号化された秘密鍵は失敗。`isValidPublicKeyPem` は結果の鍵種別が `ed25519` かだけを見るので、**Ed25519 の X.509 証明書や PKCS#8 秘密鍵の PEM も登録を通る** (秘密鍵がそのまま DB に保存される)。既存行を読めなくしないため、C++ の読み込みは同じ順で OpenSSL (`PEM_bytes_read_bio` で `PEM_STRING_PUBLIC` → `PEM_STRING_RSA_PUBLIC` → `PEM_STRING_X509` → `PEM_read_bio_PrivateKey`) を呼び、`EVP_PKEY_ED25519` 以外は検証失敗とする (10.6 のリスク)。

Ed25519 以外の鍵で検証すると Node は偽か例外 (どちらも検証失敗扱い) なので、C++ は鍵種別が違えば偽でよい。署名長が 64 でなければ偽。

---

## 6. 環境変数

| 変数 | 読む場所・時点 | 既定 | 検証 |
|---|---|---|---|
| `CHECKIN_MIN_ASSURANCE` | `service.ts` `configuredMinimumAssurance()`。`processCheckin` と R6 (`getCheckinPolicy`) の呼び出しごと | `medium` | trim 後に `low` `medium` `high` `manual` のどれか (大小区別) でなければ `medium`。空文字列も `medium`。GPS 経路には効かない |
| `CHECKIN_PASSKEY_STREAK_WARN` | `service.ts` `configuredPasskeyStreakWarning()`。R6 の呼び出しごと | `5` | `Number(値 ?? '5')` が `Number.isInteger` かつ `> 0` でなければ `5` (JS `Number()` 規則。`' 7 '`→7、`'1e1'`→10、`'0x10'`→16、`'7.0'`→7、`''`→0→5) |
| `MEMORIA_WEBHOOK_URL` | `notify.ts`。送信のたび | 未設定 = 送らない | trim 後に空なら送らない。URL の形式検査なし (不正なら送信時に warn) |

Excubitor が起動時に注入し実行中に変わらないので、C++ は起動時に 1 回読んで不変値 (`constexpr` 既定 + 起動時確定) にしてよい。テストでは方針を引数で注入する (Node のテストは `process.env` を書き換えている)。

周辺 (本領域では読まないが挙動に効く): `AEDILIS_ADMIN_IDS` (管理者判定)、`CERNERE_BASE_URL` `AEDILIS_PUBLIC_URL` (利用者トークン)、`CERNERE_PROJECT_CLIENT_ID` `CERNERE_PROJECT_CLIENT_SECRET` (4.2)、`AEDILIS_DB_BACKEND` `AEDILIS_DATABASE_URL` (DB)、`AEDILIS_DEFAULT_GATEWAY_URL` (`/api/health` の `defaultGatewayUrl`。PWA のゲートウェイ URL 初期値)、`VESTIGIUM_LOGS_DIR` `AUGUR_CONTRACT_LOG_RETENTION_DAYS` (契約ログ)。

---

## 7. 純粋関数と不変条件

すべて I/O を持たない関数として C++ に置き、DB・HTTP・時計は引数で渡す (親文書の実装境界)。

### 7.1 base64url (`b64urlEncode` / `b64urlDecode`)

- 符号化: 標準 base64 → `+`→`-`、`/`→`_`、末尾の `=` を全部除く (Portus `base64url_encode` と同じ)。
- 復号 (Node `Buffer.from(s.replace(/-/g,'+').replace(/_/g,'/'), 'base64')` の挙動): 文字を先頭から読み、`A-Z a-z 0-9 + /` (置換前の `-` `_` を含む) だけを 6 ビット値として採り、**それ以外の文字は読み飛ばし**、`=` に出会ったら打ち切る。有効文字 4 個ごとに 3 バイト、端数が 2 個なら 1 バイト、3 個なら 2 バイト、1 個なら捨てる。余りビットは検査しない。例外は起きない。
- Portus の `base64_decode` は不明文字を拒否するので使えない (lib-portus.md §7)。上記の寛容版を Aedilis 側 (または Portus に `base64_decode_lenient`) で用意し、CTest に Node で採った値を固定する。非 ASCII 文字を含む入力の Node の扱いは未確認 (10.6)。

### 7.2 attestation (`attestation.ts`)

形式: `<第 1 区間>.<第 2 区間>[.<任意の続き>]`。区間は `token.split('.')`。

`decodeAttestationPayload(token)` (署名前):
1. `body = split('.')[0]`。空なら `null`。
2. `JSON.parse(utf8(b64urlDecode(body)))` (不正 UTF-8 は U+FFFD。先頭 U+FEFF があれば JSON 不正)。例外なら `null`。
3. `isPayload`: オブジェクト (配列は `sub` 等が無いので結果的に不可) で、`sub` `placeId` `lanId` `nonce` が `string`、`issuedAt` が `number` (負・小数・`1e400` 由来の `Infinity` も通る)、`method` は欠落か `face` `face_passive` `passkey` `staff_override` `session` `password` のどれか、`assurance` は欠落か `high` `medium` `manual` `low`、`purpose` は欠落か `attendance` `mfa`。空文字列の `sub` 等も通る。同じキーが重複すれば後勝ち。
4. 通らなければ `null`。`purpose` が `location` のものは 3 で落ちる。

`verifyAttestation(token, key)`: `[body, sig] = split('.')` (**第 3 区間以降は無視**)。どちらか空なら失敗。署名検証 (5 章) が偽なら失敗。真なら `decodeAttestationPayload` と同じ解析 + `isPayload` で `payload` を返す。例外は失敗。

`verifyAttestationWithPem(token, pem)`: PEM を読めなければ失敗、読めれば `verifyAttestation`。

`isValidPublicKeyPem(pem)`: 5 章の読み込みが成功し鍵種別が Ed25519 なら真。

### 7.3 署名付き JSON と位置の宣言 (`verifySignedJson` / `peekSignedJson` / `location-statement.ts`)

- `peekSignedJson(token)`: 第 1 区間を 7.2 の 1〜2 と同じく JSON にする。どんな JSON 値でも返す (失敗は `null`)。
- `verifySignedJson(token, pem)`: `[body, sig, extra] = split('.')`。`body` か `sig` が空、または **第 3 区間が存在** すれば `null`。PEM 読み込み・署名検証が失敗なら `null`。成功なら JSON 値 (解析失敗は `null`)。
- `asStatement(o)`: オブジェクトで、`lanId` が空でない文字列、`facilityId` が文字列 (空可)、`lat` が有限数かつ `|lat| <= 90`、`lon` が有限数かつ `|lon| <= 180`、`radiusM` が有限数かつ `>= 0`、`issuedAt` が有限数、`purpose` が文字列。満たさなければ `null`。余分なキーは無視。
- `decodeLocationStatement(token) = asStatement(peekSignedJson(token))`。
- `verifyLocationStatement(token, pem)`: `asStatement(verifySignedJson(token, pem))` が非 `null` かつ `purpose === 'location'` なら返す。
- Ostiarius が作る payload のキー順は `{ lanId, facilityId, lat, lon, radiusM, issuedAt, purpose: "location" }` (CONTRACTS §6 G1)。署名は base64url 文字列に対して行うので、C++ 側でキー順を問う処理は無い。

### 7.4 `processCheckin(db, attestation, { subjectUserId?, gatewayLanId? }, now = Date.now())`

`now` は呼び出し直後に 1 回取る。この順で判定し、最初に当たった結果を返す:

1. `decoded = decodeAttestationPayload(attestation)`。`null` なら:
   - `isSignedLocationStatement`: `decodeLocationStatement` が非 `null` で、その `lanId` の gateway が存在し、`verifyLocationStatement(attestation, gateway.public_key_pem)` が非 `null` → **403** `purpose_mismatch` / `PURPOSE_MISMATCH`。
   - それ以外 → **400** `attestation_malformed` / `ATTESTATION_MALFORMED`。
2. `gateway = getGateway(decoded.lanId)` が無い → **400** `unknown_gateway` / `UNKNOWN_GATEWAY`。
3. `verifyAttestationWithPem(attestation, gateway.public_key_pem)` が失敗 → **400** `attestation_invalid` / `ATTESTATION_INVALID`。
4. `payload.placeId !== gateway.facility_id` → **403** `gateway_facility_mismatch` / `GATEWAY_FACILITY_MISMATCH`。
5. `gatewayLanId` が truthy かつ `payload.lanId !== gatewayLanId` → **403** `gateway_mismatch` / `GATEWAY_MISMATCH`。
6. `(payload.purpose ?? 'attendance') !== 'attendance'` → **403** `purpose_mismatch` / `PURPOSE_MISMATCH`。
7. `subjectUserId` が truthy かつ `payload.sub !== subjectUserId` → **403** `subject_mismatch` / `SUBJECT_MISMATCH`。
8. `method = payload.method ?? 'passkey'`、`assurance = payload.assurance ?? 'medium'`。`method !== 'staff_override'` かつ `RANK[assurance] < RANK[CHECKIN_MIN_ASSURANCE]` → **403** `assurance_too_low` / `ASSURANCE_TOO_LOW`。`RANK = { low: 0, medium: 1, high: 2, manual: 3 }`。
9. `now - payload.issuedAt > 120000` (`FRESHNESS_MS`) → **400** `attestation_stale` / `ATTESTATION_STALE`。ちょうど 120000 ms 前は受理。**未来の `issuedAt` は無条件に通る** (片側判定)。
10. `reservation = findMatchingReservation(payload.sub, payload.placeId, payload.issuedAt)`。
11. `insertAttendance({ userId: sub, facilityId: placeId, lanId: payload.lanId, checkedInAt: issuedAt, reservationId: reservation?.id ?? null, nonce, method, assurance })` が `'duplicate'` → **409** `replay_detected` / `REPLAY_DETECTED`。
12. `notifyAttendance({ userId: sub, facilityId: placeId, checkedInAt: issuedAt, reservationId })`。
13. `{ ok: true, attendanceId, matchedReservation: reservation?.id ?? null }`。

数値の注意 (PostgreSQL 版の実挙動): pg は JS 数値の引数を `String(n)` で送る。`issuedAt` が整数でない (`1.5`)・`1e21` 以上・`Infinity` なら手順 10 の SQL が int8 変換で失敗して 500 (記録されない)。`2^53` 以上 `2^63` 未満の整数は INSERT まで成功し、直後の `SELECT *` の int8→数値変換で 500 になり、**行は残る** (以後その利用者の R5 と R6 が毎回 500)。C++ 推奨: 手順 10 の前に「整数かつ `|issuedAt| <= 2^53-1`」でなければ書き込まずに 500 を返す (応答は Node 版と同じで、毒行だけを作らない)。

文字列に U+0000 を含む値 (`lanId` など) は PostgreSQL が拒否して 500 (手順 2 は署名検証より前なので、認証済み利用者なら誰でも起こせる)。C++ も DB に渡す前の失敗として 500 でよい。

### 7.5 attestation 経路の方針値

- `getCheckinPolicy()` = `{ minAssurance, passkeyStreakWarning }` (6 章)。
- `staff_override` は assurance に関係なく受理。最低 `manual` なら `manual` (と `staff_override`) だけ通る。
- GPS 経路は `CHECKIN_MIN_ASSURANCE` を見ずに `assurance: 'low'` で記録する。

### 7.6 GPS 入力の検査 (`parseGpsCheckinForm`)

`field(name)`: 値が文字列 (ファイルでない) で、JS `String.prototype.trim` 後に空でなければ trim 後の値、他は `null`。trim の対象は U+0009〜U+000D、U+0020、U+00A0、U+1680、U+2000〜U+200A、U+2028、U+2029、U+202F、U+205F、U+3000、U+FEFF。

`numberField(name)`: `field` が `null` なら `null`。JS `Number(s)` (下記) が有限ならその値、他は `null`。

`timeField(name)`: `numberField` が非 `null` ならそれ。そうでなければ `Date.parse(field)` が有限ならその値、他は `null`。

JS `Number(s)` の規則 (Portus G15。C++ 移植用に固定):
1. 前後の上記空白を除く。空なら `0` (`field` が空を除くので本経路では起きない)。
2. `0x`/`0X` + 16 進数字 1 個以上、`0o`/`0O` + 8 進、`0b`/`0B` + 2 進 (符号不可、小数不可)。
3. それ以外は `[+-]?` に続けて `Infinity`、または `数字+ ('.' 数字*)? 指数?`、または `'.' 数字+ 指数?` (指数 = `[eE][+-]?数字+`)。先頭の 0 は許す (`007` = 7)。`_` 区切りは不可。
4. どれにも合わなければ `NaN`。値は最近接偶数丸めで double にする (`std::from_chars` 相当)。`Infinity` は有限判定で落ちる。

`Date.parse` (positionAt の数値でない場合): V8 は ES の Date Time String Format (`YYYY`、`YYYY-MM`、`YYYY-MM-DD`、`±YYYYYY…`、続けて任意で `THH:mm`、`:ss`、`.小数`、`Z` か `±HH:mm`) に加え、独自の旧形式 (`2026/10/05 10:00`、`Oct 5 2026` など) も受ける。日付だけの ISO は UTC、時刻付きでオフセットの無いものと旧形式はプロセスのローカル時刻。C++ 推奨は ES の ISO 形式だけを V8 と同じ範囲検査 (7.9.4 と同じ: 月 1〜12、日 1〜31 で月末超過は繰り越し、時 0〜23 か `24:00:00`、分・秒 0〜59、オフセット時 0〜23・分 0〜59、小数は先頭 3 桁) で実装し、オフセットなし時刻は OS のローカル時刻で解釈、旧形式は `NaN` (`invalid_input`) とする。旧形式の差は 10.6 に記録。CONTRACTS は「epoch ms の数値文字列、ISO 8601 も可」で、GLAB は数値文字列を送る。

判定 (この順に計算し、どれか 1 つでも外れたら `invalid_input`):

- `locationStatement` が `null`、`lat` が `null` か `< -90` か `> 90`、`lon` が `null` か `< -180` か `> 180`、`accuracyM` が `null` か `<= 0`、`positionAt` が `null`。
- 次に `photo` がファイルでない (欠落・文字列欄) → `invalid_input`。
- `mime = photo.type.toLowerCase()` が `image/jpeg` か `image/heic` と完全一致しない (パラメータ付き `image/jpeg; x=y` や `image/jpg` `image/heif` も不可)、`photo.size === 0`、`photo.size > 10485760` → `photo_invalid`。File の `type` は部分の `Content-Type` で、U+0020〜U+007E 以外を含めば空文字列になる (undici の File 正規化)。
- 本体を読み、長さが 10,485,760 を超えるか `matchesPhotoMagic(bytes, mime)` が偽 → `photo_invalid`。
- 成功: `{ locationStatement, lat, lon, accuracyM, positionAt, photo: { bytes, mime } }`。

`accuracyM` の上限 (100) はここでは見ない (7.7 の `accuracy_too_low`)。

### 7.7 `processGpsCheckin(db, input, userId, now = Date.now())`

`now` は呼び出し直後に 1 回取る (本文の解析後)。この順:

1. `decoded = decodeLocationStatement(input.locationStatement)` が `null` → `statement_invalid`。
2. `gateway = getGateway(decoded.lanId)` が無い → `unknown_gateway`。
3. `statement = verifyLocationStatement(input.locationStatement, gateway.public_key_pem)` が `null` (署名不正・区間数が 2 でない・`purpose !== 'location'`) → `statement_invalid`。
4. `statement.facilityId !== gateway.facility_id` → `facility_mismatch`。
5. `|now - statement.issuedAt| > 900000` (`STATEMENT_FRESHNESS_MS`、両側) → `statement_stale`。ちょうど 15 分は受理。
6. `input.accuracyM > 100` (`MAX_ACCURACY_M`) → `accuracy_too_low`。100 は受理。
7. `allowedM = statement.radiusM + input.accuracyM`、`distanceM = haversineMeters(statement.lat, statement.lon, input.lat, input.lon)`。`distanceM > allowedM` → `out_of_range`。
8. `|now - input.positionAt| > 300000` (`POSITION_WINDOW_MS`) → `invalid_input`。ちょうど 5 分は受理。
9. `exif = readPhotoExif(bytes, mime)` (7.9)、`takenAt = exifTakenAtMs(exif, '+09:00')` (`FACILITY_UTC_OFFSET`)。`null` → `exif_missing`。
10. `|now - takenAt| > 600000` (`EXIF_TIME_WINDOW_MS`) → `exif_time_out_of_window`。ちょうど 10 分は受理。
11. `exif.gpsLat` と `exif.gpsLon` が両方あるときだけ、`haversineMeters(statement.lat, statement.lon, gpsLat, gpsLon) > allowedM` → `exif_location_out_of_range`。
12. `photoSha256 = hex(sha256(bytes))`。`isGpsPhotoReused({ photoSha256, userId, exifTakenAt: takenAt })` → `photo_reused`。
13. `reservation = findMatchingReservation(userId, statement.facilityId, now)` (照合はサーバー時刻。`positionAt` ではない)。
14. `roundedDistanceM = jsRound(distanceM * 10) / 10` (`jsRound(x)`: `r = floor(x)`、`x - r >= 0.5` なら `r + 1`。`Math.round` と同じ)。
15. 3.4 の 1 トランザクションで `insertAttendance({ userId, facilityId: statement.facilityId, lanId: statement.lanId, checkedInAt: now, reservationId, nonce: 'gps:' + photoSha256, method: 'gps', assurance: 'low' })` と `insertGpsCheckinPhoto({ photoSha256, userId, exifTakenAt: takenAt, result: 'accepted', distanceM: roundedDistanceM, attendanceId })`。どちらかの重複 → `photo_reused`。
16. `notifyAttendance({ userId, facilityId: statement.facilityId, checkedInAt: now, reservationId })`。
17. `{ ok: true, attendanceId, matchedReservation, distanceM: roundedDistanceM }` (HTTP 応答は `ok` と `attendanceId` だけ)。

不変条件 (C-3): 拒否は上表の固定語彙 13 語だけ。受理行は `method = 'gps'`、`assurance = 'low'`。写真行は `photo_sha256` `user_id` `exif_taken_at` `result` `distance_m` `attendance_id` `created_at` だけで、写真本体・Exif の位置は保存しない。

`distance_m` を PostgreSQL へ送る文字列は JS の `String(n)` (最短往復表記) と同じにする (`std::to_chars` の最短表記。`%.17g` は不可)。

### 7.8 haversine (`geo.ts`)

```
EARTH_RADIUS_M = 6371008.8
toRad(d) = (d * π) / 180          // 掛けてから割る (演算順を守る)
dLat = toRad(lat2 - lat1)          // 差を取ってから変換
dLon = toRad(lon2 - lon1)
a = sin(dLat / 2)^2 + (cos(toRad(lat1)) * cos(toRad(lat2))) * sin(dLon / 2)^2
d = (2 * EARTH_RADIUS_M) * asin(min(1, sqrt(a)))
```

`x^2` は `x * x` (1 回丸め)。`π` は `3.141592653589793`。V8 の `sin` `cos` `asin` は fdlibm 移植で、C++ 標準ライブラリと末位 1 ulp 違いうる。影響は境界ちょうどの判定と `distance_m` の 0.1 m 丸めの稀な差だけ (10.6)。

### 7.9 写真の Exif (`exif/*.ts`) — バイト単位の仕様

全体の不変条件:

- 入力は写真全体のバイト列 `B` (<= 10,485,760)。**境界検査は常に `B` 全体 (TIFF 解析では切り出した TIFF 範囲 `T` 全体) に対して行い、箱やセグメントの境界では行わない** (Node は箱の外の後続バイトを読むことがあり、それを再現する)。
- 解析失敗は例外ではなく「Exif なし」(`{}`)。プロセスを止めない。
- 走査量: JPEG は 1 反復で 1 バイト以上進む (最大約 1,000 万反復)、HEIC の箱は 1 個 8 バイト以上、TIFF の IFD は最大 3 個 × 1024 エントリ。**HEIC の `iloc` だけは Node 版に非線形の走査がある** (7.9.3 の注意)。

#### 7.9.0 入口 (`index.ts`)

```
matchesPhotoMagic(B, mime) = (mime == "image/jpeg") ? isJpeg(B) : isHeic(B)
readPhotoExif(B, mime):
  tiff = (mime == "image/jpeg") ? extractJpegTiff(B) : extractHeicTiff(B)
  if tiff が null → {}
  r = parseTiffExif(tiff)          // 長さ 0 の tiff も渡す (Node の空 Buffer は truthy)
  return r が null なら {} 、他は r
```

#### 7.9.1 JPEG (`jpeg.ts`)

```
isJpeg(B) = |B| >= 3 && B[0] == 0xFF && B[1] == 0xD8 && B[2] == 0xFF

extractJpegTiff(B):
  if !isJpeg(B) → null
  at = 2
  while at + 4 <= |B|:
    if B[at] != 0xFF → null
    m = B[at + 1]
    if m == 0xFF: at += 1; continue                 // 詰め物の 0xFF
    if m == 0xDA (SOS) or m == 0xD9 (EOI) → null
    len = BE16(B[at+2], B[at+3])
    if len < 2 or at + 2 + len > |B| → null
    start = at + 4 ; segEnd = at + 2 + len
    if m == 0xE1 and start + 6 <= |B| and B[start .. start+6) == "Exif\0\0" (45 78 69 66 00 00):
      return B[start + 6 .. segEnd)  // segEnd < start + 6 なら長さ 0
    at = segEnd
  return null
```

- 6 バイトの比較はセグメント境界を見ない (`len < 8` の APP1 では後続セグメントのバイトと比べる)。一致すれば長さ 0 の TIFF を返して走査を終える (結果は `{}`)。
- RSTn (`D0`〜`D7`)・`TEM` (`01`)・2 個目の `SOI` (`D8`) も長さ付きセグメントとして読む (特別扱いしない)。
- 最初に見つかった APP1 Exif だけを使う。

#### 7.9.2 TIFF/Exif IFD (`tiff.ts`)

```
TYPE_SIZE = {1:1, 2:1, 3:2, 4:4, 5:8, 7:1, 9:4, 10:8}   // 6, 8, 11, 12 などはここに無く 0 扱い
MAX_IFD_ENTRIES = 1024
need(at, len): at + len > |T| なら失敗
u16(at) / u32(at): need の後、バイト順 (II = LE, MM = BE) で読む

parseTiffExif(T):
  if |T| < 8 → null
  T[0..2) が "II" なら LE、"MM" なら BE、他 → null
  if u16(2) != 42 → null
  ifd0 = readIfd(u32(4))                      // オフセット 0〜7 を指してもよい (結果的に失敗が多い)
  fields = {}
  if ifd0 に tag 0x8769 (ExifIFD) があれば:
    exif = readIfd(u32(ifd0[0x8769].valueOffset))   // エントリの type・count は検査しない
    fields.dateTimeOriginal   = ascii(exif[0x9003]) (空文字列なら未設定)
    fields.offsetTimeOriginal = ascii(exif[0x9011]) (空文字列なら未設定)
  if ifd0 に tag 0x8825 (GPS IFD) があれば:
    fields に readGps(u32(ifd0[0x8825].valueOffset)) を足す
  return fields
  // どこかで失敗 (need・件数超過) すれば全体 null (途中までの項目も捨てる)

readIfd(off):
  count = u16(off) ; if count > 1024 → 失敗
  for i in 0 .. count-1:
    at = off + 2 + 12*i
    tag = u16(at) ; type = u16(at+2) ; n = u32(at+4)
    size = TYPE_SIZE.get(type, 0) * n                 // 64 ビットで計算 (最大 8 * (2^32-1))
    valueOffset = (size <= 4) ? at + 8 : u32(at + 8)  // size <= 4 なら at+8.. は読まない・検査しない
    map[tag] = { type, n, valueOffset }               // 同じ tag は後勝ち
  return map
  // 「次の IFD」オフセットは読まない。IFD1・Interop など他のポインタも辿らない (循環は起きない)

ascii(e):
  if e 無し or e.type != 2 or e.n == 0 → 未設定
  need(e.valueOffset, e.n)
  s = latin1(T[e.valueOffset .. e.valueOffset + e.n))   // 1 バイト = 1 文字 (U+0000〜U+00FF)
  最初の 0x00 で切る
  前後から {0x09,0x0A,0x0B,0x0C,0x0D,0x20,0xA0} を除く     // JS trim を latin1 に当てた集合
  return s

degrees(e):
  if e 無し or e.type != 5 or e.n < 3 → 未設定
  total = 0.0
  for i in 0..2:
    num = u32(e.valueOffset + 8*i) ; den = u32(e.valueOffset + 8*i + 4)
    if den == 0 → 未設定 (以降は読まない)
    total += (double(num) / double(den)) / {1.0, 60.0, 3600.0}[i]
  return total

readGps(off):
  g = readIfd(off)
  lat = degrees(g[0x0002]) ; lon = degrees(g[0x0004])
  if lat か lon が未設定 → {} (参照 tag は読まない)
  latRef = ascii(g[0x0001]) ; lonRef = ascii(g[0x0003])
  return { gpsLat: latRef == "S" ? -lat : lat, gpsLon: lonRef == "W" ? -lon : lon }
```

- 参照は trim 後に大文字 `S` / `W` と完全一致のときだけ負にする (`s` や欠落は正)。緯度経度の値域は検査しない。
- 読む順番は上のとおり (失敗するかどうかが順に依存する。例: `degrees` の i=0 で `den == 0` なら i=1 以降の範囲外は問題にならない)。

#### 7.9.3 HEIC (`heic.ts`)

```
isHeic(B) = |B| >= 12 && B[4..8) == "ftyp"        // ブランドは見ない

readBoxes(B, from, to):             // 例外を投げない
  boxes = [] ; at = from
  while at + 8 <= to:
    size = BE32(B[at..]) ; type = latin1(B[at+4 .. at+8)) ; header = 8
    if size == 1:
      if at + 16 > to → break
      size = BE64(B[at+8..]) ; header = 16
    else if size == 0:
      size = to - at
    if size < header or at + size > to → break     // 64 ビットの size は「to - at を超える」で判定
    boxes += { type, start: at + header, end: at + size }
    at += size
  return boxes

extractHeicTiff(B):
  if !isHeic(B) → null
  meta = readBoxes(B, 0, |B|) の最初の "meta"            ; 無ければ null
  kids = readBoxes(B, meta.start + 4, meta.end)        // FullBox の version/flags 4 バイトを飛ばす
  iinf = kids の最初の "iinf" ; iloc = kids の最初の "iloc" ; どちらか無ければ null
  itemId = findExifItemId(B, iinf) ; null なら null
  ext = findItemExtent(B, iloc, itemId)
  if ext が null or ext.length < 4 or ext.offset + ext.length > |B| → null    // 加算は桁あふれ検査付き
  tiffStart = ext.offset + 4 + BE32(B[ext.offset..])
  end = ext.offset + ext.length
  return tiffStart < end ? B[tiffStart .. end) : null
  // 下の関数の「失敗」はすべて extractHeicTiff の null

findExifItemId(B, iinf):
  version = B[iinf.start] (B の外なら「0 でない」扱い)
  entriesFrom = iinf.start + 4 + (version == 0 ? 2 : 4)    // entry_count は読まない
  for infe in readBoxes(B, entriesFrom, iinf.end):
    if infe.type != "infe" → 次
    v = B[infe.start]
    if v が B の内側 and v < 2 → 次                          // B の外 (undefined) は「< 2 でない」
    at = infe.start + 4
    itemId = (v == 2) ? BE16(B[at..]) : BE32(B[at..])      // B の外なら失敗
    at += (v == 2) ? 2 : 4
    at += 2                                                // item_protection_index
    if latin1(B[at .. min(at+4, |B|))) == "Exif" → return itemId   // 4 バイト未満なら不一致
  return null

findItemExtent(B, iloc, itemId):
  version = B[iloc.start] (B の外なら下の比較はすべて偽)
  hasConstruction = (version == 1 or version == 2)
  at = iloc.start + 4
  sizes = BE16(B[at..]) ; at += 2                          // B の外なら失敗
  offsetSize = (sizes >> 12) & 0xF ; lengthSize = (sizes >> 8) & 0xF
  baseOffsetSize = (sizes >> 4) & 0xF
  indexSize = hasConstruction ? (sizes & 0xF) : 0          // 0〜15。値は検査しない (読まずに飛ばすだけ)
  idSize = (version < 2) ? 2 : 4                           // version が B の外なら 4
  itemCount = idSize == 2 ? BE16 : BE32 ; at += idSize
  for i in 0 .. itemCount-1:
    id = idSize == 2 ? BE16 : BE32 ; at += idSize
    cm = 0
    if hasConstruction: cm = BE16(B[at..]) & 0xF ; at += 2
    at += 2                                                // data_reference_index (読まない)
    base = readUInt(at, baseOffsetSize) ; at += baseOffsetSize
    extentCount = BE16(B[at..]) ; at += 2
    first = null
    for e in 0 .. extentCount-1:
      at += indexSize
      off = readUInt(at, offsetSize) ; at += offsetSize
      len = readUInt(at, lengthSize) ; at += lengthSize
      if e == 0: first = { offset: base + off, length: len }
    if id == itemId: return (cm == 0) ? first : null       // construction_method 0 だけ扱う
  return null

readUInt(at, size):
  size 0 → 0 (読まない・境界検査もしない)
  size 4 → BE32(B[at..]) ; size 8 → BE64(B[at..])         // B の外なら失敗
  それ以外 → 失敗 (呼ばれたときだけ。extentCount == 0 なら offsetSize の不正は表に出ない)
```

- 8 バイトの値は Node では double に丸められるが、`2^53` を超える値は必ず `|B|` を超えるので、64 ビット整数 + 桁あふれ検査付き加算 (あふれたら「範囲外」) で判定結果は一致する。
- **Node 版の CPU 枯渇**: `offsetSize = lengthSize = indexSize = 0` だと内側の extent ループはバイトを読まず `at` も進まないまま `extentCount` (最大 65535) 回回る。`itemCount` を大きくし、各 item を 6 バイト (id 2 + data_reference_index 2 + extentCount 2 = `0xFFFF`) で並べると、数百 KB の HEIC で数十億回の空回りになる (Exif の `infe` が必要)。C++ は次の等価変換で O(1) にする: 1 item の extent 列で読むのは各 extent の `at + indexSize` (offset、`offsetSize > 0` のとき) と `at + indexSize + offsetSize` (length、`lengthSize > 0` のとき) だけで位置は単調に増えるので、「`extentCount >= 1` なら最初の extent を読み、`offsetSize` / `lengthSize` が 0/4/8 以外なら失敗、最後の extent の読み取りが `B` に収まるか (`at0 + (extentCount-1) * stride + …`、`stride = indexSize + offsetSize + lengthSize`、桁あふれ検査付き) だけを確かめ、`at += extentCount * stride`」とする。結果は Node と同じで、走査量は item 数 (最大 `|B| / 6`) に比例する。
- 境界は `B` 全体で見る (箱の外の後続バイトを読む Node の挙動を再現)。Lorica では `B` 全体の `byte_view` に対する絶対オフセットの `subview(off, n)` で読む (L-1: `byte_view` から整数を読む口が無いので 1 バイトずつ組み立てるか、元の `std::span` から都度 `byte_reader` を作って `skip(off)` する)。

#### 7.9.4 撮影時刻 (`exifTakenAtMs`)

```
DATETIME_RE = ^(\d{4}):(\d{2}):(\d{2}) (\d{2}):(\d{2}):(\d{2})$      // \d は ASCII 0-9
OFFSET_RE   = ^[+-]\d{2}:\d{2}$

exifTakenAtMs(fields, defaultOffset = "+09:00"):
  m = dateTimeOriginal があれば DATETIME_RE で照合 ; 無い・不一致 → null
  offset = (offsetTimeOriginal があり OFFSET_RE に一致) ? offsetTimeOriginal : defaultOffset
  return Date.parse("Y-M-DTh:mi:s" + offset) が有限ならその値、他は null
```

`Date.parse` の結果 (V8) を C++ で再現する規則:

- 月 `1..12`、日 `1..31` でなければ `null` (`0000:00:00 00:00:00` はここで `null`)。日は月の長さを見ず、超過分は翌月へ繰り越す (`2026:02:30` は 3 月 2 日)。年 `0000` も有効。
- 時 `0..23` かつ分・秒 `0..59`、または `24:00:00` ちょうど (翌日 0 時) でなければ `null`。
- オフセットの時 `0..23`、分 `0..59` でなければ `null`。**`+24:00` や `+09:60` は OFFSET_RE に一致するので既定値に戻らず `null` (結果は `exif_missing`)**。
- 値 = `(days_from_civil(Y, M, 1) + (D - 1)) * 86400000 + ((h*60 + mi)*60 + s) * 1000 - sign * (oh*60 + om) * 60000`。

### 7.10 レート制限 (`SlidingWindowLimiter`)

```
hits: map<key, 時刻列>
tryConsume(key, now):
  recent = hits[key] (無ければ空) のうち now - t < windowMs のもの
  if |recent| >= limit: hits[key] = recent ; return false     // 拒否は記録しない
  recent に now を足す ; hits[key] = recent
  prune(now) ; return true
prune(now):
  if |hits| < 1024 → 何もしない
  全キーについて、全時刻が now - t >= windowMs (空列を含む) ならキーを消す
```

- `limit = 5`、`windowMs = 60000`、キーは認証済み `userId`。プロセス内だけ (再起動で消える、複数プロセスで共有しない)。
- 例: `limit 2, window 1000` で `t=0` 真、`t=10` 真、`t=20` 偽、`t=1001` 真 (テスト固定)。
- C++: ワーカースレッドから並行に呼ばれるので排他する。時刻は注入可能にし、本番は Node と同じ壁時計 ms (単調時計にしても差は時計の巻き戻し時だけ)。

### 7.11 ゲートウェイトークン (`gateway-token.ts`) と `authorizedGateway`

- `gatewayTokenFromAuthorization(h)`: `h` が空なら `null`。`/^Bearer ([A-Za-z0-9_-]{32,})$/` (大小区別の `Bearer`、空白 1 個、32 文字以上、後続なし) に一致すれば捕獲部分。複数の `Authorization` ヘッダは `, ` で連結された値になり一致しない。
- `authorizedGateway`: トークン → `hashGatewayToken` → `getGatewayByTokenHash` → 行があり `tokenHashesMatch(hash, row.token_hash)` なら行。`token_hash = ''` の旧行はどのトークンでも引けない (再登録が必要)。
- `tokenHashesMatch(a, b)`: hex を復号 (Node は最初の不正な 2 文字で打ち切り) し、長さが同じなら定数時間比較。

### 7.12 件数サマリーの検査と保存形 (`isCountSummary`、`JSON.stringify(counts)`)

- 受理条件: `counts` が `null` でないオブジェクトで配列でなく、全値が `number` で `Number.isSafeInteger` かつ `>= 0`。`{}` は受理。`-0` は受理し `0` として保存。`4.0` `1e2` は整数として受理。
- `counts_json` は JS `JSON.stringify` の出力と **バイト単位で同じ** にする:
  - キーの順: 配列添字の形のキー (`"0"`〜`"4294967294"` の正規の 10 進表記。先頭 0 なし) を数値昇順に先に、残りを本文に現れた順。同じキーが重複したら位置は最初、値は最後。
  - 数値: 安全整数なので 10 進整数表記。
  - 文字列のエスケープ: `"`→`\"`、`\`→`\\`、U+0008→`\b`、U+000C→`\f`、U+000A→`\n`、U+000D→`\r`、U+0009→`\t`、他の U+0000〜U+001F→`\u00xx` (小文字 hex)、対になっていないサロゲート→`\udxxx` (小文字)。U+007F と U+2028/U+2029 はそのまま。
  - Portus の `json_quote` は U+0008/U+000C を `\u0008`/`\u000c`、U+007F を `\u007f` にし、`Json::parse` は孤立サロゲートを U+FFFD にするため一致しない (10.3)。段階 0 で解消した: 出力は D-2、孤立サロゲートは `JsonParseLimits::lone_surrogates` で残せる。

### 7.13 passkey 連続利用の集計 (`getAttendancePolicySummary(db, threshold)`)

Node の手順:
1. `staffOverrideCount` = `method = 'staff_override'` の件数。
2. 全行を `user_id, checked_in_at DESC` 順に読み、利用者ごとに UTC 日付 (`new Date(ms).toISOString().slice(0, 10)`) → その日の method の集合。
3. 利用者ごとに「集合がちょうど `{passkey}` の日」を文字列降順に並べ、`Date.parse(date + 'T00:00:00.000Z')` の差がちょうど 86,400,000 なら連続 +1、そうでなければ 1 から数え直し、最長を `longest`。
4. `longest >= threshold` の利用者を `{ userId, days: longest }` として、利用者が最初に現れた順 (= `ORDER BY user_id` の照合順) で並べる。

C++ 推奨 SQL (日番号 `floor(ms / 86400000)` は UTC 日付と 1 対 1。`bool_and(method = 'passkey')` は「集合がちょうど {passkey}」と同値):

```sql
WITH d AS (
  SELECT user_id, floor(checked_in_at::numeric / 86400000)::bigint AS day
    FROM attendance
   GROUP BY user_id, floor(checked_in_at::numeric / 86400000)
  HAVING bool_and(method = 'passkey')
), r AS (
  SELECT user_id, day - row_number() OVER (PARTITION BY user_id ORDER BY day) AS run
    FROM d
)
SELECT user_id, max(n) AS days
  FROM (SELECT user_id, run, count(*) AS n FROM r GROUP BY user_id, run) s
 GROUP BY user_id
HAVING max(n) >= $1
 ORDER BY user_id
```

差が出る極端な値: `|checked_in_at| > 8.64e15` の行があると Node は `toISOString` の `RangeError` で R6 が毎回 500。年が 0000〜9999 の外の日付は Node の文字列ソート・`Date.parse` が拡張年表記で崩れる。いずれも未来の `issuedAt` を署名した attestation でしか作れない (7.4 の C++ 推奨で `2^53` 超は書き込まれない)。C++ はこの範囲を検査して 500 にするか、差として記録する (10.6)。

### 7.14 `numQuery` と int8 引数

- `numQuery(v)`: `v === undefined` → 未指定。`Number(v)` (7.6 の規則、空・空白だけは 0) が有限ならその値、他は未指定。
- pg は JS 数値を `String(n)` で送るので、int8 列との比較・挿入で次のときだけ成功する: `n` が整数で `-2^63 <= n < 2^63`。小数・`1e21` 以上 (指数表記)・範囲外は SQLSTATE `22P02` / `22003` で 500。C++ は同じ条件を満たさなければ DB に送らず 500 とする。

### 7.15 ID・文字列の不変条件

- `attendance.id`・`checkin_event_summary.id` は UUID v4。`attendance.nonce` は attestation の `nonce` (任意の文字列) か `gps:<64 桁 hex>`。
- `method` の値域は `face` `face_passive` `passkey` `staff_override` `session` `password` `gps`、`assurance` は `high` `medium` `manual` `low`。
- 位置の宣言の `facilityId` と attestation の `placeId` は登録ゲートウェイの `facility_id` と一致したものだけが記録される。

---

## 8. Augur 契約

`augur.contracts.json` で本領域に関わる契約 (`mode: "observe"`、`sample: 1`):

| ID | criterion (原文) | symbol / file / module |
|---|---|---|
| C-2 | `C-2 processCheckin(db, attestation, authorization): purpose 欠落または "attendance" は従来通り受理し、それ以外 (例 "mfa") は purpose_mismatch (403, code PURPOSE_MISMATCH) で拒否する。browser 経路 (subjectUserId) と kiosk 直送 gateway-verify 経路 (gatewayLanId) の両方に適用される` | `processCheckin` / `server/checkin/service.ts` / `contracts/checkin-purpose.contract.ts` |
| C-3 | `C-3 processGpsCheckin(db, input, userId): 拒否は固定語彙のエラーコードのみで返し、受理時は attendance に method="gps"・assurance="low" で記録し、写真行には SHA-256・撮影時刻・判定結果・距離だけを残す (写真本体・Exif 位置は保存しない)` | `processGpsCheckin` / `server/checkin/gps-service.ts` / `contracts/gps-checkin.contract.ts` |
| C-4 | `C-4 processCheckin(db, attestation, authorization): purpose "location" の位置の宣言は出席として受理しない (署名が正規なら purpose_mismatch 403)` | `processCheckin` / `server/checkin/service.ts` / `contracts/location-purpose.contract.ts` |

述語 (`post` のみ):

- C-2 `post(result, _db, attestation)`: `payload = decodeAttestationPayload(attestation)`。`null` なら真。`(payload.purpose ?? 'attendance') === 'attendance'` なら真。それ以外は `result.ok === false && result.status === 403 && result.code === 'PURPOSE_MISMATCH'`。
- C-3 `post(result, db)`: 拒否なら `error` が `invalid_input` `statement_invalid` `unknown_gateway` `facility_mismatch` `statement_stale` `accuracy_too_low` `out_of_range` `photo_invalid` `exif_missing` `exif_time_out_of_window` `exif_location_out_of_range` `photo_reused` `rate_limited` のどれか。受理なら `SELECT method, assurance FROM attendance WHERE id = ?` が `gps` / `low`、`SELECT * FROM gps_checkin_photo WHERE attendance_id = ?` の行が存在し、そのキーが全部 `photo_sha256` `user_id` `exif_taken_at` `result` `distance_m` `attendance_id` `created_at` のどれかで、`photo_sha256` が `/^[0-9a-f]{64}$/`。
- C-4 `post(result, _db, attestation)`: `payload = peekSignedJson(attestation)`。`payload` が falsy か `payload.purpose !== 'location'` なら真。それ以外は `result.ok === false`。

現状の実行時: `augur.inject.json` の `include` は `server/meetings/scoped-sessions.ts` だけで、`service.ts` / `gps-service.ts` に織り込み (`augur-inject` 行) が無い。C-2〜C-4 は本番では観測されていない。また C-3 の述語は better-sqlite3 の同期 API (`db.prepare(...).get`) を使うため、PostgreSQL で織り込むと述語が例外 (`contract predicate threw`) になる。

C++ への指示: C-2〜C-4 は CTest の検査として必ず置く (9 章の該当ケースに述語を重ねる)。実行時観測は親文書どおり Actio `cpp/include/augur` と同じ形 (G20) で、C-2・C-4 は I/O の無い述語なので本番で観測してよい。C-3 は受理時に 2 回の読み取りが要るため、本番では観測しないか、同じトランザクション内で読んだ値を渡す形にする。観測結果は `contracts.jsonl` (JST の日替わり回転) へ記録し、引数・結果は記録しない。

`server/contracts/` には本領域の契約は無い (会議の C-5・C-6 だけ)。

---

## 9. 既存テストが固定している振る舞い

C++ の CTest へ写す。SQLite の in-memory DB を使うテストは、PostgreSQL の隔離 DB (各ケースで 4 表 + `reservation` を空にする) に置き換える。署名は各ケースで Ed25519 鍵を生成し、第 1 区間 = `b64urlEncode(JSON.stringify(payload))`、第 2 区間 = `b64urlEncode(Ed25519(第 1 区間の ASCII))`。

### 9.1 `test/checkin.test.ts`

前提: gateway `lan-1` / 施設 `room-101` / label `Room 101` / tokenHash `test-token-hash`、利用者 `user-alice`、payload 既定 `{ sub: 'user-alice', placeId: 'room-101', lanId: 'lan-1', nonce: 'nonce-<乱数>', issuedAt: Date.now() }`。

| ケース | 期待 |
|---|---|
| upserts and reads a gateway | `getGateway('lan-1').facility_id == 'room-101'` |
| updates the key on re-upsert (PK = lan_id) | `upsertGateway({ lanId:'lan-1', publicKeyPem:'PEM2', facilityId:'room-2', tokenHash:'replacement-token-hash' })` 後、`public_key_pem == 'PEM2'`、`facility_id == 'room-2'`、`listGateways` は 1 件 |
| returns null for an unknown gateway | `getGateway('no-such-lan')` は `null` |
| accepts only Ed25519 public keys | Ed25519 SPKI PEM → 真、RSA 2048 SPKI PEM → 偽 |
| inserts and lists attendance for a user | `insertAttendance(user-alice, room-101, lan-1, checkedInAt 1000, null, nonce 'n1')` は重複でない、`listAttendanceForUser` は 1 件 |
| detects replay via UNIQUE nonce | `nonce 'dup'` を別利用者 `user-bob` で 2 回目 → `'duplicate'` |
| filters admin listing by facility | `room-a`・`room-b` を 1 件ずつ、`listAttendance({ facilityId: 'room-a' })` は 1 件 |
| records a walk-in | 正当な attestation → `ok`、`matchedReservation` は `null`、`attendanceId` あり、一覧 1 件 |
| matches a covering confirmed reservation | 予約 `[at-60000, at+60000)` `confirmed` → `matchedReservation == reservation.id` |
| does not match a cancelled reservation | 同区間 `cancelled` → `ok` で `matchedReservation` は `null` |
| rejects when sub !== auth user | `sub: 'someone-else'` → `{ ok:false, status:403, code:'SUBJECT_MISMATCH' }` |
| rejects a stale attestation | `issuedAt = now - 121000` → `400` `ATTESTATION_STALE` |
| rejects replay | 同じ payload 2 回目 → `409` `REPLAY_DETECTED` |
| rejects an unknown gateway | `lanId: 'ghost-lan'` → `400` `UNKNOWN_GATEWAY` |
| rejects a tampered signature | 別鍵で署名 → `400` `ATTESTATION_INVALID` |
| rejects a malformed token | `'not-a-valid-token'` → `400` `ATTESTATION_MALFORMED` |
| gateway checks in without browser token | `method:'face', assurance:'high'`、`{ gatewayLanId: 'lan-1' }` → `ok` |
| rejects a gateway token used for another LAN | `{ gatewayLanId: 'other-lan' }` → `403` `GATEWAY_MISMATCH` |
| rejects another facility | `placeId: 'room-202'`、`{ gatewayLanId: 'lan-1' }` → `403` `GATEWAY_FACILITY_MISMATCH` |
| legacy defaults | method・assurance 無し → 記録行が `method:'passkey', assurance:'medium'` |
| purpose omitted / `attendance` | どちらも `ok` |
| purpose `mfa` (browser / gateway) | どちらも `403` `PURPOSE_MISMATCH` (C-2) |
| assurance policy | `CHECKIN_MIN_ASSURANCE` 未設定で `method:'session', assurance:'low'` → `ASSURANCE_TOO_LOW`、`'low'` に設定すると `ok` |

### 9.2 `test/checkin-gateway-routes.test.ts`

前提: gateway `kiosk-lan` / `room-101`、トークン `gateway_route_test_token_12345678901234567890` のハッシュを登録。payload `{ sub:'student-1', placeId:'room-101', lanId:'kiosk-lan', nonce:'gateway-route-nonce', issuedAt: now, method:'face', assurance:'high' }`。

| ケース | 期待 |
|---|---|
| requires a gateway token | `Authorization` なしの `POST /api/checkin/gateway-verify` → `401` |
| accepts a registered gateway attestation and count-only event summary | `Bearer <token>` で `gateway-verify` → `200`、続けて `POST /api/checkin/events-summary` `{"counts":{"face_verified":4,"retry":1}}` → `200`、本文に `"ok":true` |
| rejects purpose `mfa` | `403`、本文 `code` が `PURPOSE_MISMATCH` |

### 9.3 `test/exif.test.ts` (fixture は `test/fixtures/photo-exif.ts`)

fixture の形 (C++ の CTest でも同じバイト列を組み立てる):
- `buildTiff(spec, little)`: ヘッダ `II*\0`/`MM\0*` + IFD0 オフセット 8。IFD0 は `0x8769` (type 4, count 1, ExifIFD オフセット) と GPS があれば `0x8825`。ExifIFD に `0x9003` / `0x9011` (type 2、NUL 終端込みの長さ)。GPS IFD に `0x0001` (`N`/`S`)、`0x0002` (RATIONAL×3: 度/1、分/1、秒×1e6 を四捨五入/1000000)、`0x0003` (`E`/`W`)、`0x0004`。各 IFD の次オフセットは 0。4 バイトを超える値は IFD 群の後ろに順に置く。
- `buildJpeg(spec, little)`: `FFD8` + APP0 (`JFIF\0\x01\x01\0\0\x01\0\x01\0\0`) + (spec があれば) APP1 `Exif\0\0` + TIFF + COM (`FFFE`、乱数 16 バイト) + SOS (`FFDA`、長さ 12、0 埋め 10 バイト) + `FFD9`。
- `buildHeic(spec)`: `ftyp` (`heic\0\0\0\0mif1heic`) + `meta` (version 0: `iinf` version 0 entry_count 1 + `infe` version 2 (item_ID 1、protection 0、`Exif`、名前 `\0`) + `iloc` version 0、sizes `0x44 0x00`、item_count 1、item_ID 1、data_reference_index 0、extent_count 1、offset u32、length u32) + `free` (乱数 16 バイト) + `mdat` (u32 6 + `Exif\0\0` + TIFF (BE))。

| ケース | 期待 |
|---|---|
| big-endian JPEG APP1 | `2026:10:05 10:00:00`、`+09:00`、GPS (35.681236, 139.767125) → 同じ文字列、緯度経度は小数 6 桁まで一致 |
| little-endian TIFF + S/W | (-33.8688, -70.6693) → 負の値、6 桁一致 |
| HEIC Exif item | `matchesPhotoMagic(heic,'image/heic')` 真、日時一致、(35.0, 135.0) |
| no Exif / corrupt | APP1 無し JPEG → `{}`、先頭 40 バイトに切った JPEG は例外を出さない、`'not a photo'` を HEIC として → `{}` |
| magic | APP1 無し JPEG: `image/jpeg` 真、`image/heic` 偽。HEIC を `image/jpeg` として → 偽 |
| offset 適用 | `2026:10:05 01:00:00` + `+00:00` → `Date.parse('2026-10-05T01:00:00Z')` |
| 既定オフセット | `2026:10:05 10:00:00`、offset 無し、既定 `+09:00` → `2026-10-05T01:00:00Z` |
| 不正 | `{}`、`0000:00:00 00:00:00`、`2026-10-05 10:00` → `null` |

### 9.4 `test/gps-checkin.test.ts`

前提: `NOW = Date.parse('2026-10-05T01:00:00Z')`、gateway `lan-gps` / `room-101` / tokenHash `gps-test-hash`、利用者 `user-alice`、会場 `{ lat: 35.681236, lon: 139.767125, radiusM: 50 }`、宣言 `{ lanId:'lan-gps', facilityId:'room-101', lat, lon, radiusM, issuedAt: NOW, purpose:'location' }`、入力既定 `lat/lon` = 会場、`accuracyM: 10`、`positionAt: NOW`、写真 = `exifDateTime(NOW)` (+09:00 の壁時計) の JPEG。`latOffset(lat, m) = lat + (m / 6371008.8) * (180 / π)`。

| ケース | 期待 |
|---|---|
| records attendance | `ok`、行 `{ facility_id:'room-101', lan_id:'lan-gps', method:'gps', assurance:'low', checked_in_at: NOW }`、`attendanceId` が行の `id` |
| stores only hash/time/result/distance | Exif GPS = 会場、端末 `lat = latOffset(20m)` → 写真行 1 件、キー集合が `attendance_id created_at distance_m exif_taken_at photo_sha256 result user_id`、`photo_sha256` = 写真の SHA-256 hex、`exif_taken_at = NOW`、`result = 'accepted'`、`distance_m` ≈ 20 (整数位まで)、バイナリ値なし (C-3) |
| HEIC | HEIC 写真で `ok` |
| reservation | 予約 `[NOW-60000, NOW+3600000)` `confirmed` → `matchedReservation == reservation.id` |
| malformed statement | `'garbage'` → `{ ok:false, error:'statement_invalid' }` |
| another key | `statement_invalid` |
| purpose `attendance` | `statement_invalid` |
| unregistered gateway | `lanId:'unknown-lan'` → `unknown_gateway` |
| facility | `facilityId:'room-999'` → `facility_mismatch` |
| freshness | `issuedAt = NOW - 900000` → `ok`、`NOW - 900001` → `statement_stale` |
| accuracy | `100` → `ok`、`100.5` → `accuracy_too_low` |
| distance | 半径 50 + 精度 10: `latOffset(59.9)` → `ok`、`latOffset(60.1)` → `out_of_range` |
| positionAt | `NOW - 300000` → `ok`、`NOW + 300001` → `invalid_input` |
| no DateTimeOriginal | APP1 無し、GPS だけの Exif → `exif_missing` |
| capture window | `NOW - 600000` → `ok`、`NOW - 660000` → `exif_time_out_of_window` |
| OffsetTimeOriginal | UTC 壁時計 + `+00:00` → `ok`、同じ壁時計で offset 無し → `exif_time_out_of_window` |
| Exif GPS 範囲外 | Exif 緯度 `latOffset(500)` → `exif_location_out_of_range` |
| same bytes twice | 2 回目を別利用者 `user-bob` → `photo_reused` |
| same user same time | 同じ撮影時刻の別写真 (COM の乱数でバイトが違う) → `photo_reused` |
| other user same time | `user-bob` は `ok` |
| location statement to processCheckin | `processCheckin(db, 宣言, { subjectUserId:'user-alice' }, NOW)` → `{ ok:false, status:403, error:'purpose_mismatch' }`、出席 0 件 (C-4) |

### 9.5 `test/gps-checkin-route.test.ts`

認証は `x-test-user` ヘッダで識別子を差し込むモック (C++ では認証ミドルウェアを差し替えられる構成にする)。gateway `lan-gps` / `room-101`、宣言の `issuedAt` は実時刻。欄の既定: `lat`/`lon` = 会場の `String()`、`accuracyM: '12'`、`positionAt: String(Date.now())`、写真 `photo.jpg` (`image/jpeg`)。

| ケース | 期待 |
|---|---|
| requires identity | `x-test-user` なし → `401` |
| records | `200`、本文がちょうど `{ ok: true, attendanceId: <文字列> }`、行 `{ user_id:'student-1', method:'gps', assurance:'low' }` |
| malformed fields (上限 100 回のリミッタ) | `lat:'91'`、`lon:'-181'`、`accuracyM:'0'`、`positionAt:'yesterday'`、`locationStatement:''` → 各 `400` `{"error":"invalid_input"}`。写真なし → `{"error":"invalid_input"}` |
| photos | `image/png` の 4 バイト、`image/jpeg` だが `not a jpeg`、`image/jpeg` の 10,485,761 バイト → 各 4xx で `{"error":"photo_invalid"}` |
| reused | 同じバイトで `student-2` → `409` `{"error":"photo_reused"}` |
| rate limit | `lat:'x'` で 5 回 `400`、6 回目 `429` `{"error":"rate_limited"}`、`student-2` は `400` |
| limiter 単体 | 7.10 の例 |

### 9.6 `test/routes.test.ts` (本領域分)

未認証 (本文 `{}`、`content-type: application/json`) で `POST /api/checkin/verify`、`GET /api/checkin/mine`、`GET /api/checkin`、`POST /api/admin/gateways`、`GET /api/admin/gateways` → すべて `401`。

### 9.7 追加を推奨する CTest (現行テストに無いが本書で固定した挙動)

- JPEG: `len < 8` の APP1 の直後に `Exif\0\0` がある場合 `{}`。RSTn を含む列。詰め物 `FF FF FF E1`。
- TIFF: type 11/12 (FLOAT/DOUBLE) がインライン扱いになること。IFD 件数 1025 で `{}`。ExifIFD ポインタ不正で GPS も失われること。`den == 0`。参照 `s` (小文字) が正の値になること。
- HEIC: `size == 1` の 64 ビット長、`size == 0`、`iinf` version 1、`infe` version 3、`iloc` version 1/2 (`construction_method` 1 → `{}`)、`offsetSize` 2 → `{}`、**extent 空回り入力が一定時間内に終わること**。
- 撮影時刻: `+24:00` → `null`、`2026:02:30` の繰り越し、`24:00:00`。
- base64url の寛容復号 (不正文字の読み飛ばし、`=` の打ち切り) を Node で採った値で固定。
- `events-summary`: `{}` 受理、キー順 (`{"b":1,"2":3,"a":4}` → `{"2":3,"b":1,"a":4}`)、`-0`、`1.5` 拒否、`-1` 拒否、`9007199254740992` 拒否。
- `GET /api/checkin?from=` (空) が `>= 0`、`?from=1.5` が 500。
- policy 集計: 連続 5 日の passkey のみ、途中に `gps` が混ざる日で途切れること、しきい値ちょうど。
- 未来の `issuedAt` (`now + 1 日`) が受理されること (Node 互換)。

---

## 10. C++ 移植メモ

### 10.1 推奨の配置 (src と tests を対で置く)

| C++ | 対応する TS | I/O |
|---|---|---|
| `cpp/src/checkin/signed_token.{hpp,cpp}` | `b64url*`、`peekSignedJson`、`verifySignedJson` | なし (公開鍵は引数) |
| `cpp/src/checkin/attestation.{hpp,cpp}` | `isPayload`、`decodeAttestationPayload`、`verifyAttestation*` | なし |
| `cpp/src/checkin/location_statement.{hpp,cpp}` | `asStatement` ほか | なし |
| `cpp/src/checkin/checkin_policy.{hpp,cpp}` | assurance 順位、方針値 | なし |
| `cpp/src/checkin/checkin_service.{hpp,cpp}` | `processCheckin` | DB は抽象 (gateway 取得・予約照合・挿入) |
| `cpp/src/checkin/gps_input.{hpp,cpp}` | `parseGpsCheckinForm` | なし |
| `cpp/src/checkin/gps_service.{hpp,cpp}` | `processGpsCheckin` | DB は抽象 |
| `cpp/src/checkin/haversine.{hpp,cpp}` | `geo.ts` | なし |
| `cpp/src/checkin/exif/{jpeg,tiff,heic,taken_at}.{hpp,cpp}` | `exif/*.ts` | なし (Lorica) |
| `cpp/src/checkin/rate_limiter.{hpp,cpp}` | `rate-limit.ts` | なし (時計注入) |
| `cpp/src/checkin/gateway_token.{hpp,cpp}` | `gateway-token.ts` | 乱数は Portus |
| `cpp/src/checkin/attendance_notifier.{hpp,cpp}` | `notify.ts` | 外部 HTTP (adapter) |
| `cpp/src/checkin/checkin_store_pg.{hpp,cpp}` | `db.ts` の 12 関数 | PostgreSQL (adapter) |
| `cpp/src/checkin/policy_summary.{hpp,cpp}` | `getAttendancePolicySummary` | SQL 集計 |
| `cpp/src/http/checkin_routes.{hpp,cpp}` | `routes/checkin.ts` | HTTP |
| `cpp/src/compat/js_number`・`js_date_iso`・`js_json` | JS `Number()`・`Date.parse`・`JSON.stringify` 互換 | なし (G14・G15。他領域と共用) |
| `cpp/tests/checkin/...` | 9 章 | — |

### 10.2 使う Portus / Lorica の部品

- Portus: `HttpServer`・`RouteDef`・`Reply`・ミドルウェア (経路表)、`crypto.hpp` の `sha256`・`hex`・`random_bytes`・`base64url_encode`、`id.hpp` の `uuidv4`、`net.hpp` の `fetch` (webhook)、`db.hpp` + Actio から移す PostgreSQL 接続層、`ws.hpp` (Cernere project client、identity 領域)、`log.hpp`。
- Lorica: `byte_view` (本文・写真の範囲)、`byte_reader` (前進走査)、`checked_add` / `checked_multiply` (IFD・box・iloc のオフセット計算)、`input_budget` (要求ごと)、`sealed_value` か `constexpr` (上限値)、`lorica_harden_target_tree`。

上限値 (`constexpr`):

| 名前 | 値 | 出典 |
|---|---|---|
| `kMaxPhotoBytes` | 10,485,760 | `MAX_PHOTO_BYTES` |
| `kGpsBodyLimitBytes` | 10,551,296 | `GPS_BODY_LIMIT_BYTES` |
| `kFreshnessMs` | 120,000 | `FRESHNESS_MS` |
| `kStatementFreshnessMs` | 900,000 | `STATEMENT_FRESHNESS_MS` |
| `kMaxAccuracyM` | 100 | `MAX_ACCURACY_M` |
| `kPositionWindowMs` | 300,000 | `POSITION_WINDOW_MS` |
| `kExifTimeWindowMs` | 600,000 | `EXIF_TIME_WINDOW_MS` |
| `kFacilityUtcOffset` | `+09:00` | `FACILITY_UTC_OFFSET` |
| `kGpsRateLimit` / `kGpsRateWindowMs` | 5 / 60,000 | `GPS_RATE_LIMIT` |
| `kMaxIfdEntries` | 1024 | `MAX_IFD_ENTRIES` |
| `kLimiterPruneThreshold` | 1024 | `prune` |
| `kEarthRadiusM` | 6371008.8 | `EARTH_RADIUS_M` |
| `kMineLimit` / `kAdminLimit` | 200 / 500 | SQL の `LIMIT` |
| `kJsonBodyLimitBytes` (新設) | 65,536 (推奨) | Node 版には無い (10.6) |

### 10.3 Portus に不足しているもの (本領域で具体的に要るもの)

| 不足 | 本領域の用途 | lib-portus.md |
|---|---|---|
| `crypto.hpp` に Ed25519 検証と、Node `createPublicKey` と同じ順で PEM (SPKI・RSA PUBLIC KEY・X.509 証明書・秘密鍵からの導出) を読み鍵種別を返す関数。提案の `ed25519_public_from_spki_pem` は SPKI だけなので、既存行 (証明書・秘密鍵 PEM) を読めない | 7.2・7.3・R7 | G4 |
| `crypto.hpp` に定数時間比較 (`CRYPTO_memcmp`) | 7.11 | G6 |
| Node 互換の **寛容な** base64 復号 (不正文字を読み飛ばし `=` で打ち切る)。現行 `base64_decode` は拒否し、G6 の提案は厳密版だけ | 7.1 (attestation・宣言の復号。厳密版では `ATTESTATION_MALFORMED` と `ATTESTATION_INVALID` の振り分けが変わりうる) | G6 に追加 |
| multipart/form-data 解析器 (境界、`Content-Disposition` の `name` / `filename` の有無で欄とファイルを区別、部分の `Content-Type`、同名は後勝ち、部分数・ヘッダ長・値長を `input_budget` で先に消費) | R2 | G8 |
| ルート単位の本文上限と、超過時の応答を `{"error":"photo_invalid"}` (413) にする口。既定 `max_body_bytes` は全体で 1 MiB | R2 (10,551,296)、他経路 (推奨 65,536) | G9 |
| 本文受信より前 (ヘッダ受信時) に認証とレート制限を走らせる前段フック。Portus は本文を全部読んでからハンドラを呼ぶので、Node 版と違い 429/401 の要求でも 10 MiB を受信・保持する。`max_pending` 1024 × 10 MiB のメモリ上限も要る | R2 | G9 に追加 |
| `HEAD` → `GET` | R5・R6・R8 | G11 |
| クエリの同名キーを **最初の出現** で取る口 (`parse_query_string` は後勝ちで `__proto__` 等を捨てる)、不正な `%` 列の寛容復号 | R6 | (新規。G10 の生ターゲットで代替可) |
| JSON 出力の JS 互換: 数値の最短表記 (`%.17g` 不可) と JS の指数規則、`\b` `\f` のエスケープ、U+007F を素通し、孤立サロゲートの保持と `\udxxx` 出力、配列添字形キーの昇順先出し | 応答全般、`counts_json` (7.12)、`vantanProfile.grade` | G14 に追加 |
| JSON 入力: 先頭 BOM の除去、不正 UTF-8 の U+FFFD 置換 (WHATWG 復号) を `Json::parse` の前に。`Json::parse` の深さ上限 64 は V8 より厳しい | R1・R3・R4・R7 | (新規) |
| DB: SQLSTATE の分類 (一意制約違反) か `ON CONFLICT DO NOTHING RETURNING` 前提の結果行数、列名の取得 (`DbRow` は値だけ)、`db_max_rows = 1024` を超える集計、int8 / float8 の型付き引数 (JS 数値規則 7.14、最短表記) | 3 章・7.13・7.14 | G19 |
| `fetch` の非同期送信 (上限付き待ち行列 + ワーカー)、短いタイムアウト | 4.1 | G17 |
| JS `Number()`・ES ISO 日付解析 | 7.6・7.14・6 章 | G15 |

Lorica (L-1): `byte_view` から整数を読む口・`std::span` を得る口が無い。Exif は絶対オフセットで飛ぶので、写真の `std::span<const std::byte>` を別に持ち、読み取りごとに `byte_view::subview(off, n)` で範囲を確かめてから組み立てる。

### 10.4 外部入力の面と Lorica の当て方

| 面 | 上限・検査 |
|---|---|
| JSON 本文 (R1・R3・R4・R7) | `kJsonBodyLimitBytes` を超えたら解析しない。`input_budget{bytes: 本文長, elements: 4096, allocations: 4096, depth: 64}` を解析前に作り、値・キーごとに `consume`。超過は各経路の「本文不正」応答 (R1/R3 `ATTESTATION_REQUIRED`、R4 `COUNTS_REQUIRED`、R7 `bad_json`) |
| attestation / 宣言の文字列 | 区間の切り出しは `byte_view`。base64 復号後の長さは `checked_multiply` で事前計算し `consume` |
| ゲートウェイトークンヘッダ | 正規表現でなく固定長走査 (`Bearer ` + `[A-Za-z0-9_-]` 32 文字以上) |
| multipart (R2) | 本文全体を `byte_view::make(…, kGpsBodyLimitBytes)`。部分数 (推奨 16)・部分ヘッダ長 (推奨 8 KiB)・文字欄の値長 (推奨 64 KiB) を `consume`。写真は 1 部分 <= `kMaxPhotoBytes` |
| 写真の Exif | 写真全体の `byte_view`。`input_budget{bytes: 写真長, elements: 4,194,304, allocations: 16, depth: 3}`: JPEG はセグメント 1 個、HEIC は箱 1 個・`infe` 1 個・`iloc` item 1 個、TIFF は IFD エントリ 1 個ごとに `elements` を 1 消費。値は 10 MiB 以下の正規入力で Node と同じ結果を保つ大きさ (到達しない) にし、超過時は「Exif なし」(`exif_missing`)。オフセット加算はすべて `checked_add` (桁あふれ = 範囲外) |
| クエリ (R6) | `from` / `to` は 7.14 の規則で int8 にしてから束縛 |
| DB へ渡す文字列 | U+0000 を含めば DB に送らず 500 (Node 版で PostgreSQL が拒否するのと同じ結果) |

JSON 行のキー順: 起動時に `SELECT table_name, column_name FROM information_schema.columns WHERE table_schema = 'public' AND table_name IN ('attendance','gateway_registry') ORDER BY table_name, ordinal_position` を読み、R5・R6・R7・R8 の行をその順に出す (Node 版の `SELECT *` と同じ順になる)。

### 10.5 判断が要る点への推奨 (ユーザー指示「ポスグレでいく / それ以外推奨で」に従い、PostgreSQL 以外の判断は推奨案で確定する)

| 点 | 推奨 | Node 版との差 |
|---|---|---|
| GPS 以外の本文上限 | 65,536 バイトを超えたら本文を解析せずに `413` `{"error":"payload_too_large"}` (新設の語彙) | Node 版は無制限 |
| chunked で上限超過した GPS 本文 | `413` `{"error":"photo_invalid"}` (Node 版 4.13.5 と同じ) | なし |
| 認証・レート制限の評価時点 | 本文受信前 (前段フック) | なし (資源の使い方だけ) |
| `issuedAt` の毒行 | 7.4 のとおり書き込み前に 500 | 行が残らない |
| HEIC `iloc` の空回り | 7.9.3 の O(1) 変換 | 結果同じ、時間だけ短縮 |
| `positionAt` の旧形式日付 | ES ISO だけ受け、旧形式は `invalid_input` | 旧形式が通らなくなる |
| webhook のリダイレクト | 追わずに warn | 追従しない |
| 秘密鍵・証明書 PEM の登録 | 互換のため受理 (別件として拒否への変更を検討) | なし |
| JSON 深さ | 64 | V8 は実質無制限 |
| C-3 の実行時観測 | 本番では観測しない (CTest で必ず検査) | Node 版も未観測 |

### 10.6 リスク・曖昧さ

1. base64 の非 ASCII 文字: Node の `Buffer.from(str, 'base64')` は 2 バイト文字列の扱いが実装依存 (下位バイトへの切り詰めの可能性)。正規のゲートウェイ出力には現れないが、`ATTESTATION_MALFORMED` / `ATTESTATION_INVALID` / `PURPOSE_MISMATCH` の振り分けが変わりうる。段階 5 の隔離比較で採取して固定する。
2. `Date.parse` の旧形式と、オフセットなし ISO 時刻のローカル時刻解釈 (HQ と AWS でプロセスの TZ が違えば Node 版自体の結果も違う)。
3. haversine の `sin` `cos` `asin` が V8 (fdlibm) と 1 ulp 違いうる。境界ちょうどの `out_of_range` と `distance_m` の丸めに稀に差。厳密一致が要るなら fdlibm を移植する。
4. 行の JSON キー順がサイトの DB 履歴に依存 (3.1)。10.4 の起動時読み取りで一致させる。
5. `createPublicKey` が証明書・秘密鍵 PEM を受けるため、DB に秘密鍵 PEM が保存されている可能性がある。C++ も読めないと既存ゲートウェイが全滅する。
6. `processCheckin` の鮮度判定は片側で、未来の `issuedAt` を受理する (仕様の穴だが互換を保つ)。極端な未来値は R5・R6 を壊す (7.4・7.13)。
7. Node 版は全 DB 操作をプロセス内で直列化している。C++ のプール並行実行では読み取りの順序が変わるが、本領域の正しさは UNIQUE 制約と advisory lock に依存しており結果は同じ。ただし `isGpsPhotoReused` の事前検査と記録の間の競合は `photo_reused` (409) になる経路が変わるだけで応答は同じ。
8. 写真を最大 10 MiB 丸ごとメモリに持つ。同時 GPS 要求数の上限 (Portus `max_pending`・ワーカー数) とメモリの見積もりが要る。写真バイト・Exif 位置をログ・例外メッセージ・コアダンプに残さない。
9. `getVantanUserProfile` の応答形 (`targetProjectKey` の越境読み取り) は Cernere 側の実装との突合が未了 (ソースの NOTE)。R6 は失敗しても `null` で返すので互換は保てる。
10. 管理者一覧は最大 500 利用者分の WS 要求を同時に投げる。C++ も同時数を制限しないと Cernere へ負荷が集中する (推奨: 同時 16、全体の期限 10 秒、超過分は `null`)。
11. `GET /api/admin/gateways` は PEM を含めて全件返す (秘密鍵 PEM が登録されていればそれも返る)。互換のため変えないが、10.6-5 と合わせて別件で扱う。
12. ドメイン宣言の穴 (1 章) のため、Revisor の target-domain ゲートで `exif/`・`contracts/`・GPS 系テストが本領域として扱われない。C++ 側の `spec/domains` 更新で `cpp/src/checkin/**`・`cpp/tests/checkin/**` を attendance-checkin に含める。
