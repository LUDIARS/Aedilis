# C++ 移植仕様: 施設・予約 (reservation 領域)

要件 `AE-CPP-BACKEND` の段階 4 (施設・予約) と、段階 2 (永続化) のうち `server/db.ts` に属する部分の移植仕様。上位文書は [C++ 移行](../cpp-migration.md)。正本はソース (ローカル main `5289e15`) で、既存の `spec/interface/rest-api.md` などと食い違う点は §11 に挙げる。C++ 版は PostgreSQL だけを扱うため、照合の基準は「`AEDILIS_DB_BACKEND=postgres` で動く Node 版」の挙動とする (SQLite 固有の挙動は参考扱い)。

本書の表記:
- 応答本文は Hono の `c.json()` が出す圧縮 JSON (`JSON.stringify`、空白なし) で、`Content-Type: application/json`。本書の JSON 例も空白なしの形が正。
- 「JS 互換文字列化」は ECMAScript の `JSON.stringify` / `Number::toString` と同じ出力を指す (§10.3 G7)。
- SQL は `server/db.ts` 等の文字列をそのまま写した。`?` は PostgreSQL 送信前に `postgresParameters()` で `$1, $2, …` に左から順に置き換わる (引用符・コメント内の `?` は置換しない)。

---

## 1. 対象ファイル一覧

### 1.1 担当ファイル

| ファイル | 行数 | 所有ドメイン (`spec/domains/*.domain.json`) | 役割 |
|---|---:|---|---|
| `server/db.ts` | 521 | `persistence` と `attendance-checkin` の両方が membership に持つ | SQLite スキーマ (参照用) / 施設キャッシュ / 予約 CRUD / 重複検知 `findConflicts` / 表示名キャッシュ / ゲートウェイ登録 / 出席 / GPS 写真 / 出席方針集計 |
| `server/facility/source.ts` | 24 | `facility-reservation` | `Facility` 型と `FacilitySource` 抽象 |
| `server/facility/local.ts` | 57 | `facility-reservation` | `LocalFacilitySource` (JSON マスタ読み込み) |
| `facilities.json` | 33 | どのドメインにも属さない (§10.5 R16) | 施設マスタ (4 件) |
| `server/routes/facilities.ts` | 64 | `facility-reservation` | `/api/facilities` ルーター |
| `server/routes/reservations.ts` | 259 | `facility-reservation` | `/api/reservations` ルーター |

### 1.2 呼び出し関係で読んだ周辺ファイル (本書で挙動を固定する範囲のみ)

| ファイル | 行数 | 本領域との関係 | 主担当 (想定) |
|---|---:|---|---|
| `server/index.ts` | 205 | マウント接頭辞・CORS・notFound | service-runtime |
| `server/auth.ts` | 153 | `requireAuth` / `requireAdmin` / `getIdentity` | identity-access |
| `server/routes/me.ts` | 21 | `upsertUserDisplay` を呼ぶ唯一の経路 (`/api/me`)。設計の段階 4 に含まれるため §2.4 に記載 | どのドメインにも属さない |
| `server/booking-access/policy.ts` | 69 | `booking_audience` の読み書き・可視性判定 | どのドメインにも属さない |
| `server/booking-access/request.ts` | 16 | `bookingPrincipal` | 同上 |
| `server/booking-access/context.ts` | 42 | GLab 予約文脈 (HMAC) の検証 | 同上 |
| `server/persistence/database.ts` | 70 | `prepare` / `transaction` | どのドメインにも属さない |
| `server/persistence/postgres.ts` | 109 | PostgreSQL のトランザクション・advisory lock・エラー整形 | 同上 |
| `server/persistence/sql-parameters.ts` | 28 | `?` → `$n` 変換 | 同上 |
| `server/persistence/queue.ts` | 12 | 接続ごとの直列化 | 同上 |
| `server/lib/async-collection.ts` | 5 | `filterAsync` | persistence |
| `server/lib/database-bootstrap.ts` | 46 | `verifyPostgres` (必須列照合の参照スキーマに `openDb` を使う) | persistence |
| `server/glab/reservation-target.ts` | 45 | 本領域の 2 ルーターを `/api/integrations/glab` 配下に再マウント | glab-delegation |
| `server/meetings/facility-reservation.ts` | 43 | 会議確定時に `createReservation` / `cancelReservation` / `findConflicts` を呼ぶ | meeting-scheduling |
| `server/meetings/facilities.ts` | 25 | `upsertFacilityCache` / `FacilitySource` を使う | meeting-scheduling |
| `server/checkin/service.ts`, `server/checkin/gps-service.ts`, `server/routes/checkin.ts` | — | `findMatchingReservation` / `insertAttendance` ほか `db.ts` の出席系関数を呼ぶ | attendance-checkin |
| `server/corpus.ts` | 266 | マニフェストが `/api/facilities`・`/api/reservations`・`/api/reservations/:id`・`/api/facilities/:id/overlap` を宣言 (経路名を変えられない) | identity-access |
| `scripts/site/postgres-transfer.mjs`, `scripts/site/transfer-format.mjs`, `scripts/site/sqlite-transfer.mjs` | — | PostgreSQL 側 DDL の生成元 (§3.2) | service-runtime |

---

## 2. 経路表

### 2.0 全経路に共通する前提

**マウント順** (`server/index.ts`、本領域に関係するもの): `app.use('*', cors({ origin: '*', allowMethods: ['GET', 'POST', 'PATCH', 'DELETE', 'OPTIONS'] }))` → `/api/health` → Corpus マニフェスト → `app.route('/api/me', …)` → `/api/meet` → `/api/meetings` → `app.route('/api/integrations/glab/meetings', …)` → `app.route('/api/integrations/glab/meet', …)` → `app.route('/api/integrations/glab', makeGlabReservationTarget(…))` → `app.route('/api/facilities', makeFacilityRouter(db, facilitySource))` → `app.route('/api/reservations', makeReservationRouter(db, facilitySource))` → `app.route('/api', makeCheckinRouter(…))` → 静的配信 → `app.notFound`。

**CORS**: 全応答に `Access-Control-Allow-Origin: *`。`OPTIONS` の preflight は CORS ミドルウェアが 204 で返す (詳細は基盤領域の仕様)。

**認証ミドルウェア** (`server/auth.ts`、詳細は認証領域の仕様。本領域の経路に現れる結果だけを記す):

| 条件 | 応答 |
|---|---|
| `Authorization` が `bearer ` (大小無視) で始まらず、Cookie `cernere_token` も無い | 401 `{"error":"unauthorized"}` |
| トークンが `v4.public.` で始まらない / どの公開鍵でも検証できない / `payload.kind !== 'user_for_project'` / `sub` が文字列でない | 401 `{"error":"invalid_token"}` |
| Cookie 値の `decodeURIComponent` が失敗 (不正な `%` 列) | 例外。予約ルーターでは 503 `{"error":"booking_access_unavailable"}`、施設ルーター・`/api/me` では 500 `Internal Server Error` (§2.0「エラー」) |
| `requireAdmin` で `isAdmin` が偽 | 403 `{"error":"admin_required"}` |

トークンは `Authorization: Bearer <token>` (`h.slice(7).trim()`) を優先し、無ければ Cookie 正規表現 `(?:^|;\s*)cernere_token=([^;]+)` の 1 個目を `decodeURIComponent` する。識別子は `{ userId: sub, role: payload.role ?? 'general', displayName: payload.displayName (文字列でなければ null), projectKey, isAdmin: AEDILIS_ADMIN_IDS に sub が含まれる }`。

**エラー変換** (Hono の挙動。C++ で同じ対応表を持つ):

| ルーター | 未捕捉の例外 | 応答 |
|---|---|---|
| 予約 (`makeReservationRouter`) | `ReservationConflict` | 409 `{"error":"reservation_conflict","code":"RESERVATION_CONFLICT"}` |
| 予約 | `ReservationRangeError` | 400 `{"error":"bad_request","code":"startAt must precede endAt"}` |
| 予約 | それ以外すべて (DB 障害、`bookingPrincipal` の検証失敗、トランザクション内の `parseAudience` 失敗、認証ミドルウェア内の例外、GLab の `assertActive` 失敗) | 503 `{"error":"booking_access_unavailable"}` |
| 施設 (`makeFacilityRouter`)・`/api/me` | すべて | 500、本文 `Internal Server Error`、`Content-Type: text/plain; charset=UTF-8` (Hono 既定。サーバーログに例外を出す) |

`r.onError` は `app.route()` 時に予約ルーターの各ハンドラ (`requireAuth` と `cache-control` ミドルウェアを含む) を個別に包む。施設ルーターには `onError` が無い。

**予約ルーターのヘッダ**: `r.use('*', …)` で `/api/reservations` と `/api/reservations/*` の **全応答** (401・404・409・503・後述の `not_found` を含む) に `cache-control: private, no-store` を付ける。施設ルーター・`/api/me` (直接マウント) には付けない。

**未一致の経路**: `/api/` で始まる未一致パスは 404 `{"error":"not_found"}` (`index.ts` の `notFound`)。例: `GET /api/reservations/<id>` (GET の `:id` ハンドラは無い) は 404 `{"error":"not_found"}` + `cache-control: private, no-store`。Hono は末尾スラッシュを区別するため `GET /api/reservations/` も 404 `{"error":"not_found"}`。`HEAD` は Hono が GET ハンドラに回し本文を空にする (基盤領域)。

**本文**: 直接マウントの経路に本文サイズ上限は無い (Node 版)。`c.req.json()` は `Content-Type` を見ずに本文全体を UTF-8 として復号 (不正なバイト列は U+FFFD、先頭 BOM は除去) し `JSON.parse` する。失敗は `.catch(() => null)` で `null` 扱い。

**パス変数**: Hono は照合時にパスを `decodeURI` し、`c.req.param()` で 1 回 `decodeURIComponent` する (不正な `%` 列は文字どおり残る)。例: `/api/facilities/%E4%BC%9A` の `:id` は `会`。

**クエリ**: `c.req.query(key)` は **最初に現れた** 同名キーの値。`+` は空白、`%xx` は復号 (不正な列は文字どおり)。`?facility` (`=` 無し) は `""`。

### 2.1 施設 (`/api/facilities`)

#### F1. `GET /api/facilities`

- ミドルウェア: CORS → `requireAuth` → ハンドラ。
- 入力: なし (クエリ・本文は読まない)。
- 処理: `source.listFacilities()` の順 (§7 P3) に各施設について `syncAndView` (`assertActive()` → `upsertFacilityCache` (書き込みトランザクション) → `getFacilityCache`) → 全件後に `assertActive(c)`。
- 200: `{"items":[<FacilityView>, …]}` (§7 P4)。施設 0 件なら `{"items":[]}`。
- 401 (§2.0)。DB 障害: 500 `Internal Server Error`。
- DB 更新: 施設ごとに `facility_cache` を upsert (`fetched_at` が毎回更新される)。

#### F2. `GET /api/facilities/:id`

- ミドルウェア: CORS → `requireAuth` → ハンドラ。
- 入力: パス変数 `id` (任意の文字列。`source.getFacility(id)` で完全一致)。
- 404: `{"error":"facility_not_found"}` (マスタに無い)。
- 200: `{"facility":<FacilityView>}`。
- DB 更新: 当該施設の `facility_cache` を upsert。DB 障害: 500。

#### F3. `POST /api/facilities/:id/overlap` (管理者の重複可フラグ切替)

- ミドルウェア: CORS → `requireAuth` → `requireAdmin` → ハンドラ。
- 判定順:
  1. 非管理者: 403 `{"error":"admin_required"}` (施設の有無より先)。
  2. `source.getFacility(id)` が無い: 404 `{"error":"facility_not_found"}` (本文を読む前)。
  3. 本文 JSON が読めない・偽値 (`null`/`false`/`0`/`""`)・`allowOverlap` が JSON の真偽値でない (配列・文字列 `"true"`・数値・欠落を含む): 400 `{"error":"bad_request","code":"allowOverlap required"}`。
  4. `syncAndView` (行が無ければ作る) → `setFacilityOverlap(id, allowOverlap)` (戻り値は使わない) → もう一度 `syncAndView`。
- 200: `{"facility":<FacilityView>}` (`allowOverlap` は設定後の値)。
- 本文フィールド: `allowOverlap: boolean` のみ。他のキーは無視。
- この経路では `assertActive` を渡さない (GLab からは到達しない)。

### 2.2 予約 (`/api/reservations`)

共通: 全応答に `cache-control: private, no-store`。例外は §2.0 の予約ルーター対応表で変換する。`<ReservationView>` / `<PublicReservationView>` の形は §7 P7。

#### R1. `GET /api/reservations/capabilities`

- ミドルウェア: CORS → `cache-control` → `requireAuth` → ハンドラ。
- 200: `{"groupContextVersion":1}`。DB を読まない。

#### R2. `GET /api/reservations/public` (認証なし)

- ミドルウェア: CORS → `cache-control` → ハンドラ (**認証なし**)。
- 入力: なし。
- 処理 (1 トランザクション、advisory lock を取る): `listReservations(db, {})` (取消以外、`ORDER BY start_at LIMIT 500`) → 各行について `SELECT visibility FROM booking_audience WHERE resource_type=? AND resource_id=?` (`'reservation'`, id) を読み、**行があり** `visibility === 'public'` のものだけ残す (行が無い既存予約は出さない) → `decorate` → `owner_user_id` と `owner_display_name` を除去。
- 200: `{"items":[<PublicReservationView>, …]}`。LIMIT 500 は絞り込み **前** に掛かる。
- DB 障害: 503 `{"error":"booking_access_unavailable"}`。

#### R3. `GET /api/reservations`

- ミドルウェア: CORS → `cache-control` → `requireAuth` → ハンドラ。
- クエリ:

| キー | 解釈 | 不正値 |
|---|---|---|
| `facility` | `c.req.query('facility') \|\| undefined`。空文字は絞り込みなし。値はそのまま (trim なし) で `facility_id = ?` | なし |
| `from` | `parseMinute` (§7 P1) → 分に切り捨てた epoch ms。`end_at > from` | 解釈できなければ **無視** (400 にしない) |
| `to` | 同上。`start_at < to` | 同上 |

- ヘッダ: 任意の `x-glab-booking-context` (§5.2)。
- 処理: `bookingPrincipal(c)` (トランザクション外。検証失敗は 503) → トランザクション (advisory lock) 内で `listReservations` → 各行 `canReadBooking(readAudience(row), principal, row.owner_user_id === principal.userId)` で残す (順序維持) → `decorate` → トランザクション後に `assertActive(c)`。
- 200: `{"items":[<ReservationView>, …]}`。LIMIT 500 は可視性の絞り込み前。
- 401 / 503。

#### R4. `GET /api/reservations/mine`

- ミドルウェア: CORS → `cache-control` → `requireAuth` → ハンドラ。
- 入力: なし (クエリは読まない。`?userId=another` も無視)。
- 処理 (トランザクションなし): `listReservationsForUser(db, userId)` (取消以外、`ORDER BY start_at DESC LIMIT 200`) → `decorate` → `assertActive(c)`。可視性の絞り込みはしない。会議連動の予約も含む。
- 200: `{"items":[<ReservationView>, …]}`。401 / 503。

#### R5. `POST /api/reservations` (作成)

- ミドルウェア: CORS → `cache-control` → `requireAuth` → ハンドラ。
- 本文フィールド:

| フィールド | 型 | 扱い |
|---|---|---|
| `facilityId` | 文字列 | 偽値 (欠落・`null`・`""`・`0`・`false`) は 400。偽でない非文字列 (数値・オブジェクト・`true`・配列) は時刻検査の後に 404 `facility_not_found` になる (マスタは文字列キーの完全一致) |
| `startAt`, `endAt` | 文字列 (ISO 8601) | `parseMinute`。文字列以外 (epoch ms の数値を含む) は不正 |
| `purpose` | 文字列 | 文字列以外は `''`。長さ上限なし |
| `visibility` | `'public'` / `'internal'` / `'private'` | 欠落・`null` は `'public'` (§7 P5) |
| `group` | `{ "kind", "id" }` | 欠落は `null`。§7 P5 |
| その他 (`ownerUserId`, `isAdmin` 等) | — | 無視。所有者は常に認証主体 |

- 判定順 (上から最初に当たったもので返す):

| # | 条件 | 応答 |
|---|---|---|
| 1 | 本文が JSON として読めない、または偽値 (`null`/`false`/`0`/`""`) | 400 `{"error":"bad_json"}` |
| 2 | `bookingPrincipal(c)` が例外 (§5.2) | 503 `{"error":"booking_access_unavailable"}` |
| 3 | `parseAudience(body, principal)` が例外 | 403 `{"error":"invalid_booking_audience"}` |
| 4 | `body.facilityId` が偽値 | 400 `{"error":"bad_request","code":"facilityId required"}` |
| 5 | `startAt` / `endAt` のどちらかが `parseMinute` で `null` | 400 `{"error":"bad_request","code":"startAt/endAt invalid"}` |
| 6 | `startAt >= endAt` (分丸め後) | 400 `{"error":"bad_request","code":"startAt must precede endAt"}` |
| 7 | `source.getFacility(facilityId)` が無い | 404 `{"error":"facility_not_found"}` |
| — | (施設あり) `assertActive` → `upsertFacilityCache` (別トランザクションで確定) → `getFacilityCache` → `allowOverlap = (allow_overlap ?? 0) === 1` | — |
| 8 | `allowOverlap` が偽で `findConflicts(facilityId, startAt, endAt)` が 1 件以上 (事前検査、ロックなし) | 409 `{"error":"reservation_conflict","code":"RESERVATION_CONFLICT"}` |
| 9 | トランザクション内: `getFacilityCache` の `allow_overlap` が偽 (0 または行なし) で `findConflicts` が 1 件以上 | 例外 `ReservationConflict` → 409 (同じ本文) |
| 10 | トランザクション内: `parseAudience(body, await bookingPrincipal(c))` が例外 (所属や期限が直前に変わった) | 503 `{"error":"booking_access_unavailable"}` |
| 11 | トランザクション内: `assertActive(c)` が例外 (GLab のみ) | 503 |
| — | `createReservation({ facilityId, ownerUserId: userId, startAt, endAt, purpose, state: 'confirmed' })` → `saveAudience('reservation', id, audience)` → コミット | — |
| 12 | 成功 | 201 `{"reservation":<ReservationView>}` (`decorate` はコミット後、トランザクション外) |

- DB 更新: `facility_cache` upsert (手順 7 の後。409 で終わっても残る)、`reservation` INSERT、`booking_audience` upsert。
- 冪等性: 無い。同じ本文の再送は `allow_overlap` が偽なら 409、真なら重複作成になる。

#### R6. `PATCH /api/reservations/:id` (時刻・目的・公開範囲の変更。所有者のみ)

- ミドルウェア: CORS → `cache-control` → `requireAuth` → ハンドラ。
- 入力: パス変数 `id`。本文 `startAt?` `endAt?` (文字列)、`purpose?`、`visibility?`、`group?`。
- 判定順:

| # | 条件 | 応答 |
|---|---|---|
| 1 | `SELECT 1 FROM meeting_facility_reservation WHERE reservation_id=?` に行がある (**存在・所有者・本文より先**) | 409 `{"error":"manage_reservation_from_meeting"}` |
| 2 | `getReservation` が無い、または `state === 'cancelled'` | 404 `{"error":"not_found"}` |
| 3 | `owner_user_id !== userId` (**管理者も不可**) | 403 `{"error":"forbidden","code":"owner only"}` |
| 4 | 本文が読めない・偽値 | 400 `{"error":"bad_json"}` |
| 5 | `bookingPrincipal(c)` が例外 | 503 `{"error":"booking_access_unavailable"}` |
| 6 | `parseAudience(body, principal, await readAudience(db, 'reservation', id))` が例外。`readAudience` の DB 障害もこの `try` 内なので 403 になる | 403 `{"error":"invalid_booking_audience"}` |
| 7 | `startAt = body.startAt === undefined ? current.start_at : parseMinute(body.startAt)` (`endAt` も同様)。どちらかが `null` (`null` を明示した場合を含む) | 400 `{"error":"bad_request","code":"startAt/endAt invalid"}` |
| 8 | `startAt >= endAt` | 400 `{"error":"bad_request","code":"startAt must precede endAt"}` |
| 9 | 時刻が `current` と異なるときだけ: `resolveFacility(current.facility_id)` (マスタに無ければ upsert も `assertActive` もせず `allowOverlap=false` 扱いで **404 にしない**)。`allowOverlap` が偽で `findConflicts(facility, startAt, endAt, id)` が 1 件以上 | 409 `{"error":"reservation_conflict","code":"RESERVATION_CONFLICT"}` |
| 10 | トランザクション内: `latest` が無い・取消済み・所有者が変わった | トランザクションは `null` を返して書き込みなしでコミットし、404 `{"error":"not_found"}` |
| 11 | トランザクション内: `lockedStart = body.startAt === undefined ? latest.start_at : startAt` (終了も同様)、`lockedStart >= lockedEnd` | `ReservationRangeError` → 400 `{"error":"bad_request","code":"startAt must precede endAt"}` |
| 12 | トランザクション内: `getFacilityCache(latest.facility_id)?.allow_overlap` が偽で `findConflicts(latest.facility_id, lockedStart, lockedEnd, id)` が 1 件以上。**時刻を変えない (目的だけの) 変更でも必ず検査する** | `ReservationConflict` → 409 |
| 13 | トランザクション内: `parseAudience(body, await bookingPrincipal(c), await readAudience(…))` が例外 | 503 |
| 14 | トランザクション内: `assertActive(c)` が例外 (GLab のみ) | 503 |
| — | `updateReservation(id, { startAt: lockedStart, endAt: lockedEnd, purpose: body.purpose })` → 結果が非 null なら `saveAudience` → コミット | — |
| 15 | 成功 | 200 `{"reservation":<ReservationView>}` (`decorate` はコミット後) |

- `purpose` の型変換は §7 P9 (文字列以外も保存される)。
- 公開範囲の継承: `visibility` / `group` を省略すると現在の値を引き継ぐ。現在 `group` を持つ予約 (internal 等) は、GLab の署名済み所属文脈で同じグループに属さない限り、目的だけの変更でも手順 6 で 403 になる。
- DB 更新: (時刻変更かつ施設がマスタにあるとき) `facility_cache` upsert、`reservation` UPDATE (`updated_at` は値が同じでも更新)、`booking_audience` upsert。

#### R7. `DELETE /api/reservations/:id` (取消。所有者または管理者)

- ミドルウェア: CORS → `cache-control` → `requireAuth` → ハンドラ。本文は読まない。
- ハンドラ全体を 1 トランザクション (advisory lock) で実行する。早期 return (404/403/409) もコミットで終わる (書き込みは無い)。
- 判定順:

| # | 条件 | 応答 |
|---|---|---|
| 1 | `meeting_facility_reservation` に行がある | 409 `{"error":"manage_reservation_from_meeting"}` |
| 2 | 無い・取消済み | 404 `{"error":"not_found"}` |
| 3 | 所有者でなく、`isAdmin` も偽 | 403 `{"error":"forbidden","code":"owner or admin only"}` |
| 4 | `assertActive(c)` が例外 (GLab のみ) | 503 |
| 5 | `cancelReservation` が `null` (競合) | 404 `{"error":"not_found"}` |
| 6 | 成功・要求者が所有者 | 200 `{"reservation":<ReservationView>}` (`state` は `"cancelled"`、`decorate` はトランザクション内) |
| 7 | 成功・要求者が所有者でない管理者 | 200 `{"reservation":{"id":"<id>","state":"cancelled"}}` |

- 物理削除はしない。`booking_audience` は残る。

### 2.3 GLab 委譲経路 (同じハンドラの再マウント)

`app.route('/api/integrations/glab', …)` は内部で `router.route('/facilities', makeFacilityRouter(db, source, inherited, assertActive))` と `router.route('/reservations', makeReservationRouter(db, source, inherited, assertActive))` を持つ。認証は `requireAuth` の代わりに GLab ゲート (`glabRequestGate`) と `inherited` (`assertActive(c)` を呼んでから `next()`) を使う。ゲートの詳細 (`Authorization: Cernere-Delegation <43 文字>`、`x-cernere-request-id`、Cookie 禁止、本文 64 KiB 上限で 413、委譲の消費と 503 `current_delegation_unconfirmed` 等) は GLab 領域の仕様に従う。本領域として固定するのは次の点。

- 到達できる形は `reservationOperation()` の 8 つだけ (下表)。それ以外 (`/reservations/public`、`/facilities/:id/overlap`、UUID 形でない `:id`、`HEAD` など) はゲートが 403 `{"error":"unclassified_glab_operation"}`。
- ゲートが `c.set('auth', { userId: decision.user.id, role: decision.user.role, displayName: decision.user.displayName, projectKey: 'aedilis', isAdmin: AEDILIS_ADMIN_IDS.has(userId) })` を設定し、以後のハンドラは §2.1・§2.2 と同じ判定・本文を返す。ゲートが全応答に `Cache-Control: private, no-store` を付ける (施設経路にも付く)。
- `assertActive(c)` は委譲の期限切れ・接続切断で `DelegatedBodyError(408)` を投げる。予約ハンドラ内では予約ルーターの `onError` が 503 `{"error":"booking_access_unavailable"}` に変換する。施設ハンドラ内では Hono 既定の 500 になる。
- `bookingPrincipal` が署名照合に使うパスは GLab 接頭辞付きの実パス (`/api/integrations/glab/reservations…`)。

| メソッド | フルパス | action | risk |
|---|---|---|---|
| GET | `/api/integrations/glab/facilities` | `facility.list` | `read` |
| GET | `/api/integrations/glab/facilities/:id` | `facility.read` | `read` |
| GET | `/api/integrations/glab/reservations/capabilities` | `reservation.capabilities` | `read` |
| GET | `/api/integrations/glab/reservations` | `reservations.list` | `sensitive_read` |
| GET | `/api/integrations/glab/reservations/mine` | `reservations.own` | `sensitive_read` |
| POST | `/api/integrations/glab/reservations` | `reservations.create` | `important` |
| PATCH | `/api/integrations/glab/reservations/:id` (`:id` は `[0-9a-f-]{36}` 大小無視) | `reservations.update` | `important` |
| DELETE | `/api/integrations/glab/reservations/:id` (同上) | `reservations.delete` | `important` |

### 2.4 `GET /api/me` (隣接経路。`user_display_cache` の唯一の書き手)

- ミドルウェア: CORS → `requireAuth` → ハンドラ。
- 処理: `displayName` が真値 (空文字でない) なら `upsertUserDisplay(userId, displayName)` (書き込みトランザクション)。
- 200: `{"userId":"<sub>","displayName":<string|null>,"role":"<role>","isAdmin":<bool>}` (キー順固定)。
- 401 (§2.0)。DB 障害: 500 `Internal Server Error`。
- Cookie の発行・削除、リダイレクトは本領域のどの経路にも無い。

---

## 3. 永続化

### 3.1 接続とトランザクションの規約 (Node 版 `server/persistence/postgres.ts` の挙動)

| 項目 | 値 |
|---|---|
| プール | `max: 4`, `connectionTimeoutMillis: 5000`, `idleTimeoutMillis: 30_000`, `statement_timeout: 10_000`, `application_name: 'aedilis'` |
| `int8` (OID 20) の受け取り | 数値に変換。`Number.isSafeInteger` でなければ例外 (`Database integer exceeds supported range`) → DB 障害扱い |
| 同一プロセス内 | 全 DB 操作を 1 本のキュー (`operations`) で直列化。トランザクションはキューを保持したまま完了まで走る |
| トランザクション外の読み取り | `pool.query` (自動コミット、ロックなし) |
| トランザクション外の書き込み (`run`) | `BEGIN` → `SELECT pg_advisory_xact_lock(17502, 2)` → 文 (`SAVEPOINT aedilis_statement_0` で包む) → `COMMIT` (1 文ずつ独立したトランザクション) |
| `transaction(db, work)` | `BEGIN` → `SELECT pg_advisory_xact_lock(17502, 2)` → `work` 内の各文を `SAVEPOINT aedilis_statement_<n>` / `RELEASE SAVEPOINT aedilis_statement_<n>` で包む (失敗時は `ROLLBACK TO SAVEPOINT` → `RELEASE` → 例外) → `work` が例外なら `ROLLBACK`、正常なら `COMMIT` → 接続返却 |
| 入れ子の `transaction` | `SAVEPOINT aedilis_nested_<n>` / `RELEASE` / `ROLLBACK TO SAVEPOINT` |
| エラー整形 | 例外は `new Error('Database operation failed')` に置き換え、`code` は SQLSTATE `23505`→`SQLITE_CONSTRAINT_UNIQUE`、`23503`→`SQLITE_CONSTRAINT_FOREIGNKEY`、`23514`→`SQLITE_CONSTRAINT_CHECK`、`23502`→`SQLITE_CONSTRAINT_NOTNULL`、その他→`DATABASE_UNAVAILABLE`。PostgreSQL の detail・値・接続情報は出さない |
| バックグラウンドのプールエラー | ログ `[aedilis] PostgreSQL background connection unavailable` のみ |

advisory lock のキー `(17502, 2)` は「業務書き込み」。データ移行スクリプトは `(17502, 1)` を使う。C++ 版も同じ 2 引数形 (`int4, int4`) で同じ値を取る (Node 版との並走中に互いを排他するため)。

本領域のトランザクション境界:

| 場所 | トランザクションに含まれる処理 |
|---|---|
| R2 `GET /api/reservations/public` | 一覧 → 各行の公開判定 → `decorate` |
| R3 `GET /api/reservations` | 一覧 → 各行の `readAudience` → `decorate` (`bookingPrincipal` は外) |
| R5 `POST` | 施設キャッシュ再読 → 重複再検査 → `parseAudience` (再署名検証) → INSERT → `saveAudience` |
| R6 `PATCH` | 最新行再読 → 範囲再検査 → 重複再検査 → `parseAudience` → UPDATE → `saveAudience` |
| R7 `DELETE` | ハンドラ全体 (`decorate` を含む) |
| 暗黙 | トランザクション外の書き込み 1 文ごと: `upsertFacilityCache` (F1・F2・F3・R5・R6)、`setFacilityOverlap` (F3)、`upsertUserDisplay` (`/api/me`) |

### 3.2 スキーマ (本領域が所有する表)

**C++ 版は実行時に DDL を発行しない** (Node 版も PostgreSQL では `openDb` の DDL を使わず、`ensureBookingAccessSchema` は `isPostgres` で即 return する)。PostgreSQL の表は移行スクリプト (`scripts/site/postgres-transfer.mjs`) が SQLite の `PRAGMA table_info` から生成したもの。起動時に `verifyPostgres` と同じ必須列照合を行う (段階 2)。

#### 3.2.1 参照スキーマ (SQLite、`openDb` の DDL をそのまま)

```sql
CREATE TABLE IF NOT EXISTS facility_cache (
  facility_id   TEXT PRIMARY KEY,
  display_name  TEXT NOT NULL,
  source        TEXT NOT NULL,
  allow_overlap INTEGER NOT NULL DEFAULT 0,
  raw_json      TEXT NOT NULL,
  fetched_at    INTEGER NOT NULL
);

CREATE TABLE IF NOT EXISTS reservation (
  id            TEXT PRIMARY KEY,
  facility_id   TEXT NOT NULL,
  owner_user_id TEXT NOT NULL,
  start_at      INTEGER NOT NULL,
  end_at        INTEGER NOT NULL,
  purpose       TEXT NOT NULL DEFAULT '',
  state         TEXT NOT NULL DEFAULT 'confirmed',
  created_at    INTEGER NOT NULL,
  updated_at    INTEGER NOT NULL
);
CREATE INDEX IF NOT EXISTS reservation_facility_time
  ON reservation(facility_id, start_at, end_at)
  WHERE state != 'cancelled';
CREATE INDEX IF NOT EXISTS reservation_owner
  ON reservation(owner_user_id);

CREATE TABLE IF NOT EXISTS user_display_cache (
  user_id    TEXT PRIMARY KEY,
  name       TEXT NOT NULL,
  updated_at INTEGER NOT NULL
);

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

後付けの列 (`addColumnIfMissing`、`PRAGMA table_info` に無いときだけ `ALTER TABLE <table> ADD COLUMN <column> <definition>`):

| 表 | 列 | 定義 |
|---|---|---|
| `gateway_registry` | `token_hash` | `TEXT NOT NULL DEFAULT ''` |
| `attendance` | `method` | `TEXT NOT NULL DEFAULT 'passkey'` |
| `attendance` | `assurance` | `TEXT NOT NULL DEFAULT 'medium'` |

予約処理が読み書きする booking-access の表 (`ensureBookingAccessSchema`、所有はドメイン未登録の booking-access):

```sql
CREATE TABLE IF NOT EXISTS booking_audience (
  resource_type TEXT NOT NULL CHECK(resource_type IN ('reservation','meeting')),
  resource_id TEXT NOT NULL,
  visibility TEXT NOT NULL CHECK(visibility IN ('public','internal','private')),
  group_kind TEXT CHECK(group_kind IN ('organization','team')),
  group_id TEXT, group_name TEXT,
  PRIMARY KEY(resource_type,resource_id),
  CHECK(visibility != 'internal' OR (group_kind IS NOT NULL AND group_id IS NOT NULL))
);
CREATE TABLE IF NOT EXISTS meeting_facility_reservation (
  meeting_id TEXT PRIMARY KEY, reservation_id TEXT NOT NULL UNIQUE
)
```

#### 3.2.2 PostgreSQL 側の形 (移行スクリプトの生成結果)

型の写像: `INTEGER`→`BIGINT` (`udt_name` は `int8`)、`TEXT`→`TEXT` (`text`)、`REAL`→`DOUBLE PRECISION` (`float8`)。主キーは `PRIMARY KEY (…)` 句。非 INTEGER 主キー列は SQLite の `notnull=0` のため列定義に `NOT NULL` が付かない (主キー制約で非 NULL になる)。

```sql
CREATE TABLE IF NOT EXISTS public."facility_cache" ("facility_id" TEXT,"display_name" TEXT NOT NULL,"source" TEXT NOT NULL,"allow_overlap" BIGINT NOT NULL DEFAULT 0,"raw_json" TEXT NOT NULL,"fetched_at" BIGINT NOT NULL,PRIMARY KEY ("facility_id"));
CREATE TABLE IF NOT EXISTS public."reservation" ("id" TEXT,"facility_id" TEXT NOT NULL,"owner_user_id" TEXT NOT NULL,"start_at" BIGINT NOT NULL,"end_at" BIGINT NOT NULL,"purpose" TEXT NOT NULL DEFAULT '',"state" TEXT NOT NULL DEFAULT 'confirmed',"created_at" BIGINT NOT NULL,"updated_at" BIGINT NOT NULL,PRIMARY KEY ("id"));
CREATE INDEX IF NOT EXISTS "reservation_facility_time" ON public."reservation" ("facility_id","start_at","end_at") WHERE state != 'cancelled';
CREATE INDEX IF NOT EXISTS "reservation_owner" ON public."reservation" ("owner_user_id");
CREATE TABLE IF NOT EXISTS public."user_display_cache" ("user_id" TEXT,"name" TEXT NOT NULL,"updated_at" BIGINT NOT NULL,PRIMARY KEY ("user_id"));
CREATE TABLE IF NOT EXISTS public."booking_audience" ("resource_type" TEXT NOT NULL,"resource_id" TEXT NOT NULL,"visibility" TEXT NOT NULL,"group_kind" TEXT,"group_id" TEXT,"group_name" TEXT,PRIMARY KEY ("resource_type","resource_id"),CHECK (resource_type IN ('reservation','meeting')),CHECK (visibility IN ('public','internal','private')),CHECK (group_kind IN ('organization','team')),CHECK (visibility != 'internal' OR (group_kind IS NOT NULL AND group_id IS NOT NULL)));
CREATE TABLE IF NOT EXISTS public."meeting_facility_reservation" ("meeting_id" TEXT,"reservation_id" TEXT NOT NULL,PRIMARY KEY ("meeting_id"));
CREATE UNIQUE INDEX IF NOT EXISTS "meeting_facility_reservation_transfer_unique_0" ON public."meeting_facility_reservation" ("reservation_id");
```

`gateway_registry` / `attendance` / `checkin_event_summary` / `gps_checkin_photo` も同じ規則で生成される (索引 `attendance_nonce` (UNIQUE)、`attendance_user`、`checkin_event_summary_gateway`、`gps_checkin_photo_user_taken` (UNIQUE) を含む)。**列の物理順は移行元 SQLite の順** で、`ALTER ADD COLUMN` の履歴がある DB では `gateway_registry` の `token_hash`、`attendance` の `method`・`assurance` が末尾に来る (§10.5 R8)。

#### 3.2.3 起動時の必須列照合 (C++ に固定する表のうち本領域分)

`information_schema.columns` (`table_schema='public'`) に次の (表, 列, `udt_name`) が全てあること。欠けていれば `Ae PostgreSQL schema is incomplete; apply the approved service migration before starting` で起動を止める (照合全体の手順・移行受領の確認は永続化領域の仕様)。

| 表 | 列: `udt_name` |
|---|---|
| `facility_cache` | `facility_id`: text, `display_name`: text, `source`: text, `allow_overlap`: int8, `raw_json`: text, `fetched_at`: int8 |
| `reservation` | `id`: text, `facility_id`: text, `owner_user_id`: text, `start_at`: int8, `end_at`: int8, `purpose`: text, `state`: text, `created_at`: int8, `updated_at`: int8 |
| `user_display_cache` | `user_id`: text, `name`: text, `updated_at`: int8 |
| `gateway_registry` | `lan_id`: text, `public_key_pem`: text, `facility_id`: text, `label`: text, `token_hash`: text, `created_at`: int8 |
| `attendance` | `id`: text, `user_id`: text, `facility_id`: text, `lan_id`: text, `checked_in_at`: int8, `reservation_id`: text, `nonce`: text, `method`: text, `assurance`: text, `created_at`: int8 |
| `checkin_event_summary` | `id`: text, `lan_id`: text, `counts_json`: text, `received_at`: int8 |
| `gps_checkin_photo` | `photo_sha256`: text, `user_id`: text, `exif_taken_at`: int8, `result`: text, `distance_m`: float8, `attendance_id`: text, `created_at`: int8 |
| `booking_audience` | `resource_type`: text, `resource_id`: text, `visibility`: text, `group_kind`: text, `group_id`: text, `group_name`: text |
| `meeting_facility_reservation` | `meeting_id`: text, `reservation_id`: text |

### 3.3 SQL 文 (関数ごと、ソースの文字列どおり)

パラメータは左から順に `$1…`。数値は 10 進文字列、真偽は使わない (`allow_overlap` は `1`/`0`)。`Date.now()` はミリ秒の epoch。

#### 施設キャッシュ

`upsertFacilityCache(db, { facilityId, displayName, source, allowOverlap, rawJson })` — `allow_overlap` は **初回 INSERT のときだけ** 入る。衝突時の更新列に含めない (管理者トグルが権威)。

```sql
INSERT INTO facility_cache
       (facility_id, display_name, source, allow_overlap, raw_json, fetched_at)
     VALUES (?, ?, ?, ?, ?, ?)
     ON CONFLICT(facility_id) DO UPDATE SET
       display_name  = excluded.display_name,
       source        = excluded.source,
       raw_json      = excluded.raw_json,
       fetched_at    = excluded.fetched_at
```
パラメータ: `facilityId, displayName, source, allowOverlap ? 1 : 0, rawJson, Date.now()`。

`getFacilityCache(db, facilityId)` → 行または `null`:
```sql
SELECT * FROM facility_cache WHERE facility_id = ?
```

`setFacilityOverlap(db, facilityId, allowOverlap)` → 更新行数 `> 0` を返す (行が無ければ `false`。新規行は作らない):
```sql
UPDATE facility_cache SET allow_overlap = ? WHERE facility_id = ?
```
パラメータ: `allowOverlap ? 1 : 0, facilityId`。

#### 予約

`findConflicts(db, facilityId, startAt, endAt, excludeId?)` — 半開区間の重なり:
```sql
SELECT * FROM reservation
       WHERE facility_id = ?
         AND state != 'cancelled'
         AND start_at < ?
         AND end_at > ?
         AND id != ?
       ORDER BY start_at
```
パラメータ: `facilityId, endAt, startAt, excludeId ?? ''` (**終了を先、開始を後** に渡す)。

`createReservation(db, { facilityId, ownerUserId, startAt, endAt, purpose, state })` — `id = randomUUID()`、`created_at = updated_at = Date.now()` (同じ値):
```sql
INSERT INTO reservation
       (id, facility_id, owner_user_id, start_at, end_at, purpose, state,
        created_at, updated_at)
     VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)
```
直後に `getReservation(id)` を返す。

`getReservation(db, id)` → 行または `null`:
```sql
SELECT * FROM reservation WHERE id = ?
```

`listReservations(db, { facilityId?, from?, to? })` — 動的に組み立てる。WHERE 句は次の順に `' AND '` で連結:
1. `state != 'cancelled'` (常に)
2. `facility_id = ?` (`facilityId` が真値のとき)
3. `end_at > ?` (`typeof from === 'number'`。`0` も有効)
4. `start_at < ?` (`typeof to === 'number'`)

```sql
SELECT * FROM reservation WHERE ${where.join(' AND ')}
       ORDER BY start_at LIMIT 500
```
例 (全条件): `SELECT * FROM reservation WHERE state != 'cancelled' AND facility_id = $1 AND end_at > $2 AND start_at < $3 ORDER BY start_at LIMIT 500`。

`listReservationsForUser(db, userId)`:
```sql
SELECT * FROM reservation
       WHERE owner_user_id = ? AND state != 'cancelled'
       ORDER BY start_at DESC LIMIT 200
```

`updateReservation(db, id, { startAt?, endAt?, purpose? })` — 先に `getReservation`。無い・取消済みなら `null` で終わる (UPDATE しない)。値は `patch.x ?? current.x`:
```sql
UPDATE reservation
       SET start_at = ?, end_at = ?, purpose = ?, updated_at = ?
       WHERE id = ?
```
パラメータ: `startAt, endAt, purpose, Date.now(), id`。最後に `getReservation(id)` を返す。

`cancelReservation(db, id)` — 先に `getReservation`。無い・取消済みなら `null`:
```sql
UPDATE reservation SET state = 'cancelled', updated_at = ? WHERE id = ?
```
最後に `getReservation(id)` を返す。

`findMatchingReservation(db, userId, facilityId, checkedInAt)` (出席照合。`[start_at, end_at)` が時刻を含む confirmed を 1 件):
```sql
SELECT * FROM reservation
         WHERE owner_user_id = ?
           AND facility_id = ?
           AND state = 'confirmed'
           AND start_at <= ?
           AND end_at > ?
         ORDER BY start_at DESC
         LIMIT 1
```
パラメータ: `userId, facilityId, checkedInAt, checkedInAt`。

#### 表示名キャッシュ

`upsertUserDisplay(db, userId, name)`:
```sql
INSERT INTO user_display_cache(user_id, name, updated_at)
     VALUES (?, ?, ?)
     ON CONFLICT(user_id) DO UPDATE SET
       name = excluded.name,
       updated_at = excluded.updated_at
```
`getUserDisplay(db, userId)` → `name` または `null`:
```sql
SELECT * FROM user_display_cache WHERE user_id = ?
```

#### ルーターが直接発行する SQL (`server/routes/reservations.ts`)

```sql
SELECT meeting_id FROM meeting_facility_reservation WHERE reservation_id=?
SELECT visibility FROM booking_audience WHERE resource_type=? AND resource_id=?
SELECT 1 FROM meeting_facility_reservation WHERE reservation_id=?
```

#### booking-access (`server/booking-access/policy.ts`、予約処理から呼ぶ)

`readAudience(db, type, id)`:
```sql
SELECT * FROM booking_audience WHERE resource_type=? AND resource_id=?
```
`saveAudience(db, type, id, audience)`:
```sql
INSERT INTO booking_audience(resource_type,resource_id,visibility,group_kind,group_id,group_name)
    VALUES(?,?,?,?,?,?) ON CONFLICT(resource_type,resource_id) DO UPDATE SET
    visibility=excluded.visibility,group_kind=excluded.group_kind,group_id=excluded.group_id,group_name=excluded.group_name
```
パラメータ: `type, id, audience.visibility, group?.kind ?? null, group?.id ?? null, group?.name ?? null`。

#### 出席系 (`db.ts` 内。経路は出席領域が所有)

| 関数 | SQL | 結果の扱い |
|---|---|---|
| `upsertGateway` | `INSERT INTO gateway_registry (lan_id, public_key_pem, facility_id, label, token_hash, created_at)` / `VALUES (?, ?, ?, ?, ?, ?)` / `ON CONFLICT(lan_id) DO UPDATE SET public_key_pem = excluded.public_key_pem, facility_id = excluded.facility_id, label = excluded.label, token_hash = excluded.token_hash` | `created_at` は初回のみ。`label ?? ''`。直後に `getGateway` |
| `getGatewayByTokenHash` | `SELECT * FROM gateway_registry WHERE token_hash = ?` | 行または `null` |
| `getGateway` | `SELECT * FROM gateway_registry WHERE lan_id = ?` | 行または `null` |
| `listGateways` | `SELECT * FROM gateway_registry ORDER BY created_at` | 全行 |
| `insertAttendance` | `INSERT INTO attendance` / `(id, user_id, facility_id, lan_id, checked_in_at, reservation_id, nonce, method, assurance, created_at)` / `VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)` | `id = randomUUID()`、`method ?? 'passkey'`、`assurance ?? 'medium'`。一意制約違反 (`SQLITE_CONSTRAINT_UNIQUE`) は `'duplicate'`。成功時 `SELECT * FROM attendance WHERE id = ?` |
| `isGpsPhotoReused` | `SELECT 1 AS found FROM gps_checkin_photo` / `WHERE photo_sha256 = ? OR (user_id = ? AND exif_taken_at = ?) LIMIT 1` | 行があれば `true` |
| `insertGpsCheckinPhoto` | `INSERT INTO gps_checkin_photo` / `(photo_sha256, user_id, exif_taken_at, result, distance_m, attendance_id, created_at)` / `VALUES (?, ?, ?, ?, ?, ?, ?)` | `code` が `SQLITE_CONSTRAINT` で始まる違反は全て `'duplicate'`、成功は `'inserted'` |
| `insertCheckinEventSummary` | `INSERT INTO checkin_event_summary (id, lan_id, counts_json, received_at) VALUES (?, ?, ?, ?)` → `SELECT * FROM checkin_event_summary WHERE id = ?` | `counts_json = JSON.stringify(counts)` |
| `getAttendancePolicySummary` | `SELECT COUNT(*) AS count FROM attendance WHERE method = 'staff_override'` と `SELECT user_id, checked_in_at, method FROM attendance ORDER BY user_id, checked_in_at DESC` | §7 P13 |
| `listAttendanceForUser` | `SELECT * FROM attendance WHERE user_id = ? ORDER BY checked_in_at DESC LIMIT 200` | — |
| `listAttendance` | WHERE は `'1 = 1'` に `facility_id = ?` (真値のとき)、`checked_in_at >= ?` (`from` が数値)、`checked_in_at < ?` (`to` が数値) を順に連結。`SELECT * FROM attendance WHERE ${where.join(' AND ')}` / `ORDER BY checked_in_at DESC LIMIT 500` | — |

### 3.4 経路ごとの更新行 (隔離 DB 照合の観点)

| 経路 | 更新される行 |
|---|---|
| F1 | 各施設の `facility_cache` (`display_name`・`source`・`raw_json`・`fetched_at`。行が無ければ `allow_overlap` も) |
| F2 | 当該施設の `facility_cache` |
| F3 | `facility_cache` upsert ×2 と `allow_overlap` 更新 |
| R5 | `facility_cache` upsert、`reservation` 1 行追加、`booking_audience` 1 行 upsert |
| R6 | (条件付き) `facility_cache` upsert、`reservation` の `start_at`・`end_at`・`purpose`・`updated_at`、`booking_audience` upsert |
| R7 | `reservation` の `state='cancelled'`・`updated_at` |
| `/api/me` | `user_display_cache` upsert (表示名が空でないとき) |
| R1–R4 | なし |

時刻列 (`fetched_at`・`created_at`・`updated_at`) は照合時に差を許す列として扱う。

### 3.5 重複・冪等の扱い

- 予約の重複は `findConflicts` による検査で防ぐ (DB 制約は無い)。事前検査 (ロックなし) とトランザクション内の再検査 (advisory lock 下) の 2 回。再検査だけが正しさを保証する。
- 予約 API には冪等キーが無い。GLab 経路は委譲トークンの 1 回消費で再送を防ぐ。会議確定は `meeting_facility_reservation` (`meeting_id` 主キー、`reservation_id` UNIQUE) で 1 会議 1 予約を保つ (会議領域)。
- `attendance.nonce` の UNIQUE が出席の再送検出。`gps_checkin_photo` の主キーと `(user_id, exif_taken_at)` UNIQUE が写真の使い回し検出。Node 版は一意違反を捕まえて `'duplicate'` に変換し、トランザクションは文単位の SAVEPOINT で継続する。

---

## 4. 外部呼び出し・バックグラウンド処理

- 外向き HTTP 呼び出し: **なし** (施設マスタはローカルファイル)。
- タイマー・定期処理: **なし**。`LocalFacilitySource` は **起動時に 1 回だけ** ファイルを読み、以後メモリの内容を返す (ファイルを変えても再起動まで反映しない)。
- ファイル読み込み: `AEDILIS_FACILITIES` (§6) のパスを UTF-8 で読む。成功時ログ `[facility] LocalFacilitySource: ${parsed.length} 件 (${jsonPath})`、失敗時 (ファイル無し・JSON 不正・先頭 BOM) 警告 `[facility] 施設マスタ JSON を読めません (${jsonPath}): ${msg} — 空で起動` を出して空の施設一覧で起動を続ける (`${msg}` は Node の例外文言で、C++ では同一にできない。§10.5 R17)。
- 周辺: GLab 委譲の消費 (Cernere への呼び出し) は GLab 領域、Cernere 公開鍵の 6 時間ごとの取得は認証領域。

---

## 5. 暗号・乱数

### 5.1 ID 生成

| 用途 | 方式 | 形式 |
|---|---|---|
| `reservation.id`、`attendance.id`、`checkin_event_summary.id` | `crypto.randomUUID()` (CSPRNG) | UUID v4、小文字 16 進、`xxxxxxxx-xxxx-4xxx-[89ab]xxx-xxxxxxxxxxxx`。C++ は `portus::uuidv4()` (同じ形式) |

### 5.2 GLab 予約文脈 (`x-glab-booking-context`) の検証 (`verifyBookingContext`)

所有は booking-access (段階 3 の「予約アクセス文脈の HMAC」)。予約経路の 503 / 403 の出方に直結するため要点を記す。`bookingPrincipal(c)` は認証済み主体 (`c.get('auth')`) と、ヘッダがあればその検証結果の `groups` を返す。ヘッダが無い・空文字なら `groups = []`、`source = null`。

検証 (どれか 1 つでも外れたら例外 `Invalid booking context`。例外は呼び出し位置により 503 または 403):
1. `userId` が null、`GLAB_AEDILIS_CONTEXT_SECRET` 未設定、秘密の UTF-8 バイト長 `< 32`、ヘッダ長 `> 32768` のいずれか。
2. `.` で分けて **ちょうど 2 部分**、両方空でない。
3. `HMAC-SHA256(key = 秘密の UTF-8, data = 1 つ目の部分の文字列)` と、2 つ目を base64url 復号したバイト列が同じ長さ (32) で、`timingSafeEqual` (定数時間比較) で一致。
4. 1 つ目を base64url 復号 → UTF-8 → `JSON.parse` (失敗も例外)。
5. `version === 1`、`source === 'glab'`、`userId` が認証主体と一致、`method` が要求メソッド (大文字) と一致、`path` が `url.pathname + url.search` (WHATWG URL 正規化後。クエリが無ければ `search` は空) と一致、`bodyHash` が要求本文テキストの SHA-256 小文字 16 進と一致 (GET/HEAD は空文字の SHA-256)、`expiresAt` が数値で `now < expiresAt <= now + 30000`、`groups` が配列で 200 件以下。
6. 各 `groups[i]`: 真値、`kind` が `'organization'` か `'team'`、`id` が 1〜200 文字 (UTF-16 単位)、`name` が 1〜300 文字 (UTF-16 単位)、`representative` は省略または (`true` かつ `kind === 'organization'`)。結果は `{ kind, id, name, representative?: true }` の配列 (順序維持)。

`bodyHash` の対象は **UTF-8 として復号した本文テキスト** (不正バイトは U+FFFD、先頭 BOM 除去) を再び UTF-8 にしたもの。C++ も同じ正規化をしてからハッシュする (§10.5 R19)。

### 5.3 その他

- 本領域の経路は秘密・トークンを応答・ログに出さない。PASETO v4.public 検証 (Ed25519) は認証領域。
- `gateway_registry.token_hash`・`gps_checkin_photo.photo_sha256` の生成は出席領域 (本領域は文字列として保存・検索するだけ)。

---

## 6. 環境変数

| 変数 | 読む場所 | 既定値・検査 | 本領域での用途 |
|---|---|---|---|
| `AEDILIS_FACILITIES` | `server/index.ts` (起動時 1 回) | 未設定または trim 後に空なら `<cwd>/facilities.json`。設定時は **trim していない元の値** を `path.resolve` (相対は cwd 基準) | 施設マスタのパス |
| `AEDILIS_ADMIN_IDS` | `server/index.ts` (起動時 1 回) | 未設定は空。`,` で分割 → 各要素 trim → 空要素を除く → 集合 | `isAdmin` (F3 の管理者判定、R7 の管理者取消、GLab 経路の `isAdmin`) |
| `GLAB_AEDILIS_CONTEXT_SECRET` | `server/booking-access/request.ts` (**要求ごとに** `process.env` を読む) | 未設定・UTF-8 で 32 バイト未満なら、`x-glab-booking-context` 付きの要求は検証失敗 (ヘッダ無しの要求には影響しない) | §5.2 |
| `TZ` (暗黙) | Node の `Date.parse` | プロセスの時刻帯 | オフセット無しの日時文字列を **ローカル時刻** として解釈する (§7 P1) |
| `AEDILIS_DB_BACKEND`, `AEDILIS_DATABASE_URL` | 永続化 | C++ は PostgreSQL のみ (`sqlite` 指定は起動前に失敗) | 接続先 (永続化領域の仕様) |
| `AEDILIS_DATA` | `server/index.ts` | SQLite の置き場所 | C++ では使わない |

秘密は Excubitor が注入した env だけから読む。`GLAB_AEDILIS_CONTEXT_SECRET` の値を診断に出さない。

---

## 7. 純粋関数と不変条件

C++ では以下を I/O を持たない関数として `cpp/src/` に置き、`cpp/tests/` に対で CTest を置く。

### P1. `parseMinute(value) -> optional<int64>` (分丸め)

```
value が文字列でない → null
ms = Date.parse(value); 有限でなければ null
return floor(ms / 60000) * 60000   // 負値は -∞ 方向へ切り捨て
```
- 文字列以外 (数値の epoch ms、`null`、真偽、オブジェクト) は全て `null`。
- `Date.parse` の受理形式は ECMAScript の Date Time String Format (V8 実装):
  - 日付だけ (`YYYY`、`YYYY-MM`、`YYYY-MM-DD`、拡張年 `±YYYYYY…`) は **UTC** の 0 時。
  - 日付 + `THH:mm[:ss[.sss]]` にオフセット (`Z` または `±HH:mm`) があればそのオフセット、**無ければプロセスのローカル時刻**。
  - 範囲は `±8.64e15` ms。外れれば `NaN`。
  - V8 は上記以外にも独自形式 (`2028-01-01 10:00`、`2028/01/01`、RFC 2822 形式など) を受理する。
- 推奨: C++ は ECMAScript 形式を V8 と同じに実装し、それ以外の形式は不正 (POST/PATCH は 400、R3 の `from`/`to` は無視) とする。差異は §10.5 R1 に記録し、切り替え前に Node で採取したゴールデンベクタ (§9.12) で照合する。画面 (`public/src/app.ts`) は `toISOString()` (`YYYY-MM-DDTHH:mm:ss.sssZ`)、GLab は `2028-01-01T10:00:00Z` 形式を送るため、通常経路は影響しない。
- 例: `"2028-01-01T10:00:59.999Z"` → `1830333600000`、`"2028-01-01T10:00:00Z"` と同じ値。`""` → null。`"abc"` → null。

### P2. 重なり判定

`[s1, e1)` と `[s2, e2)` は `s1 < e2 && s2 < e1` のとき重なる。SQL では `start_at < endAt AND end_at > startAt`。端点一致 (`e1 == s2`) は重ならない。対象は同一施設・`state != 'cancelled'`・自分以外 (`id != excludeId`、無指定は `''`)。

### P3. 施設マスタの解釈 (`parseFacilities` と `LocalFacilitySource`)

- 最上位が配列でなければ空 (警告なし。ログは `0 件`)。
- 各要素: 偽値・オブジェクトでないものは飛ばす (配列はオブジェクト扱いだが `id` が無いので飛ぶ)。`id` と `name` が両方とも文字列でなければ飛ばす (空文字は可)。
- 出力 `Facility` のキー順と値: `id`, `name`, `location` (文字列なら値、それ以外は未定義), `capacity` (JSON 数値なら値。`1e400` は `Infinity` で、文字列化すると `null`), `equipment` (配列なら文字列要素だけ残した配列 (空配列もあり得る)、配列でなければ未定義), `allowOverlap` (`=== true` のときだけ `true`、他は `false`。キーは常にある)。
- `id` の重複: `new Map(parsed.map(f => [f.id, f]))` と同じく、**値は後勝ち、位置は最初の出現位置**。`listFacilities()` はこの順。`getFacility(id)` は大小区別ありの完全一致。
- `sourceName` は `'local'` (`facility_cache.source` に入る)。
- ファイルは UTF-8 (不正バイトは U+FFFD)。先頭 BOM は `JSON.parse` 失敗となり空で起動。

### P4. 施設の表示形 (`syncAndView`) とキャッシュ保存形

- `FacilityView = { ...facility, allowOverlap: (cache.allow_overlap ?? 0) === 1 }`。キー順は P3 のまま (`allowOverlap` は既存キーの位置で上書き)。未定義の値は出力しない。
  - 例: `{"id":"room-a","name":"会議室A","location":"本館2F","capacity":8,"equipment":["プロジェクタ","ホワイトボード"],"allowOverlap":false}`
  - 例 (`equipment` 無し): `{"id":"lab-1","name":"実験室1","location":"本館3F","capacity":12,"allowOverlap":false}`
- `raw_json = JSON.stringify(facility)` (マスタ側の `allowOverlap` を含む。キャッシュの値ではない)。`display_name = facility.name`、`source = 'local'`、初回だけ `allow_overlap = facility.allowOverlap === true ? 1 : 0`。
- `raw_json` は DB に残るため JS 互換文字列化が必要 (数値・文字列エスケープ。§10.3 G7)。

### P5. 公開範囲 (`readAudience` / `parseAudience` / `canReadBooking`)

`readAudience(row)`: 行が無ければ `{ visibility: 'public', group: null }`。あれば `{ visibility, group: (group_kind && group_id) ? { kind: group_kind, id: group_id, name: group_name ?? group_id } : null }` (空文字の `group_id` は偽で `null`)。

`parseAudience(input, principal, current?)`:
1. `visibility = input.visibility ?? current?.visibility ?? 'public'` (`null` は省略と同じ)。3 値以外なら例外。
2. `requested = input.group === undefined ? (current?.group ?? null) : input.group` (`null` 明示で解除)。
3. `requested !== null` なら: `principal.userId` が真値、`typeof requested === 'object'`、`'kind' in requested`、`'id' in requested` (配列は不可) でなければ例外。`principal.groups` から `kind`・`id` が厳密一致するものを探し、無ければ例外。**返すのは principal 側のオブジェクト** (`name` は署名済みの値。要求本文の `name` は使わない)。
4. `visibility !== 'public'` かつ `principal.userId` が偽なら例外。
5. `visibility === 'internal'` かつ `group` が無ければ例外。

直接の要求 (GLab 文脈なし) は `groups = []` のため、作成できるのは `public` と `private` (グループなし) だけ。

`canReadBooking(audience, principal, isOwner)`: `isOwner || visibility === 'public'` なら可。`principal.userId` が偽、`private`、`group` なしなら不可。それ以外は `principal.groups` に `kind`・`id` が一致するものがあれば可。

### P6. 管理者集合

`AEDILIS_ADMIN_IDS` を `,` で分割 → trim → 空を除く。`isAdmin = set.has(sub)`。

### P7. 予約の表示形 (`decorate`)

`ReservationView` = DB 行のキー (物理列順: `id`, `facility_id`, `owner_user_id`, `start_at`, `end_at`, `purpose`, `state`, `created_at`, `updated_at`) → `visibility` → `group` (`null` または `{"kind","id","name"}`) → `meeting_id` (`meeting_facility_reservation` から。無ければ `null`) → `facility_name` (`facility_cache.display_name`。無ければ `null`) → `owner_display_name` (`user_display_cache.name`。無ければ `null`)。

例:
```json
{"id":"0b6c…","facility_id":"room-a","owner_user_id":"user-1","start_at":1830333600000,"end_at":1830337200000,"purpose":"定例","state":"confirmed","created_at":1830000000000,"updated_at":1830000000000,"visibility":"public","group":null,"meeting_id":null,"facility_name":"会議室A","owner_display_name":null}
```

`PublicReservationView` = 上から `owner_user_id` と `owner_display_name` を除いたもの (残りの順序は同じ): `id`, `facility_id`, `start_at`, `end_at`, `purpose`, `state`, `created_at`, `updated_at`, `visibility`, `group`, `meeting_id`, `facility_name`。

数値列は整数として出力 (`int8` を JS 数値に変換したもの)。

### P8. 取消応答の射影

要求者が所有者なら `decorate(cancelled)`。所有者でない管理者なら `{ "id": cancelled.id, "state": cancelled.state }` (この順)。

### P9. PATCH の `purpose` の型変換 (PostgreSQL 上の Node 版と同じ結果を保存する)

| `body.purpose` | 保存値 |
|---|---|
| 省略・`null` | 現在の値のまま |
| 文字列 (`""` を含む) | そのまま (`""` で消える) |
| 数値 | JS `Number.prototype.toString()` の結果 (例 `5`→`"5"`、`1e21`→`"1e+21"`、`0.1`→`"0.1"`) |
| 真偽 | `"true"` / `"false"` |
| オブジェクト | `JSON.stringify(obj)` (圧縮、キー順は受信順、JS 互換エスケープ) |
| 配列 | node-postgres の配列リテラル: `{` + 要素を `,` 連結 + `}`。要素が `null` は `NULL`、配列は再帰、それ以外は上の規則で文字列化した後 `\` を `\\`、`"` を `\"` にして `"…"` で囲む。例 `[1,"a",null,[true]]` → `{"1","a",NULL,{"true"}}` |

POST の `purpose` は文字列以外を `''` にするため、この変換は PATCH だけ。§10.5 R4 も参照。

### P10. 予約の作成・変更の判定順

§2.2 R5・R6・R7 の判定表がそのまま仕様。C++ では「本文解釈 → 公開範囲 → 必須項目 → 時刻 → 施設 → 事前重複 → (トランザクション) 再検査」の各段を、DB を引数に取らない判定関数 (例: `validateCreate(body, principal) -> variant<Error, CreateInput>`) と adapter に分ける。

### P11. `allow_overlap` の判定 3 種 (同じ値でも書き方が違う)

| 場所 | 判定 |
|---|---|
| 施設表示 (`syncAndView`)・予約の事前検査 (`resolveFacility`) | `(cache?.allow_overlap ?? 0) === 1` |
| 予約のトランザクション内再検査 | `!currentFacility?.allow_overlap` (0 または行なしで重複検査をする) |
| 会議確定 (`reserveMeetingFacility`) | `!facility.allow_overlap` (行なしは先に 409 `施設一覧を更新して会場を選び直してください`) |

列は 0/1 しか入らないため通常は同じ結果になる。C++ は `allow_overlap != 0` を「重複可」として統一してよいが、行なしの扱い (事前: 重複不可、再検査: 重複不可、会議: 409) は保つ。

### P12. 不変条件

- I1 予約の `state` は API からは `'confirmed'` で作り、`'cancelled'` にだけ変える (`'pending'` は型にあるが書かれない)。物理削除しない。
- I2 `start_at < end_at`、両方とも 60000 の倍数 (API 経由の作成・変更)。
- I3 所有者は認証主体 (Cernere `sub`)。本文の `ownerUserId` は無視。変更は所有者だけ、取消は所有者か管理者。
- I4 `allow_overlap` は初回キャッシュ投入時だけマスタ値、以後は管理者トグルが権威。起動同期・一覧取得で上書きしない。
- I5 会議連動の予約 (`meeting_facility_reservation` に行がある) は予約 API から変更・取消できない (409)。
- I6 `booking_audience` 行が無い予約は `readAudience` では public 扱いだが、R2 (`/public`) には出さない。
- I7 個人データは `owner_user_id` と表示名キャッシュだけ。

### P13. 出席方針集計 (`getAttendancePolicySummary`、`db.ts` 内)

- `staffOverrideCount` = `COUNT(*)` (`int8` を数値に)。
- 行 (`ORDER BY user_id, checked_in_at DESC`) を利用者 → UTC 日付 (`new Date(checked_in_at).toISOString().slice(0, 10)`) → 方式の集合に集計 (利用者の順は最初の出現順 = DB の並び順)。
- 利用者ごとに、方式の集合が **ちょうど `{passkey}`** の日を降順に並べ、`Date.parse(\`${date}T00:00:00.000Z\`)` の差が `86400000` なら連続 +1、そうでなければ 1 から数え直し、最長連続日数を求める。`>= streakThreshold` なら `{ userId, days }` を追加。
- 戻り値 `{ staffOverrideCount, passkeyOnlyStreakUsers }`。

---

## 8. Augur 契約

`augur.contracts.json` (C-1〜C-6)、`contracts/`、`server/contracts/` に **予約・施設を直接対象とする契約は無い**。本領域の関数が関わるもの:

| ID | criterion (原文) | 本領域との関係 |
|---|---|---|
| C-2 | `C-2 processCheckin(db, attestation, authorization): purpose 欠落または "attendance" は従来通り受理し、それ以外 (例 "mfa") は purpose_mismatch (403, code PURPOSE_MISMATCH) で拒否する。browser 経路 (subjectUserId) と kiosk 直送 gateway-verify 経路 (gatewayLanId) の両方に適用される` | `processCheckin` が `findMatchingReservation`・`getGateway`・`insertAttendance` を呼ぶ |
| C-3 | `C-3 processGpsCheckin(db, input, userId): 拒否は固定語彙のエラーコードのみで返し、受理時は attendance に method="gps"・assurance="low" で記録し、写真行には SHA-256・撮影時刻・判定結果・距離だけを残す (写真本体・Exif 位置は保存しない)` | 事後条件が `SELECT method, assurance FROM attendance WHERE id = ?` と `SELECT * FROM gps_checkin_photo WHERE attendance_id = ?` を読み、写真行の列が `photo_sha256`, `user_id`, `exif_taken_at`, `result`, `distance_m`, `attendance_id`, `created_at` 以外を持たないこと、`photo_sha256` が `^[0-9a-f]{64}$` であることを要求する。**`gps_checkin_photo` に列を足すと契約違反** |
| C-4 | `C-4 processCheckin(db, attestation, authorization): purpose "location" の位置の宣言は出席として受理しない (署名が正規なら purpose_mismatch 403)` | C-2 と同じ関数を通る |
| C-1 | `C-1 assertRequiredEnv(env): 必須4変数が非空なら成功し、不足時は変数名のみのエラーで停止する。管理者IDは任意` | `AEDILIS_FACILITIES`・`AEDILIS_ADMIN_IDS` は必須に含めない (任意のまま) |

C++ 版の Augur 実行時 (Actio `cpp/include/augur` と同じ形) では、C-3 の事後条件の SQL を PostgreSQL 版に写す (列集合の照合は `information_schema` ではなく取得行のキー集合で行う)。

---

## 9. 既存テストが固定している振る舞い (CTest に写す)

### 9.1 `test/db.test.ts` (178 行)

`t(min) = min * 60000`。各ケースは空の DB から。

| ケース | 入力 → 期待 |
|---|---|
| schema | 表 `facility_cache`・`reservation`・`user_display_cache` が存在 (C++ は必須列照合で代替) |
| upsert と読み出し | `upsertFacilityCache('room-a', displayName 'Facility room-a', 'local', false, '{}')` → `getFacilityCache('room-a').display_name === 'Facility room-a'` |
| allow_overlap の権威 | `allowOverlap=true` で upsert → `allow_overlap === 1`、続けて `false` で upsert → **1 のまま** |
| トグル | `false` で upsert → `setFacilityOverlap(true)` が `true` を返し `1`、`setFacilityOverlap(false)` で `0` |
| 未知施設のトグル | `setFacilityOverlap('no-such-room', true) === false` (行を作らない) |
| 未キャッシュ | `getFacilityCache('never-seen') === null` |
| 作成と取得 | `room-a`, `t(10)`〜`t(11)` → `getReservation(id)` の `state === 'confirmed'`, `facility_id === 'room-a'` |
| 時刻更新 | `updateReservation(id, { startAt: t(20), endAt: t(21) })` → `start_at === t(20)`, `end_at === t(21)` |
| 無い予約の更新 | `updateReservation('no-such-id', { purpose: 'x' }) === null` |
| 取消済みの更新 | 取消後の `updateReservation === null` |
| 取消 | `cancelReservation(id).state === 'cancelled'` |
| 二重取消 | 2 回目の `cancelReservation === null` |
| 重なり検出 | `[t(10),t(12))` がある → `findConflicts('room-a', t(11), t(13))` 1 件 |
| 端点接触 | `[t(10),t(12))` → `findConflicts(t(12), t(14))` 0 件 |
| 別施設 | `room-a` の予約 → `findConflicts('room-b', t(10), t(12))` 0 件 |
| 取消済みは対象外 | 取消後 → `findConflicts('room-a', t(11), t(13))` 0 件 |
| 自分除外 | `findConflicts('room-a', t(10), t(12), r.id)` 0 件 |
| 一覧: 施設絞り | `room-a`・`room-b` 各 1 → `listReservations({ facilityId: 'room-a' })` 1 件で `facility_id === 'room-a'` |
| 一覧: 期間絞り | `[t(10),t(12))` と `[t(100),t(102))` → `{ from: t(50), to: t(200) }` は後者だけ |
| 一覧: 取消除外 | 取消後 `listReservations({})` 0 件 |
| 本人一覧 | alice・bob 各 1 → `listReservationsForUser('alice')` 1 件 |
| 本人一覧: 取消除外 | 0 件 |
| 表示名 | `upsertUserDisplay('alice','Alice')` → `'Alice'`、再 upsert `'Alice Cooper'` → 更新、未知 → `null` |

### 9.2 `test/routes.test.ts` (68 行)

トークン無し (`POST`/`PATCH` は `content-type: application/json` と本文 `{}`) で次がすべて 401: `GET /api/me`, `GET /api/facilities`, `GET /api/facilities/room-a`, `GET /api/reservations`, `GET /api/reservations/mine`, `POST /api/reservations`, `PATCH /api/reservations/some-id`, `DELETE /api/reservations/some-id` (他は出席領域)。`GET /api/me` の本文は `{"error":"unauthorized"}`。`GET /api/nonexistent` は 404 (テストの app は `notFound` を持たないため Hono 既定。本番の app では `{"error":"not_found"}`)。認証は存在確認・会議連動確認より先に掛かる (`PATCH /api/reservations/some-id` が 404/409 でなく 401)。

### 9.3 `test/facility-source.test.ts` (106 行)

| ケース | 期待 |
|---|---|
| 正しい JSON 2 件 | `listFacilities()` 2 件、`getFacility('room-a').name === 'Room A'` |
| ファイル無し | `[]` (起動は止めない) |
| 不正要素 | `[{id:'ok',name:'OK'},{id:'no-name-here'},{name:'no id here'},{},'not-an-object',null]` → 1 件 (`ok`) |
| `allowOverlap` | `true`→`true`、`'true'`→`false`、省略→`false` |
| 任意項目 | `location '2F'`, `capacity 10`, `equipment ['projector','wifi']` をそのまま |
| 未知 ID | `null` |
| 名前 | `sourceName === 'local'` |

### 9.4 `test/booking-access.test.ts` (60 行)

- 署名検証 (`verifyBookingContext`, `now = 1000`, 秘密 `test-key-with-at-least-thirty-two-bytes`): 正しい署名で `[{kind:'team',id:'project-a',name:'制作A'}]`。`userId:'other'`、`path:'/api/meetings'`、`method:'GET'`、`expiresAt:999`、`expiresAt:90000`、`source:'other'` の改変、本文 `'{"visibility":"public"}'` (ハッシュ不一致)、別の秘密、`userId=null` は全て例外。
- `parseAudience`: 偽名 `{...team, name:'spoofed'}` を要求しても返る `name` は `'制作A'`。非所属の internal、group 無しの internal、匿名の private は例外。
- `canReadBooking`: internal は所属者のみ可 (所属を外すと不可、匿名不可)、private は所属者でも不可・所有者は可、public は匿名でも可。
- 保存: 同じ ID の reservation/meeting を独立に保存・読み出し、`saveAudience` の上書きで `{visibility:'private', group:null}`。

### 9.5 `test/glab-reservation-target.test.ts` (201 行) — 本領域のハンドラに関わる期待

- 許可外の形 (`/reservations/public`, `/meetings`, `/facilities/room/overlap`, `GET /reservations/<uuid>`) は 403、旧資格情報 (`Bearer`、Cookie、`HEAD`) は 401 か 403 で、委譲を消費しない。
- `GET …/facilities` 200 で `cache-control: private, no-store`。`GET …/facilities/room` 200。`GET …/reservations/capabilities` は `{"groupContextVersion":1}`。
- 一覧: 自分の private・所属グループの internal は見え、他人の private は見えない。internal を private に変えると次の一覧から消える。
- 他人の予約の取消 (非管理者) は 403 で `state` は `confirmed` のまま。管理者にすると 200 `{"reservation":{"id":"<id>","state":"cancelled"}}`。
- 作成: 本文の `ownerUserId:'spoofed'`, `isAdmin:true` は無視され `owner_user_id === 'subject'`、`visibility === 'internal'`。PATCH `{purpose:'Revised', visibility:'private', group:null}` は 200 で `purpose === 'Revised'`。同じ作成本文の再送は 409 `{"error":"reservation_conflict","code":"RESERVATION_CONFLICT"}`。`GET …/reservations/mine?userId=another` は自分の予約だけ。
- 所属文脈ヘッダを外す・本文末尾に空白を足す・別秘密に変える: 503 (本文に内部情報や `internal-purpose` を含まない)、予約は作られない。
- 施設取得中に切断: 408 または 503、予約は作られない。

### 9.6 `test/meeting-facility-reservation.test.ts` (43 行)

会議確定で `meeting_facility_reservation` に予約が結び付き `state === 'confirmed'`、予約の公開範囲は会議の `private` を引き継ぐ。会議を開き直すと予約は `cancelled`。同じ時間帯に他人の confirmed 予約があると再確定は `既に予約` を含むエラーで、会議は `open` のまま・`revision === 3`。(会議経由の作成は `Date.parse` の結果を分丸めし、`startAt >= endAt` は 400 `予約は1分以上にしてください`。)

### 9.7 `test/glab-handoff.test.ts` (67 行、該当部分)

同じ確定の並行 2 回で `SELECT count(*) AS n FROM reservation` が `{ n: 1 }`。会議中止後は `SELECT state FROM reservation` が `{ state: 'cancelled' }`。

### 9.8 `test/checkin.test.ts` (195 行)・`test/gps-checkin.test.ts` (159 行) — `db.ts` 関数に関わる期待

- `upsertGateway` は `lan_id` 主キーで上書き (鍵・施設が置き換わり `listGateways` は 1 件)。未知 `getGateway` は `null`。
- `insertAttendance` は同じ `nonce` の 2 回目で `'duplicate'`。`listAttendance({ facilityId: 'room-a' })` は施設で絞る。旧形式の attestation は `method:'passkey'`, `assurance:'medium'`。
- `findMatchingReservation`: `[at-60000, at+60000)` の confirmed 予約は照合され、`state:'cancelled'` で作った予約は照合しない (walk-in は `null`)。GPS 経路も同じ。
- GPS の写真行の列は `attendance_id, created_at, distance_m, exif_taken_at, photo_sha256, result, user_id` だけ。

### 9.9 `test/postgres-database.test.ts` (74 行)

トランザクション内の文は 1 接続に固定 (`pool.query` を使わない)、`SELECT pg_advisory_xact_lock(17502, 2)` を発行、`INSERT INTO fixture VALUES ($1)` に変換、最後が `COMMIT` → 接続返却。一意違反 (`23505`) は `{ code: 'SQLITE_CONSTRAINT_UNIQUE', message: 'Database operation failed' }` になり、`ROLLBACK TO SAVEPOINT aedilis_statement_…` の後も同じトランザクションで読めてコミットできる。PostgreSQL の詳細文言を出さない。業務側の例外では `ROLLBACK` → 返却で `COMMIT` しない。

### 9.10 `test/async-database.test.ts` (70 行)

`postgresParameters("SELECT '?' AS \"?\", 'it''s ?' WHERE id=? -- ?\n AND name=? /* ? */")` → `SELECT '?' AS "?", 'it''s ?' WHERE id=$1 -- ?\n AND name=$2 /* ? */`。閉じない文字列リテラルは `Invalid SQL literal`。`openRuntimeDatabase` は postgres 指定で URL 無し → `AEDILIS_DATABASE_URL`、不明な値 → `Unsupported`、別 DB/ロール → `approved local database` を含むエラー。

### 9.11 その他

- `test/meeting-facilities.test.ts`: 会議の公開施設一覧 (`/api/meetings/facilities`) は `{"items":[{"id":"room","name":"Meeting room"}]}` だけを `cache-control: no-store` で返す (場所・備品は出さない)。`validateFacilities` はマスタに無い・名前が違う施設を `施設` を含むエラーで拒否 (会議領域)。
- `test/data-transfer.test.mjs`: 部分索引の述語 `state != 'cancelled'` は移行で許可され、`state != 'cancelled'; DROP TABLE reservation` は `unsupported_predicate`。

### 9.12 C++ で追加する CTest (推奨)

| CTest 名 | 内容 |
|---|---|
| `reservation_minute_time` | P1。Node で採取したゴールデンベクタ (ISO 各形式、オフセット有無、拡張年、範囲外、空、非文字列) と一致。採取は人間の実行許可を得てから |
| `reservation_overlap` | P2 の境界 (端点接触、包含、同一、別施設、取消、自分除外) |
| `facility_master_parse` | P3 (§9.3 の全ケース + 重複 ID の位置と値 + BOM + 非配列) |
| `facility_view_json` | P4 の出力バイト列 (`raw_json` を含む) が Node の `JSON.stringify` と一致 |
| `reservation_create_order` / `reservation_patch_order` / `reservation_delete_order` | §2.2 の判定表を 1 行ずつ (ステータスと本文のバイト列) |
| `reservation_patch_purpose` | P9 の全行 |
| `reservation_view_json` | P7 のキー順・`null` の出し方・`/public` の射影・P8 |
| `booking_audience_policy` | §9.4 の全ケース |
| `postgres_tx_protocol` | §9.9 と同じ発行順 (隔離 DB で実行。人間の許可が必要) |
| `reservation_parity` | 同一初期状態の隔離 DB に同じ要求列を Node 版と C++ 版へ流し、応答と更新行 (時刻列を除く) を照合 (段階 4 の回帰確認) |

---

## 10. C++ 移植メモ

### 10.1 置き場所 (SRP・ファイル分割。`spec/domains` の境界に合わせる)

| C++ (提案) | 中身 | 由来 |
|---|---|---|
| `cpp/src/facility/facility.hpp` | `Facility` 構造体、`FacilitySource` 抽象 (`source_name()`, `list()`, `get(id)`) | `server/facility/source.ts` |
| `cpp/src/facility/local_facility_source.{hpp,cpp}` | P3 (ファイル読み込みは adapter、解釈は純粋関数) | `server/facility/local.ts` |
| `cpp/src/facility/facility_view.{hpp,cpp}` | P4 | `server/routes/facilities.ts` |
| `cpp/src/reservation/minute_time.{hpp,cpp}` | P1 | `parseMinute` |
| `cpp/src/reservation/conflict.{hpp,cpp}` | P2 | `findConflicts` の述語 |
| `cpp/src/reservation/reservation_rules.{hpp,cpp}` | P10・P9・P8 | `server/routes/reservations.ts` |
| `cpp/src/reservation/reservation_view.{hpp,cpp}` | P7 | `decorate` |
| `cpp/src/db/facility_cache_repository.{hpp,cpp}`、`reservation_repository.{hpp,cpp}`、`user_display_repository.{hpp,cpp}`、`attendance_repository.{hpp,cpp}` | §3.3 の SQL。全関数が `portus::DbConnection&` と期限を引数に取る | `server/db.ts` |
| `cpp/src/db/booking_transaction.hpp` | `BEGIN` → `SELECT pg_advisory_xact_lock(17502, 2)` → 処理 → `COMMIT`/`ROLLBACK` | `server/persistence/postgres.ts` |
| `cpp/src/http/facility_routes.cpp`、`reservation_routes.cpp` | 経路表と HTTP 変換 (§2) | 2 ルーター |
| `cpp/tests/…` | 上記と対で | — |

### 10.2 使う Portus / Lorica の部品

- Portus: `portus::HttpServer` / `RouteDef` / `Reply` / `Middleware` (経路表は §2 の直接 11 経路 + GLab 8 経路だけを載せる)、`portus::Json` (順序保持オブジェクト)、`portus::uuidv4()`、`portus::sha256` / `portus::hmac_sha256` / `portus::hex` / `portus::base64_decode`、`portus::DbPool` / `portus::DbConnection` / `portus::DbTimeout` / `portus::DbDisconnected` (Actio から移設する PostgreSQL 接続層)、`portus::Logger`。
- Lorica: 要求ごとの `lorica::input_budget` (本文 JSON の解析前に `consume`)、本文・ヘッダ・マスタファイルを表す `lorica::byte_view`、長さ計算の `lorica::checked_add` / `lorica::checked_multiply`、上限値 (`500`、`200`、本文上限、`32768`、`30000`、`200` 件/`200`/`300` 文字) を `constexpr` または `lorica::sealed_value`、全ターゲットに `lorica_harden_target_tree`。

### 10.3 Portus の不足 (具体的に)

| # | 対象 | 不足 | 本領域で必要な理由 |
|---|---|---|---|
| G1 | `portus/http.hpp` `RequestContext` | 生の要求ターゲット (クエリ文字列) を持たない。`path` はクエリを除いた文字列、`query` は `parse_query_string` の **後勝ち** 結果に本文のキーまで混ぜたもの | Hono の `c.req.query()` は **先勝ち**。予約文脈の署名照合は `url.pathname + url.search` の文字列一致が必要 |
| G2 | `HttpServerOptions` | 未一致時の応答が固定 (`text("not found.", 404)`)。差し替え口が無い | `/api/*` は 404 `{"error":"not_found"}`、`/api/reservations/*` はさらに `cache-control: private, no-store`、他は `/` へのリダイレクト |
| G3 | `Router::match` | 空セグメントを捨てるため末尾スラッシュ・`//` も一致する。不正な `%` 列は全ルート不一致 | Hono は末尾スラッシュを区別 (404 JSON) し、不正な `%` 列は文字どおり照合する。厳密一致の選択肢が要る |
| G4 | `HttpServerOptions::max_body_bytes` | サーバー全体で 1 つ。経路ごとの上限が無い | GLab 経路は 64 KiB で 413、直接経路は (推奨) 64 KiB、チェックインの写真は別の上限 |
| G5 | `Router` | `HEAD` を GET ルートに回さない | Hono は HEAD を GET ハンドラで処理し本文を空にする |
| G6 | `run_guarded` | 未捕捉例外は `text("internal error.", 500)` 固定 | 施設・`/api/me` は 500 `Internal Server Error` (`text/plain; charset=UTF-8`)。ハンドラ側で捕まえるか差し替え口が要る |
| G7 | `portus/json.hpp` | (a) 数値は整数以外 `%.17g` で出力 (JS は最短往復表現、`1e+21` 形式) (b) `json_quote` が `\b`・`\f` を `\u0008`・`\u000c` にし、`0x7F` を `\u007f` にする (JS はそのまま) (c) 孤立サロゲートを `\udXXX` で出せない (d) 解析時に UTF-8 の妥当性を見ない (e) 深さ上限 64 (JS は実質無制限) | `raw_json`・PATCH の `purpose` (オブジェクト時)・`capacity`・`distance_m` の出力をバイト一致させる。ECMAScript 互換の文字列化モード (`dump_es()` 等) が要る |
| G8 | `portus/db.hpp` と移設予定の Actio `PostgresConnection` | (a) 更新行数 (`PQcmdTuples`) を返さない (b) 失敗は `57014` 以外すべて `std::runtime_error("PostgreSQL statement rejected")` で SQLSTATE が取れない (c) SAVEPOINT・advisory lock 付きトランザクションの補助が無い (`inWriteTransaction` は Actio 側) (d) `int8` 文字列を安全整数 (±2^53−1) で読む補助が無い (e) `postgresPolicy()` が Actio の値に固定で、`application_name` も設定できない | (a) `setFacilityOverlap` の戻り値 (`RETURNING facility_id` で代替可) (b) `insertAttendance` / `insertGpsCheckinPhoto` の `'duplicate'` (`ON CONFLICT DO NOTHING RETURNING` で代替可) (c) §3.1 の規約 (d) Node 版と同じ範囲検査 (e) Aedilis は `max 4`・接続 5 秒・アイドル 30 秒・文 10 秒・`application_name 'aedilis'` |
| G9 | `portus/crypto.hpp` | 定数時間比較 (`CRYPTO_memcmp` の包み) が無い | 予約文脈の HMAC 比較 (`timingSafeEqual`) |
| G10 | (どこにも無い) | WHATWG の UTF-8 復号 (不正バイトを U+FFFD、先頭 BOM 除去) | 要求本文の解釈と `bodyHash`、マスタファイルの読み込みを Node と同じにする |
| G11 | (どこにも無い) | ECMAScript `Date.parse` 互換の解析 (ローカル時刻の既定を含む) | P1。まず Aedilis 内の純粋関数として実装し、Actio で同じ需要が出たら Portus へ移す |
| G12 | (どこにも無い) | UTF-16 単位の長さ計算 | 予約文脈の `id` ≤ 200・`name` ≤ 300 |

### 10.4 外部入力の境界 (Lorica を通す所)

| 入力 | 処理 | 上限・検査 |
|---|---|---|
| R5・R6・F3 の本文 | `byte_view` で受け、UTF-8 復号 (G10) → `input_budget{bytes, elements, allocations, depth}` で JSON 解析前に `consume` | 推奨: 本文 64 KiB (超過は 413)、深さ 64。予算切れ・解析失敗は 400 `{"error":"bad_json"}` (F3 は 400 `allowOverlap required`) |
| `x-glab-booking-context` | 長さ `<= 32768` を先に確認、base64url 復号長を `checked_multiply`/`checked_add` で計算、ペイロード JSON にも予算 | `groups` ≤ 200、`id` ≤ 200、`name` ≤ 300 (UTF-16 単位)、`expiresAt` 窓 30000 ms |
| クエリ `facility` / `from` / `to` | 先勝ちで取り出し (G1) | 長さ上限 (推奨 1 KiB。超過は「絞り込みなし」ではなく 400 にするかは §10.5 R13) |
| パス変数 `:id` | 1 回だけ percent 復号 | 長さ上限 (推奨 256 バイト。施設・予約 ID とも実データは 36 文字以内) |
| `facilities.json` | `byte_view` で読み、UTF-8 復号、`input_budget` で解析 | 推奨 1 MiB。超過・失敗は警告して空の施設一覧 (Node 版の graceful degrade と同じ) |
| DB の `int8` 結果 | 10 進文字列 → `int64` | ±(2^53−1) を外れたら DB 障害扱い (§3.1) |
| 認証トークン・Cookie | 認証領域 | — |

### 10.5 リスクと曖昧さ (推奨の決定)

| # | 内容 | 推奨 |
|---|---|---|
| R1 | `Date.parse` の V8 独自形式とローカル時刻の解釈 (`TZ`) | ECMAScript 形式だけを V8 と同じに実装し、それ以外は不正とする差異として記録。HQ・AWS のプロセス時刻帯を切り替え前に確認し、ゴールデンベクタで照合 |
| R2 | 直接経路に本文上限が無い (Node 版) | C++ は 64 KiB で 413 (GLab 経路と同じ)。差異として記録 |
| R3 | JSON の深さ 65 以上は Node では受理 (例: `group` に深い配列 → 403)、C++ では 400 `bad_json` | 病的入力のみの差異として許容し記録 |
| R4 | PATCH の `purpose` が文字列以外でも保存される (配列は PostgreSQL 配列リテラル) | 照合のため P9 どおり再現する。仕様として望ましくないため、切り替え後に「文字列以外は 400」へ改める変更を別 PR で提案 |
| R5 | 予約ルーターの例外は全て 503 `booking_access_unavailable`、施設・`/api/me` は 500 テキスト | 同じ対応表を持つ (§2.0) |
| R6 | C++ で書き込み補助関数が別接続で advisory lock を取り直すと、トランザクション内から呼んだとき自分自身を待って止まる (Node は AsyncLocalStorage で入れ子を SAVEPOINT にしている) | リポジトリ関数は全て `DbConnection&` を受け取り、トランザクションの外か中かを呼び出し側が決める。トランザクション外の単独書き込みだけが自分で `BEGIN` + lock を取る |
| R7 | `ORDER BY start_at` (と `ORDER BY created_at`) の同値の順序は不定 | SQL は変えず、照合側で同値の並びを区別しない |
| R8 | `SELECT *` のキー順は実表の物理列順。`attendance`・`gateway_registry` は ALTER 履歴で順序が変わり得る | C++ は列名を明示し、出力キー順は §3.2.1 の CREATE 順に固定。出席系の応答照合はキー順を問わない比較にする (出席領域と共有) |
| R9 | 既存文書 (§11) がコードと食い違う | コードを正とし、本書を正本にする |
| R10 | R2 (`/public`) と R3 は LIMIT 500 を絞り込み前に掛けるため、500 件超で見える件数が減る | そのまま再現 |
| R11 | グループ付きの予約は GLab 文脈なしの PATCH で常に 403 | そのまま再現 |
| R12 | 目的だけの PATCH でもトランザクション内で重複検査し、後から重複不可にした施設では 409 になる | そのまま再現 |
| R13 | 末尾スラッシュ・不正 `%` 列・クエリの先勝ちが Portus の既定と違う (G1・G3) | Portus に厳密モードと生クエリを足す (独立 PR)。足せない場合は差異として記録 |
| R14 | GLab 経路で `assertActive` が失敗すると、予約は 503、施設は 500 (Hono の既定)。GLab 仕様の 408 `delegated_request_ended_or_invalid` にはならない | GLab 領域の仕様と合わせて決める。本領域としては現挙動を再現 |
| R15 | `AEDILIS_FACILITIES` は空白込みの値で `resolve` される | 同じ (trim 判定は既定値の選択だけ) |
| R16 | `facilities.json`・`server/routes/me.ts`・`server/booking-access/*`・`server/persistence/*` がどのドメインにも属さない | C++ 版では `facility-reservation` (施設マスタ)、`identity-access` (`/api/me`、booking-access)、`persistence` (接続層) に入れ、`spec/domains` の membership を同時に更新する |
| R17 | マスタ読み込み失敗の警告文の `${msg}` は Node の例外文言 | 固定の分類文 (`not_found` / `invalid_json` / `too_large` 等) に置き換え、ログ照合の対象外とする |
| R18 | GLab の再マウントでは施設の `:id` に形の制限が無い (予約の `:id` は UUID 形のみ) | そのまま |
| R19 | 予約文脈の `bodyHash` は UTF-8 復号後のテキストに対して計算される (不正バイト・BOM で GLab 側のハッシュと一致しない) | C++ も復号・BOM 除去後に計算して同じ結果にする |
| R20 | 予約文脈の base64url 復号は Node では寛容 (不正文字を読み飛ばし、標準 base64 の文字も受ける) | C++ は正規の base64url だけを受ける。GLab は正規形しか送らないため差異として記録 |
| R21 | `POST` は事前検査の前に `facility_cache` を確定させるため、409 で終わってもキャッシュ更新は残る | そのまま再現 (照合の更新行に含める) |
| R22 | 予約作成に冪等キーが無く、重複可の施設では再送が重複予約になる | 現挙動を維持。改善は別要件 |
| R23 | `findConflicts` は全件 (`SELECT *`) を読むが件数しか使わない | 同じ SQL を使う (照合優先)。最適化は切り替え後 |

---

## 11. 既存文書との差異 (コードが正)

| 文書 | 記述 | 実際 (コード) |
|---|---|---|
| `spec/interface/rest-api.md`, `spec/feature/facility.md`, `spec/feature/conflict-detection.md` | `POST /api/facilities/:id/overlap` は「指定時間帯の重複チェック (予約前の空き確認)」 | 管理者専用の重複可フラグ切替 (`{"allowOverlap": boolean}`)。空き確認の API は無い |
| `spec/feature/reservation.md` | 作成本文は `facility_id` + `start_at`/`end_at` (epoch ms) | 本文は `facilityId`・`startAt`・`endAt` で、ISO 8601 文字列。数値は 400 |
| `spec/feature/reservation.md`, `spec/interface/rest-api.md` | 変更・取消は所有者または admin | 変更 (PATCH) は所有者のみ。取消 (DELETE) だけ所有者または admin |
| `spec/interface/rest-api.md` | 全 `/api/*` は Cernere PASETO 検証 | `GET /api/reservations/public` は認証なし。GLab 経路は委譲トークン |
| `spec/interface/rest-api.md` | Corpus マニフェストのパスは `/.well-known/ludiars-app.json` | `CORPUS_MANIFEST_PATH = '/.well-known/corpus-service.json'` |
| `spec/interface/rest-api.md` | reservations の経路 5 本 | 他に `GET /capabilities`、`GET /public` がある |
