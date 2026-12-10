# C++ 移植仕様: meetings-core (会議の日程調整: 経路・検証・リポジトリ・会議ページ)

親仕様: [Aedilis サーバーの C++ 移行](../cpp-migration.md) (`AE-CPP-BACKEND`)。本書は段階 4 (施設連携の一部) と段階 6 (会議) のうち、下記「対象ファイル」の振る舞いを、TypeScript を読まずに C++23 で再現できる粒度で固定する。
前提 (親仕様の決定事項): C++ 版は PostgreSQL のみ。Ed25519・PASETO v4.public 検証、静的配信、PostgreSQL 接続層は Portus の共有部品。`public/src` は移植せず esbuild 生成物を静的配信する。

根拠ソース: `E:/Document/Ars/Aedilis-docs-cpp-migration-design` (local main 5289e15 と同一)。依存ライブラリの挙動は `E:/Document/Ars/Aedilis/node_modules` の hono 4.13.5 / @hono/node-server 2.x の実装で確認した。

隣接エリア (本書では呼び出し契約だけを書き、内部の詳細はそれぞれの仕様に委ねる):

| 隣接部品 | ファイル | 本書との関係 |
|---|---|---|
| 会議の自前ログイン (PKCE / scoped session) | `server/meetings/cernere-login.ts`, `scoped-sessions.ts`, `scoped-middleware.ts`, `server/vendor/cernere-composite/*` | 本エリアの全 `/api/meetings` 経路の前段で動く。`operation-policy.ts` (本エリア) を呼ぶ |
| 行為者解決・端末 Cookie | `server/meetings/identity.ts`, `device-identity.ts`, `discord-respondent.ts` | 全ハンドラが `actorFor` / `ensureActor` / `linkActor` を呼ぶ |
| Discord 回答者引き継ぎ | `server/meetings/discord-handoff.ts` | `makeMeetingRouter` の中で経路を登録する (登録順が本エリアの middleware 適用に影響) |
| GLAB 引き継ぎ | `server/meetings/glab-handoff.ts`, `glab-handoff-state.ts` | 同上。`requireLocalMeeting` / `glabHandoff` を repository が呼ぶ |
| 通知 outbox 送信 | `server/meetings/outbox.ts`, `discord.ts` | repository が `meeting_outbox` に行を積む。`discordIdentity` を経路が呼ぶ |
| 公開範囲 | `server/booking-access/policy.ts`, `request.ts`, `context.ts` (どのドメインにも未所属) | `readAudience` / `parseAudience` / `saveAudience` / `canReadBooking` / `bookingPrincipal` |
| 予約台帳 | `server/db.ts` | `findConflicts` / `createReservation` / `cancelReservation` / `getReservation` / `getFacilityCache` / `upsertFacilityCache` |
| GLAB 委譲 | `server/glab/meeting-target.ts` | 同じ `meetingRouter` を `/api/integrations/glab/meetings` に再マウントする |

---

## 1. 対象ファイル一覧

行数は `[System.IO.File]::ReadAllLines` の行数。ドメインは `spec/domains/*.domain.json` の `membership.pathPattern` で判定。

| ファイル | 行数 | 所有ドメイン | 内容 |
|---|---:|---|---|
| `server/meetings/routes.ts` | 237 | `meeting-scheduling` (`server/meetings/[^/]+$`) | `makeMeetingRouter`: 全 `/api/meetings` 経路、共通 middleware、onError |
| `server/meetings/repository.ts` | 170 | `meeting-scheduling` | `MeetingRepository`: 会議・回答の CRUD、確定・中止、outbox 積み込み、読取 ACL、表示整形 |
| `server/meetings/schema.ts` | 62 | `meeting-scheduling` | `migrateMeetings`: SQLite 用 DDL と ALTER (PostgreSQL では即 return) |
| `server/meetings/types.ts` | 39 | `meeting-scheduling` | 入出力型と `MeetingError` |
| `server/meetings/validation.ts` | 69 | `meeting-scheduling` | `object` / `text` / `range` / `meetingInput` / `responseInput` / `revision` |
| `server/meetings/operation-policy.ts` | 33 | `meeting-scheduling` | `meetingOperation`: scoped session の action / risk 許可表 |
| `server/meetings/participation-policy.ts` | 23 | `meeting-scheduling` | 主催者・ゲスト回答の規則 |
| `server/meetings/facilities.ts` | 25 | `meeting-scheduling` | 匿名用施設一覧、会場の施設照合 + `facility_cache` 更新 |
| `server/meetings/facility-reservation.ts` | 43 | `meeting-scheduling` | 確定時の施設予約・解放 |
| `server/meetings/config.ts` | 44 | `meeting-scheduling` | `meetingConfig` / `requireMeetingAuthConfig` (env 読取と検証) |
| `server/meetings/settings.json` | 7 | `meeting-scheduling` | 既定値 |
| `server/meetings/pages.ts` | 35 | `meeting-scheduling` | 会議ページ (`/meetings`, `/meeting/:id`) と旧リンクのリダイレクト |
| `server/contracts/meeting-operation.contract.ts` | 4 | `meeting-scheduling` (`server/contracts/meeting-[a-z]+\.contract\.ts$`) | Augur C-6 の post 述語 |

ドメイン所属の欠落 (移植時に `spec/domains` を直す候補): `test/meeting-create-route.test.ts`, `test/meeting-facilities.test.ts`, `test/meeting-facility-reservation.test.ts`, `test/meeting-pages.test.ts`, `test/postgres-meeting-response.test.ts`, `server/booking-access/*` はどの domain にも属さない。C++ では `cpp/src/meetings/*` と `cpp/tests/meetings/*` を `meeting-scheduling` に登録する。

---

## 2. 経路表

### 2.1 マウントと共通 middleware

`server/index.ts` の登録順 (Hono は一致した handler / middleware を登録順に合成する):

1. `app.use('*', cors({ origin: '*', allowMethods: ['GET','POST','PATCH','DELETE','OPTIONS'] }))` — 全応答に `Access-Control-Allow-Origin: *`。`OPTIONS` は全経路で 204 の preflight 応答を返して以降に進まない (詳細は runtime エリア)。
2. `/api/health`, `/.well-known/corpus-service.json`, `/api/me`, `/api/meet` (他エリア)
3. `app.route('/api/meetings', meetingRouter)` ← 本エリア
4. `app.route('/api/integrations/glab/meetings', makeGlabMeetingTarget(db, meetingRouter, ...))` ← 同じ router を GLAB 委譲の後ろに再マウント (glab エリア)
5. `/api/integrations/glab/meet` (Managed Meet、`GLAB_MANAGED_MEET_PREFIX`), `/api/integrations/glab` (予約), `/api/facilities`, `/api/reservations`, `/api` (checkin) (他エリア)
6. `/checkin.html`, `/checkin.js` の no-store
7. `app.route('/', meetingPages())` ← 本エリア (会議ページ)
8. `app.use('/*', serveStatic({ root: './public' }))`, `app.get('/', serveStatic({ path: './public/index.html' }))`
9. `notFound`: パスが `/api/` で始まれば `404 {"error":"not_found"}`、それ以外は `302 Location: /`

`/api/meetings` 配下で handler に一致しない要求 (例 `POST /api/meetings/` 末尾スラッシュ、`GET /api/meetings/<id>/unknown`) は、下記 M1〜M4 の middleware を通った後に 9 の `404 {"error":"not_found"}` になる (M2 の `Cache-Control: no-store` も付く)。Hono は strict ルーティングで、`/api/meetings/` と `/api/meetings` は別パス。

`meetingRouter` 内の middleware (全 `/api/meetings/*` に登録順で適用):

**M1 本文上限** `bodyLimit({ maxSize: 131072 })`
- 要求に本文ストリームがある場合だけ評価。`Content-Length` があり `Transfer-Encoding` が無ければその値 (parseInt) で、そうでなければ実際に読んだ累計バイトで判定。
- `> 131072` なら `413` `{"error":"入力が大きすぎます"}`。この応答は M2 より前なので `Cache-Control` を持たない。

**M2 共通ヘッダ・同一サイト・JSON・レート制限**
- 常に `Cache-Control: no-store` を設定 (以降のエラー応答にも残る。Hono は先に設定したヘッダをエラー応答にも引き継ぐ)。
- メソッドが `GET` / `HEAD` / `OPTIONS` 以外のとき、次の順に検査:
  1. `directSession = /\/session(?:\/|$)/.test(pathname)` (pathname は URL の生パス全体。例 `/api/meetings/session/login/start` は真)。
  2. `trustedProxy = !directSession && x-glab-booking-context ヘッダが空でない && bookingPrincipal(c).userId が真`。`bookingPrincipal` が例外を投げた場合は onError (通常 503、§2.4)。
  3. `!trustedProxy && (Origin ヘッダ !== origin || Sec-Fetch-Site === 'cross-site')` なら `403` `{"error":"同じサイトから操作してください"}`。`origin` は `new URL(AEDILIS_PUBLIC_URL).origin` (完全一致比較。Origin ヘッダ欠落も不一致)。
  4. `Content-Type` を小文字化して `application/json` で始まらなければ `400` `{"error":"JSON形式で送信してください"}` (DELETE や本文を読まない POST にも適用)。
  5. レート制限 (プロセス内メモリ、router インスタンスごと。GLAB 再マウントと共有):
     - `now = Date.now()`。表の全エントリのうち `until <= now` を削除。
     - キー = 接続元ソケットのアドレス (`getConnInfo(c).remote.address`、取れなければ `'unknown'`。`X-Forwarded-For` は見ない)。
     - キーが表に無く表の件数が `>= 10000` なら `429` `{"error":"時間をおいて再度お試しください"}`。
     - 無ければ `{count: 0, until: now + 60000}` を作り、`count++` して保存 (窓は最初の要求から固定 60 秒、延長しない)。
     - `count > 120` なら `429` `{"error":"操作が多すぎます。1分後にお試しください"}` (121 回目以降。拒否された要求も数える)。
  - 3 で拒否された要求はレート制限を数えない (順序に注意)。

**M3 scoped session** (`scopedMeetings`, 隣接エリア。本エリアの `meetingOperation` を使う)
1. `path = pathname.replace(/^\/api\/meetings/, '') || '/'` (GLAB 再マウント時は置換されず全パスのまま)。`meetingAuth = null` を設定。
2. `path` が `/config`, `/session/login/start`, `/session/login/complete`, `/session/logout` のいずれかなら何もせず次へ。
3. `x-glab-booking-context` が空で、かつ (`Authorization` ヘッダが存在 (空文字でも) || `Cookie` ヘッダが `/(?:^|;\s*)cernere_token=/` に一致 || 文脈 `auth` が設定済み) なら `401` `{"error":"会議専用のログインをやり直してください"}`。
4. Cookie `__Host-aedilis_meeting_session` が無ければ次へ (ゲスト / Discord 回答者 / GLAB 署名は各自の ACL)。
5. あるのに `x-glab-booking-context` も付いていれば `403` `{"error":"認証経路を混在させないでください"}`。sessions 未設定なら `503` `{"error":"ログイン設定を確認してください"}`。
6. `sessions.check(id)`。失敗時は `Set-Cookie: __Host-aedilis_meeting_session=; Max-Age=0; Path=/; HttpOnly; Secure; SameSite=Strict` を付けて例外をそのまま返す (`401 ログインが失効しました` または Cernere 障害なら汎用 503)。
7. `meetingAuth = { userId, displayName, role, projectKey: 'aedilis', isAdmin: false }`。
8. `operation = meetingOperation(method, path)` (§7.3。許可表に無ければ `403` `{"error":"許可された操作ではありません"}`)。
9. `body = GET/HEAD ? '' : 本文テキスト`。`sessions.run(id, { action, resource: pathname + search, body, requestId: randomUUID() }, risk, authorize, execute)`:
   - Cernere `authorize` → `consume` (遠隔、DB transaction の外)。
   - `authorize()` (DB transaction の外で 1 回、内側で 1 回): `actorFor` の `userId !== session user` → false。`operation.meetingId` があれば `repo.requireReadable` (404 を投げうる) → `repo.get` → `operation.owner` なら所有確認 → `operation.responseId` があれば `SELECT owner_id FROM meeting_response WHERE id=? AND meeting_id=?` の所有確認。いずれか false なら外側は `Error('Service resource access denied')` → 503、内側は `403` `{"error":"対象を操作する権限がありません"}`。
   - `execute`: **1 つの DB transaction** の中で `authorizeCurrent()` → handler 実行 → handler がエラー応答を作っていれば (Hono の `c.error`) 例外を再送出して rollback。
   - 成功時に Augur C-6 を観測 (§8)。

**M4 読取 ACL** — `makeMeetingRouter` 内で Discord 引き継ぎ経路の登録**後**に `app.use('/:id', ...)` と `app.use('/:id/*', ...)` を登録: `repo.requireReadable(c.req.param('id'), await actorFor(db, c))`。会議が無い、または読めなければ `404` `{"error":"会議が見つかりません"}`。
- `POST /:id/discord-handoff` と `DELETE /:id/discord-session` は M4 より前に登録された handler なので M4 を**通らない**。
- `/:id/glab-event/*`, `/:id`, `/:id/finalize`, `/:id/responses...` は M4 を通る (`/:id` には 2 つの middleware が両方一致しうるが、副作用の無い読取なので C++ は 1 回でよい)。
- 単一セグメントの未定義経路 (例 `PATCH /api/meetings/config`, `GET /api/meetings/session`) も M4 に一致し、該当 id の会議は存在しないので 404 `会議が見つかりません` になる。

**M5 GLAB 起点** — `/:id/glab-event/*` だけ: `bookingPrincipal(c).source !== 'glab'` なら `403` `{"error":"GLABから操作してください"}` (glab-handoff.ts)。

### 2.2 応答の共通形

- JSON 応答は `Content-Type: application/json`、本文は `JSON.stringify` (空白なし)。エラーは常に `{"error":"<文言>"}`。
- エラー応答は、それまでに設定済みのヘッダ (`Cache-Control`、`Set-Cookie`、CORS) を保持する。
- 状態コードは `MeetingError.status` (400/401/403/404/409/413/429/503) をそのまま使う。

### 2.3 経路一覧 (`/api/meetings`)

「認証」列: **G** = ゲスト可 (資格情報なし、端末 Cookie 任意)、**S** = scoped session (`__Host-aedilis_meeting_session`) があれば M3 で Cernere の一回許可を消費、**P** = 旧 GLAB 署名経路 (`x-glab-booking-context` + Cernere PASETO、§2.5)、**D** = Discord 回答者 Cookie (`aedilis_discord_respondent`、`/:id` 系のみ)。M3 の許可表で action が決まらない経路に session Cookie を付けると 403 `許可された操作ではありません`。

| # | メソッド | フルパス | middleware | 認証 | 成功応答 | operation (M3) |
|---|---|---|---|---|---|---|
| 1 | GET | `/api/meetings/config` | M1 M2 (M3 免除) | なし | 200 config | 免除 |
| 2 | GET | `/api/meetings/facilities` | M1 M2 M3 | G S | 200 `{items}` | `meetings.facilities.read` / `read` |
| 3 | POST | `/api/meetings/session` | M1 M2 M3 | G S P | 200 `{linked, notifications}` (+ 端末 Cookie) | `meetings.session.ensure` / `important` |
| 4 | POST | `/api/meetings/session/login/start` | M1 M2 (M3 免除) | なし | 200 `{nonce}` + nonce Cookie | 免除 |
| 5 | POST | `/api/meetings/session/login/complete` | M1 M2 (M3 免除) | nonce Cookie | 200 `{ok:true}` + session Cookie | 免除 |
| 6 | POST | `/api/meetings/session/link` | M1 M2 M3 | S P | 200 `{ok:true}` + 端末 Cookie 削除 | `meetings.session.link` / `important` |
| 7 | POST | `/api/meetings/session/logout` | M1 M2 (M3 免除) | なし | 200 `{ok:true}` + Cookie 削除 | 免除 |
| 8 | POST | `/api/meetings/session/notifications` | M1 M2 M3 | S P | 200 `{ok:true}` | `meetings.notifications.update` / `important` |
| 9 | GET | `/api/meetings/session/notifications` | M1 M2 M3 | S P | 200 `{items}` | `meetings.notifications.read` / `sensitive_read` |
| 10 | POST | `/api/meetings/session/notifications/retry` | M1 M2 M3 | S P | 200 `{ok:true}` | `meetings.notifications.retry` / `important` |
| 11 | GET | `/api/meetings/mine` | M1 M2 M3 | G S P | 200 `{items}` | `meetings.mine.read` / `sensitive_read` |
| 12 | GET | `/api/meetings` | M1 M2 M3 | G S P | 200 `{items}` | `meetings.list.read` / `sensitive_read` |
| 13 | POST | `/api/meetings` | M1 M2 M3 | S P (登録ユーザー必須) | 201 `{id}` | `meetings.create` / `important` |
| 14 | POST | `/api/meetings/:id/discord-handoff` | M1 M2 M3 (M4 なし) | ゲスト | 200 `{linked:true, displayName}` + Discord Cookie | 許可表に無し → session 付きは 403 |
| 15 | DELETE | `/api/meetings/:id/discord-session` | M1 M2 M3 (M4 なし) | D | 200 `{ok:true}` + Cookie 削除 | 許可表に無し |
| 16 | GET | `/api/meetings/:id` | M1 M2 M3 M4 | G S P D | 200 会議ビュー | `meetings.read` / `sensitive_read` |
| 17 | PATCH | `/api/meetings/:id` | M1 M2 M3 M4 | 所有者 (S P / 端末) | 200 `{ok:true}` | `meetings.update` / `important` (owner) |
| 18 | POST | `/api/meetings/:id/glab-event/finalize` | M1 M2 M3 M4 M5 | P (GLAB) | 200 snapshot | 許可表に無し |
| 19 | POST | `/api/meetings/:id/glab-event/cancel` | M1 M2 M3 M4 M5 | P (GLAB) | 200 `{ok:true}` | 許可表に無し |
| 20 | POST | `/api/meetings/:id/finalize` | M1 M2 M3 M4 | 所有者 | 200 `{ok:true}` | `meetings.finalize` / `important` (owner) |
| 21 | DELETE | `/api/meetings/:id` | M1 M2 M3 M4 | 所有者 | 200 `{ok:true}` | `meetings.cancel` / `important` (owner) |
| 22 | POST | `/api/meetings/:id/responses` | M1 M2 M3 M4 | G S P D (会議設定次第) | 201 `{ok:true}` | `meetings.response.create` / `important` |
| 23 | PATCH | `/api/meetings/:id/responses/:responseId` | M1 M2 M3 M4 | 回答所有者 | 200 `{ok:true}` | `meetings.response.update` / `important` (responseId 所有) |
| 24 | DELETE | `/api/meetings/:id/responses/:responseId` | M1 M2 M3 M4 | 回答所有者 | 200 `{ok:true}` | `meetings.response.delete` / `important` (responseId 所有) |

GLAB 委譲 (`/api/integrations/glab/meetings` + 上の相対パス) からは同じ handler のうち 11, 12, 13, 16, 17, 18, 19, 20, 21, 22, 23 だけが到達可能 (分類・本文上限 64 KiB・委譲消費は glab エリア)。この経路では M2 の Origin 検査は `trustedProxy` で免除され、M3 は `path` が置換されないため免除表に一致しない。ただし Cookie ヘッダ付きの要求は先に `server/glab/request-gate.ts` (35-36 行) が 401 `{"error":"scoped_delegation_required"}` で拒否するため、M3 の 403 `認証経路を混在させないでください` には到達しない。

### 2.4 onError (meetingRouter 共通)

| 例外 | 応答 |
|---|---|
| `MeetingError(status, message)` | `status` `{"error":message}` |
| `SyntaxError` (本文 JSON の解析失敗、DB に保存された JSON の解析失敗、GLAB assertion の payload JSON、Concordia 応答 JSON を含む) | `400` `{"error":"入力形式が不正です"}` |
| その他 (DB エラー `Database operation failed`、Cernere/SDK の `Error`、`Invalid booking context` など) | `503` `{"error":"処理結果を確認できませんでした。再送前に現在の状態を確認してください"}`。ログ `[meetings] request failed <err.name>` |

本文 JSON は Hono の `c.req.json()` = `JSON.parse(UTF-8 テキスト)`。空本文・不正 JSON は SyntaxError → 400。`null`・配列・数値など非オブジェクトは `object()` が `400 入力形式が不正です`。

### 2.5 行為者の解決 (全ハンドラ共通、`identity.ts`)

`actorFor(db, c)` (C++ でも同じ順序で実装する):
1. `meetingAuth` が偽 (ゲスト・GLAB) なら Discord 回答者を試す: ルート param `id` が `/^[0-9a-f-]{36}$/i` に一致し、Cookie `aedilis_discord_respondent` が §5.2 の端末資格として有効で、その identity の `meeting_discord_respondent.meeting_id` が当該会議、`user_id` が NULL、`SELECT display_name FROM meeting_discord_respondent WHERE meeting_id=? AND owner_id=?` が行を返せば、`{ current: identity, identities: [identity], userId: null, groups: [], discord: { displayName } }` を返して終了。
2. `principal = bookingPrincipal(c)`:
   - `isDirect = pathname.startsWith('/api/meetings') && x-glab-booking-context が空`。
   - `identity = isDirect ? meetingAuth : (文脈 auth ?? readIdentity(c))`。`readIdentity` は直接経路なら `meetingAuth ?? null`、それ以外は `Authorization: Bearer <token>` または Cookie `cernere_token` (decodeURIComponent) の PASETO v4.public を検証 (失敗は null)。
   - `groups = verifyBookingContext(x-glab-booking-context, GLAB_AEDILIS_CONTEXT_SECRET, userId, method, pathname + search, 本文テキスト)` (ヘッダが空なら `[]`、不正なら `Error('Invalid booking context')` → 503)。
   - `{ userId: identity?.userId ?? null, groups, source: ヘッダあり ? 'glab' : null }`。
3. `auth = isDirect ? meetingAuth : (meetingAuth ?? 文脈 auth ?? readIdentity(c))`。
4. `userId = auth?.projectKey === 'aedilis' ? auth.userId : (principal.source === 'glab' ? principal.userId : null)`。
5. `identities = userId ? SELECT id, user_id, notify FROM meeting_identity WHERE user_id = ? ORDER BY created_at : []`。
6. Cookie `aedilis_meeting_device` を `deviceIdentity` (meetingId 無し) で検証し、`user_id` が NULL でまだ含まれていなければ末尾に追加。
7. `{ identities, current: identities[0] ?? null, userId, groups: principal.groups }`。

帰結 (C++ で落としやすい点):
- 直接 `/api/meetings` 経路では `groups` は常に `[]`。`internal` 公開の会議は直接経路では所有者しか読めない。
- 直接経路に `x-glab-booking-context` + Cernere PASETO を付けた要求 (**旧 GLAB 署名経路 P**) は今も到達可能で、`userId` は PASETO の `sub`、`groups` は署名の中身になる。C++ は段階 3 の PASETO 部品でこれを再現するか、廃止を明示決定する (§10 リスク)。
- `owns(actor, owner) = actor.identities.some(i => i.id === owner)`。

`ensureActor(db, c, actor, secure)`: `actor.current` があればそのまま返す。無ければ `id = randomUUID()`、`INSERT INTO meeting_identity(id,user_id,created_at) VALUES(?,?,?)` (`user_id = actor.userId`、notify は既定 0)、`actor.userId` が null なら端末 Cookie を発行 (§5.2: name `aedilis_meeting_device`, path `/api/meetings`, lifetime `180 * 86400` 秒)。返す actor は `current` = 新 identity、`identities` の末尾に追加。

### 2.6 経路ごとの詳細

以下「→」は評価順。DB 文は §3 の番号で参照する。

#### 1. `GET /api/meetings/config`
- 入力なし。M3 免除なので旧資格情報があっても 401 にならない。
- `200` `{"publicUrl":<origin>,"googleClientId":<AEDILIS_GOOGLE_CLIENT_ID trim または "">,"discordEnabled":<discordToken が非 null>,"cernereUrl":<cernerePublicUrl>,"cernereClientId":<CERNERE_PROJECT_CLIENT_ID trim または "">}`。
- `cernereUrl` は `CERNERE_BASE_URL` ではなく `AEDILIS_CERNERE_PUBLIC_URL` (未設定なら `settings.cernerePublicUrl` = `""`)。secret は返さない。

#### 2. `GET /api/meetings/facilities`
- facility source 未設定 → `503` `施設一覧が設定されていません` (本番は常に設定)。
- `200` `{"items":[{"id":..,"name":..}, ...]}` — `FacilitySource.listFacilities()` の順序のまま id と name だけ。場所・設備・予約は出さない。

#### 3. `POST /api/meetings/session`
- 本文は読まない (M2 の JSON Content-Type 必須。scoped では本文を digest に使う)。
- → `actor = ensureActor(actorFor(c))` → `200` `{"linked":!!actor.userId,"notifications":actor.identities.some(i => i.notify === 1)}`。
- ゲストで identity が無ければ identity 作成 + `Set-Cookie: aedilis_meeting_device=<uuid>.<secret>; Max-Age=15552000; Path=/api/meetings; HttpOnly[; Secure]; SameSite=Lax` (`Secure` は `AEDILIS_PUBLIC_URL` が `https:` のときだけ)。
- ログイン済みで登録 identity が無く未リンク端末 Cookie を持つ場合、`current` は端末 identity なので新規作成しない (`linked` は userId の有無を表すだけ)。

#### 4. `POST /api/meetings/session/login/start`
- → sessions 未設定 or `AEDILIS_PUBLIC_URL` が https でない → `503` `HTTPSとCernereログイン設定を確認してください`。
- → 既存 Cookie `__Host-aedilis_login_nonce` の試行を取消、期限切れ掃除、試行数 `>= 10000` → `429` `時間をおいてログインしてください`。
- `nonce = base64url(32 乱数バイト)` (43 文字)、期限 300 秒。`Set-Cookie: __Host-aedilis_login_nonce=<nonce>; Max-Age=300; Path=/; HttpOnly; Secure; SameSite=Strict`、`200` `{"nonce":"<nonce>"}`。
- `directSession` なので GLAB の Origin 免除は無い (Origin 不一致は 403)。

#### 5. `POST /api/meetings/session/login/complete`
- 評価順: sessions/https 検査 (503) → 本文 `object(json)`。
- 本文: `{ nonce: string, code: string, verifier: string }`。Cookie nonce が無い / `input.nonce !== cookie` / code・verifier が文字列でない → `403` `ログインをやり直してください`。
- 既存 session Cookie を logout (遠隔 revoke) → `completeLogin` (verifier `/^[A-Za-z0-9._~-]{43,128}$/`、code 1〜2048 文字、試行が未使用・未取消・期限内でなければ 403 `ログインをやり直してください`。交換後に取消済みなら `401 ログインが中断されました`、bind 結果不正なら `401 ログインが失効しました`、session 数 `>= 10000` なら `429 時間をおいてログインしてください`、遠隔障害は 503)。
- 成功: `Set-Cookie: __Host-aedilis_login_nonce=; Max-Age=0; Path=/; HttpOnly; Secure; SameSite=Strict` → `Set-Cookie: __Host-aedilis_meeting_session=<43 文字 opaque>; Max-Age=<max(1, floor((expiresAt - now)/1000))>; Path=/; HttpOnly; Secure; SameSite=Strict` (この順)、`200` `{"ok":true}`。Domain 属性なし。

#### 6. `POST /api/meetings/session/link`
- 本文は読まない。→ `actor = actorFor` → `actor.userId` が null → `401` `Cernereへのログインが必要です`。
- 端末 Cookie が有効 (§5.2、meetingId 無しで検証) なら transaction 内で: `device.user_id` が非 null かつ `!== actor.userId` → `409` `別のアカウントに登録済みです`。それ以外は SQL L1・L2。
- 常に `Set-Cookie: aedilis_meeting_device=; Max-Age=0; Path=/api/meetings; HttpOnly[; Secure]; SameSite=Lax`、`200` `{"ok":true}`。

#### 7. `POST /api/meetings/session/logout`
- sessions/https 検査 (503) → `Set-Cookie` で session と nonce の両 Cookie を `Max-Age=0; Path=/; HttpOnly; Secure; SameSite=Strict` で削除 (session → nonce の順) → ローカル session・試行を失効させてから遠隔 revoke。revoke 失敗は 503 (削除 Cookie は応答に残る)。成功 `200` `{"ok":true}`。

#### 8. `POST /api/meetings/session/notifications`
- 評価順: `actorFor` → `object(json)` → `userId` が null → `401` `Cernereにログインしてください` → `typeof input.enabled !== 'boolean'` → `400` `通知設定が不正です`。
- `enabled === true` のとき: `discordToken` 無し → `503` `Discord通知は管理者による設定待ちです` → `discordIdentity(client, userId)` (§4.1: 失敗 `503 CernereのDiscord連携権限を確認できません`、`discord_id` が `/^\d{10,25}$/` でなければ `409 CernereでDiscordアカウントを連携してください`)。
- SQL N1 (`notify = enabled ? 1 : 0`)。`200` `{"ok":true}`。

#### 9. `GET /api/meetings/session/notifications`
- `userId` null → 401 `Cernereにログインしてください`。SQL N2 → `200` `{"items":[{"id","event","status","attempts","error"}...]}` (最大 20、`error` は null 可)。

#### 10. `POST /api/meetings/session/notifications/retry`
- 本文は読まない。`userId` null → 401 → `discordToken` 無し → 503 `Discord通知は管理者による設定待ちです` → `discordIdentity` (503/409) → SQL N3 (`due_at = now`) → `200` `{"ok":true}`。

#### 11. `GET /api/meetings/mine`
- `actor = actorFor`。結果は `Map<id,row>` (挿入順、同じ id は最初の位置で値だけ上書き)。
- `actor.identities` の順に: SQL R7 (`identity.id` を 2 回束縛) → 各行で `repo.get(row.id)` (SQL R1) → `canReadBooking(readAudience('meeting', id), {userId, groups}, owns(actor, booking.owner_id))` が真なら `map.set(row.id, row)`。
- `200` `{"items":[{"id","title","state","updated_at"}...]}` (キー名 `updated_at` はスネークケースのまま、数値)。identity が無いゲストは `{"items":[]}`。

#### 12. `GET /api/meetings`
- `actor = actorFor` → SQL R8 (最大 200 件、`updated_at DESC`) → 各行:
  - `!owns(actor, row.owner_id)` かつ SQL A3 (`booking_audience` の行) が無い → 除外 (公開範囲未設定の旧会議は所有者だけに一覧表示)。
  - `canReadBooking(...)` が偽 → 除外。
  - `repo.view(row.id, actor)` (§3 R-view) を配列に追加。
- `200` `{"items":[<会議ビュー>...]}`。

#### 13. `POST /api/meetings`
評価順:
1. `body = object(json)`。
2. `input = validateFacilities(meetingInput(body), facilities, db)` (§7.1, §7.6)。**施設付き会場は、この時点で `facility_cache` を upsert する** (認証確認より前。ゲスト経路では独立 commit)。
3. `actor = actorFor` → `requireRegisteredOrganizer` (`userId` null → `401` `会議の作成にはCernereへの登録・ログインが必要です`)。
4. `actor = ensureActor(...)`。
5. `audience = parseAudience(body, { userId, groups })`。どんな例外も `403` `公開範囲と所属を確認してください`。
6. `guestResponses = resolveGuestResponses(input.guestResponses, audience.visibility)` (§7.2。`true` かつ非 public → `400` `ログインなしの回答は、公開範囲が「URLを知っている人」の会議だけ受け付けられます`)。
7. transaction { SQL M1 (`repo.create`。`actor.current` 無し → `401` `ブラウザのCookieを有効にしてください`) → SQL A2 (`saveAudience('meeting', id, audience)`) }。
- `201` `{"id":"<uuid v4 小文字>"}`。
- 本文の余分なキー (例 `ownerUserId`) は無視する。所有者は常に `actor.current.id`。

本文フィールド:

| キー | 型 | 規則 |
|---|---|---|
| `title` | string | trim 後非空、UTF-16 長 ≤ 150 |
| `description` | string | 必須 (空文字可)、≤ 3000 |
| `organizerName` | string | trim 後非空、≤ 80 |
| `onlineAllowed` | boolean 省略可 | 省略時 false。null・非 boolean は 400 `オンライン参加可否を確認してください` |
| `guestResponses` | boolean 省略可 | null・非 boolean は 400 `ログインなし回答の設定を確認してください`。作成時省略 = false |
| `slots` | array 1〜100 | §7.1 |
| `venues` | array 0〜30 | §7.1 |
| `visibility` | `"public"`/`"internal"`/`"private"` 省略可 | 省略 = `public`。§7.5 |
| `group` | `{kind,id}` / null 省略可 | §7.5。直接経路では groups が空なので指定すると 403 |

#### 14. `POST /api/meetings/:id/discord-handoff` (定義は discord-handoff.ts)
- M4 を通らない。→ `requireGuestMeeting` (会議なし 404 `会議が見つかりません`、`state !== 'open'` or `guest_responses !== 1` or 公開範囲 ≠ public → `403` `この予定ではDiscordからの回答を受け付けていません`) → `object(json)` → `code` が `/^[A-Za-z0-9_-]{43}$/` でない → `400` `Discordの回答ボタンから新しいリンクを取得してください` → handoff 設定なし → `503` `Discord本人確認は設定待ちです` → Concordia 呼び出し (§4.3) → 再度 `requireGuestMeeting` → Discord 回答者 identity を確立し `Set-Cookie: aedilis_discord_respondent=<uuid>.<secret>; Max-Age=43200; Path=/api/meetings/<id>; HttpOnly[; Secure]; SameSite=Lax` → `200` `{"linked":true,"displayName":"<表示名>"}`。

#### 15. `DELETE /api/meetings/:id/discord-session` (定義は discord-handoff.ts)
- 本文は読まない。Cookie `aedilis_discord_respondent` がその会議用に有効なら `DELETE FROM meeting_device WHERE id=?` (Cookie の `.` 前)。常に `Set-Cookie: aedilis_discord_respondent=; Max-Age=0; Path=/api/meetings/<id>; HttpOnly[; Secure]; SameSite=Lax`、`200` `{"ok":true}`。

#### 16. `GET /api/meetings/:id`
- M4 → `repo.view(id, actorFor)` → `200` 会議ビュー (§3 R-view)。

#### 17. `PATCH /api/meetings/:id`
評価順:
1. `body = object(json)`、`actor = actorFor`。
2. `input = validateFacilities(meetingInput(body), facilities, db)` (施設 upsert を含む)。
3. `audience = parseAudience(body, {userId, groups}, readAudience('meeting', id))` 失敗 → `403` `公開範囲と所属を確認してください`。省略時は現在の公開範囲・グループを維持。
4. `guestResponses = resolveGuestResponses(input.guestResponses, audience.visibility, repo.get(id).guest_responses === 1)`。
5. transaction { `revision(body.revision)` (`400` `版番号が不正です`) → `repo.update` (§3 U) → SQL A2 }。
- `200` `{"ok":true}`。主催者の登録ユーザー要件は無い (所有者確認だけ。端末所有の旧会議は端末で編集可)。
- 本文フィールドは 13 と同じ + `revision` (正の安全整数)。

#### 18. `POST /api/meetings/:id/glab-event/finalize` (定義は glab-handoff.ts)
- M4 → M5 → `object(json)` → `text(body.slotId, 64, true)` → `revision(body.revision)` → `actorFor` → `finalizeForGlab` (transaction。所有者でない 403 `この端末・アカウントには編集権限がありません`、`userId` 無し 401 `ログインしてください`、中止済み 409 `中止済みの会議です`、既存 snapshot の slot 不一致 409 `別の日程でGLABの予定に確定済みです`、非 public 400 `GLABの予定へ確定する調査は公開範囲をPublicにしてください`、版不一致 409 `別の端末で変更されました。再読込してください` (repository.ts `requireRevision`)、確定スロット不明 409 `確定した候補が見つかりません`、施設予約なし 409 `施設予約が確認できません`)。
- `200` `{"meetingId","title","description","createdBy","slot":{"startAt","endAt","id","venue"},"facilityId","reservationId"}` (既存 snapshot があればその JSON を再返却 = 冪等)。

#### 19. `POST /api/meetings/:id/glab-event/cancel` (定義は glab-handoff.ts)
- M4 → M5 → transaction { 所有者確認 403 → snapshot 無し → `409` `GLABへの引き継ぎがありません` → 未中止なら `repo.cancel(id, row.revision, actor, fromGlab = true)` } → `200` `{"ok":true}`。

#### 20. `POST /api/meetings/:id/finalize`
- 評価順: M4 → `body = object(json)` → `slotId = text(body.slotId, 64, true)` → `revision(body.revision)` → `actorFor` → `repo.finalize` (§3 F) → `200` `{"ok":true}`。

#### 21. `DELETE /api/meetings/:id`
- 本文 JSON 必須 `{ "revision": n }`。→ `object(json)` → `revision` → `actorFor` → `repo.cancel(id, rev, actor)` (§3 C) → `200` `{"ok":true}`。

#### 22. `POST /api/meetings/:id/responses`
評価順:
1. `body = object(json)`、`row = repo.get(id)` (SQL R1、transaction 外)。
2. `actor = actorFor`。`actor.userId` があれば `ensureActor` (identity が無ければ作成。ゲストには作らない → ゲストは事前に `POST /session` で端末 Cookie が必要)。
3. `input = responseInput(body, JSON.parse(row.slots_json))` (§7.1)。
4. `meetingRevision = revision(body.meetingRevision)`。
5. `repo.saveResponse(id, input, null, null, meetingRevision, actor)` (§3 S)。
- `201` `{"ok":true}`。

本文: `name` (trim 後非空 ≤ 80)、`comment` (必須 ≤ 2000)、`topic` (必須 ≤ 2000)、`answers` (object、全候補に `"yes"|"maybe"|"no"`)、`defaultOnline` (boolean 省略可)、`online` (object 省略可、候補 id → boolean)、`meetingRevision` (正の安全整数)。

#### 23. `PATCH /api/meetings/:id/responses/:responseId`
- `body = object(json)` → `row = repo.get(id)` → `responseInput(body, slots)` → `revision(body.revision)` → `revision(body.meetingRevision)` → `actorFor` (ensureActor しない) → `repo.saveResponse(id, input, responseId, rev, meetingRev, actor)` → `200` `{"ok":true}`。

#### 24. `DELETE /api/meetings/:id/responses/:responseId`
- `body = object(json)` → `revision(body.revision)` → `actorFor` → `repo.deleteResponse` (§3 D) → `200` `{"ok":true}`。会議の状態・会議版は見ない (確定・中止後も自分の回答は削除できる)。

### 2.7 会議ページ (`pages.ts`、`/` にマウント)

`uuid = /^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$/i`。

ヘッダ middleware: パス `/meetings`, `/meetings/`, `/meetings.html`, `/meeting/*`, `/meetings.js`, `/meetings.css`, `/meetings-controls.css` に一致する全メソッドの要求に `Referrer-Policy: no-referrer`, `X-Frame-Options: DENY`, `X-Content-Type-Options: nosniff`, `Cache-Control: no-store` を設定して次へ (404 テキストやリダイレクトにも付く)。`/meetings.js` などの本体は後段の `serveStatic({ root: './public' })` が返す。

| メソッド | パス | 条件 | 応答 |
|---|---|---|---|
| GET | `/meeting/:id` | id が uuid | `./public/meetings.html` を静的配信 (`200`, `Content-Type: text/html; charset=utf-8`, `Content-Length`, `Last-Modified`、Range 対応。ファイルが無ければ後段へ) |
| GET | `/meeting/:id` | それ以外 | `404` `Content-Type: text/plain; charset=UTF-8` 本文 `会議URLが不正です` |
| GET | `/meeting/:id/` | id が uuid | `308` `Location: /meeting/<id>` (大文字小文字はそのまま)、本文なし |
| GET | `/meeting/:id/` | それ以外 | `404` text `会議URLが不正です` |
| GET | `/meetings` | クエリ `meeting` が非空 | uuid なら `308` `Location: /meeting/<値>`、でなければ `404` text `会議URLが不正です` |
| GET | `/meetings` | `meeting` が無い/空 | `meetings.html` を静的配信 |
| GET | `/meetings.html` | `meeting` が非空で非 uuid | `404` text `会議URLが不正です` |
| GET | `/meetings.html` | それ以外 | `308` `Location: /meeting/<id>` (id あり) または `/meetings` |
| GET | `/meetings/` | 同上 | 同上 |
| GET | `/meetings.js`, `/meetings.css`, `/meetings-controls.css` | — | ヘッダ付与のみ。本体は静的配信 |

- クエリ値は Hono の `c.req.query('meeting')` (最初の値、`+` を空白、percent-decode)。
- HEAD は Hono が GET handler を実行し本文を捨てる。
- `meetings.html` の内容 (例: `response-default-online`、`/meetings.js?v=20260924-calendar-2`) は静的資産で、C++ はバイトを変えずに配信する。

---

## 3. 永続化

### 3.1 トランザクションと排他 (PostgreSQL、`persistence/postgres.ts` の現行挙動)

- プール: `max 4`, `connectionTimeoutMillis 5000`, `idleTimeoutMillis 30000`, `statement_timeout 10000`, `application_name 'aedilis'`。int8 (oid 20) は `Number` に変換し、安全整数を超えたら例外 (→ 503)。
- プロセス内では全 DB 操作が 1 本の待ち行列で直列化される (transaction 外の読取も、他要求の transaction が終わるまで待つ)。
- **最上位 transaction**: `BEGIN` → `SELECT pg_advisory_xact_lock(17502, 2)` → 処理 → `COMMIT` (失敗時 `ROLLBACK`)。読取だけの `view()` も最上位なら advisory lock を取る。
- transaction 内の各文は `SAVEPOINT aedilis_statement_<n>` で囲み、失敗時は `ROLLBACK TO SAVEPOINT` して例外を上げる。入れ子 `transaction()` は `SAVEPOINT aedilis_nested_<n>`。本エリアには「内側の DB 失敗を捕まえて外側を続行する」箇所が無いので、C++ は**入れ子を平坦化してよい** (内側の失敗 = 最上位の rollback)。
- transaction 外の書き込み (`prepare(...).run()`) は、1 文ごとに独立した最上位 transaction (advisory lock 付き) で commit される。transaction 外の読取は transaction も lock も無し。
- DB 例外は詳細を捨て `Error('Database operation failed')` (code `SQLITE_CONSTRAINT_UNIQUE` 等に写像) → 本エリアでは常に 503。
- scoped session (§2.1 M3) のある要求は **handler 全体が 1 つの最上位 transaction** (ACL 再確認を含む)。ゲスト・旧 GLAB 署名経路では repository の各 `transaction()` と、その外の単発書き込み (`ensureActor` の INSERT、`facility_cache` upsert、端末 Cookie の INSERT) が別々に commit される。C++ はこの境界を保つ (部分 commit も現行どおり)。
- 外部呼び出しを transaction 内で待つ箇所: scoped 要求の 8・10 (`discordIdentity`、Cernere WS 最大 10 秒) は advisory lock とプロセス内待ち行列を保持したまま待つ。

### 3.2 SQL 一覧 (逐語。`?` は PostgreSQL では `$1..$n` に順番で置換)

行為者解決 (identity.ts / device-identity.ts / discord-respondent.ts、全経路が使う):

| # | SQL |
|---|---|
| I1 | `SELECT id, user_id, notify FROM meeting_identity WHERE user_id = ? ORDER BY created_at` |
| I2 | `INSERT INTO meeting_identity(id,user_id,created_at) VALUES(?,?,?)` |
| I3 | `SELECT owner_id,salt,digest FROM meeting_device WHERE id=? AND expires_at>?` |
| I4 | `SELECT meeting_id FROM meeting_discord_respondent WHERE owner_id=?` |
| I5 | `SELECT id,user_id,notify FROM meeting_identity WHERE id=?` |
| I6 | `DELETE FROM meeting_device WHERE expires_at<=?` |
| I7 | `INSERT INTO meeting_device(id,owner_id,salt,digest,expires_at) VALUES(?,?,?,?,?)` |
| I8 | `SELECT display_name FROM meeting_discord_respondent WHERE meeting_id=? AND owner_id=?` |
| L1 | `UPDATE meeting_identity SET user_id = ? WHERE id = ?` |
| L2 | `DELETE FROM meeting_device WHERE owner_id = ?` |

通知設定 (routes.ts):

| # | SQL |
|---|---|
| N1 | `UPDATE meeting_identity SET notify=? WHERE user_id=?` |
| N2 | `SELECT o.id,o.event,o.status,o.attempts,o.last_error AS error FROM meeting_outbox o`<br>`      JOIN meeting_identity i ON i.id=o.recipient_id WHERE i.user_id=? ORDER BY o.created_at DESC LIMIT 20` |
| N3 | `UPDATE meeting_outbox SET status='pending',attempts=0,due_at=?,last_error=NULL WHERE status='failed'`<br>`      AND recipient_id IN (SELECT id FROM meeting_identity WHERE user_id=? AND notify=1)` |

会議 (routes.ts / repository.ts):

| # | SQL | 使用箇所 |
|---|---|---|
| R1 | `SELECT * FROM meeting_poll WHERE id = ?` | `get` (無ければ 404 `会議が見つかりません`) |
| R2 | `SELECT * FROM meeting_response WHERE meeting_id = ? ORDER BY id` | `responses` (PostgreSQL。SQLite は `ORDER BY rowid`。`SPEC-PG-MEETING-RESPONSE-ORDERING`) |
| R3 | `SELECT * FROM meeting_response WHERE id=? AND meeting_id=?` | `response` (無ければ 404 `回答が見つかりません`) |
| R4 | `SELECT user_id FROM meeting_identity WHERE id=? AND notify=1` | `enqueue` |
| R5 | `SELECT snapshot_json FROM meeting_glab_handoff WHERE meeting_id=?` | `glabHandoff` / `requireLocalMeeting` |
| R6 | `SELECT owner_id FROM meeting_response WHERE id=? AND meeting_id=?` | M3 の ACL |
| R7 | `SELECT DISTINCT p.id,p.title,p.state,p.updated_at FROM meeting_poll p`<br>`        LEFT JOIN meeting_response r ON r.meeting_id=p.id WHERE p.owner_id=? OR r.owner_id=? ORDER BY p.updated_at DESC LIMIT 100` | `/mine` |
| R8 | `SELECT id,owner_id FROM meeting_poll ORDER BY updated_at DESC LIMIT 200` | `GET /` |
| M1 | `INSERT INTO meeting_poll(id,owner_id,title,description,organizer_name,online_allowed,guest_responses,slots_json,venues_json,created_at,updated_at)`<br>`      VALUES(?,?,?,?,?,?,?,?,?,?,?)` | `create` |
| M2 | `UPDATE meeting_response SET answers_json = ?, online_json = ?, revision = revision + 1 WHERE id = ?` | `update` |
| M3 | `UPDATE meeting_poll SET title=?,description=?,organizer_name=?,online_allowed=?,guest_responses=?,slots_json=?,venues_json=?,state='open',selected_slot=NULL,revision=revision+1,updated_at=? WHERE id=?` | `update` |
| M4 | `UPDATE meeting_poll SET state='finalized',selected_slot=?,revision=revision+1,updated_at=? WHERE id=?` | `finalize` |
| M5 | `UPDATE meeting_poll SET state='cancelled',selected_slot=NULL,revision=revision+1,updated_at=? WHERE id=?` | `cancel` |
| M6 | `UPDATE meeting_response SET name=?,comment=?,topic=?,answers_json=?,default_online=?,online_json=?,revision=revision+1 WHERE id=?` | `saveResponse` (編集) |
| M7 | `INSERT INTO meeting_response(id,meeting_id,owner_id,name,comment,topic,answers_json,default_online,online_json) VALUES(?,?,?,?,?,?,?,?,?)` | `saveResponse` (新規) |
| M8 | `DELETE FROM meeting_response WHERE id=?` | `deleteResponse` |
| M9 | `INSERT INTO meeting_outbox(id,meeting_id,recipient_id,event,due_at,created_at) VALUES(?,?,?,?,?,?)` | `enqueue` |

公開範囲 (booking-access/policy.ts):

| # | SQL |
|---|---|
| A1 | `SELECT * FROM booking_audience WHERE resource_type=? AND resource_id=?` (行なし = `{visibility:'public', group:null}`) |
| A2 | `INSERT INTO booking_audience(resource_type,resource_id,visibility,group_kind,group_id,group_name)`<br>`    VALUES(?,?,?,?,?,?) ON CONFLICT(resource_type,resource_id) DO UPDATE SET`<br>`    visibility=excluded.visibility,group_kind=excluded.group_kind,group_id=excluded.group_id,group_name=excluded.group_name` |
| A3 | `SELECT 1 FROM booking_audience WHERE resource_type=? AND resource_id=?` (`GET /` の旧会議判定) |

施設 (facilities.ts / facility-reservation.ts / db.ts):

| # | SQL |
|---|---|
| F1 | `SELECT reservation_id FROM meeting_facility_reservation WHERE meeting_id=?` |
| F2 | `INSERT INTO meeting_facility_reservation(meeting_id,reservation_id) VALUES(?,?)`<br>`    ON CONFLICT(meeting_id) DO UPDATE SET reservation_id=excluded.reservation_id` |
| F3 | `INSERT INTO facility_cache`<br>`       (facility_id, display_name, source, allow_overlap, raw_json, fetched_at)`<br>`     VALUES (?, ?, ?, ?, ?, ?)`<br>`     ON CONFLICT(facility_id) DO UPDATE SET`<br>`       display_name  = excluded.display_name,`<br>`       source        = excluded.source,`<br>`       raw_json      = excluded.raw_json,`<br>`       fetched_at    = excluded.fetched_at` (`allow_overlap` は初回 INSERT だけ。以後は管理者トグルが権威) |
| F4 | `SELECT * FROM facility_cache WHERE facility_id = ?` |
| F5 | `SELECT * FROM reservation`<br>`       WHERE facility_id = ?`<br>`         AND state != 'cancelled'`<br>`         AND start_at < ?`<br>`         AND end_at > ?`<br>`         AND id != ?`<br>`       ORDER BY start_at` (束縛順: facilityId, endAt, startAt, excludeId ?? '') |
| F6 | `INSERT INTO reservation`<br>`       (id, facility_id, owner_user_id, start_at, end_at, purpose, state,`<br>`        created_at, updated_at)`<br>`     VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)` |
| F7 | `SELECT * FROM reservation WHERE id = ?` |
| F8 | `UPDATE reservation SET state = 'cancelled', updated_at = ? WHERE id = ?` |

### 3.3 リポジトリの手順 (C++ の adapter が守る順序)

時刻 `now` はすべて `Date.now()` (UNIX ミリ秒、int8)。ID はすべて `randomUUID()` (UUID v4 小文字)。

**create (M)**: `actor.current` 無し → 401 `ブラウザのCookieを有効にしてください`。M1 を `(uuid, actor.current.id, title, description, organizerName, onlineAllowed?1:0, (guestResponses ?? false)?1:0, JSON(slots), JSON(venues), now, now)`。`state`='open'・`revision`=1・`selected_slot`=NULL は既定値。

**update (U)** — transaction:
1. R5 があれば `409` `GLABの予定に引き継いだ会議です。中止はGLABの予定から行ってください`。
2. R1 (404) → 所有者でない `403` `この端末・アカウントには編集権限がありません` → `row.revision !== expected` `409` `別の端末で変更されました。再読込してください` → `state === 'cancelled'` `409` `中止済みの会議です`。
3. `unchanged` = 新 slots のうち、旧 slots (保存値) に `id`・`startAt`・`endAt`・`venue` が全て文字列一致するものの id 集合。
4. R2 の全回答について: `answers_json` と `online_json` を `unchanged` に含まれるキーだけに絞り (キー順は JS のオブジェクト順、§7.7)、M2 で保存。**変更が無い回答も revision が +1 される**。
5. `releaseMeetingFacility` (§3.4)。
6. M3: `guest_responses = (input.guestResponses ?? row.guest_responses === 1) ? 1 : 0`。確定済みでも `state='open'`・`selected_slot=NULL` に戻す。
7. `enqueue(id, 'meeting_changed', R2 の owner_id 列, actor)`。

**finalize (F)** — transaction:
1. R5 → 409 (上と同文)。R1 → 所有者 403 → 版 409 → 中止済み 409。
2. `slot = slots.find(s => s.id === slotId)`、無ければ `400` `候補を選択してください`。
3. `venue = venues.find(v => v.name === slot.venue)`。`venue.busy` のいずれか `b` が `b.startAt < slot.endAt && b.endAt > slot.startAt` (**ISO 文字列のバイト比較**) なら `409` `その会場は予定が重複しています`。
4. `reserveMeetingFacility` (§3.4)。
5. M4 (`selected_slot = slotId`)。確定済み会議の再確定も許す。
6. `enqueue(id, 'meeting_finalized', R2 の owner_id 列, actor)`。

**cancel (C)** — transaction: `fromGlab` でなければ R5 → 409。R1 → 所有者 403 → 版 409 → 中止済み 409 → `releaseMeetingFacility` → M5 → `enqueue(id, 'meeting_cancelled', ...)`。

**saveResponse (S)** — transaction:
1. R1 (404) → `meeting.revision !== meetingRevision` 409 `別の端末で変更されました。再読込してください` → `state !== 'open'` `409` `この会議の回答受付は終了しています` → `requireResponder(guest_responses === 1, actor)` (`401` `この会議に回答するにはCernereへのログインが必要です`) → `actor.current` 無し `401` `Cookieを有効にしてください`。
2. 編集 (`responseId` あり): R3 (404 `回答が見つかりません`) → 所有者 403 → `row.revision !== (expected ?? 0)` 409 → M6 (`default_online = (defaultOnline ?? false)?1:0`, `online_json = JSON(online ?? {})`)。
3. 新規: R2 に `owns(actor, r.owner_id)` が 1 件でもあれば `409` `回答済みです。自分の回答を編集してください` → R2 の件数 `>= 500` なら `409` `参加者の上限に達しました` → M7 (`owner_id = actor.current.id`)。
4. `enqueue(id, responseId ? 'response_changed' : 'response_added', [meeting.owner_id], actor)`。

**deleteResponse (D)** — transaction: R3 (404) → 所有者 403 → 版 409 → M8 → `enqueue(meetingId, 'response_deleted', [R1.owner_id], actor)`。

**enqueue(meetingId, event, owners, actor)**: `owners` を出現順で重複除去。各 `owner` について: `owns(actor, owner)` ならスキップ → R4 が行なし or `user_id` null ならスキップ → 同じ `user_id` を今回すでに積んでいればスキップ → M9 `(uuid, meetingId, owner, event, now, now)` (`status`='pending'・`attempts`=0 は既定値)。送信は outbox エリアの worker (間隔 `notificationIntervalMs` = 15000、上限 `notificationMaxAttempts` = 8)。

**requireReadable(id, actor)**: R1 (404) → `canReadBooking(A1 の結果, {userId, groups}, owns(actor, row.owner_id))` が偽なら `404` `会議が見つかりません` (存在を隠す)。

**R-view: view(id, actor)** — transaction: `requireReadable` → R1 → 次の順のキーで JSON を作る:

```
{ "visibility": <A1>, "group": null | {"kind","id","name"(group_name ?? group_id)},
  "id", "title", "description", "organizerName", "onlineAllowed": online_allowed===1,
  "guestResponses": guest_responses===1, "slots": JSON.parse(slots_json), "venues": JSON.parse(venues_json),
  "state", "selectedSlot": selected_slot (null 可), "revision", "canManage": owns(actor, owner_id),
  "glabHandoff": R5 が行あり, "discordRespondent": actor.discord ?? null,
  "responses": [ { "id", "name", "comment", "topic", "answers": JSON.parse(answers_json),
                   "defaultOnline": default_online===1, "online": JSON.parse(online_json),
                   "revision", "canEdit": owns(actor, r.owner_id) } ... (R2 の順) ] }
```
`owner_id`・Cernere の `user_id`・Discord の利用者 ID は出さない。保存 JSON の再出力は JS の `JSON.parse` → `JSON.stringify` を通るため、キー順・エスケープは §7.7 の規則で正規化される。

### 3.4 施設予約の連動

**linkedReservation(meetingId)**: F1 の `reservation_id` または null。

**releaseMeetingFacility(meetingId)**: `id = linkedReservation`。`id` があり F7 の `state !== 'cancelled'` (行が無い場合も含む) なら `cancelReservation(id)` = F7 → 行がありかつ未取消なら F8 `(now, id)` → F7。リンク行 (`meeting_facility_reservation`) は消さない。

**reserveMeetingFacility(meeting, slot, actor)** (finalize の transaction 内):
1. `venue = venues.find(v => v.name === slot.venue)`。`venue?.facilityId` が無ければ release して終了。
2. `actor.userId` null → `401` `施設の予約にはログインしてください`。
3. F4 が無ければ `409` `施設一覧を更新して会場を選び直してください`。
4. `startAt = floor(Date.parse(slot.startAt) / 60000) * 60000`、`endAt` も同様 (負値は -∞ 方向へ切り捨て)。`startAt >= endAt` → `400` `予約は1分以上にしてください`。
5. `previous = linkedReservation`。`facility.allow_overlap` が 0 で F5 `(facilityId, endAt, startAt, previous ?? '')` が 1 件以上 → `409` `その施設は既に予約されています`。
6. release → F6 `(uuid, facilityId, actor.userId, startAt, endAt, purpose = meeting.title, 'confirmed', now, now)` → F7 → A2 で予約に会議の公開範囲を複写 (`saveAudience('reservation', reservation.id, readAudience('meeting', meeting.id))`。会議に行が無ければ public の行を新たに作る) → F2。

**validateFacilities(input, source, db)** (§7.6): 施設 id 付き会場ごとに `source.getFacility(id)`、名前不一致・不明・source 無し → `400` `施設が変更されています。施設一覧を再読込して選び直してください`。一致すれば F3 `(facility.id, facility.name, source.sourceName ?? 'meeting', facility.allowOverlap === true ? 1 : 0, JSON.stringify(facility), now)`。`raw_json` は `LocalFacilitySource` の値なら `{"id","name","location"?,"capacity"?,"equipment"?,"allowOverlap"}` の順 (undefined のキーは出ない、`allowOverlap` は常に boolean)。

### 3.5 冪等性・重複

- 会議作成に冪等キーは無い (同一本文でも毎回新規)。
- 楽観的排他: 会議 `revision` と回答 `revision` (いずれも 1 始まり、更新ごとに +1)。不一致は 409。
- 1 会議 1 owner 1 回答 (アプリ検査 409 + 一意制約 `UNIQUE(meeting_id, owner_id)`。advisory lock で直列化されるため制約違反は通常起きず、起きれば 503)。
- 回答者上限 500 (409)。
- outbox は 1 回の enqueue 内で同一 `user_id` を 1 件に絞る。
- `meeting_facility_reservation` と `booking_audience` は upsert。`facility_cache` は upsert (allow_overlap 除外)。
- GLAB 引き継ぎ snapshot は 1 会議 1 行 (glab エリア)。

### 3.6 スキーマ (本エリア所有の DDL)

SQLite 版 (`migrateMeetings`、逐語。PostgreSQL では呼ばれても即 return):

```sql
CREATE TABLE IF NOT EXISTS meeting_identity (
  id TEXT PRIMARY KEY, user_id TEXT, notify INTEGER NOT NULL DEFAULT 0,
  created_at INTEGER NOT NULL
);
CREATE INDEX IF NOT EXISTS meeting_identity_user ON meeting_identity(user_id);
CREATE TABLE IF NOT EXISTS meeting_device (
  id TEXT PRIMARY KEY, owner_id TEXT NOT NULL REFERENCES meeting_identity(id),
  salt TEXT NOT NULL, digest TEXT NOT NULL, expires_at INTEGER NOT NULL
);
CREATE TABLE IF NOT EXISTS meeting_poll (
  id TEXT PRIMARY KEY, owner_id TEXT NOT NULL REFERENCES meeting_identity(id),
  title TEXT NOT NULL, description TEXT NOT NULL, organizer_name TEXT NOT NULL,
  slots_json TEXT NOT NULL, venues_json TEXT NOT NULL,
  state TEXT NOT NULL DEFAULT 'open', selected_slot TEXT,
  revision INTEGER NOT NULL DEFAULT 1, created_at INTEGER NOT NULL, updated_at INTEGER NOT NULL
);
CREATE INDEX IF NOT EXISTS meeting_poll_owner ON meeting_poll(owner_id);
CREATE TABLE IF NOT EXISTS meeting_response (
  id TEXT PRIMARY KEY, meeting_id TEXT NOT NULL REFERENCES meeting_poll(id) ON DELETE CASCADE,
  owner_id TEXT NOT NULL REFERENCES meeting_identity(id), name TEXT NOT NULL,
  comment TEXT NOT NULL, topic TEXT NOT NULL, answers_json TEXT NOT NULL,
  revision INTEGER NOT NULL DEFAULT 1, UNIQUE(meeting_id, owner_id)
);
CREATE INDEX IF NOT EXISTS meeting_response_owner ON meeting_response(owner_id);
CREATE TABLE IF NOT EXISTS meeting_outbox (
  id TEXT PRIMARY KEY, meeting_id TEXT NOT NULL REFERENCES meeting_poll(id) ON DELETE CASCADE,
  recipient_id TEXT NOT NULL REFERENCES meeting_identity(id), event TEXT NOT NULL,
  status TEXT NOT NULL DEFAULT 'pending', attempts INTEGER NOT NULL DEFAULT 0,
  due_at INTEGER NOT NULL, last_error TEXT, message_id TEXT, created_at INTEGER NOT NULL
);
CREATE INDEX IF NOT EXISTS meeting_outbox_due ON meeting_outbox(status, due_at);
```

続けて `GLAB_HANDOFF_SCHEMA` (`CREATE TABLE IF NOT EXISTS meeting_glab_handoff (meeting_id TEXT PRIMARY KEY REFERENCES meeting_poll(id), snapshot_json TEXT NOT NULL)`)、`migrateDiscordRespondents` (`meeting_discord_respondent`)、そして列が無い場合だけの ALTER:

```sql
ALTER TABLE meeting_poll ADD COLUMN online_allowed INTEGER NOT NULL DEFAULT 0 CHECK (online_allowed IN (0,1))
ALTER TABLE meeting_poll ADD COLUMN guest_responses INTEGER NOT NULL DEFAULT 1 CHECK (guest_responses IN (0,1))
ALTER TABLE meeting_response ADD COLUMN default_online INTEGER NOT NULL DEFAULT 0 CHECK (default_online IN (0,1))
ALTER TABLE meeting_response ADD COLUMN online_json TEXT NOT NULL DEFAULT '{}' CHECK (json_valid(online_json))
```
`guest_responses` の既定 1 は「この設定以前の会議はログイン無し回答を受け付けていた」互換のため。

PostgreSQL 側 (C++ はスキーマを作らない。HQ/AWS の表は `scripts/site/postgres-transfer.mjs` が SQLite から機械変換して作る):
- 型: `INTEGER` → `BIGINT` (udt `int8`)、`TEXT` → `TEXT` (`text`)。既定値・NOT NULL はそのまま。
- CHECK: `json_valid(online_json)` → `(online_json::jsonb IS NOT NULL)`、他は同文。
- 外部キー: `... ON DELETE <元の動作> ON UPDATE NO ACTION DEFERRABLE INITIALLY DEFERRED` (**違反は COMMIT 時に出る → 503**)。
- `UNIQUE(meeting_id, owner_id)` は一意索引 `meeting_response_transfer_unique_<序数>` として作られる (C++ は名前に依存しない)。通常索引は同名で複製。

C++ の起動検査 (段階 2「必須列の照合」) に固定する本エリア分の表 (`information_schema.columns` の `table_name, column_name, udt_name`):

| 表 | 列 (udt) |
|---|---|
| `meeting_identity` | `id` text, `user_id` text, `notify` int8, `created_at` int8 |
| `meeting_device` | `id` text, `owner_id` text, `salt` text, `digest` text, `expires_at` int8 |
| `meeting_poll` | `id` text, `owner_id` text, `title` text, `description` text, `organizer_name` text, `slots_json` text, `venues_json` text, `state` text, `selected_slot` text, `revision` int8, `created_at` int8, `updated_at` int8, `online_allowed` int8, `guest_responses` int8 |
| `meeting_response` | `id` text, `meeting_id` text, `owner_id` text, `name` text, `comment` text, `topic` text, `answers_json` text, `revision` int8, `default_online` int8, `online_json` text |
| `meeting_outbox` | `id` text, `meeting_id` text, `recipient_id` text, `event` text, `status` text, `attempts` int8, `due_at` int8, `last_error` text, `message_id` text, `created_at` int8 |
| `meeting_discord_respondent` (schema.ts から作成) | `meeting_id` text, `discord_user_id` text, `guild_id` text, `display_name` text, `owner_id` text |
| `meeting_glab_handoff` (schema.ts から作成) | `meeting_id` text, `snapshot_json` text |
| 参照のみ: `booking_audience` | `resource_type`, `resource_id`, `visibility`, `group_kind`, `group_id`, `group_name` (全て text) |
| 参照のみ: `meeting_facility_reservation` | `meeting_id` text, `reservation_id` text |
| 参照のみ: `facility_cache`, `reservation` | db.ts の定義 (施設エリア) |

保存値の形 (他プロセス・移行データとの互換のため不変):
- `slots_json`: `[{"startAt":"<ISO>","endAt":"<ISO>","id":"<id>","venue":"<名>"}...]` (キー順固定、ISO は `toISOString` 形式)。
- `venues_json`: `[{"name":"<名>","busy":[{"startAt","endAt"}...],"facilityId":"<id>"?}...]` (`facilityId` は指定時のみ)。
- `answers_json`: `{"<slotId>":"yes"|"maybe"|"no",...}` (候補順。ただし §7.7 の整数キー規則)。
- `online_json`: `{"<slotId>":true|false,...}` (送られたものだけ)。
- `state`: `open` / `finalized` / `cancelled`。outbox `event`: `response_added` / `response_changed` / `response_deleted` / `meeting_changed` / `meeting_finalized` / `meeting_cancelled`。

---

## 4. 外部呼び出し

本エリアの経路から発生するもの (実装は隣接エリア。C++ は同じ要求・同じ扱いにする):

### 4.1 Cernere WS `managed_project.get_identity_claims` (経路 8・10)
- 経路: `cernereProjectClient.request('managed_project', 'get_identity_claims', { userId, claims: ['discord_id'] })` = `wss://{CERNERE_BASE_URL の host}/ws/project` 上の `{ type: 'module_request', request_id, module, action, payload }`。応答待ち既定 10000 ms。再試行なし。
- 例外 (未接続・時間切れ・エラー応答) → `503` `CernereのDiscord連携権限を確認できません`。
- 応答 `discord_id` が文字列で `/^\d{10,25}$/` → 成功 (値は使わない)。それ以外 → `409` `CernereでDiscordアカウントを連携してください`。

### 4.2 Cernere Composite (M3 の scoped session、経路 4・5・7)
- `routes.ts` は `CERNERE_PROJECT_CLIENT_ID` と `..._SECRET` が両方あるとき `new CernereComposite({ cernereUrl: CERNERE_BASE_URL, projectKey: 'aedilis', clientId, clientSecret })` を作る。`CERNERE_BASE_URL` が https (または loopback http) の origin (パス `/`、資格情報・query・fragment 無し) でなければ起動時に `Cernere authority must be an HTTPS or loopback HTTP origin` で停止。
- 呼ぶ先 (全て POST、`redirect: 'error'`): `/api/auth/login` (project 資格、15 s)、`/api/auth/exchange` (15 s)、`/api/auth/service/{bind|check|authorize|consume|revoke}` (10 s、`Authorization: Bearer <project credential>`)。再試行なし。詳細は scoped session エリア。
- 経路 1〜24 のうち許可表に載るものは、session Cookie 付きなら毎回 `check` → `authorize` → `consume` の 3 往復を行う。

### 4.3 Concordia (経路 14)
- `POST {CONCORDIA_URL}/v1/discord/meeting-handoffs/consume`、`Content-Type: application/json`、本文 `{"code","meetingId","audience":<origin>}`、`redirect: 'error'`、timeout 8000 ms、再試行なし (消費済み証明を二度送らない)。
- 通信失敗 → `503` `本人確認を完了できませんでした。Discordで新しいリンクを取得してください`。非 2xx → `403` `リンクが期限切れ・使用済み、または組織への所属を確認できません。Discordで取得し直してください`。応答 JSON 不正 → 400 `入力形式が不正です`。中身の不一致 → `403` `Discordの本人確認結果を検証できませんでした`。

### 4.4 背景処理
- 本エリア自体はタイマーを持たない。プロセス内状態: レート制限表 (§2.1 M2、最大 10000 キー、要求時に掃除)、`MeetingSessions` (scoped session エリア)。`dispose()` で sessions と composite を閉じる (`SIGTERM`/`SIGINT` の shutdown から)。
- `settings.json` の `notificationIntervalMs: 15000` と `notificationMaxAttempts: 8` は outbox worker (別エリア) が使う。`discordToken` が null なら worker は起動しない。

---

## 5. 暗号・乱数

| 用途 | 方式 | 実装注意 |
|---|---|---|
| 会議・回答・outbox・identity・端末の ID | `crypto.randomUUID()` (v4、小文字ハイフン付き) | Portus `uuidv4()` |
| 端末 Cookie 秘密 (§5.2) | 32 乱数バイト → base64url (パディング無し 43 文字) | Portus `random_bytes` + `base64url_encode` |
| 端末 Cookie の salt | 16 乱数バイト → hex 小文字 (32 文字) | Portus `hex` |
| 端末 Cookie の保存値 | `hex(SHA-256(salt ‖ ':' ‖ secret))` (UTF-8 文字列連結) | |
| 端末 Cookie の照合 | 保存 hex を復号 (不正 hex は Node `Buffer.from(hex)` の切り詰め = 長さ不一致) → 長さ一致かつ定数時間比較 | Portus に定数時間比較が無い (§10) |
| scoped session の nonce / session ID | 32 乱数バイト → base64url | |
| session binding / 本文 digest | `base64url(SHA-256(UTF-8))` | 本文 digest は**復号後テキストの UTF-8** (BOM 除去・不正 UTF-8 置換後) |
| GLAB booking context (`x-glab-booking-context`) | `<payload>.<sig>`、`HMAC-SHA256(GLAB_AEDILIS_CONTEXT_SECRET, payload)` を base64url 復号した値と定数時間比較、secret は 32 バイト以上、assertion 長 ≤ 32768、payload JSON の `version===1`, `source==='glab'`, `userId`, `method`, `path`(pathname+search), `bodyHash`(本文 SHA-256 hex), `expiresAt` (now < expiresAt ≤ now+30000), `groups` (≤200、各 kind/id(≤200)/name(≤300)/representative) | booking-access エリア |
| Cernere PASETO v4.public | 旧 GLAB 署名経路 P の `readIdentity` | 段階 0/3 の Portus 部品 |

### 5.2 端末 Cookie (`deviceIdentity` / `issueDeviceCookie`)
- 値の形: `<id>.<secret>`、検証正規表現 `/^[0-9a-f-]{36}\.[A-Za-z0-9_-]{43}$/` (hex は小文字のみ)。
- 検証: I3 (`expires_at > now`) → digest 照合 → I4: Discord 回答者 identity なら `meeting_id` が要求の meetingId と一致する場合だけ有効、通常端末は meetingId を指定しない呼び出しでだけ有効 → I5。
- 発行: I6 (期限切れ掃除) → I7 (`expires_at = now + lifetime * 1000`) → `Set-Cookie: <name>=<id>.<secret>; Max-Age=<lifetime>; Path=<path>; HttpOnly[; Secure]; SameSite=Lax`。

### 5.3 Cookie の読み書き規則 (Hono 互換)
- 読取: `Cookie` ヘッダに名前の部分文字列が無ければ未設定。`;` 区切り、名前・値の前後の空白とタブを除去、名前が `/^[!#-:<>-[\]-~]+$/` に一致し同名が未出現のもののうち、値 (両端の `"` を除去後) が `/^[ !#-:<-[\]-~]*$/` に一致する最初のもの。値は `decodeURIComponent` (失敗時はそのまま)。
- 書込: `name=encodeURIComponent(value)` に続けて `; Max-Age=` (指定時、整数)、`; Domain=`、`; Path=`、`; Expires=`、`; HttpOnly`、`; Secure`、`; SameSite=<先頭大文字>` の順。`__Host-` 名は Secure・Path=/・Domain 無しを強制 (違反は例外)。Max-Age は 34560000 秒以下。削除は値空・`Max-Age=0`。複数の `Set-Cookie` は追記順に出す。

---

## 6. 環境変数

| 変数 | 読む場所 | 既定 | 検証・扱い |
|---|---|---|---|
| `AEDILIS_PUBLIC_URL` | index.ts → `meetingConfig(publicUrl)` | 必須 (欠落は起動停止) | http/https・資格情報なし (`Meeting integration URLs must be HTTP(S), without credentials`)。`origin` を Origin 検査・`/config`・Concordia の audience に使う。`https:` のときだけ Cookie に Secure、ログイン経路を有効化 |
| `CERNERE_BASE_URL` | index.ts → `meetingConfig(cernereUrl)` | 必須 | 同上の URL 検査。Composite の authority (https or loopback http origin) |
| `AEDILIS_CERNERE_PUBLIC_URL` | config.ts | `settings.cernerePublicUrl` (`""`) | trim、空なら既定。非空なら URL 検査。`/config` の `cernereUrl` |
| `CERNERE_PROJECT_CLIENT_ID` | config.ts | なし (index.ts で必須) | trim。`requireMeetingAuthConfig` が空なら `Meeting login requires CERNERE_PROJECT_CLIENT_ID and CERNERE_PROJECT_CLIENT_SECRET`。`/config` で返す |
| `CERNERE_PROJECT_CLIENT_SECRET` | config.ts | なし (同上) | trim。応答・ログに出さない |
| `AEDILIS_DISCORD_ENABLED` | config.ts | `settings.discordEnabled` (false) | 定義されていて `true`/`false` 以外 (空文字含む) → `AEDILIS_DISCORD_ENABLED must be true or false` |
| `AEDILIS_DISCORD_BOT_TOKEN` (`settings.discordBotTokenSecret`) | config.ts | — | 有効時に trim して必須 (`Discord enabled without AEDILIS_DISCORD_BOT_TOKEN`)。無効時は読まず `discordToken = null` |
| `AEDILIS_DISCORD_HANDOFF_ENABLED` | config.ts | 未定義 = 無効 | 定義されていて `true`/`false` 以外 → `AEDILIS_DISCORD_HANDOFF_ENABLED must be true or false` (最初に評価) |
| `CONCORDIA_URL` | config.ts | handoff 無効なら null | handoff 有効時 trim 必須。WHATWG URL で username・password・search・hash が空、pathname `/`、`https:` または `http:` かつ hostname が `localhost`/`127.0.0.1`/`[::1]`。違反 `Discord handoff issuer must be an HTTPS or loopback HTTP origin`。不正 URL は TypeError で停止 |
| `AEDILIS_DISCORD_GUILD_ID` | config.ts | handoff 無効なら null | handoff 有効時 trim 後 `/^\d{17,20}$/` 必須 (`Discord handoff requires CONCORDIA_URL and AEDILIS_DISCORD_GUILD_ID`) |
| `AEDILIS_GOOGLE_CLIENT_ID` | `googleOAuthClientConfig` | `""` | trim。`/config` の `googleClientId` |
| `GLAB_AEDILIS_CONTEXT_SECRET` | `bookingPrincipal` (要求ごと) | — | assertion 検証時だけ必要。32 バイト未満・未設定なら assertion 付き要求は 503 |

`meetingConfig` の評価順: handoff 値検査 → handoff 必須値 → issuer 検査 → `AEDILIS_DISCORD_ENABLED` 値検査 → token 必須 → cernerePublicUrl → 3 URL の検査 → client id/secret → google client id。`settings.json` は C++ でも起動時に同じファイルを読む (spec/setup/meeting-integrations.md が利用者に編集を案内しているため。meetings-session.md R15/R16 と同じ結論)。現行の値は `cernerePublicUrl ""`, `discordEnabled false`, `discordBotTokenSecret "AEDILIS_DISCORD_BOT_TOKEN"`, `notificationIntervalMs 15000`, `notificationMaxAttempts 8`。

---

## 7. 純粋関数と不変条件 (I/O 無しで移植し CTest で固定する)

### 7.1 入力検証 (`validation.ts`)

**文字列の長さと trim**: 長さは **UTF-16 符号単位数** (補助面の文字は 2)。trim は ECMAScript の WhiteSpace + LineTerminator (U+0009, U+000A, U+000B, U+000C, U+000D, U+0020, U+00A0, U+1680, U+2000〜U+200A, U+2028, U+2029, U+202F, U+205F, U+3000, U+FEFF。U+0085 と U+180E は含まない)。

- `object(v)`: v が null・非オブジェクト・配列 → `400` `入力形式が不正です`。
- `text(v, max, required=false)`: 文字列でない / 長さ (trim **前**) > max / required で trim 後が空 → `400` `` `文字数・必須項目を確認してください（最大${max}文字）` `` (全角括弧 U+FF08/U+FF09)。戻り値は trim 後。
- `range(v)`: `object` → `start = text(startAt, 40, true)` → `end = text(endAt, 40, true)` → 両方が `/T.*(?:Z|[+-]\d{2}:\d{2})$/` に一致し、`Date.parse` が有限、`a < b`、`b - a <= 31 * 86400000` でなければ `400` `開始・終了日時を確認してください`。戻り値 `{ startAt: toISOString(a), endAt: toISOString(b) }`。
- `meetingInput(v)` (評価順が誤りメッセージを決める):
  1. `object`。
  2. `slots` が配列で 1〜100、かつ `venues` が配列で ≤ 30 でなければ `400` `候補は1〜100件、会場は30件以内です` (「〜」は U+301C)。
  3. 各 venue を順に: `object` → `busy` が配列で ≤ 200 でなければ `400` `会場の予定が多すぎます` → `name = text(name, 100, true)` → `busy` を順に `range` → `facilityId` が `undefined` でなければ `text(facilityId, 200, true)`。
  4. venue 名 (trim 後) の重複 → `400` `会場名が重複しています`。
  5. 各 slot を順に: `object` → `id = text(id, 64, true)` → `venue = text(venue, 100)` (文字列必須・空可) → id が `/^[a-zA-Z0-9_-]+$/` でなければ `400` `候補IDが不正です` → venue が非空で venues に無ければ `400` `候補の会場を登録してください` → `range`。結果は `{startAt, endAt, id, venue}`。
  6. slot id の重複 → `400` `候補IDが重複しています`。
  7. `onlineAllowed !== undefined && typeof !== 'boolean'` → `400` `オンライン参加可否を確認してください`。
  8. `guestResponses` 同様 → `400` `ログインなし回答の設定を確認してください`。
  9. `title = text(title, 150, true)` → `description = text(description, 3000)` → `organizerName = text(organizerName, 80, true)`。`onlineAllowed ?? false`、`guestResponses` は指定時のみ。
- `responseInput(v, slots)`:
  1. `object(v)` → `answers = object(v.answers)`。
  2. `defaultOnline` が undefined でも boolean でもない → `400` `基本ONLINEの値が不正です`。
  3. `online` が undefined なら `{}`、そうでなければ `object(online)`。各エントリ (JS のキー順) で、キーが slot id に無い or 値が boolean でない → `400` `日程ごとのONLINEの値が不正です`。
  4. `answers` のキーに slot に無いものがある → `400` `候補が変更されています。再読込してください`。
  5. slots の順に `answers[slot.id]` が `yes`/`maybe`/`no` でなければ `400` `すべての候補に回答してください` (`__proto__`・`constructor` などの id も「自前のプロパティとして与えられた値」だけを見る。未指定なら不正)。
  6. `name = text(name, 80, true)` → `comment = text(comment, 2000)` → `topic = text(topic, 2000)`。`defaultOnline ?? false`。
- `revision(v)`: `Number.isSafeInteger(v)` (JS の number で整数、|v| ≤ 2^53−1) かつ `v >= 1` でなければ `400` `版番号が不正です`。`1.0`・`1e0` は 1 として通る。`-0` は拒否。文字列 `"1"` は拒否。

**Date.parse / toISOString** (§10 リスク 1):
- C++ は ECMAScript の日時文字列形式を実装する: `YYYY-MM-DDTHH:mm`、`YYYY-MM-DDTHH:mm:ss`、`YYYY-MM-DDTHH:mm:ss.s+` + `Z` または `±HH:mm`。拡張年 `±YYYYYY` (`-000000` は不可)。`T24:00` (秒・ミリ秒 0) は翌日 0 時。V8 は日を 1〜31 で受け、月の日数超過は MakeDay で繰り上げる (例 `2026-02-30` → 3 月 2 日)。分・秒 0〜59。小数秒はミリ秒未満を切り捨て。結果が ±8.64e15 ms を超えれば無効。
- `toISOString`: 年 0〜9999 は `YYYY-MM-DDTHH:mm:ss.sssZ`、それ以外は `±YYYYYY-...` (6 桁符号付き)。負のエポックは床除算。
- 区間の重なりは保存された ISO 文字列の**バイト比較** (`<`, `>`)。

### 7.2 参加方針 (`participation-policy.ts`)
- `requireRegisteredOrganizer(actor)`: `!actor.userId` → `401` `会議の作成にはCernereへの登録・ログインが必要です`。
- `resolveGuestResponses(requested, visibility, current?)`: `requested === true && visibility !== 'public'` → `400` `ログインなしの回答は、公開範囲が「URLを知っている人」の会議だけ受け付けられます`。`visibility !== 'public'` → false。それ以外 `requested ?? current ?? false`。
- `requireResponder(guestResponses, actor)`: `!guestResponses && !actor.userId` → `401` `この会議に回答するにはCernereへのログインが必要です`。

### 7.3 scoped 操作の許可表 (`operation-policy.ts`)
入力 `(method, path)` (`path` は `/api/meetings` を除いた部分、空なら `/`)。完全一致表:

| キー | action | risk |
|---|---|---|
| `GET /facilities` | `meetings.facilities.read` | `read` |
| `POST /session` | `meetings.session.ensure` | `important` |
| `POST /session/link` | `meetings.session.link` | `important` |
| `POST /session/notifications` | `meetings.notifications.update` | `important` |
| `GET /session/notifications` | `meetings.notifications.read` | `sensitive_read` |
| `POST /session/notifications/retry` | `meetings.notifications.retry` | `important` |
| `GET /mine` | `meetings.mine.read` | `sensitive_read` |
| `GET /` | `meetings.list.read` | `sensitive_read` |
| `POST /` | `meetings.create` | `important` |

一致すれば `owner: false`、meetingId なし。無ければ `/^\/([^/]+)(?:\/(finalize|responses)(?:\/([^/]+))?)?$/`:
- 名前表: `GET ` → `read`、`PATCH ` → `update`、`DELETE ` → `cancel`、`POST finalize` → `finalize`、`POST responses` → `response.create`、`PATCH responses` → `response.update`、`DELETE responses` → `response.delete` (キーは `${method} ${kind ?? ''}`)。
- 条件: `kind === 'responses'` なら (`POST` は responseId 無し、他は responseId 必須)、それ以外は responseId 無し。
- 戻り値 `{ action: 'meetings.' + name, risk: method === 'GET' ? 'sensitive_read' : 'important', meetingId, owner: (!kind && method !== 'GET') || kind === 'finalize', responseId }`。
- どれにも当たらなければ `403` `許可された操作ではありません`。`HEAD` は表に無いので session 付き HEAD は常に 403。`/<id>/discord-handoff`, `/<id>/discord-session`, `/<id>/glab-event/*` も 403。`GET /session` は `meetings.read` (meetingId=`session`) になり ACL で 404。
- meetingId は**生の pathname** の部分文字列 (percent-decode しない)。

### 7.4 回答の候補変更追従 (repository.update 内の純粋部分)
- `unchanged(newSlots, oldSlots) = { s.id | s ∈ newSlots, ∃o ∈ oldSlots: o.id===s.id && o.startAt===s.startAt && o.endAt===s.endAt && o.venue===s.venue }`。
- `filterKeys(obj, unchanged)` を `answers` と `online` に適用 (`defaultOnline` は保持)。

### 7.5 公開範囲 (booking-access/policy.ts、使う側の不変条件)
- `parseAudience(input, principal, current?)`: `visibility = input.visibility ?? current?.visibility ?? 'public'`、3 値以外 → 例外。`group = input.group === undefined ? current?.group ?? null : input.group`。非 null なら principal.userId 必須・`kind`/`id` を持つオブジェクト・`principal.groups` に同 kind・id があること (名前は principal 側の値を採用)。非 public は userId 必須、`internal` は group 必須。どの例外も経路側で `403 公開範囲と所属を確認してください`。
- `canReadBooking(audience, principal, isOwner)`: 所有者 or public → 真。userId 無し / private / group 無し → 偽。それ以外は所属一致。

### 7.6 施設関連
- `publicFacilities(source)`: `[{id, name}]` のみ。
- `validateFacilities`: §3.4。`facilityId` の無い会場 (旧データ・手入力) は無条件に通す。
- `reservationWindow(startIso, endIso)`: 分単位の床。`start >= end` なら 400。

### 7.7 JSON 直列化の互換規則 (保存値と応答の両方)
- オブジェクトのキー順は JS の規則: **配列添字キー** (`0`〜`4294967294` の正規 10 進表記、先頭ゼロ無し) を数値昇順で先に、その他の文字列キーは挿入順。数字だけの slot id (例 `"10"`, `"2"`) を持つ `answers_json` / `online_json` は `{"2":..,"10":..}` になる。
- 重複キーの JSON 入力は後勝ち (位置は最初の出現)。
- 文字列のエスケープは `JSON.stringify`: `"` → `\"`, `\` → `\\`, U+0008 → `\b`, U+0009 → `\t`, U+000A → `\n`, U+000C → `\f`, U+000D → `\r`, その他 U+0000〜U+001F → `\u00xx` (小文字 hex)。U+007F・U+2028・U+2029・`/` はそのまま。孤立サロゲートは `\udxxx`。
- 数値は JS の Number → String (整数は小数点なし。本エリアの数値は全て安全整数)。
- 本文の UTF-8 復号は WHATWG 準拠 (先頭 BOM を除去、不正バイト列は U+FFFD)。

### 7.8 レート制限・同一サイト
- `originGate(method, pathname, originHeader, secFetchSite, trustedProxy, configuredOrigin)`、`jsonContentType(header)`、`RateLimiter{ check(address, nowMs) }` (上限・窓・表上限は `constexpr`: 120, 60000, 10000) を純粋に切り出し、時刻は注入する。

---

## 8. Augur 契約

| ID | criterion (逐語) | symbol | 述語モジュール |
|---|---|---|---|
| C-6 | `C-6 MeetingSessions.run(id,operation,risk,authorize,execute): オンライン許可消費後に現在sessionと対象ACLを確認し一度だけ操作する` | `MeetingSessions.run` (`server/meetings/scoped-sessions.ts`) | `server/contracts/meeting-operation.contract.ts` (本エリア) |
| C-5 (隣接) | `C-5 MeetingSessions.completeLogin(nonce,code,verifier): PKCEを一度交換し原期限内の自前sessionをbindする` | `MeetingSessions.completeLogin` | `server/contracts/meeting-login.contract.ts` |

C-6 の述語 (post のみ、pre なし):
```
post(result, sessionId, operation, risk) =
  sessionId.length >= 32 && !!operation.action && !!operation.resource
  && typeof operation.body === 'string' && ['read','sensitive_read','important'].includes(risk)
```
- mode `observe`, sample 1, id `418fa5f1`, where `server/meetings/scoped-sessions.ts:98`。
- 観測は `run` が**成功して値を返したとき**だけ (reject は記録しない)。結果・引数は記録しない。
- 記録先 `${VESTIGIUM_LOGS_DIR || <cwd>/logs}/contracts.jsonl` に 1 行 `{"time":<ISO>,"msg":"contract observed"|"contract violated"|"contract predicate threw","ctx":{"contract":"C-6","id":"418fa5f1","where":"server/meetings/scoped-sessions.ts:98","observed_at":<ISO>,"phase":"ok"|"post","reason"?:"predicate failed"|"post predicate threw"}}`。日付境界は JST、前日分は `archive/contracts-YYYY-MM-DD.jsonl` へ移し、`AUGUR_CONTRACT_LOG_RETENTION_DAYS` (既定 7) より古いものを削除。
- C++ では Actio `cpp/include/augur/contract_runtime.hpp` と同じ形で、`MeetingSessions::run` 相当の成功後に述語を評価する。

---

## 9. 既存テストが固定している振る舞い (CTest に写す)

テストの実行は人間の許可後 (親仕様)。以下は期待値の写しで、C++ では PostgreSQL の隔離 DB と固定時計で再現する。SQLite 固有の移行テスト (ALTER の冪等性) は C++ では「移行済みデータの既定値」の検査に置き換える。

### `test/meetings.test.ts` (repository・validation・端末 Cookie)
- 準備: identity `host` (user `cernere-host`, notify 1)、`participant`、`stranger` (user null)。会議 `guestResponses: true`、slot `slot-a` 01:00–02:00Z、venue `Room`。
- 旧回答の移行後: `default_online = 0`, `online_json = '{}'`, `answers_json` 保持。
- 2 候補 (`slot-a`, `slot-b`) に `defaultOnline: true, online: {'slot-a': false}` で回答 → 保存 `default_online 1`, `online_json {"slot-a":false}`、view の `responses[0]` が `defaultOnline: true, online: {'slot-a': false}`。`online: {unknown: true}`・`online: {'slot-a': 'true'}`・`defaultOnline: 'true'` は `ONLINE` を含むエラー。`slot-a` の終了時刻を変えて update(rev 1) → `online_json {}`, `answers_json {"slot-b":"maybe"}`, `default_online 1`。
- 他者 (`stranger`) の回答編集・削除 → `編集権限`、参加者による会議中止 → `編集権限`、回答数 1 のまま。
- 候補変更 update(rev 1) → 回答 `{}`。同じ rev 1 で再 update → `別の端末`。会議 rev 1 で回答 → `別の端末`。
- 同じ linked user の別端末 actor (`current: null`, identities に `participant`) は回答を削除できる。
- busy 01:30–02:30 の会場で確定 → `重複`、state `open` のまま。
- `stranger` の view に `owner_id` と `cernere-host` を含まず、`"canManage":false` と `"canEdit":false` を含む。
- 回答で outbox 1 行。rev 10 の不正編集は失敗し outbox は 1 行のまま。
- 端末 Cookie: 正しい `id.secret` → identity `participant`。secret 違い → null。`expires_at = 0` → null。
- タイムゾーン無し `2026-10-01T01:00` → 例外。`answers: {}` → 例外。`answers` に未知キー `fake` → 例外。

### `test/meeting-create-route.test.ts`
- `POST https://ae.example.com/api/meetings/` (末尾スラッシュ, origin 一致, JSON) → `404`。
- scoped session で `POST /api/meetings` (`onlineAllowed: true`) → id。`GET /api/meetings/<id>` → `onlineAllowed: true`, `canManage: true`。`PATCH` (`onlineAllowed: false`, `revision`) → 再取得で `onlineAllowed: false` と venues 不変。`onlineAllowed: 'yes'` → `オンライン` を含む 400。

### `test/meeting-facilities.test.ts`
- Cookie・認証ヘッダ無し `GET /facilities` → `200`、`cache-control: no-store`、本文 `{"items":[{"id":"room","name":"Meeting room"}]}` (location・equipment・capacity を出さない)。
- `validateFacilities`: 正しい facilityId は保持。`missing` id・名前 `Spoofed room`・source 無し → `施設` を含む 400。facilityId 無し会場は入力どおり。

### `test/meeting-facility-reservation.test.ts`
- facility cache `room` (allowOverlap false)。会議 private、finalize(rev 1) → linked reservation `confirmed`、予約の公開範囲 `private`。他ユーザー (`identities: []`) の view → 例外 (404)。update(rev 2) → 予約 `cancelled`。他者の重複予約作成後 finalize(rev 3) → `既に予約`、state `open`、revision 3。

### `test/meeting-pages.test.ts`
- `GET /meeting/7395f8d0-a6b6-4c44-808b-24e3073dc777` → 200、`referrer-policy: no-referrer`、HTML に `response-default-online` と `/meetings.js?v=20260924-calendar-2`。
- `/meetings.js?v=...`, `/meetings.css?v=...`, `/meetings-controls.css?v=...` → 200、`cache-control: no-store`。
- `/meetings?meeting=<id>`, `/meetings.html?meeting=<id>`, `/meetings/?meeting=<id>`, `/meeting/<id>/` → `308`、`location: /meeting/<id>`。
- `/meeting/not-an-id` → 404。`/meetings?meeting=https://example.com` → 404。

### `test/meeting-participation.test.ts`
- `requireRegisteredOrganizer(guest)` → `Cernere` を含む例外、userId あり → 通過。`requireResponder(false, guest)` → `ログイン` を含む例外。`(true, guest)` と `(false, user)` → 通過。
- `resolveGuestResponses(true,'private')` → `URL` を含む例外。`(undefined,'public')` → false。`(undefined,'public',true)` → true。`(undefined,'internal',true)` → false。`(false,'public',true)` → false。
- `GET /config` → `publicUrl: https://ae.example.com`。
- ゲスト端末 Cookie だけで `POST ''` → 401、`meeting_poll` 0 行。
- `guestResponses: true` の会議にゲスト回答 (`meetingRevision: 1`) → 201。設定なしの会議にゲスト → 401、ログイン済み `cr-member` → 201。ゲストの GET → `guestResponses: true`。
- `guestResponses: true, visibility: 'private'` → 400。public で作成後、`guestResponses` 省略の PATCH (rev 1) → 200 かつ `guestResponses: true` 維持、`title: 'Renamed'`。`guestResponses: false` (rev 2) → 200 かつ false。
- 列追加前の旧会議は `guest_responses = 1`。

### `test/meeting-scoped-routes.test.ts`
- `POST /session/login/start` を Origin `https://evil.example` → 403。正規 → nonce と Cookie。誤 nonce の complete → 403 かつ exchange 未呼出。正しい complete → 200、session Cookie に `Secure`・`HttpOnly`・`SameSite=Strict`・`Path=/`、`Domain=` と `project-token` を含まない。そのCookie で `POST /session` → `linked: true`、Cernere `authorize` が action `meetings.session.ensure` で呼ばれる。revoke 失敗の logout → 503、同じ Cookie の `POST /session` → 401。同じ nonce の再 complete → 200 以外。
- 遠隔 authorize 待ちの間に別の DB 書き込みが 50 ms 以内に完了する (遠隔待ちで DB transaction を保持しない)。解放後 `GET /mine` → 200。
- `cookie: cernere_token=v4.public.legacy` または `authorization: Bearer v4.public.legacy` で `POST /session`・`GET /mine`・`POST ''` → 401 かつ `Set-Cookie` なし。資格情報無しの `POST /session` → 200 `linked: false`、`Set-Cookie` に `aedilis_meeting_device=`、Cernere 未呼出。
- consume 中に所有 identity の user が変わると `PATCH` は 200 以外、タイトル不変。authority 障害時の `GET /mine` → 503。

### `test/meeting-scoped-sessions.test.ts` (本エリア分)
- `meetingOperation('POST', '/unknown/new-action')` → 例外。他は scoped session エリア。

### `test/meeting-scoped-identity.test.ts`
- 直接 `/api/meetings/private` では generic `auth` を無視 (`principal.userId: null`, `actor.userId: null`, `current: null`)、`readIdentity` 未呼出。`meetingAuth` があればそれを使う (`current.id = scoped-owner`)。`/api/meet/poll` では generic auth を使う (`current.id = generic-owner`)。

### `test/postgres-meeting-response.test.ts`
- `responses(meetingId)` の SQL は `rowid` を含まず `FROM meeting_response WHERE meeting_id = $1` を含む。該当会議の 2 行をそのまま返し、別会議は空配列。

### `test/glab-handoff.test.ts` (本エリアの経路・repository に係る分)
- 公開会議でも、GLAB 署名無しの `POST /api/meetings/<id>/glab-event/finalize` と `/cancel` → 403。
- `finalizeForGlab` 後は `repo.update` → `GLAB` を含む 409、`repo.cancel` (fromGlab=false) → `GLAB` を含む 409。`repo.cancel(..., true)` は成功し予約は `cancelled`。

### `test/glab-meeting-target.test.ts` (同じ handler を通る分)
- GLAB 経由の一覧は自分の private と他者の public を含み、他者の private を含まない。他者 private の GET → 404。他者 public の PATCH → 403 で revision 1 のまま。
- 本文の `ownerUserId` は無視され、所有 identity の user は委譲主体。PATCH(rev) → 200、DELETE `{"revision":n}` → 200 で `cancelled`。
- 回答者の POST responses → 201、別主体の PATCH → 403、本人の PATCH → 200 で名前更新。
- 本文 `{` → 400、identity・poll とも 0 行。

### `test/discord-respondent.test.ts` (repository 分)
- Discord 回答者 actor で `saveResponse` 成功。view は `canManage: false`, `responses[0].canEdit: true`。主催者の view に Discord 利用者 ID を含まない。Discord actor の `cancel` → 例外。

### `test/booking-access.test.ts`, `test/google-oauth-config.test.ts` (本エリアが依存)
- `meetingConfig` は `AEDILIS_DISCORD_ENABLED=false`, `AEDILIS_DISCORD_HANDOFF_ENABLED=false`, client id/secret 空で例外なく返り、`requireMeetingAuthConfig` が `CERNERE_PROJECT_CLIENT_ID` を含む例外。secret `' '` → 例外。両方あり → 通過。`AEDILIS_GOOGLE_CLIENT_ID=' shared-client '` → `googleClientId: 'shared-client'`、config の JSON に `AEDILIS_GOOGLE_CLIENT_SECRET` の値を含まない。
- `canReadBooking`・`parseAudience` の真理値表 (§7.5)。

CTest への写し方の推奨: 純粋関数 (`validation`, `participation_policy`, `operation_policy`, `slot_diff`, `reservation_window`, `es_date`, `js_json`, `rate_limiter`) はプロセス内単体テスト。repository は隔離 PostgreSQL (`aedilis` DB とは別) に対する adapter テスト。経路は Portus `HttpServer` を空きポートで起動し、Cernere authority・Concordia・Cernere WS を固定応答の偽物に差し替える (test/fixtures/meeting-authority.ts と同じ応答形)。

---

## 10. C++ 移植メモ

### 10.1 推奨ファイル構成 (SRP、src と tests を対で置く)

| C++ 単位 | 性質 | 元 |
|---|---|---|
| `cpp/src/meetings/validation.{hpp,cpp}` | 純粋 | validation.ts |
| `cpp/src/meetings/participation_policy.*` | 純粋 | participation-policy.ts |
| `cpp/src/meetings/operation_policy.*` | 純粋 | operation-policy.ts |
| `cpp/src/meetings/slot_diff.*`, `venue_conflict.*`, `reservation_window.*` | 純粋 | repository.ts / facility-reservation.ts の判断部分 |
| `cpp/src/meetings/request_gate.*` (origin・JSON・rate limit) | 純粋 + 時計注入 | routes.ts M2 |
| `cpp/src/meetings/meeting_view.*` | 純粋 (行 → JSON) | repository.view |
| `cpp/src/meetings/repository_pg.*` | adapter | repository.ts |
| `cpp/src/meetings/facility_link_pg.*` | adapter | facility-reservation.ts, facilities.ts |
| `cpp/src/meetings/routes.*` | adapter (経路表) | routes.ts |
| `cpp/src/meetings/pages.*` | adapter | pages.ts |
| `cpp/src/meetings/config.*` | env 読取 | config.ts, settings.json |
| `cpp/src/js_compat/{utf16_text,es_date,js_json}.*` | 純粋 (共有) | JS 実行時の意味論 |

### 10.2 必要な Portus / Lorica 部品

- Portus: `HttpServer`/`RouteDef`/`Reply` (経路)、`json.hpp` (要修正)、`crypto.hpp` (`random_bytes`, `sha256`, `hmac_sha256`, `hex`, `base64url_encode`, `base64_decode`)、`id.hpp` (`uuidv4`)、`net.hpp` (`fetch`: Concordia。3xx は FetchError = 現行の `redirect: 'error'` と同じ扱い)、`ws.hpp` (Cernere project client、別エリア)、段階 0 の PostgreSQL 接続層・PASETO v4.public・静的配信、`log.hpp`。
- Lorica: 要求ごとの `input_budget` (bytes 131072、elements は venues 30 × busy 200 + slots 100 + answers/online を賄う値、depth は §10.4)、本文の `byte_view::make(data, size, 131072)`、時刻計算 (`now + 120000`、`now + lifetime * 1000`、`floor(ms / 60000) * 60000`、`b - a`) に `checked_add` / `checked_multiply`、上限値 (131072, 120, 60000, 10000, 500, 100, 30, 200, 文字数上限) は `constexpr`、全ターゲットに `lorica_harden_target_tree`。

### 10.3 Portus の不足 (具体)

1. `portus/http.hpp` `Router`: `split_path` が空セグメントを捨てるため **末尾スラッシュと二重スラッシュを区別しない** (Hono は strict。`POST /api/meetings/` = 404、`/meeting/:id/` = 308 と `/meeting/:id` = HTML を区別できない)。生パスを見る option か、RouteDef に strict 指定が必要。
2. 同 `Router`: 複数セグメントのワイルドカード / catch-all が無い。未定義の `/api/meetings/**` に M1〜M4 を通してから `404 {"error":"not_found"}` を返す経路を書けない。
3. 同: `Middleware` は `HttpServerOptions::middlewares` の全体適用だけで、接頭辞・パターン単位 (`/:id`, `/:id/*`, `/:id/glab-event/*`) の middleware が無い。`RouteDef::meta` で印を付けて全体 middleware で分岐する設計が必要。
4. 同: `HEAD` を `GET` ルートに落とす仕組みが無い (method 完全一致)。Hono は GET handler を実行して本文を捨てる。
5. 同: 不正な `%` 列は「どのルートにも一致しない」。Hono は decode に失敗しても元の文字列で照合する。`RequestContext::query` に本文 JSON とパス変数を混ぜる仕様は外部入力の混入になるので、本エリアは `ctx.body` だけを自前で解析する。
6. 経路単位の本文上限が無い (`max_body_bytes` は全体 1 MiB、超過時の 413 本文は Portus 既定)。`/api/meetings` は 131072 で `{"error":"入力が大きすぎます"}` (Cache-Control なし) を返す必要がある。
7. Cookie の解析・直列化 (`portus/cookie.hpp` 相当) が無い。§5.3 の Hono 互換規則が必要。
8. `portus/json.hpp`: `json_quote` が U+0008/U+000C を `\u0008`/`\u000c`、U+007F を `\u007f` にする (JS は `\b`/`\f`/生)。`dump_number` が非整数を `%.17g` (JS は最短往復表記)。整数風キーの JS 順序付けが無い。解析で孤立サロゲートを U+FFFD にする (JS は保持し `\udxxx` で再出力)。`max_depth` 既定 64 と `input_budget` 連携が無い。
9. `portus/util.hpp` `iso_time`: 負のエポック (ミリ秒部が負) と年 > 9999 (`±YYYYYY`) が `toISOString` と異なる。ES `Date.parse` 相当の解析関数が無い。`trim` は ASCII 空白だけ (ES の空白集合が必要)。UTF-16 長の関数が無い。
10. `portus/url.hpp`: WHATWG URL ではない (pathname/search/hash を分けない、IPv6 の `[]` を外す)。`new URL(x).origin`、`pathname !== '/'`、`hostname === '[::1]'` の判定を再現できない。
11. `portus/crypto.hpp`: 定数時間比較 (`timingSafeEqual` 相当) が無い (端末 Cookie digest・HMAC 照合で必要)。Ed25519 は段階 0。
12. `portus/db.hpp`: 引数は text のみ (数値は 10 進文字列で渡す)、SAVEPOINT・入れ子スコープの API 無し、SQLSTATE を例外に載せない (Actio の接続層は `PostgreSQL statement rejected`)、**NUL を含む文字列引数** を libpq の text 形式で渡すと切り詰められうる (Node + pg は PostgreSQL のエラー → 503)。int8 → 安全整数の変換 helper、`pg_advisory_xact_lock(17502, 2)` 付き最上位 transaction の helper が必要。PostgreSQL ドライバ本体は段階 0 で Actio から移設。
13. 単一ファイルの静的配信 (`serveStatic({ path })` 相当: `Content-Type` = 拡張子の MIME (`text/html; charset=utf-8`)、`Content-Length`、`Last-Modified`、`Range`→206/416、HEAD) は段階 0 の `http.hpp` 追加分に含める。

### 10.4 外部入力の境界 (`input_budget` / `byte_view` / `checked_*` を通す面)

| 入力 | 上限・扱い |
|---|---|
| 要求本文 (全 POST/PATCH/DELETE) | `byte_view` 131072。UTF-8 復号 (BOM 除去・U+FFFD 置換) → JSON 解析に budget。深さ上限を設けると、Node が別メッセージで返す病的入力 (深い入れ子) が `入力形式が不正です` に変わる差がある (§10.5-13) |
| `Cookie` ヘッダ (端末・Discord・session・nonce・`cernere_token`) | ヘッダ全体 16 KiB (Node 既定と同じ)。Cookie 値は §5.2 の正規表現で長さ固定 |
| `x-glab-booking-context` | ≤ 32768 (実際はヘッダ上限が先)。HMAC 前に長さ・`.` 分割、payload JSON は budget |
| `Authorization` (旧 GLAB 署名経路の PASETO) | 段階 3 の部品の上限 |
| パス param `id` / `responseId` | 任意長の 1 セグメント。DB には text 引数で渡すだけ |
| クエリ `meeting` (pages) | uuid 正規表現で判定 |
| DB から読む JSON (`slots_json`, `venues_json`, `answers_json`, `online_json`, `snapshot_json`) | 外部入力として budget 付きで解析。解析失敗は Node と同じく `400 入力形式が不正です` |
| Concordia 応答 (経路 14) | 応答サイズ上限・JSON budget |
| Cernere WS 応答 (`discord_id`) | 別エリアの上限 |

### 10.5 リスク・曖昧点

1. **V8 `Date.parse` の寛容さ**: ISO 形式で解けない文字列を V8 は旧式パーサで再解釈する。正規表現 (`T` を含み `Z`/`±HH:mm` で終わる) を通る非 ISO 文字列の扱いが C++ と一致しない可能性がある。切替前に「ミリ秒 4 桁以上」「`T24:00`」「`2026-02-30`」「拡張年」「`+14:00` 超のオフセット」などの検証ベクタを Node で採取して固定する (採取は人間の許可後)。
2. **JSON 直列化差** (§7.7 / §10.3-8): エスケープ・キー順・孤立サロゲートが保存値 (`slots_json` 等) と応答のバイトを変える。Portus の修正 or JS 互換 serializer が必要。
3. **UTF-16 長と ES trim**: バイト長や ASCII trim で実装すると上限判定とエラー文言 (`最大N文字`) の境界がずれる。
4. **NUL 文字**: JSON の `\u0000` を含む値。Node + PostgreSQL は 503。C++ は libpq に渡す前に検出して同じ 503 にする (切り詰めて保存してはならない)。
5. **入れ子 transaction の平坦化** は本エリアでは安全 (§3.1) だが、transaction 外の単発 commit 境界 (`ensureActor`、端末 Cookie、`facility_cache` upsert が認証失敗前に commit される) は現行どおり残す必要がある。特に `POST /api/meetings` は未ログインでも施設付き会場なら `facility_cache` を更新する。
6. **遠隔呼び出し中の lock 保持**: scoped の経路 8・10 は Cernere WS (最大 10 s) を advisory lock 下で待つ。C++ で改善するなら挙動差として記録する。
7. **プロセス内直列化**: Node は transaction 外の読取も含め全 DB 操作を 1 列で処理する。C++ (ワーカー 4 本) で読取を並行させると順序だけが変わる (READ COMMITTED で可視データは同じ)。transaction はプロセス内 mutex + advisory lock で直列化する。
8. **並び順の非決定**: `updated_at` 同値 (`GET /`, `/mine`)、`created_at` 同値 (identity の先頭 = 新規会議の所有者、通知一覧) は PostgreSQL の実行計画に依存し、Node 版との照合で順序差が出うる。照合は順序非依存で行う。
9. **旧 GLAB 署名経路 P** (`/api/meetings` + `x-glab-booking-context` + Cernere PASETO) は現行で到達可能。GLAB 委譲 (`/api/integrations/glab/meetings`) へ一本化済みなら廃止を人間に確認する。残すなら段階 3 の PASETO と HMAC を本エリアの経路にも配線する。
10. **エラー応答のヘッダ継承**: 失敗前に付けた `Set-Cookie` (session 失効の削除、logout の削除、端末 Cookie) と `Cache-Control` がエラー応答にも残る。C++ の `Reply` を作り直すときに落としやすい。
11. **Hono のルーティング細部**: param の `%` decode (handler は decode 済み id、M3 の許可表は生 pathname の id を使う)、`/:id/*` が `/:id` にも一致、`/meeting/*` のヘッダ middleware が `/meeting` にも及ぶ、HEAD の扱い。UUID 以外の id は全て 404 になるため実害は小さいが、C++ の経路表で再現方針を決めて記録する。
12. **重複ヘッダ**: Node は同名ヘッダ (Origin 等) を `, ` で連結して比較する。Portus `Headers::find` は最初の 1 つ。連結して比較するか、重複を 400 にするかを決める。
13. **JSON 深さ上限**: Portus 既定 64。Node は実質無制限で、深い入れ子でも各検証の文言で失敗する。上限超過を `入力形式が不正です` とするのは病的入力だけの差として許容を明記する。
14. **`/api/meetings` の 413 と Portus 全体上限**: 本文が Portus の `max_body_bytes` を超えると Portus 既定の 413 本文になる。全体上限を 131072 以上にし、経路側で JSON の 413 を返す。
15. **端末所有の会議**: ログイン済みでも登録 identity が無く未リンク端末 Cookie があれば、新規会議の所有者は端末 identity になる (`ensureActor` が `current` を再利用)。仕様上の意図か不明。現行どおり移植し、変更は別 PR で判断する。
16. **`requireMeetingAuthConfig` と index.ts の必須 env**: 実際には `requireEnv` が先に `[aedilis] <名前> が未設定です。 Excubitor の環境変数注入設定を確認してください。` で exit 1 する。C++ の起動検査 (C-1, 別エリア) と順序を揃える。
17. **`booking-access/*` と一部テストがどのドメインにも属さない**: C++ 化と同時に domain 定義を補う。
