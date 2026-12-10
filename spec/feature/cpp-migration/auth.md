# C++ 移植仕様: 認証 (auth)

親文書: [Aedilis サーバーの C++ 移行](../cpp-migration.md) (`AE-CPP-BACKEND`) の段階 3 (認証) と、段階 4 のうち `GET /api/me`。
基準: Aedilis local main `5289e15` の `server/`。C++ 版は PostgreSQL のみを扱う (SQLite 経路は移植しない)。

本書は TypeScript を読まずに同じ振る舞いを C++23 (Portus + Lorica) で再現するための仕様である。文字列・識別子・SQL・JSON キー・状態コードは原文のまま記す。
「Node の振る舞い」と書いた箇所は現行の事実、「推奨」と書いた箇所は移植時の推奨 (外部契約は変えない) である。

---

## 1. 対象ファイル一覧

| ファイル | 行数 (`wc -l`) | 役割 | 所属ドメイン (`spec/domains/*.domain.json`) |
|---|---:|---|---|
| `server/auth.ts` | 153 | Cernere PASETO v4.public 検証、公開鍵の定期取得、`requireAuth`・`requireAdmin`・`readIdentity`・`getIdentity` | `identity-access` |
| `server/booking-access/context.ts` | 42 | GLab の署名付き所属宣言 (`x-glab-booking-context`) の HMAC 検証 `verifyBookingContext` | 未所属 (どのパターンにも一致しない) |
| `server/booking-access/policy.ts` | 69 | 公開範囲 (`booking_audience`) の読み書きと判定 `readAudience`・`parseAudience`・`saveAudience`・`canReadBooking`、SQLite 用スキーマ | 未所属 |
| `server/booking-access/request.ts` | 16 | 要求から `BookingPrincipal` を作る `bookingPrincipal` | 未所属 |
| `server/lib/cernere-project-client.ts` | 349 | Cernere `/ws/project` 常時接続 (project 資格情報ログイン、`module_request`)、`translateVantanProfile` | `persistence` (`server/lib/` の包括パターン) |
| `server/vendor/cernere-composite/composite.ts` | 89 | Cernere Composite backend SDK 本体 (project 資格情報、`/api/auth/exchange`、`/api/auth/service/{action}`) | 未所属 |
| `server/vendor/cernere-composite/service-session.ts` | 97 | サービスセッション (`bind`・`check`・`revoke`・`authorize`・`consume`) | 未所属 |
| `server/vendor/cernere-composite/delegation.ts` | 89 | 1 操作委譲 (`delegate`・`consume-delegation`)、`delegationHeadersDigest` | 未所属 |
| `server/vendor/cernere-composite/service-identity.ts` | 65 | Cr 所有資源の自己参照 (`identity-*`)。Aedilis からは未使用 | 未所属 |
| `server/vendor/cernere-composite/types.ts` | 34 | `CompositeConfig`・`CernereUser`・`ExchangeResult` | 未所属 |
| `server/vendor/cernere-composite/source-lock.json` | 12 | 取込元 commit `b2bc69cf2130c719fa4db3db9cdcf44f4c5f5836` と 5 ファイルの SHA-256 | 未所属 |
| `server/vendor/cernere-composite/LICENSE` | 21 | MIT | 未所属 |
| `server/lib/google-oauth-config.ts` | 12 | `AEDILIS_GOOGLE_CLIENT_ID`・`AEDILIS_GOOGLE_CLIENT_SECRET` の読み取り | `meeting-scheduling` と `persistence` の両方に一致 |
| `server/routes/me.ts` | 21 | `GET /api/me` | 未所属 (`facility-reservation` は `facilities\|reservations` だけ) |

推奨: C++ 化に合わせ、`cpp/src/auth/**`・`cpp/src/booking_access/**`・`cpp/src/cernere/**`・`cpp/src/routes/me.*` と対の `cpp/tests/**` を `identity-access` に、`google_oauth_config` を `meeting-scheduling` だけに所属させる (`persistence` の `server/lib/` 包括一致は C++ 側に持ち込まない)。

### 1.1 呼び出し元 (server/ と test/ を grep した結果)

| 呼び出し元 | 使う物 |
|---|---|
| `server/index.ts` | `startAuth`、`makeMeRouter`、`createCernereProjectClient` (起動時 `start()`、停止時 `close()`)、`new CernereComposite(...)` (`glabComposite`、停止時 `dispose()`) |
| `server/lib/database-bootstrap.ts` | `ensureBookingAccessSchema` (PostgreSQL 検証の参照スキーマ作成) |
| `server/lib/env-bootstrap.ts` (C-1) | 認証系の必須 env 4 つを起動前に検査 |
| `server/routes/checkin.ts` | `requireAuth`・`requireAdmin`・`getIdentity`、型 `VantanUserProfile` (`getVantanUserProfile`) |
| `server/routes/facilities.ts` | `requireAuth`・`requireAdmin` |
| `server/routes/reservations.ts` | `requireAuth`・`getIdentity`・`bookingPrincipal`・`ensureBookingAccessSchema`・`readAudience`・`parseAudience`・`saveAudience`・`canReadBooking` |
| `server/meet/routes.ts` | `requireAuth`・`getIdentity`・`bookingPrincipal`、`CernereProjectClient` |
| `server/meet/tokens.ts` | `CernereProjectClient.request('managed_project','get_oauth_token'/'store_oauth_token', ...)` |
| `server/meet/oauth.ts`・`organizers.ts`・`provision.ts`・`config.ts` | 型 `AuthIdentity`・`BookingGroup`、`readAudience`、`ensureBookingAccessSchema`、`googleOAuthClientConfig` |
| `server/meetings/routes.ts` | `bookingPrincipal`・`parseAudience`・`readAudience`・`saveAudience`・`canReadBooking`、`new CernereComposite(...)` (会議用) |
| `server/meetings/identity.ts` | `readIdentity`・`bookingPrincipal` (`actorFor`) |
| `server/meetings/scoped-sessions.ts` | `CernereComposite.exchange`・`sessions.bind/check/revoke/run` |
| `server/meetings/discord.ts`・`outbox.ts` | `CernereProjectClient.request('managed_project','get_identity_claims', ...)`、`readAudience` |
| `server/meetings/config.ts` | `googleOAuthClientConfig` |
| `server/meetings/glab-handoff.ts`・`discord-handoff.ts`・`facility-reservation.ts`・`repository.ts`・`participation-policy.ts`・`operation-policy.ts` | `bookingPrincipal`・`readAudience`・`saveAudience`・`canReadBooking`・型 `Visibility`・`ServiceOperationRisk` |
| `server/glab/request-gate.ts`・`reservation-target.ts`・`meeting-target.ts`・`managed-meet-target.ts` | `CompositeDelegations.run` (`consume-delegation`)、`verifyBookingContext`、`getIdentity` |
| test | `routes.test.ts`、`booking-access.test.ts`、`cernere-project-client.test.ts`、`meeting-scoped-identity.test.ts`、`meeting-scoped-sessions.test.ts`、`fixtures/meeting-authority.ts`、`env-bootstrap.test.ts`、`google-oauth-config.test.ts`、`db.test.ts` (表示名キャッシュ)、`glab-*-target.test.ts`・`meet-glab-relay.test.ts` (間接) |

---

## 2. 経路表

### 2.1 本領域が持つ経路

マウント: `server/index.ts` の `app.route('/api/me', makeMeRouter(db))`、ルーター内 `r.get('/', requireAuth, handler)`。Hono の合成で経路は `/api/me` 1 本 (末尾スラッシュ無し、strict)。

| 項目 | 内容 |
|---|---|
| メソッド・完全パス | `GET /api/me`。`HEAD /api/me` も Hono が GET として処理する (後述) |
| ミドルウェア順 | (全体) `cors({ origin: '*', allowMethods: ['GET','POST','PATCH','DELETE','OPTIONS'] })` → `requireAuth` → ハンドラ。本文上限ミドルウェアは無し。scoped session は無し |
| 入力 | ヘッダ `authorization` (任意)、ヘッダ `cookie` の `cernere_token` (任意)。パス変数・クエリ・本文は読まない |
| 副作用 | `displayName` が空でない文字列なら `user_display_cache` を upsert (3 章) |
| Cookie | 設定も削除もしない |
| リダイレクト | 無し |
| `Cache-Control` | 付けない |

応答 (全応答に `Access-Control-Allow-Origin: *` が付く。JSON は `Content-Type: application/json`):

| 条件 | 状態 | 本文 (完全一致) |
|---|---|---|
| トークンが取り出せない (2.3.1) | 401 | `{"error":"unauthorized"}` |
| トークンはあるが検証不成立 (2.3.2) | 401 | `{"error":"invalid_token"}` |
| 検証成功 | 200 | `{"userId":<sub>,"displayName":<string\|null>,"role":<string>,"isAdmin":<bool>}` (キー順はこの通り) |
| `cookie` の `cernere_token` 値の %エスケープが壊れていて `decodeURIComponent` が `URIError` (Authorization が Bearer でない時だけ到達) | 500 | `Internal Server Error` (`Content-Type: text/plain; charset=UTF-8`、Hono 既定の onError) |
| upsert の DB 失敗 | 500 | `Internal Server Error` (同上) |

200 の例: `{"userId":"0d6c…","displayName":"山田","role":"general","isAdmin":false}`。`displayName` が JSON 上 `null` になるのはトークンの `displayName` が文字列でない時。空文字列 `""` はそのまま `""` を返す (upsert はしない)。

周辺の振る舞い (C++ のルート表で再現が必要):

- `GET /api/me/` (末尾スラッシュ) は Hono strict 経路で一致しない。`/*` の静的配信で `public/api/me/index.html` が無いので次へ進み、`app.notFound` が `/api/` 始まりなので `404 {"error":"not_found"}`。
- `HEAD /api/me`: Hono は HEAD を GET として配車し本文を捨てる。`requireAuth` とハンドラが実行されるので、200 の時は upsert も起きる。状態・ヘッダは GET と同じ、本文なし。
- `OPTIONS /api/me` (どのパスでも): CORS ミドルウェアが 204 を返す。`Access-Control-Allow-Origin: *`、`Access-Control-Allow-Methods: GET,POST,PATCH,DELETE,OPTIONS`、要求に `Access-Control-Request-Headers` があれば `,` 区切りの各要素を trim して `,` で連結した値を `Access-Control-Allow-Headers` に入れ `Vary: Access-Control-Request-Headers` を追加。`Content-Length`・`Content-Type` は削除。認証は走らない。
- POST/PATCH/DELETE `/api/me`: 一致経路なし → `404 {"error":"not_found"}`。

### 2.2 他領域の経路が使う本領域のミドルウェア (参照用)

各経路の詳細は各領域の仕様に書く。ここでは本領域の部品がどこに挟まるかだけを固定する。

| 経路 (完全パス) | 本領域の部品 |
|---|---|
| `GET /api/facilities`、`GET /api/facilities/:id` | `requireAuth` (`authenticate` の既定値) |
| `POST /api/facilities/:id/overlap` | `requireAuth` → `requireAdmin` |
| `GET /api/reservations`、`GET /api/reservations/mine`、`POST /api/reservations`、`PATCH /api/reservations/:id`、`DELETE /api/reservations/:id` 等 | `requireAuth` (`authenticate` 既定)、`getIdentity`、`bookingPrincipal`、`parseAudience`・`readAudience`・`saveAudience`・`canReadBooking` |
| `POST /api/checkin/verify`、`POST /api/checkin/gps`、`GET /api/checkin/mine` | `requireAuth`・`getIdentity` |
| `GET /api/checkin`、`POST /api/admin/gateways`、`GET /api/admin/gateways` | `requireAuth` → `requireAdmin` |
| `/api/meet/*` | `bookingPrincipal` (GLab 中継判定、`requireAuth` より前に走る)、委譲操作でなければ `requireAuth`、`getIdentity(c).projectKey !== 'aedilis'` で 403 |
| `/api/meetings/*` | `scopedMeetings` が `meetingAuth` を設定。`actorFor` → `bookingPrincipal`・`readIdentity` |
| `/api/integrations/glab/*`、`/api/integrations/glab/meetings/*`、`/api/integrations/glab/meet/*` | `CompositeDelegations.run` (`consume-delegation`)、成功時に `c.set('auth', …)`、`verifyBookingContext` |

`requireAuth` を経由する経路の 401 本文はすべて 2.1 と同じ 2 種。`requireAdmin` の失敗は 2.3.4。

### 2.3 ミドルウェアと補助関数の正確な振る舞い

#### 2.3.1 トークン取り出し `extractToken`

1. `authorization` ヘッダ (Node は値の前後の OWS を除いた形で渡す。複数ヘッダは `, ` 連結) が存在し、ASCII 小文字化した値が `bearer ` (空白 1 つ) で始まるなら、8 文字目以降を JS の `trim()` した文字列を返す。空になっても `""` を返し、Cookie は見ない。
2. そうでなければ `cookie` ヘッダ (無ければ `""`) に正規表現 `/(?:^|;\s*)cernere_token=([^;]+)/` を左から最初に一致させる。`\s` は JS の空白 (Latin-1 範囲では 0x09–0x0D、0x20、0xA0)。値が空の `cernere_token=` はその位置では一致せず、後ろの位置を探し続ける。値は `;` の直前まで (末尾空白を含む)。一致すれば `decodeURIComponent(値)` を返す (不正な %列・不正な UTF-8 で例外)。一致しなければ `null`。

`requireAuth` は結果が `null` または `""` なら `401 {"error":"unauthorized"}`。

#### 2.3.2 `requireAuth`

```
token = extractToken(c)            // 例外はそのまま上へ (ルーターの onError、無ければ 500)
if (!token) → 401 {"error":"unauthorized"}
identity = verifyToken(token)      // 例外を出さない
if (!identity) → 401 {"error":"invalid_token"}
c.set('auth', identity); next()
```

`verifyToken` の詳細は 5 章。`AuthIdentity` は次の形:

```ts
{ userId: string; role: string; displayName: string | null; projectKey: string | null; isAdmin: boolean }
```

`auth` を設定する経路は 3 つあり、C++ でも同じ型 1 つに揃える:

| 設定元 | 値 |
|---|---|
| `requireAuth` (PASETO) | 5.1 の `identity` |
| GLab 委譲ゲート (`server/glab/request-gate.ts`) | `{ userId: decision.user.id, role: decision.user.role, displayName: decision.user.displayName, projectKey: 'aedilis', isAdmin: adminIds.has(decision.user.id) }` |
| 会議の自前セッション (`meetingAuth`、`server/meetings/scoped-middleware.ts`) | `{ userId: user.id, displayName: user.displayName, role: user.role, projectKey: 'aedilis', isAdmin: false }` |

#### 2.3.3 `readIdentity` (任意の本人)

```
pathname = new URL(c.req.url).pathname        // 要求全体のパス (ルーター相対ではない)
if (pathname.startsWith('/api/meetings') && !c.req.header('x-glab-booking-context'))
    return c.get('meetingAuth') ?? null       // 汎用トークンは見ない
try { token = extractToken(c); return token ? await verifyToken(token) : null }
catch { return null }                          // 壊れた Cookie は匿名扱い
```

- `startsWith('/api/meetings')` は文字列前方一致 (`/api/meetingsX` も一致)。C++ も同じ前方一致にする。
- ヘッダ値が空文字列の `x-glab-booking-context` は「無い」と同じ。

#### 2.3.4 `requireAdmin`

`c.get('auth')` が無ければ `401 {"error":"unauthorized"}`、`isAdmin` が偽なら `403 {"error":"admin_required"}`、それ以外は `next()`。

#### 2.3.5 `getIdentity`

`c.get('auth')` を返す。無ければ `Error('auth identity missing — requireAuth not mounted')` を投げる (配線誤りの検出用。到達すればルーターの onError、無ければ 500)。

#### 2.3.6 `bookingPrincipal` (`server/booking-access/request.ts`)

```
url = new URL(c.req.url)
isDirectMeeting = url.pathname.startsWith('/api/meetings') && !header('x-glab-booking-context')
identity = isDirectMeeting ? c.get('meetingAuth') : (c.get('auth') ?? await readIdentity(c))
userId = identity?.userId ?? null
body = (method が 'GET' か 'HEAD') ? '' : await c.req.text()
assertion = header('x-glab-booking-context')
groups = verifyBookingContext(assertion, process.env.GLAB_AEDILIS_CONTEXT_SECRET, userId,
                              c.req.method, url.pathname + url.search, body)
return { userId, groups, source: assertion ? 'glab' : null }
```

- `c.req.method` は HEAD 要求なら `'HEAD'` (HEAD を GET として配車しても method は変わらない)。
- `c.req.text()` は WHATWG の UTF-8 decode (先頭 BOM `EF BB BF` を除去、不正列を U+FFFD に置換) した文字列。本文は Hono が保持するので後続ハンドラも読める。
- `url.pathname + url.search` は WHATWG URL で正規化済み (ドット区間除去、`\` → `/`、一部文字の %エンコード)。`?` だけのクエリは `search === ''`。
- `verifyBookingContext` の例外 (`Error('Invalid booking context')`、または HMAC 成立後の `JSON.parse` の `SyntaxError`・`null` 参照の `TypeError`) はそのまま上へ。HTTP への写像は呼び出し側ルーター (例: `/api/meet` は 403 `GLabからの依頼を確認できません`)。

---

## 3. 永続化

### 3.1 所有する表と PostgreSQL 上の形

C++ 版では表を作らない。PostgreSQL のスキーマはデータ移行 (`scripts/site/postgres-transfer.mjs`) が SQLite 定義から生成したもので、起動時は段階 2 の必須列検査 (Node の `verifyPostgres`: 列名と `udt_name` が `text`/`int8`/`float8` で一致) で存在を確かめるだけにする。

SQLite 定義 (正本。`ensureBookingAccessSchema`、PostgreSQL では何もしない):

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

移行が作る PostgreSQL の形 (`createTable` の生成規則から導出):

```sql
CREATE TABLE IF NOT EXISTS public."booking_audience" ("resource_type" TEXT NOT NULL,"resource_id" TEXT NOT NULL,"visibility" TEXT NOT NULL,"group_kind" TEXT,"group_id" TEXT,"group_name" TEXT,PRIMARY KEY ("resource_type","resource_id"),CHECK (resource_type IN ('reservation','meeting')),CHECK (visibility IN ('public','internal','private')),CHECK (group_kind IN ('organization','team')),CHECK (visibility != 'internal' OR (group_kind IS NOT NULL AND group_id IS NOT NULL)))
CREATE TABLE IF NOT EXISTS public."meeting_facility_reservation" ("meeting_id" TEXT,"reservation_id" TEXT NOT NULL,PRIMARY KEY ("meeting_id"))
CREATE UNIQUE INDEX IF NOT EXISTS "meeting_facility_reservation_transfer_unique_0" ON public."meeting_facility_reservation" ("reservation_id");
```

C++ に固定する必須列 (段階 2 の照合表に含める):

| 表 | 列 → `udt_name` |
|---|---|
| `booking_audience` | `resource_type`→`text`、`resource_id`→`text`、`visibility`→`text`、`group_kind`→`text`、`group_id`→`text`、`group_name`→`text` |
| `meeting_facility_reservation` | `meeting_id`→`text`、`reservation_id`→`text` |
| `user_display_cache` (所有は `server/db.ts`、書き込みは `/api/me`) | `user_id`→`text`、`name`→`text`、`updated_at`→`int8` |

`meeting_facility_reservation` は本領域では作成だけ (読み書きは予約・会議領域)。

### 3.2 SQL (原文。PostgreSQL では `postgresParameters` が `?` を `$1…` に置換する)

| 関数 | SQL (Node 原文) | PostgreSQL に送られる形 |
|---|---|---|
| `readAudience(db, type, id)` | `SELECT * FROM booking_audience WHERE resource_type=? AND resource_id=?` | `SELECT * FROM booking_audience WHERE resource_type=$1 AND resource_id=$2` |
| `saveAudience(db, type, id, audience)` | 下記 | 下記の `?` を `$1`〜`$6` に置換 |
| `upsertUserDisplay(db, userId, name)` (`/api/me` から) | 下記 | 下記の `?` を `$1`〜`$3` に置換 |

```sql
INSERT INTO booking_audience(resource_type,resource_id,visibility,group_kind,group_id,group_name)
    VALUES(?,?,?,?,?,?) ON CONFLICT(resource_type,resource_id) DO UPDATE SET
    visibility=excluded.visibility,group_kind=excluded.group_kind,group_id=excluded.group_id,group_name=excluded.group_name
```

束縛値: `type, id, audience.visibility, audience.group?.kind ?? null, audience.group?.id ?? null, audience.group?.name ?? null`。

```sql
INSERT INTO user_display_cache(user_id, name, updated_at)
     VALUES (?, ?, ?)
     ON CONFLICT(user_id) DO UPDATE SET
       name = excluded.name,
       updated_at = excluded.updated_at
```

束縛値: `id.userId, id.displayName, Date.now()` (UNIX エポックのミリ秒、int8)。

### 3.3 トランザクション・ロック・冪等性

- 書き込み (`saveAudience`・`upsertUserDisplay`) は、呼び出し側のトランザクション外なら Node の `PostgresDatabase.run` が単独トランザクションを張る: `BEGIN` → `SELECT pg_advisory_xact_lock(17502, 2)` → `SAVEPOINT aedilis_statement_0` → 文 → `RELEASE SAVEPOINT aedilis_statement_0` → `COMMIT`。失敗時は `ROLLBACK TO SAVEPOINT …`・`RELEASE SAVEPOINT …` の後 `ROLLBACK`。
- 呼び出し側のトランザクション内 (例: 予約作成・会議作成の `transaction(db, …)`) なら、同じ接続で `SAVEPOINT aedilis_statement_<n>` を張って実行する。
- 読み取り (`readAudience`) はトランザクション外なら pool から 1 文で実行。Node は全 DB 操作をプロセス内で直列化している (`ConnectionQueue`)。直列化と advisory lock の実装は永続化層の仕様に従う。
- 冪等性: 両 upsert とも `ON CONFLICT … DO UPDATE` で同じ入力の再実行は同じ結果。`booking_audience` の行が無い資源は「既存の公開予約」とみなし `{ visibility: 'public', group: null }` を返す (行を作り直さない)。
- PostgreSQL のエラーは Node では `Error('Database operation failed')` + 分類コード (`23505`→`SQLITE_CONSTRAINT_UNIQUE` 等、他は `DATABASE_UNAVAILABLE`) に丸められる。本領域では分類を使わず、`/api/me` は 500 になる。

### 3.4 行から公開範囲への変換 (`readAudience`)

```
row 無し → { visibility: 'public', group: null }
group = (row.group_kind と row.group_id がともに空でない) ? { kind: row.group_kind, id: row.group_id, name: row.group_name ?? row.group_id } : null
→ { visibility: row.visibility, group }
```

---

## 4. 外部呼び出し

### 4.1 一覧

| # | 呼び出し元 | 先 | 方式 | 期限 | 再試行 | 用途 |
|---|---|---|---|---|---|---|
| E1 | `auth.ts` | `GET {CERNERE_BASE_URL}/.well-known/cernere-public-key` | fetch | 指定なし (undici 既定) | 6 時間毎の定期実行のみ | PASETO 公開鍵 |
| E2 | `CernereProjectClient` | `POST {CERNERE_BASE_URL}/api/auth/login` | fetch | 指定なし | 接続失敗時 5000 ms 後に接続ごと再試行 | `/ws/project` 用 project トークン |
| E3 | `CernereProjectClient` | `{ws\|wss}://{host}/ws/project` | WebSocket | 応答待ち 10000 ms | 切断で 5000 ms 後に再接続 | `module_request` |
| E4 | `CernereComposite` | `POST {CERNERE_BASE_URL origin}/api/auth/login` | fetch `redirect:"error"` | 15000 ms | しない (単一飛行で共有) | Composite 用 project 資格情報 |
| E5 | `CernereComposite.exchange` | `POST …/api/auth/exchange` | fetch `redirect:"error"` | 15000 ms | しない (コードは使い捨て) | PKCE 交換 |
| E6 | `CernereComposite` (`authority`) | `POST …/api/auth/service/{action}` | fetch `redirect:"error"` | 10000 ms | しない | `bind`・`check`・`revoke`・`authorize`・`consume`・`consume-delegation` (使用中)、`delegate`・`identity-*` (未使用) |

`CernereComposite` のインスタンスは 2 つある: `server/index.ts` の `glabComposite` (GLab 委譲の `consume-delegation` 専用) と `server/meetings/routes.ts` の会議用 (`exchange`・`sessions.*`)。それぞれが別に project 資格情報を持つ。`CernereProjectClient` (E2) はさらに別にログインする。

### 4.2 E1: 公開鍵の取得 (`refreshPublicKeys`)

- URL: `CERNERE_BASE_URL` を trim し、末尾の `/` を全て除いた文字列 + `/.well-known/cernere-public-key`。
- 要求: `GET`、独自ヘッダなし、本文なし。Node の fetch はリダイレクトに従う (最大 20 回)。
- 応答 (Cernere 実装、`cache-control: public, max-age=600`):
  ```json
  { "keys": [ { "kid": "v1", "alg": "EdDSA", "public_key": "<標準 base64、32 バイト>", "current": true } ] }
  ```
- 処理:
  1. `res.ok` (2xx) でなければ `Error('fetch failed: ' + status)`。
  2. 本文を JSON として読む (失敗は例外)。
  3. `keys` が配列でなければ空配列。
  4. 各要素: `k?.kid` と `k?.public_key` がともに truthy でなければ飛ばす。`Buffer.from(public_key, 'base64')` の長さが 32 でなければ `[auth] skipped kid=${kid} (length=${len})` を warn して飛ばす。32 なら `keyCache.set(kid, { key, fetchedAt: Date.now() })` (同じ kid は上書き、挿入順の位置は最初のまま)。
  5. 成功時 `[auth] public keys refreshed: +${added} total=${keyCache.size}` を info。
  6. どこかで例外なら `[auth] refresh failed: ${message} (cache=${keyCache.size})` を warn。それまでに追加した鍵は残る。
- 鍵の削除はしない (配布元から消えた kid もプロセス終了まで有効)。
- 開始・停止: `startAuth` で 1 回即時実行 (await しない)、以後 `setInterval(…, 21600000)` (6 時間、`unref`)。`startAuth` の再呼び出しで前のタイマーを止める。停止処理は無い (プロセス終了で消える)。初回取得が終わるまで、または失敗し続ける間は全トークンが `invalid_token`。

### 4.3 E2/E3: `CernereProjectClient` (`/ws/project`)

構成値 (index.ts): `cernereBaseUrl = CERNERE_BASE_URL`、`clientId = CERNERE_PROJECT_CLIENT_ID`、`clientSecret = CERNERE_PROJECT_CLIENT_SECRET`、`reconnectDelayMs = 5000`、`requestTimeoutMs = 10000`。コンストラクタは 3 値のいずれかが空・空白だけなら `CernereProjectClient: cernereBaseUrl is required` / `CernereProjectClient: clientId is required` / `CernereProjectClient: clientSecret is required` を投げる。`cernereBaseUrl` は末尾 `/` を全て除いて保持。

接続 (`connect`):

1. E2 `POST {base}/api/auth/login`、ヘッダ `content-type: application/json`、本文 (この順):
   ```json
   {"grant_type":"project_credentials","client_id":"<id>","client_secret":"<secret>"}
   ```
   2xx でなければ `Error('cernere project login failed: HTTP ' + status)`。本文の `accessToken` が空でない文字列でなければ `Error('cernere project login response missing accessToken')`。他の項目 (`tokenType`・`expiresIn`・`project`) は見ない。トークンは保存せず接続ごとに取り直す。
2. WS URL: `base` の先頭 `http` (大小無視) を `ws` に置換 + `/ws/project` (`https://x` → `wss://x/ws/project`)。
3. サブプロトコル `['bearer', <accessToken>]` で接続 (`Sec-WebSocket-Protocol: bearer, <accessToken>`)。Cernere は `bearer` を echo する。クエリ `?token=` は使わない。
4. open で接続済み、`[aedilis] cernere project WS connected` を info。open 前の error は `cernere project WS error: <message または 'unknown error'>`、open 前の close は `cernere project WS closed before open (code=<code>)` で失敗。

開始・再接続:

- `start()`: 失敗しても投げない。`[aedilis] cernere project connect 失敗 (起動時): ${message} — ${delay}ms 後に再試行` を warn し、再接続を予約。
- 開通後の close: 保留中の要求を全て `cernere project WS disconnected` で失敗させ、`[aedilis] cernere project WS 切断 (code=${code}) — ${delay}ms 後に再接続` を warn し、5000 ms 後に `connect()`。失敗時は `[aedilis] cernere project 再接続失敗: ${message} — ${delay}ms 後に再試行`。予約済みタイマーがあれば重ねない。`close()` 後は予約しない。
- `close()`: 再接続を止め、保留中を `CernereProjectClient closed` で失敗させ、WS を閉じる。

受信 (テキストフレームのみ意味を持つ。バイナリと JSON でない物は無視):

| 受信 | 処理 |
|---|---|
| `{"type":"ping","ts":…}` | 即座に `{"type":"pong","ts":<受信した ts>}` を送る (`ts` が無ければ `{"type":"pong"}`) |
| `request_id` が文字列でない、または保留中に無い | 無視 |
| `{"type":"module_response","request_id":…,"payload":…}` | 保留を解決。`payload` が `null`・欠落なら `{}` で解決 |
| `{"type":"error","request_id":…,"message":…}` | `message` が文字列ならそれ、でなければ `cernere module_request failed` で失敗 |
| その他の `type` | `unexpected cernere WS response type: <type>` で失敗 |

送信 (`request(module, action, payload)`):

- WS が OPEN でなければ即 `cernere project WS is not connected`。
- `request_id = 'aedilis-' + Date.now() + '-' + 連番` (連番は 0 からのプロセス内カウンタ)。
- 送信 JSON (キー順): `{"type":"module_request","request_id":…,"module":…,"action":…,"payload":{…}}`。
- 10000 ms 以内に応答が無ければ `cernere module_request timed out: ${module}.${action}` で失敗 (遅れて届いた応答は無視)。

本クライアント経由で使われている Cernere の操作 (呼び出し側の扱いは各領域):

| module.action | payload | 期待する応答 payload | 呼び出し元 |
|---|---|---|---|
| `managed_project.get_user_data` | `{"userId":…,"targetProjectKey":"glab","columns":["department_name","grade","name","desired_job"]}` | `{ department_name, grade, name, desired_job }` (各 null 可) | `getVantanUserProfile` → `GET /api/checkin` (管理者一覧) |
| `managed_project.get_oauth_token` | `{"userId":…,"provider":"google"}` | `GoogleToken` または null (null は `{}` に化ける点に注意) | `server/meet/tokens.ts` |
| `managed_project.store_oauth_token` | `{"userId":…,"provider":"google",…GoogleToken}` | 任意 | `server/meet/tokens.ts` |
| `managed_project.get_identity_claims` | `{"userId":…,"claims":["discord_id"]}` | `{ discord_id }` | `server/meetings/discord.ts` (outbox) |

`getVantanUserProfile(userId)`: `userId` が空・空白だけなら `getVantanUserProfile: userId is required`。応答を `translateVantanProfile` (7 章) に通す。ソース内の注記どおり、`targetProjectKey` によるクロスプロジェクト読み取りの Cernere 側応答形 (権限不足時に null 埋めか error か) は未確認 (要人間確認)。

### 4.4 E4–E6: `CernereComposite`

構成値: `cernereUrl = CERNERE_BASE_URL`、`projectKey = 'aedilis'`、`clientId`・`clientSecret` は project 資格情報。コンストラクタ検査 (違反は起動時例外 = プロセス起動失敗):

- `clientId`・`clientSecret`・`projectKey` のいずれかが空 → `Composite project clientId, clientSecret and projectKey are required`
- `new URL(cernereUrl)` に userinfo・クエリ・フラグメントがある、パスが `/` でない、または `https:` でも `localhost`・`127.0.0.1`・`[::1]` の `http:` でもない → `Cernere authority must be an HTTPS or loopback HTTP origin`

共通: 全要求に `redirect: "error"`、期限 (`AbortSignal.timeout`) と `dispose()` による中断。非 2xx は `CompositeAuthorityError(status)` (メッセージ `Cernere service authority denied or unavailable (${status})`)、401 の時は保持中の project 資格情報を捨てる。再試行はしない。

#### E4 project 資格情報 (`credential()` / `authenticateProject()`)

- 保持中で `expiresAt > Date.now()` ならそれを使う。取得中なら同じ取得を待つ (単一飛行)。`dispose` 済みなら `Composite is disposed`。
- `POST {origin}/api/auth/login`、ヘッダ `content-type: application/json`、本文 (この順) `{"grant_type":"project_credentials","client_id":…,"client_secret":…}`、期限 15000 ms。
- 非 2xx → `Cernere project authentication failed (${status})`。
- 応答検査: `tokenType === "project"`、`accessToken` が文字列、`expiresIn` が有限数で 60 より大きい、`project.key === "aedilis"`。違反は `Invalid project credential response`。
- 保持: `{ token: accessToken, expiresAt: Date.now() + (expiresIn - 60) * 1000 }`。

#### E5 `exchange(authCode, codeVerifier)`

- `codeVerifier` が `/^[A-Za-z0-9._~-]{43,128}$/` でなければ `PKCE verifier is required` (通信前)。
- `POST {origin}/api/auth/exchange`、ヘッダ `content-type: application/json`・`authorization: Bearer <project 資格情報>`、本文 `{"code":…,"code_verifier":…}`、期限 15000 ms。
- 応答検査: `projectToken` が空でない文字列、`accessToken` と `refreshToken` がともに未定義 (キーが在れば値が null でも拒否)、`user.id`・`user.role`・`user.displayName` が文字列、`user.email` が null か文字列。違反は `Invalid Cernere exchange response`。戻り値 `{ projectToken, user }` (`user` は受信したオブジェクトそのもの)。
- `projectToken` は Cr が署名した `user_for_project` PASETO だが、Aedilis はこれを検証せず `sessions.bind` にだけ渡す。

#### E6 `POST {origin}/api/auth/service/{action}`

ヘッダ `content-type: application/json`・`authorization: Bearer <project 資格情報>`、本文は下表の JSON (キー順は表の順)、期限 10000 ms、応答は JSON (解析失敗は `SyntaxError` のまま上へ)。Cernere 側は `.strict()` の zod 検査なので余分なキーを足さない。

| action | 送る本文 | 受ける本文と検査 |
|---|---|---|
| `bind` | `{"projectToken":…,"sessionBinding":…}` | `readServiceMetadata`: `projectKey` 文字列、`expiresAt` 文字列で `Date.parse` が有限かつ現在より後、`user.id`・`user.role`・`user.displayName` 文字列、`user.email` null か文字列。違反 `Invalid service authority response` |
| `check` | `{"projectToken":…,"sessionBinding":…}` (送る前に手元の `expiresAt` が過ぎていれば `Service session expired; sign in again`) | `readServiceMetadata` + `user.id`・`projectKey`・`user.role` が手元と一致。違反 `Service session identity changed` |
| `revoke` | 同上 | `{"revoked":true}` 以外は `Service session revocation was not confirmed` |
| `authorize` | `{"projectToken","sessionBinding","action","resource","requestId","contentDigest"}` | `permit` が `/^[A-Za-z0-9_-]{43}$/`、`expiresIn === 30`、`risk` が `read`/`sensitive_read`/`important` かつ要求した risk と一致。違反 `Invalid service operation permit or risk mismatch` |
| `consume` | `authorize` の本文 + `"permit"` | `allowed === true`、`requestId` 一致、`risk` 一致。違反 `Service operation was not authorized` |
| `consume-delegation` | `{"delegationToken","action","method","path","resource","requestId","headersDigest","contentDigest"}` | 4.5 |
| `delegate` (未使用) | `{"action","method","path","resource","requestId","headersDigest","contentDigest","projectToken","sessionBinding","targetProject","targetAudience"}` | `delegationToken` 43 文字、`requestId` 一致、`expiresAt` の寿命検査、元セッションより長生きしない |
| `identity-organizations` ほか `identity-*` (未使用) | `{"projectToken","sessionBinding","requestId","permit","payload"}` | 省略 (Aedilis から呼ばない) |

Cernere 側の制約 (`composite-service-handler.ts`): `sessionBinding` は `/^[A-Za-z0-9_-]{43}$/`、`projectToken` 1〜16384 文字、`action` 2〜128 文字、`resource` 1〜512 文字、`contentDigest` 43 文字 base64url、`requestId` は UUID、`permit` 32〜512 文字。

`sessions.bind(projectToken, opaqueSessionId)`: `projectToken` が空、または `opaqueSessionId` の長さが 32 未満・512 超なら `A random service session ID is required`。`sessionBinding = base64url(SHA-256(UTF-8(opaqueSessionId)))` (パディング無し)。戻り値 `{ projectToken, sessionBinding, user, expiresAt, projectKey }`。

`sessions.run(session, operation, resource)`: `authorizeResource`・`execute` が関数でなければ `Current resource authorization is required`。`prepareServiceOperation` → `consume` → `authorizeResource({ risk, requestId })` が偽なら `Service resource access denied` → `execute()`。`prepareServiceOperation` は risk・action・resource が揃わなければ `Classified service action, resource and risk are required`、手元の `expiresAt` 切れは `Service session expired; sign in again`。`requestId` は `operation.requestId ?? randomUUID()`、`contentDigest = base64url(SHA-256(operation.body))` (文字列は UTF-8 で、`Uint8Array` はそのまま)。

### 4.5 GLab 委譲の受け側 (`CompositeDelegations.run`)

構成: `projectKey = 'aedilis'` (空なら `Delegation project key is required`)。

```
run(token, operation, resource):
  resource.authorizeResource / execute が関数でない → 'Current destination resource authorization is required'
  resource.risk が分類外 → 'Destination operation risk is not classified'
  token が /^[A-Za-z0-9_-]{43}$/ でない → 'Invalid delegation capability'
  value = authorityResponse(call('consume-delegation', { delegationToken: token, ...envelope(operation, operation.requestId) }))
  metadata = readServiceMetadata(value)
  value.allowed === true && value.requestId === operation.requestId && metadata.projectKey === 'aedilis'
    && value.sourceProject が空でない文字列 && value.sourceProject !== 'aedilis'
    && value.risk が分類内 && value.risk === resource.risk   でなければ 'Delegation destination or risk does not match'
  decision = { user, expiresAt: lifetime(metadata.expiresAt), projectKey, sourceProject, requestId, risk }
  authorizeResource(decision) が偽 → 'Destination resource access denied'
  return execute(decision)
```

- `authorityResponse`: 値が非オブジェクト、または `accessToken`・`refreshToken`・`projectToken`・`serviceToken`・`sessionToken` のいずれかのキーを持てば `Invalid delegation authority response`。
- `lifetime(expiresAt)`: 文字列で `Date.parse` が有限、現在より後、現在 + 30000 ms 以下。違反 `Invalid delegation lifetime`。
- `envelope(operation, requestId)`: `action` 空・`path` 空・`resource !== path` なら `A classified canonical delegated HTTP resource is required`。`new URL(path, 'https://delegation.invalid')` の origin がそれ以外、`pathname + search !== path`、`hash` 有りなら `Invalid delegated request path`。戻り値 (キー順) `{ action, method, path, resource, requestId, headersDigest, contentDigest }`、`contentDigest = base64url(SHA-256(body))`。
- `delegationHeadersDigest(headers, additional)`: 7.8 参照。

GLab ゲート (`server/glab/request-gate.ts`、glab 領域) は `authorization: Cernere-Delegation <43 文字>` と `x-cernere-request-id` (128 文字以下、`,` を含まない) を要求し、`additionalHeaders: ['x-glab-booking-context']` を予約系操作で付ける。`authorizeResource` は `decision.sourceProject === 'glab' && decision.projectKey === 'aedilis' && decision.user.id.trim().length > 0` と要求未中断。

---

## 5. 暗号・乱数

### 5.1 PASETO v4.public の検証 (`verifyToken`)

使用ライブラリ: npm `paseto` 3.1.4 の `V4.verify(token, key, { complete: true, audience })`。`audience` は `AEDILIS_PUBLIC_URL` を trim した値 (必須 env なので常に非空)。

トークン形式: `v4.public.` + base64url(`m` ‖ `sig`) [+ `.` + base64url(footer)]。`sig` は末尾 64 バイトの Ed25519 署名。Cernere は footer を付けず、`kid` は payload の claim として入る (`V4.sign(claims, key, { kid, iat: false })`)。

手順 (C++ で再現する):

1. `token` が `v4.public.` で始まらなければ `null` (鍵を試さない)。
2. 鍵キャッシュが空なら `null`。
3. キャッシュの挿入順に各鍵で次を試し、例外 (署名不一致・形式不正・claim 不正) なら次の鍵へ:
   1. `token` の 10 文字目以降を `.` で分割。3 個以上なら不正。
   2. `raw = base64decode(part[0])`、`f = base64decode(part[1] ?? '')`。Node は `Buffer.from(x, 'base64')` で寛容に復号する (標準・URL 安全の両文字、パディング、空白や不正文字の読み飛ばしを許す)。
   3. `m = raw[0 .. len-64)`、`s = raw[len-64 .. len)` (64 バイト未満なら署名不成立)。
   4. `m2 = PAE("v4.public.", m, f, "")`。PAE は `LE64(4) ‖ LE64(10) ‖ "v4.public." ‖ LE64(|m|) ‖ m ‖ LE64(|f|) ‖ f ‖ LE64(0)`。LE64 は 64 ビット符号無し小端 (最上位ビット 0)。footer が空でも、`v4.public.xxx.` のように末尾 `.` だけでも、要素として長さ 0 で入る。暗黙アサーション (implicit assertion) は常に空。
   5. Ed25519 検証 (公開鍵 32 バイト生値)。不一致は次の鍵へ。
   6. `payload = JSON.parse(UTF-8 decode(m))`。プレーンオブジェクトでなければ不正 (`All PASETO payloads MUST be a JSON object`)。
   7. 登録済み claim の検査 (許容誤差 0、`now` は現在時刻のミリ秒):
      - `iss` が在れば文字列 (値は照合しない)。
      - `sub` が在れば文字列。
      - `aud` が在れば文字列。`aud === audience` (完全一致、末尾スラッシュも区別)。`aud` 欠落も不一致で不正。
      - `iat` が在れば文字列、`new Date(iat).getTime()` が NaN でも 0 でもない、かつ `iat <= now` (未来発行は不正)。
      - `nbf` が在れば同様に解析し `nbf <= now`。
      - `exp` が在れば同様に解析し `exp > now` (`exp <= now` は期限切れ)。`exp` 欠落は許す。
      - `jti`・`kid`・`compositeGrant` などは見ない (`jti` の再利用検知もしない)。
   8. ここまで通った最初の鍵で確定:
      - `payload.kind !== 'user_for_project'` → `null` (他の鍵は試さない)。
      - `sub` が空でない文字列でなければ `null`。
      - 戻り値 `{ userId: sub, role: (role が文字列ならそれ、でなければ 'general'), displayName: (文字列ならそれ、でなければ null), projectKey: (文字列ならそれ、でなければ null), isAdmin: AEDILIS_ADMIN_IDS の集合に sub が含まれるか }`。
4. どの鍵でも通らなければ `null`。

kid の扱い: トークン側の `kid` (payload claim) も footer も鍵選択に使わない。全鍵を順に試す。footer の内容は署名対象に含まれるだけで解析しない。

Cernere が発行する claim (参考、`Cernere/server/src/auth/paseto.ts`): `compositeGrant?`、`sub`、`projectKey`、`role`、`displayName`、`kind: "user_for_project"`、`aud`、`iat` (ISO 8601)、`exp` (ISO 8601、既定 TTL 15 分)、`jti`、`kid`。

時刻文字列の解析: Node は JS の `new Date(string)` (ISO 8601 以外の書式も受け、オフセット無しの日時は実行環境の地方時として扱う)。Cernere は `toISOString()` 形式 (`YYYY-MM-DDTHH:mm:ss.sssZ`) だけを出す。

### 5.2 その他の暗号・乱数

| 用途 | アルゴリズム | 鍵・入力 | 符号化・比較 |
|---|---|---|---|
| GLab 所属宣言の署名 (`verifyBookingContext`) | HMAC-SHA256 | 鍵 = `GLAB_AEDILIS_CONTEXT_SECRET` の UTF-8 バイト列 (trim しない、base64 復号もしない)。メッセージ = 宣言の payload 部分の base64url 文字列そのもの (ASCII) | 署名部分を base64url 復号 (Node は寛容)、長さ 32 で一致しなければ不正、`timingSafeEqual` で定時間比較 |
| 本文ハッシュ (`bodyHash`) | SHA-256 | `bookingPrincipal` の本文文字列 (2.3.6 の UTF-8 decode 結果) を UTF-8 で再符号化 | 小文字 16 進 64 文字、`===` 比較 |
| `sessionBinding` | SHA-256 | 不透明セッション ID の UTF-8 | base64url パディング無し (43 文字) |
| `contentDigest` | SHA-256 | 操作本文 (文字列は UTF-8、`Uint8Array` はそのまま) | base64url パディング無し |
| `headersDigest` | SHA-256 | 7.8 の JSON 文字列の UTF-8 | base64url パディング無し |
| `requestId` (未指定時) | UUID v4 (`crypto.randomUUID`) | CSPRNG | 小文字 36 文字 |
| WS の `request_id` | 非暗号 | `aedilis-<Date.now()>-<連番>` | なし |
| 公開鍵 | Ed25519 公開鍵 | E1 の `public_key` を標準 base64 復号した 32 バイト | なし |

本領域はトークンを発行しない。`cernere_token` Cookie を Aedilis サーバーは発行・削除しない (画面と Cernere が扱う)。

トークン類の形式まとめ:

| 名前 | 形式 | 運ぶ場所 |
|---|---|---|
| Cernere ユーザートークン | PASETO v4.public | `Authorization: Bearer <token>` または Cookie `cernere_token` |
| GLab 所属宣言 | `<base64url(JSON)>.<base64url(HMAC 32 バイト)>`、全体 32768 文字以下 | ヘッダ `x-glab-booking-context` |
| 委譲能力 | 43 文字 `[A-Za-z0-9_-]` | `Authorization: Cernere-Delegation <token>` + `x-cernere-request-id` |
| 操作許可 (`permit`) | 43 文字 `[A-Za-z0-9_-]` | Cernere との往復だけ |
| project 資格情報 | 不透明文字列 (Cernere の project JWT) | `Authorization: Bearer` (Cernere 宛)、`Sec-WebSocket-Protocol: bearer, <token>` |

---

## 6. 環境変数

| 変数 | 必須 | 読む場所 | 既定・検査 |
|---|---|---|---|
| `CERNERE_BASE_URL` | 必須 (C-1) | `index.ts`、`meetingConfig`、Composite、ProjectClient | 前後空白を trim。鍵取得と WS では末尾 `/` を除去。Composite の検査 (4.4) で HTTPS か loopback HTTP の origin (パス `/`) でなければ起動失敗。`meetingConfig` でも `http:`/`https:` 以外・userinfo 付きは `Meeting integration URLs must be HTTP(S), without credentials` |
| `AEDILIS_PUBLIC_URL` | 必須 (C-1) | `index.ts` → `startAuth` の `audience` | trim した値をそのまま `aud` と完全一致比較 |
| `CERNERE_PROJECT_CLIENT_ID` | 必須 (C-1) | `index.ts`、`meetingConfig` | trim。Excubitor が起動ごとに Cernere へ発行させ注入する短命資格情報 |
| `CERNERE_PROJECT_CLIENT_SECRET` | 必須 (C-1) | 同上 | trim。ログ・応答に出さない |
| `AEDILIS_ADMIN_IDS` | 任意 | `index.ts` | 未設定は `''`。`,` で分割、各要素 trim、空要素を捨てた集合。完全一致で判定 |
| `GLAB_AEDILIS_CONTEXT_SECRET` | 任意 | `bookingPrincipal`、`glab/meeting-target.ts`、`glab/managed-meet-target.ts` (要求ごとに読む) | trim しない。UTF-8 で 32 バイト未満・未設定なら、宣言ヘッダ付きの要求は全て `Invalid booking context` |
| `AEDILIS_GOOGLE_CLIENT_ID` | 任意 | `googleOAuthClientConfig` | trim、空なら `''`。`GOOGLE_CLIENT_ID` などへは退避しない |
| `AEDILIS_GOOGLE_CLIENT_SECRET` | 任意 | 同上 | trim、空なら `''` |

起動時のメッセージ (原文):

- C-1 (`assertRequiredEnv`): `[bootstrap] Missing required environment: ${missing.join(', ')}` (欠落名を `CERNERE_BASE_URL, AEDILIS_PUBLIC_URL, CERNERE_PROJECT_CLIENT_ID, CERNERE_PROJECT_CLIENT_SECRET` の順で列挙、値は出さない)。
- `index.ts` の `requireEnv` (C-1 の後なので通常到達しない): `[aedilis] ${name} が未設定です。 Excubitor の環境変数注入設定を確認してください。` を stderr に出して exit 1。
- `requireMeetingAuthConfig`: `Meeting login requires CERNERE_PROJECT_CLIENT_ID and CERNERE_PROJECT_CLIENT_SECRET`。
- 起動ログ: `[aedilis] cernere: ${CERNERE_BASE_URL}`、`[aedilis] audience: ${AUDIENCE}`、`[aedilis] admin user ids: ${ADMIN_IDS.size}`、`[aedilis] cernere project client: starting (client_id=${CERNERE_CLIENT_ID})` (client_id は出すが secret は出さない)。

---

## 7. 純粋関数と不変条件

C++ では次を I/O を持たない関数にし、HTTP・DB・外部 HTTP は adapter に分ける。

### 7.1 `extract_token(authorization?, cookie?) -> expected<optional<string>, malformed_cookie>`

2.3.1 のとおり。境界例:

| 入力 | 結果 |
|---|---|
| `authorization: Bearer abc` | `abc` |
| `authorization: bearer  abc ` (Node が末尾空白を除去済み) | `abc` |
| `authorization: Basic x`、`cookie: cernere_token=abc` | `abc` (Cookie へ退避) |
| `authorization: Bearer` (値の末尾空白は除去されるので `bearer ` に一致しない)、Cookie なし | `null` |
| `cookie: a=1; cernere_token=v4.public.x` | `v4.public.x` |
| `cookie: xcernere_token=abc` | `null` |
| `cookie: cernere_token=; cernere_token=abc` | `abc` |
| `cookie: cernere_token=%E0%A4%A` | 復号失敗 (requireAuth では 500、readIdentity では匿名) |

### 7.2 `verify_cernere_token(token, keys, audience, admin_ids, now) -> optional<AuthIdentity>`

5.1 のとおり。署名層 (`paseto_v4_public_verify`) と claim 層 (`validate_registered_claims`) と本人化 (`identity_from_payload`) に分ける。

### 7.3 `verify_booking_context(assertion?, secret?, user_id?, method, path, body, now) -> vector<BookingGroup>` (例外 = 拒否)

```
assertion が未定義・空文字列 → []
!user_id || !secret || utf8_bytes(secret) < 32 || utf16_length(assertion) > 32768 → 'Invalid booking context'
parts = assertion.split('.'); parts.length !== 2 または どちらか空 → 'Invalid booking context'
expected = HMAC_SHA256(secret, parts[0]); supplied = base64url_decode(parts[1])
supplied.length !== 32 || !timing_safe_equal → 'Invalid booking context'
value = JSON.parse(utf8_decode(base64url_decode(parts[0])))   // 失敗は SyntaxError
次のいずれかで 'Invalid booking context':
  value.version !== 1 (数値 1)、value.source !== 'glab'、value.userId !== user_id、
  value.method !== method、value.path !== path、value.bodyHash !== sha256_hex(body)、
  typeof value.expiresAt !== 'number'、value.expiresAt <= now、value.expiresAt > now + 30000、
  !Array.isArray(value.groups)、value.groups.length > 200
各 item:
  item が falsy、item.kind が 'organization'/'team' でない、
  item.id が文字列でない・空・utf16 長 > 200、item.name が文字列でない・空・utf16 長 > 300、
  item.representative が在って (true でない または kind !== 'organization')
  → 'Invalid booking context'
  出力 { kind, id, name } に representative === true なら representative: true を付ける (他の項目は捨てる)
```

不変条件: 署名は宣言本文 (base64url 文字列) に掛かる。所属は「独立に認証された呼び出し者」「正確なメソッド・パス+クエリ・本文」「30 秒以内の期限」に束縛される。`representative` は organization にだけ付けられる。期限の境界は `now < expiresAt <= now + 30000`。

### 7.4 `parse_audience(input, principal, current?) -> BookingAudience` (例外 = 拒否、判定順を守る)

```
visibility = input.visibility ?? current?.visibility ?? 'public'     // null も「無い」扱い
visibility ∉ {'public','internal','private'} → 'invalid_visibility'
requested = (input に group キーが無い/undefined) ? (current?.group ?? null) : input.group
group = null
if (requested !== null):
    !principal.userId || requested がオブジェクトでない || 'kind' キーが無い || 'id' キーが無い → 'invalid_group'
    group = principal.groups の中で kind と id が完全一致する最初の物 (名前は principal 側を使う)
    見つからない → 'group_membership_required'
visibility !== 'public' && !principal.userId → 'login_required'
visibility === 'internal' && !group → 'internal_group_required'
return { visibility, group }
```

境界例: `public` に group を付けることは許す。既存の `internal` を、もう所属していない利用者が `group` を省略して更新すると `group_membership_required` (明示的に `"group": null` を送れば外せる)。JSON 配列の `group` は `invalid_group`。呼び出し側はエラー文字列を HTTP に出さず、予約は `403 {"error":"invalid_booking_audience"}`、会議は 403 `公開範囲と所属を確認してください` に写す。

### 7.5 `can_read_booking(audience, principal, is_owner) -> bool`

```
is_owner || visibility === 'public' → true
!principal.userId || visibility === 'private' || !audience.group → false
principal.groups に kind と id が一致する物があるか (name は見ない)
```

### 7.6 `audience_from_row(row?)`

3.4 のとおり。

### 7.7 `translate_vantan_profile(raw) -> optional<VantanUserProfile>`

```
raw がオブジェクトでない (null・文字列・未定義を含む) → null
department_name・grade・name・desired_job の 4 つがすべて null/欠落 → null
departmentName = 文字列ならそれ、でなければ ''
name = 文字列ならそれ、でなければ ''
desiredJob = 文字列ならそれ、でなければ null
grade = 数値ならそれ / 空白だけでない文字列で Number() が有限ならその数 / それ以外 0
```

`Number(" 3 ")` は 3、`Number("0x10")` は 16、`Number("1e2")` は 100 (JS の数値変換)。C++ で同じ変換を書くか、受理範囲を `^\s*-?\d+(\.\d+)?\s*$` に絞るかは 10 章のリスクとして扱う。

### 7.8 `delegation_headers_digest(headers, additional) -> string`

```
additional.length > 32 → 'Too many delegated semantic headers'
names = 次の和集合を小文字化・重複除去し、UTF-16 符号単位順 (ASCII なら辞書順) に並べる:
  accept, accept-language, content-type, content-encoding, content-language,
  if-match, if-none-match, range, idempotency-key, + additional
names に authorization・proxy-authorization・cookie・set-cookie、または x-cernere- 始まりがある
  → 'Authentication headers cannot be semantic delegation headers'
json = JSON.stringify(names.map(n => [n, headers.get(n)]))   // 無いヘッダは null、複数値は ", " 連結
digest = base64url(SHA-256(UTF-8(json)))
```

既定 (予約系で `x-glab-booking-context` を足した場合) の並び: `accept, accept-language, content-encoding, content-language, content-type, idempotency-key, if-match, if-none-match, range, x-glab-booking-context`。
バイト一致の注意: Node はヘッダ値のバイトを Latin-1 として文字列化し、`JSON.stringify` は `"`・`\`・制御文字だけをエスケープ (`\b`・`\f`・`\n`・`\r`・`\t` は短縮形、他の 0x00–0x1F は `\u00xx` 小文字 16 進、0x7F はエスケープしない) した後 UTF-8 に符号化する。

### 7.9 その他

- `session_binding(opaque_id) = base64url(SHA-256(UTF-8(opaque_id)))`。前提 32 ≤ 長さ ≤ 512。
- `is_service_operation_risk(v)`: `read`・`sensitive_read`・`important` のみ。
- `read_service_metadata(v)`、`lifetime(expiresAt, now)`、`authority_response(v)`、`delegation_envelope(operation, request_id)`: 4.4・4.5 の検査をそのまま関数にする。
- `parse_admin_ids(text)`: 6 章。
- `google_oauth_client_config(env)`: `{ clientId: trim(AEDILIS_GOOGLE_CLIENT_ID) || '', clientSecret: trim(AEDILIS_GOOGLE_CLIENT_SECRET) || '' }`。
- `to_project_ws_url(base)`: 末尾 `/` 除去後、先頭 `http` (大小無視) を `ws` に置換、`/ws/project` を付ける。
- `is_direct_meeting(path, glab_header)`: `path.starts_with("/api/meetings") && glab_header が空でない値として無い`。
- `make_ws_request_id(now_ms, seq)`: `aedilis-<now_ms>-<seq>`。

---

## 8. Augur 契約

`augur.contracts.json` のうち本領域に触れる物 (C-2〜C-4 はチェックイン領域)。C++ では Actio `cpp/include/augur` と同じ形の述語として観測する (mode `observe`、sample 1)。

| ID | criterion (原文) | 本領域との関係と述語 |
|---|---|---|
| C-1 | `C-1 assertRequiredEnv(env): 必須4変数が非空なら成功し、不足時は変数名のみのエラーで停止する。管理者IDは任意` | 認証系 env (`CERNERE_BASE_URL`・`AEDILIS_PUBLIC_URL`・`CERNERE_PROJECT_CLIENT_ID`・`CERNERE_PROJECT_CLIENT_SECRET`) の検査。`post`: 4 変数すべて trim 後非空。`postThrow`: 欠落があり、例外メッセージが `[bootstrap] Missing required environment: ` + 欠落名の `, ` 連結と完全一致。`AEDILIS_ADMIN_IDS` は任意 |
| C-5 | `C-5 MeetingSessions.completeLogin(nonce,code,verifier): PKCEを一度交換し原期限内の自前sessionをbindする` | Composite の `exchange`・`sessions.bind` を使う。`post`: verifier が `/^[A-Za-z0-9._~-]{43,128}$/`、session id が `/^[A-Za-z0-9_-]{43}$/`、`grant.projectKey === 'aedilis'`、`grant.user.id` 非空、`grant.sessionBinding === base64url(SHA-256(session.id))`、`Date.parse(grant.expiresAt) >= session.expiresAt`、`session.expiresAt` が有限で現在より後かつ現在 + 900000 ms 以下 |
| C-6 | `C-6 MeetingSessions.run(id,operation,risk,authorize,execute): オンライン許可消費後に現在sessionと対象ACLを確認し一度だけ操作する` | Composite の `authorize`→`consume`→ACL→`execute` の順序。`post`: `sessionId.length >= 32`、`operation.action`・`operation.resource` 非空、`operation.body` が文字列、`risk` が `read`/`sensitive_read`/`important` |

`contracts/` と `server/contracts/` に本領域専用の契約 (PASETO・所属宣言) は無い。推奨: 段階 3 で「`verify_cernere_token` が `kind`・`aud`・`exp` を満たさないトークンを受理しない」を C-7 として追加するかは人間の判断に委ねる (本書では新設しない)。

---

## 9. 既存テストが固定している振る舞い

各項目を CTest に写す。Node 版で mock している部分は C++ でも同じ境界 (adapter 差し替え) で再現する。

### 9.1 `test/routes.test.ts` (認証ゲート)

アプリ構成: `/api/me`・`/api/facilities`・`/api/reservations`・`/api` (checkin) をマウント、公開鍵なし、in-memory DB。

| 入力 | 期待 |
|---|---|
| トークン無しの `GET /api/me`、`GET /api/facilities`、`GET /api/facilities/room-a`、`GET /api/reservations`、`GET /api/reservations/mine`、`POST /api/reservations`、`PATCH /api/reservations/some-id`、`DELETE /api/reservations/some-id`、`POST /api/checkin/verify`、`GET /api/checkin/mine`、`GET /api/checkin`、`POST /api/admin/gateways`、`GET /api/admin/gateways` (POST/PATCH は `content-type: application/json`・本文 `{}`) | すべて 401 |
| トークン無しの `GET /api/me` | 本文 `{"error":"unauthorized"}` |
| `GET /api/nonexistent` | 404 (テストアプリには `notFound` が無い。本番は `{"error":"not_found"}`) |

### 9.2 `test/booking-access.test.ts`

鍵 `test-key-with-at-least-thirty-two-bytes`、team `{ kind: 'team', id: 'project-a', name: '制作A' }`。既定の宣言: `{ version: 1, source: 'glab', userId: 'member', groups: [team], method: 'POST', path: '/api/reservations', bodyHash: sha256_hex('{}'), expiresAt: 31000 }` を base64url、署名は HMAC の base64url。

| 入力 | 期待 |
|---|---|
| 既定宣言、userId `member`、`POST`、`/api/reservations`、本文 `{}`、now 1000 | `[team]` |
| `userId: 'other'` / `path: '/api/meetings'` / `method: 'GET'` / `expiresAt: 999` / `expiresAt: 90000` / `source: 'other'` に差し替え | 各々例外 |
| 本文 `{"visibility":"public"}` | 例外 |
| 鍵 `test-key-with-at-least-thirty-two-byteswrong` | 例外 |
| userId `null` | 例外 |
| `parseAudience({ visibility: 'internal', group: { ...team, name: 'spoofed' } }, member)` | `group.name === '制作A'` |
| `parseAudience({ visibility: 'internal', group: team }, stranger)` (`groups: []`) | 例外 |
| `parseAudience({ visibility: 'internal' }, member)` | 例外 |
| `parseAudience({ visibility: 'private' }, anonymous)` | 例外 |
| `canReadBooking(internal(team), member, false)` | true |
| `canReadBooking(internal(team), { userId: 'member', groups: [] }, false)` | false |
| `canReadBooking(internal(team), anonymous, false)` | false |
| `canReadBooking(private(team), member, false)` | false |
| `canReadBooking(private(team), stranger, true)` | true |
| `canReadBooking(public(team), anonymous, false)` | true |
| スキーマ作成 2 回 → `saveAudience('reservation','same-id', internal+team)`・`saveAudience('meeting','same-id', private)` | reservation の group が team、meeting の visibility が `private` (種別ごとに独立) |
| 続けて `saveAudience('reservation','same-id', { visibility: 'private', group: null })` | `readAudience` が `{ visibility: 'private', group: null }` |

C++ では最後の 3 件を PostgreSQL の隔離 DB で行う (スキーマ作成は移行済みスキーマで代替)。

### 9.3 `test/cernere-project-client.test.ts`

| 入力 | 期待 |
|---|---|
| `translateVantanProfile({ department_name: 'ゲーム学部', grade: 2, name: '山田太郎', desired_job: 'ゲームプログラマー' })` | `{ departmentName: 'ゲーム学部', grade: 2, name: '山田太郎', desiredJob: 'ゲームプログラマー' }` |
| 4 列すべて null | null |
| `{}` | null |
| `null`・`'nope'`・`undefined` | null |
| `{ department_name: 'CG学部', grade: '3', name: '鈴木花子' }` | `{ departmentName: 'CG学部', grade: 3, name: '鈴木花子', desiredJob: null }` |
| `cernereBaseUrl: ''` / `clientId: ''` / `clientSecret: ''` | 構築時例外 (それぞれ `cernereBaseUrl`・`clientId`・`clientSecret` を含む) |
| base `https://cernere.example.com/`、id `aedilis`、secret `s3cret`、ログイン応答 accessToken `tok-xyz` | fetch が `https://cernere.example.com/api/auth/login` に `POST`、本文 `{"grant_type":"project_credentials","client_id":"aedilis","client_secret":"s3cret"}`。WS URL `wss://cernere.example.com/ws/project`、protocols `['bearer','tok-xyz']` |
| ログイン 401 | `connect()` が `HTTP 401` を含む例外、WS を作らない |
| open 前にサーバー close (401) | `closed before open` を含む例外 |
| `getVantanUserProfile('user-42')` | 送信 1 件 `{ type: 'module_request', module: 'managed_project', action: 'get_user_data', payload: { userId: 'user-42', targetProjectKey: 'glab', columns: ['department_name','grade','name','desired_job'] } }`、`request_id` は文字列。対応する `module_response` (grade 3) で `{ departmentName: 'ゲーム学部', grade: 3, name: '山田太郎', desiredJob: 'ゲームプランナー' }` |
| 応答 payload が全列 null | null で解決 (例外にしない) |
| `{ type: 'error', code: 'command_error', message: 'project not authorized for cross-project read' }` | `not authorized` を含む例外 |
| 応答なし (requestTimeoutMs 200) | `timed out` を含む例外 |
| `getVantanUserProfile('')` | `userId is required` を含む例外 |
| 受信 `{ type: 'ping', ts: 123456 }` | 送信 `{ type: 'pong', ts: 123456 }` |
| 未接続で `getVantanUserProfile('user-1')` | `not connected` を含む例外 (待たない) |
| `start()` → open → サーバー都合の close (1006)、reconnectDelayMs 1000 で 1000 ms 経過 | 2 本目の WS が作られる |

### 9.4 `test/meeting-scoped-identity.test.ts`

`readIdentity` は常に汎用 identity (`userId: 'generic'`) を返すよう mock。

| 入力 | 期待 |
|---|---|
| `GET https://ae.example/api/meetings/private`、`auth = generic`、`meetingAuth = null` | `bookingPrincipal` の `userId` が null、`actorFor` の `userId` null・`current` null、`readIdentity` を呼ばない |
| 同パス、`auth = generic`、`meetingAuth = { userId: 'scoped' }` | principal の `userId` が `scoped`、actor の `current.id` が `scoped-owner`、`readIdentity` を呼ばない |
| `GET https://ae.example/api/meet/poll`、`auth = generic` | principal の `userId` が `generic`、actor の `current.id` が `generic-owner` |

### 9.5 `test/meeting-scoped-sessions.test.ts` と `test/fixtures/meeting-authority.ts`

| 入力 | 期待 |
|---|---|
| vendor 5 ファイルの SHA-256 | `source-lock.json` と一致、commit `b2bc69cf2130c719fa4db3db9cdcf44f4c5f5836` (C++ では「移植元の固定版」を記録するテストに置き換える) |
| ログイン成功 | session id が `/^[A-Za-z0-9_-]{43}$/`、`grant.sessionBinding === base64url(sha256(id))`、同じ nonce の 2 回目は拒否、`exchange` は 1 回だけ `('code', verifier)` で呼ばれる |
| `authorize`・`consume` の順序 | `['authorize','consume','acl','execute']`。`consume` の本文に `action: 'meetings.update'`・`resource: '/api/meetings/one'`・`sessionBinding`・`requestId: 'request-one'`・`contentDigest: base64url(sha256('{"revision":1}'))` |
| `authorize` が要求と違う risk (`read`) を返す | `risk` を含む例外、execute しない |
| action が空 | 例外 |
| ログインの外部応答 401/403/409/410/503 (project ログインは成功、`{ tokenType: 'project', accessToken: 'credential', expiresIn: 300, project: { key: 'aedilis' } }`) | `exchange` が例外。呼んだパスは `['/api/auth/login','/api/auth/exchange']` だけ、2 本目の本文 `{ code: 'code', code_verifier: verifier }`・`authorization: Bearer credential`。再試行しない |

fixture の権威 (`meetingAuthority`) は `bind` (同じ token に別 binding は拒否)、`check`、`authorize` (`permit` 43 文字・`expiresIn: 30`・`meetings.facilities.read` は `read`、`.read` 終わりは `sensitive_read`、他は `important`)、`consume`、`revoke` (`{ revoked: true }`) を返す。C++ の Composite クライアントのテストダブルとして同じ規則で作る。

### 9.6 `test/env-bootstrap.test.ts` (C-1)

| 入力 | 期待 |
|---|---|
| 4 変数すべて設定 (`AEDILIS_ADMIN_IDS` なし) | 成功、入力を変更しない、`contract.post` が true |
| いずれか 1 つが未定義・`''`・`' \t\n'` | `[bootstrap] Missing required environment: <その名前>`、`contract.postThrow` が true |
| `CERNERE_PROJECT_CLIENT_SECRET` だけ設定 | `[bootstrap] Missing required environment: CERNERE_BASE_URL, AEDILIS_PUBLIC_URL, CERNERE_PROJECT_CLIENT_ID` (値を含まない) |
| `INFISICAL_CLIENT_ID`・`INFISICAL_CLIENT_SECRET` だけ | `Missing required environment:` を含む例外 |
| `contract.post(undefined, {})` | false。無関係なエラーでの `postThrow` は false |

### 9.7 `test/google-oauth-config.test.ts`

| 入力 | 期待 |
|---|---|
| `CERNERE_PROJECT_CLIENT_ID`・`SECRET` が空 | `requireMeetingAuthConfig` が `CERNERE_PROJECT_CLIENT_ID` を含む例外。secret が `' '` でも例外。`fixture-only` なら成功 |
| `AEDILIS_GOOGLE_CLIENT_ID=' shared-client '`、`AEDILIS_GOOGLE_CLIENT_SECRET=' server-only-secret '` | 会議設定の `googleClientId === 'shared-client'`、Meet 設定の `clientId` が同じ、`clientSecret === 'server-only-secret'`、会議設定の JSON に secret を含まない |
| `AEDILIS_GOOGLE_CLIENT_ID=''`、`GOOGLE_CLIENT_ID='other-service-client'` | Meet 設定の `clientId === ''` |

### 9.8 `test/db.test.ts` (表示名キャッシュ、`/api/me` の書き込み先)

| 入力 | 期待 |
|---|---|
| `upsertUserDisplay('alice','Alice')` → `getUserDisplay('alice')` | `Alice` |
| 続けて `'Alice Cooper'` | `Alice Cooper` |
| `getUserDisplay('nobody')` | null |

### 9.9 間接に固定している物 (各領域のテストを本領域の CTest でも満たす)

- `test/glab-reservation-target.test.ts`・`glab-meeting-target.test.ts`・`glab-managed-meet-target.test.ts`: 受け側の `consume-delegation` 本文の `action`・`method`・`path`・`resource`・`requestId`・`headersDigest`・`contentDigest` が、発行側 `delegate` に送った値と完全一致すること (= 7.8 と envelope を両側で同じに計算)。`Bearer` や `cernere_token` Cookie だけの要求は 401/403 で `consume-delegation` を呼ばない。
- `test/meet-glab-relay.test.ts`: `representative: true` 付きの team は宣言全体が不正 (403)。別パス向けに署名した宣言は 403。
- `test/meeting-scoped-routes.test.ts`: `/api/meetings` に `cookie: cernere_token=v4.public.legacy` や `authorization: Bearer v4.public.legacy` を付けると汎用トークンへ落とさず 401 (会議領域、`scopedMeetings` の判定は Cookie 名の正規表現 `/(?:^|;\s*)cernere_token=/`)。

### 9.10 追加すべき CTest (既存に無い)

PASETO 検証は Node 側にテストが無い。段階 0・3 で次を足す。

1. Portus: PASETO 公式テストベクタ (`paseto-standard/test-vectors` の v4 の `4-S-1`・`4-S-2`・`4-S-3` 成功、`4-F-*` 失敗) で署名層だけを照合。ベクタの `exp` は過去日付なので claim 層とは分けて呼ぶ。
2. Aedilis: テスト用 Ed25519 鍵で Cernere と同じ claim を署名し、`aud` 不一致・`aud` 欠落・`exp` 経過・`exp == now`・`iat` 未来・`nbf` 未来・`kind` 違い・`sub` 欠落/空・`role` 非文字列 (→ `general`)・`displayName` 非文字列 (→ null)・別鍵・改ざん (payload 1 バイト)・`v4.local.` 接頭辞・3 区切り・footer 付き・末尾 `.` だけ、の各結果を固定。
3. 管理者判定: `AEDILIS_ADMIN_IDS=" a , ,b"` で `a`・`b` が管理者、`requireAdmin` が 403 `{"error":"admin_required"}`。
4. 鍵取得: 32 バイトでない鍵・`kid` 欠落の要素を飛ばす、非 2xx で既存キャッシュを保つ。

---

## 10. C++ 移植メモ

### 10.1 推奨構成

| 部品 | 置き場所 | 中身 |
|---|---|---|
| `ed25519_verify` | Portus `crypto.hpp` / `src/core/crypto.cpp` (親文書の決定どおり) | OpenSSL `EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, …)` + `EVP_DigestVerify`。鍵 32 バイト・署名 64 バイト以外は false |
| `timing_safe_equal` | Portus `crypto.hpp` | `CRYPTO_memcmp`。長さ不一致は false |
| PASETO v4.public 署名層 + claim 層 | Portus 新設 `paseto.hpp` (共通認証部品) | `paseto_v4_public_open(token, public_key, implicit_assertion) -> optional<{payload bytes, footer bytes}>`、`validate_registered_claims(payload Json, {audience, now_ms})` |
| 公開鍵の定期取得 | Portus 新設 (例 `cernere_keys.hpp`) | 6 時間毎、`EventLoop::set_timer(…, repeat=true)` から取得はワーカーで、鍵表は `std::shared_ptr<const KeySet>` の原子的差し替え (挿入順を保つ `vector<pair<kid, key>>`) |
| `AuthIdentity`・`extract_token`・`verify_cernere_token`・`require_auth`・`require_admin`・`read_identity` | Aedilis `cpp/src/auth/` | 7 章の純粋関数 + Portus `Middleware` (RouteDef の `meta` に `auth: "required" \| "admin"` を書き、全体ミドルウェアで判定) |
| `verify_booking_context`・`parse_audience`・`can_read_booking`・`audience_from_row`・`booking_principal` | Aedilis `cpp/src/booking_access/` | 純粋関数 + DB adapter (`read_audience`・`save_audience`) |
| Cernere Composite クライアント | Aedilis `cpp/src/cernere/composite_*` (推奨。Actio が必要になった時点で Portus へ上げる) | `CompositeAuthority` (資格情報の単一飛行、401 で破棄)、`ServiceSessions`、`Delegations::run` (受け側のみ)。`delegate`・`identity-*`・`getLoginUrl` は呼び出し元が無いので移植しない |
| Cernere project WS クライアント | Aedilis `cpp/src/cernere/project_client.*` | 4.3。保留表はループスレッドだけが触り、`request()` はワーカーから `loop.post` + 期限付き待機 |
| `GET /api/me` | Aedilis `cpp/src/routes/me.*` | `RouteDef{"GET","/api/me", …, meta: {auth:"required"}}` + upsert adapter |

### 10.2 Portus の不足 (具体的に)

1. `crypto.hpp`: Ed25519 検証が無い (`p256_verify_sha256` のみ)。定時間比較関数が無い。
2. PASETO の部品が無い (PAE、`v4.public.` の分解、claim 検査)。
3. ISO 8601 / RFC 3339 の解析が無い (`util.hpp` は `iso_time` の書式化だけ)。`exp`・`iat`・`nbf`・Composite の `expiresAt` に必要。推奨受理形: `YYYY-MM-DDTHH:MM:SS[.f{1,9}](Z|±HH:MM)`。小数はミリ秒に切り捨て、エポック 0 ちょうどは JS と同じく不正扱い。
4. `ws.hpp` の `connect_websocket`: `wss://` を拒否する (`wss:// is not supported (terminate TLS at a reverse proxy)`)。サブプロトコルを送れない (要求ヘッダを足す引数が無い)、応答の `Sec-WebSocket-Protocol` も検証しない。Cernere は通常 HTTPS なので、TLS クライアントと `protocols` 引数 (応答は提示した中の 1 つか無しのみ許す) の追加が必要。
5. `net.hpp` の `fetch`: 中断手段が無い (Node は `dispose()` で進行中の要求を中断)。停止時は期限切れを待つか、接続ごと閉じる口が要る。既定 `timeout_ms = 120000`・`max_response_bytes = 16 MiB` は本領域では大きすぎるので呼び出しごとに指定する。
6. `http.hpp` のルータ:
   - 空区間を捨てるので `/api/me/` と `//api/me` が `/api/me` に一致する。Hono は不一致 (404 `{"error":"not_found"}`)。厳密一致の選択肢か、前段で非正規パスを 404 にするミドルウェアが要る。
   - メソッドを完全一致で見るので HEAD が GET 経路に一致しない。HEAD → GET の配車 (応答本文は既に `serialize(…, head_only)` で落ちる) が要る。
   - 一致しない要求は `not found.` (text) 固定。Aedilis は `/api/` 始まりなら `404 {"error":"not_found"}`、それ以外は `/` へのリダイレクト。差し替え口が要る。
   - 例外時は `internal error.` (text)。Node は `Internal Server Error` (`text/plain; charset=UTF-8`)。本文を合わせるなら差し替え口が要る。
   - ミドルウェアは全経路共通なので、経路ごとの認証は `RouteDef::meta` で表す。CORS (`Access-Control-Allow-Origin: *` を全応答に付け、OPTIONS は 2.1 の 204) もミドルウェアで書く。OPTIONS は経路表に無いと 404 になるので、ルータ一致より前で処理する口が要る。
7. `json.hpp`: `json_quote` が U+0008・U+000C を `\u0008`・`\u000c`、0x7F を `\u007f` にする (JS は `\b`・`\f`、0x7F はそのまま)。`/api/me` の本文と `headersDigest` のバイト一致に JS 互換の文字列化が要る。数値は `%.17g` (JS は最短表現) だが本領域の数値は整数だけなので影響しない。
8. UTF-16 符号単位での長さ (`item.id.length <= 200` 等) を数える関数が無い。
9. WHATWG UTF-8 decode (BOM 除去 + 不正列の U+FFFD 置換) が無い (`utf8_valid` のみ)。`bodyHash`・`contentDigest` を Node と同じ値にするのに要る。
10. PostgreSQL 接続層は親文書のとおり Actio から移設予定 (`db.hpp` は抽象だけ)。

### 10.3 Lorica を当てる外部入力

要求ごとに `lorica::input_budget` を作り、確保・復号・解析の前に `consume` する。上限は `constexpr` または `lorica::sealed_value`。

| 入力面 | 推奨上限と扱い |
|---|---|
| `authorization` / `cookie` の値 | ヘッダ全体は Portus の `max_header_bytes` (16 KiB、Node 既定と同じ)。トークンを `byte_view` で切り出し、base64 復号前に `checked_multiply`・`checked_add` で復号後の長さを求めて `consume` |
| PASETO payload の JSON | 復号後の `m` の長さで `consume`、`Json::parse(max_depth)` は 16 程度。要素数も `consume` |
| E1 応答 | `max_response_bytes` 64 KiB、`keys` 要素 64 個まで (Node は無制限。推奨上限) |
| `x-glab-booking-context` | 32768 バイト超は即拒否 (Node の UTF-16 長と同じ。ヘッダは Latin-1 なので 1 バイト = 1 符号単位)。payload 復号長を `consume`、`groups` 200 件・`id` 200・`name` 300 符号単位 |
| 本文 (`bodyHash`) | 各ルーターの本文上限内。UTF-8 decode の出力長 (最悪 3 倍) を `checked_multiply` で求めて `consume` |
| Cernere WS 受信 | `max_payload` 1 MiB (Portus 既定)、JSON 解析前に `consume` |
| Composite 応答 (E4〜E6) | `max_response_bytes` 64 KiB、JSON 深さ 16 |
| `module_response` の payload | 1 MiB 以内、オブジェクトでなければ各呼び出し側の扱い |

### 10.4 リスクと曖昧な点

1. 公開鍵の取得は起動時と 6 時間毎だけで、失敗時の再試行が無い。起動時に Cernere が落ちていると最大 6 時間すべて `invalid_token`。推奨 (外部契約は不変): 取得失敗または有効鍵 0 件の間は 60 秒毎に再試行し、成功後は 6 時間毎に戻す。
2. 配布元から消えた鍵を捨てない。鍵漏洩で Cernere が鍵を外しても Aedilis はプロセス再起動まで受理する。推奨: 取得成功かつ有効鍵 1 件以上なら鍵表を丸ごと差し替える。Cernere はローテーション中の旧鍵も配るので、正規の旧トークンは影響を受けない。採否は段階 3 の PR で明記する。
3. base64 の寛容さ: Node は空白・不正文字・`+/`・パディングを許して復号する。C++ (Portus `base64_decode` は両アルファベットを受けるが不正文字で失敗) は一部の壊れたトークンを拒否する。拒否側への差なので安全だが、Node との照合でこの種の入力は除く。
4. 時刻の解析: JS `new Date()` は非 ISO 書式やオフセット無し (地方時) も受ける。C++ は RFC 3339 だけを受ける。Cernere は `toISOString()` しか出さないので実害は無い想定。
5. `readIdentity` の会議判定は文字列前方一致 (`/api/meetingsX` も会議扱い)。C++ も揃える。
6. `cernere_token` の %復号失敗は `requireAuth` 経由で 500 (`/api/me` は `Internal Server Error`、他はルーターの onError 次第)。互換を優先して同じ写像にするが、401 に変える案もある (外部契約の変更になるので人間判断)。
7. `bodyHash`・`contentDigest`・`headersDigest` のバイト一致: 本文は UTF-8 decode 後の文字列、ヘッダ値は Latin-1 → UTF-8、JSON は JS 互換文字列化。どれかを生バイトで計算すると、GLab 中継と Cernere の許可照合が不一致になり全件拒否になる。
8. パスの正規化: Node は WHATWG URL で正規化したパスを宣言・委譲の `path` と比べる。C++ は受信した request-target をそのまま使い、非正規 (ドット区間、`\`、%エンコード対象文字、`#`) を含む物は拒否するのが安全。GLab は正規形で送るので通常差は出ない。WHATWG の path 用エンコード集合 (`^` を含むかどうか) は Node のバージョン依存なので、拒否側に倒す。
9. `CernereProjectClient` のログイン fetch は期限もリダイレクト禁止も無い (Node は追従)。Portus `fetch` はリダイレクトを追わない。推奨: 期限 15000 ms、リダイレクト禁止 (Composite と同じ方針)。
10. `module_response` の `payload` が null のとき `{}` で解決する。`get_oauth_token` が null を返すと呼び出し側は空オブジェクトを受ける。C++ も同じにしないと Meet 領域の分岐が変わる。
11. Cernere の非 JSON 2xx 応答は `SyntaxError` になり、会議ルーターでは 400 `入力形式が不正です` に写る (onError が `SyntaxError` を入力不正とみなすため)。C++ では外部応答の解析失敗を別の例外型にし、会議領域の写像 (503 `処理結果を確認できませんでした。再送前に現在の状態を確認してください`) と揃えるかを会議領域の仕様で決める。
12. project 資格情報のログインが 3 系統 (glab 用 Composite、会議用 Composite、WS クライアント) に分かれている。外から見える差は Cernere への要求数だけ。推奨: C++ では Composite の資格情報キャッシュを 1 つにまとめる (WS クライアントは接続ごとに取り直す現行方式でよい)。
13. `translateVantanProfile` の `grade` は JS `Number()` の変換 (`"0x10"` → 16 等)。C++ で同じ変換を書くか受理範囲を絞るかを決める。クロスプロジェクト読み取りの Cernere 側応答形は未確認 (ソース注記の「要人間確認」)。
14. `CERNERE_BASE_URL` は HTTPS か loopback HTTP でないと Composite の構築で起動失敗する (Node の現行)。C++ は起動時検査 (C-1 の直後) に同じ条件と同じメッセージを置き、HQ/AWS の catalog 値がこれを満たすことを段階 9b で確認する。
15. vendor SDK の取込方式 (`source-lock.json` と `scripts/import-cernere-composite.mjs` の固定バイト照合) は C++ では使えない。移植元 commit (`b2bc69cf2130c719fa4db3db9cdcf44f4c5f5836`) を C++ 側の文書に記録し、9.5 と 4.4・4.5 の検査を C++ の適合テストとして固定する。MIT の表示は移植コードに残す。
16. `/api/me` は GET でも DB に書く (HEAD でも書く)。キャッシュ更新が失敗すると本人確認自体が 500 になる。現行どおりにするが、照合時は副作用 (`user_display_cache.updated_at`) が時刻依存である点を除外条件に入れる。
17. 秘密値の扱い: `CERNERE_PROJECT_CLIENT_SECRET`・project 資格情報・`GLAB_AEDILIS_CONTEXT_SECRET`・トークン本体をログ・診断・例外メッセージに出さない。C++ の構造化ログでも `client_id` 以外は出さない。
