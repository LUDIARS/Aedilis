# 会議セッション領域 (meetings-session) の C++ 移植仕様

要件 `AE-CPP-BACKEND` の段階 6 (会議) のうち、スコープ付きセッション・PKCE ログイン・端末 identity・Discord 回答者・通知 outbox・GLAB 引き渡しを扱う。親仕様は [C++ 移行](../cpp-migration.md)。基準ソースは Aedilis local main `5289e15`。

本書だけで、TypeScript を読まずに同じ応答バイト列と DB 更新を再現できることを目標とする。識別子・パス・SQL・JSON キー・ステータス・エラー文字列はソースからそのまま写している。

## 0. 前提と表記

- C++ 版は PostgreSQL だけを扱う。Node 版の SQLite 分岐 (`migrateMeetings`・`migrateDiscordRespondents` の `db.exec`、`BEGIN IMMEDIATE`) は移植しない。SQLite DDL は PostgreSQL の必須列照合の参照としてだけ使う。
- 画面 (`public/src/meetings/*.ts`) は移植しない。ただし画面が呼ぶ API の契約 (本書の経路表) は変えない。
- 「直接経路」は `/api/meetings/*`、「GLAB 委譲経路」は `/api/integrations/glab/meetings/*` (`GLAB_MEETING_PREFIX`)。
- 時刻は UNIX epoch ミリ秒 (`Date.now()`、int64)。`now` は要求処理中にその都度読む (1 要求で 1 回に固定しない。Node 版も都度読む)。
- 「文字数」は JavaScript の `String.length` (UTF-16 code unit 数)。`trim()` は ECMAScript の WhiteSpace + LineTerminator (U+0009–U+000D, U+0020, U+00A0, U+1680, U+2000–U+200A, U+2028, U+2029, U+202F, U+205F, U+3000, U+FEFF) を両端から除く。
- JSON 応答は `JSON.stringify` と同じ書式 (空白なし、キーは本書の記載順)。`Content-Type: application/json` (charset なし、Hono `c.json`)。
- エラー応答はすべて `{"error":"<メッセージ>"}`。以下「`403 'X'`」は status 403、本文 `{"error":"X"}` を表す。
- 「汎用 503」は `503 '処理結果を確認できませんでした。再送前に現在の状態を確認してください'` を表す (会議ルーターの `onError` が `MeetingError` でも `SyntaxError` でもない例外に返すもの)。

## 1. 対象ファイル一覧

### 1.1 本領域のファイル

| ファイル | 行数 | 役割 | ドメイン (`spec/domains`) |
|---|---:|---|---|
| `server/meetings/scoped-sessions.ts` | 123 | `MeetingSessions`: ログイン試行 (nonce) と自前 session のメモリ管理、Cernere への bind/check/revoke/run 仲介。C-5・C-6 の contract-wrap | `meeting-scheduling` |
| `server/meetings/scoped-middleware.ts` | 60 | `scopedMeetings`: session Cookie の照合、旧資格情報の拒否、操作ごとのオンライン permit 消費と DB トランザクション | `meeting-scheduling` |
| `server/meetings/identity.ts` | 60 | `registeredActor`・`actorFor`・`ensureActor`・`linkActor`・`owns` (誰として要求を扱うか) | `meeting-scheduling` |
| `server/meetings/device-identity.ts` | 44 | 端末 Cookie (`<uuid>.<secret>`) の発行と照合 (salt 付き SHA-256) | `meeting-scheduling` |
| `server/meetings/cernere-login.ts` | 30 | nonce / session Cookie の設定・削除と login start/complete/logout | `meeting-scheduling` |
| `server/meetings/outbox.ts` | 84 | Discord 通知 outbox の常駐ワーカー | `meeting-scheduling` |
| `server/meetings/discord.ts` | 40 | Cernere から `discord_id` 取得、Discord REST 送信 | `meeting-scheduling` |
| `server/meetings/discord-handoff.ts` | 58 | `POST /:id/discord-handoff`・`DELETE /:id/discord-session` | `meeting-scheduling` |
| `server/meetings/discord-respondent.ts` | 53 | 会議限定 Discord 回答者 identity の確立と復元 | `meeting-scheduling` |
| `server/meetings/glab-handoff.ts` | 73 | `finalizeForGlab`、`POST /:id/glab-event/finalize`・`/cancel` | `meeting-scheduling` |
| `server/meetings/glab-handoff-state.ts` | 19 | `meeting_glab_handoff` DDL、`glabHandoff`・`requireLocalMeeting` | `meeting-scheduling` |
| `server/contracts/meeting-login.contract.ts` | 10 | C-5 の事後条件 | `meeting-scheduling` |

### 1.2 本領域が依存し、仕様に含めた周辺ファイル (所有は他領域)

| ファイル | 行数 | 本書で扱う範囲 | ドメイン |
|---|---:|---|---|
| `server/meetings/operation-policy.ts` | 33 | `meetingOperation` (scoped 要求の action/risk 分類、§2.5) | `meeting-scheduling` |
| `server/contracts/meeting-operation.contract.ts` | 4 | C-6 の事後条件 | `meeting-scheduling` |
| `server/meetings/routes.ts` | 237 | 会議ルーター共通ミドルウェア・`onError`・session 系ハンドラ (73–129 行) | `meeting-scheduling` |
| `server/meetings/config.ts` + `settings.json` | 44 + 7 | 本領域が使う設定値と起動時検査 | `meeting-scheduling` |
| `server/meetings/repository.ts` | 170 | `enqueue` (outbox 行の生成)、`finalize`・`cancel`・`requireReadable` の呼び出し契約 | `meeting-scheduling` |
| `server/vendor/cernere-composite/{composite,service-session,types}.ts` | — | Cernere への HTTP 契約 (§4.1)。固定版 `b2bc69cf2130c719fa4db3db9cdcf44f4c5f5836` | 未所属 |
| `server/booking-access/{request,context,policy}.ts` | — | `bookingPrincipal`・`verifyBookingContext`・`readAudience`・`canReadBooking` | 未所属 |
| `server/persistence/{database,postgres}.ts` | — | `prepare`・`transaction` の PostgreSQL 実装 (§3.3) | 未所属 |
| `server/lib/cernere-project-client.ts` | 349 | `request('managed_project','get_identity_claims',…)` (§4.2) | `persistence` |
| `server/lib/contract-runtime.ts` | 187 | Augur 観測の書式 (§8) | `persistence` |
| `server/glab/meeting-target.ts` | 91 | GLAB 委譲経路から glab-event を呼ぶ前段 (§2.3.14) | `glab-delegation` |

### 1.3 本領域を呼ぶ側 (grep で確認した全件)

| 呼び出し元 | 使うもの |
|---|---|
| `server/index.ts:106,195` | `startMeetingOutbox(db, cernereProjectClient, meetings)` と停止関数 |
| `server/index.ts:150-151,197` | `makeMeetingRouter` を `/api/meetings` に mount、`dispose()` (= `sessions.close()` + `composite.dispose()`) |
| `server/meetings/routes.ts` | `MeetingSessions`・`scopedMeetings`・`beginLogin`/`completeLogin`/`logout`・`actorFor`/`ensureActor`/`linkActor`・`discordIdentity`・`registerDiscordHandoff`・`registerGlabHandoff` |
| `server/meetings/repository.ts:3` | `glabHandoff`・`requireLocalMeeting` (handoff 済み会議の編集・中止を拒否) |
| `server/meetings/schema.ts` | `migrateDiscordRespondents`・`GLAB_HANDOFF_SCHEMA` (SQLite のみ) |
| `server/lib/database-bootstrap.ts:13` | PostgreSQL 起動時に `GLAB_HANDOFF_SCHEMA` を実行し、必須列照合に含める |
| `server/glab/meeting-target.ts:63` | `registeredActor`・`owns` |
| `server/glab/managed-meet-target.ts:44` | `registeredActor` |
| `server/meet/routes.ts:136,144` | `actorFor` (`/api/meet/:id` の GET/POST) |
| `test/*` | §9 の各テスト |

## 2. 経路表

### 2.1 マウントと共通ミドルウェア

`server/index.ts`:

- 全要求に CORS (`origin: '*'`, `allowMethods: GET, POST, PATCH, DELETE, OPTIONS`)。OPTIONS はここで応答される (service-runtime 領域)。
- `app.route('/api/meetings', meetingRouter)` (151 行)。
- `app.route('/api/integrations/glab/meetings', makeGlabMeetingTarget(db, meetingRouter, …))` (154 行)。GLAB 委譲経路は同じ会議ルーターを内側で再利用する。

会議ルーター (`makeMeetingRouter`) の共通ミドルウェアは登録順に次のとおり。直接経路・GLAB 委譲経路の両方の会議ルーター内経路に適用される。

**M1 本文上限** (`bodyLimit({ maxSize: 131072 })`)
- 要求に本文ストリームがある場合だけ働く (Node では GET/HEAD は本文なし)。
- `Content-Length` があり `Transfer-Encoding` が無い: `parseInt(Content-Length)` が 131072 を超えたら本文を読まずに `413 '入力が大きすぎます'`。
- それ以外 (chunked): 読みながら累計が 131072 を超えた時点で `413 '入力が大きすぎます'`。
- この 413 応答には M2 の `Cache-Control` は付かない (M2 より前で終わるため)。

**M2 同一サイト・JSON・レート制限** (全メソッドで先頭に `Cache-Control: no-store` を設定)
- メソッドが `GET`・`HEAD`・`OPTIONS` なら何もせず次へ。
- それ以外:
  1. `directSession` = pathname が正規表現 `/\/session(?:\/|$)/` に一致 (pathname 全体に対して。GLAB 委譲経路でも同じ)。
  2. `trustedProxy` = `!directSession` かつ `x-glab-booking-context` ヘッダが空でない かつ `bookingPrincipal(c).userId` が真。`bookingPrincipal` の HMAC 検証失敗は `Error('Invalid booking context')` → 汎用 503。
  3. `!trustedProxy` かつ (`origin` ヘッダ ≠ `new URL(AEDILIS_PUBLIC_URL).origin` (完全一致) または `sec-fetch-site` = `cross-site`) → `403 '同じサイトから操作してください'`。`origin` 欠落も不一致扱い。
  4. `content-type` を小文字化して `application/json` で始まらない (欠落を含む) → `400 'JSON形式で送信してください'`。
  5. レート制限 (§7.10): 接続元アドレス (`getConnInfo(c).remote.address ?? 'unknown'`) ごとに 60 秒窓で 121 回目から `429 '操作が多すぎます。1分後にお試しください'`。表が 10000 件で新しいアドレスは `429 '時間をおいて再度お試しください'`。
- 3→4→5 の順。403/400 で落ちた要求はレートの数に入らない。

**M3 `scopedMeetings`** (詳細は §2.3.0)。

**E `onError`** (会議ルーター)
- `MeetingError` → その status と `{"error": message}`。
- `SyntaxError` (どこで起きた JSON 解析失敗でも: 要求本文、Cernere・Concordia・Discord の応答本文を含む) → `400 '入力形式が不正です'`。
- その他 → `console.error('[meetings] request failed', err.name)` を記録し汎用 503。
- `c.header()` で先に積んだヘッダ (`Cache-Control: no-store`、削除用 `Set-Cookie`) はエラー応答にも残る (Hono の prepared headers)。

**Hono の登録順による前段の違い** (C++ のルート表で再現が必要)

`routes.ts` は `app.use('/:id', requireReadable)`・`app.use('/:id/*', requireReadable)` を 186–187 行で登録する。Hono は「登録順に並べた一致ハンドラを、`next()` を呼ばないハンドラで打ち切る」ため:

- 186 行より前に登録された経路 (`/config`・`/facilities`・`/session*`・`/mine`・`GET /`・`POST /`・`/:id/discord-handoff`・`/:id/discord-session`) には `requireReadable` が**走らない**。
- `/:id/glab-event/*` は 207 行 (`registerGlabHandoff`) で登録されるため、`requireReadable` (`/:id/*`) → GLAB 由来の確認 → ハンドラの順で走る。

### 2.2 経路一覧

| # | メソッド | 完全パス | 前段 (M1〜M3 の後) | 概要 |
|---|---|---|---|---|
| 1 | GET | `/api/meetings/config` | M3 免除 | 画面のログイン設定 (meetings-core と共有) |
| 2 | POST | `/api/meetings/session` | M3 (cookie 時は `meetings.session.ensure`) | 現在の identity を確保し状態を返す |
| 3 | POST | `/api/meetings/session/login/start` | M3 免除 | PKCE ログイン開始 (nonce 発行) |
| 4 | POST | `/api/meetings/session/login/complete` | M3 免除 | code+verifier 交換、自前 session 発行 |
| 5 | POST | `/api/meetings/session/link` | M3 (cookie 時は `meetings.session.link`) | 端末 identity を Cernere 利用者へ結び付け |
| 6 | POST | `/api/meetings/session/logout` | M3 免除 | ローカル失効 → リモート revoke |
| 7 | POST | `/api/meetings/session/notifications` | M3 (`meetings.notifications.update`) | Discord 通知の有効/無効 |
| 8 | GET | `/api/meetings/session/notifications` | M3 (`meetings.notifications.read`) | 自分宛て通知の直近 20 件 |
| 9 | POST | `/api/meetings/session/notifications/retry` | M3 (`meetings.notifications.retry`) | 失敗通知を再送待ちへ戻す |
| 10 | POST | `/api/meetings/:id/discord-handoff` | M3 (cookie 時は必ず 403) | Discord 回答者 identity の確立 |
| 11 | DELETE | `/api/meetings/:id/discord-session` | M3 (cookie 時は必ず 403) | Discord 回答者 Cookie の解除 |
| 12 | POST | `/api/meetings/:id/glab-event/finalize` | M3 → `requireReadable` → GLAB 由来確認 | GLAB 予定への確定と snapshot 保存 |
| 13 | POST | `/api/meetings/:id/glab-event/cancel` | M3 → `requireReadable` → GLAB 由来確認 | GLAB 側からの中止 |
| 14 | POST | `/api/integrations/glab/meetings/:id/glab-event/finalize` | GLAB 委譲ゲート → 外側トランザクション → 会議ルーターの 12 と同じ連鎖 | 12 の委譲経路 |
| 15 | POST | `/api/integrations/glab/meetings/:id/glab-event/cancel` | 同上 | 13 の委譲経路 |

GLAB 委譲経路では `/session*`・`/config`・`/facilities`・`HEAD` などは分類されず `403 {"error":"unclassified_glab_operation"}` になる (`glabMeetingOperation`、glab-delegation 領域)。

### 2.3 経路ごとの詳細

#### 2.3.0 M3 `scopedMeetings` (全会議ルーター経路に適用)

入力: pathname、メソッド、ヘッダ `authorization`・`cookie`・`x-glab-booking-context`、Cookie `__Host-aedilis_meeting_session`、本文。

1. `path` = pathname から先頭の `/api/meetings` を 1 回だけ除いたもの。空なら `/`。GLAB 委譲経路 (`/api/integrations/...`) は除去されず全体のまま。
2. `meetingAuth` = null に初期化。
3. `path` が `/config`・`/session/login/start`・`/session/login/complete`・`/session/logout` のいずれか → 次へ (以下を行わない)。
4. `x-glab-booking-context` が空 かつ (`authorization` ヘッダが存在する (空文字でも存在扱い) または `cookie` ヘッダが `/(?:^|;\s*)cernere_token=/` に一致 または 文脈に `auth` が設定済み) → `401 '会議専用のログインをやり直してください'`。Cookie 削除はしない。
   - 直接経路で `auth` が設定されることはない (`auth` を設定するのは GLAB 委譲ゲートだけで、それはヘッダ必須)。
5. session Cookie の値 (§2.4 の解析規則) が無い・空 → 次へ (guest / 端末 / Discord 回答者 / 署名付き GLAB の各経路に委ねる)。
6. `x-glab-booking-context` が空でない → `403 '認証経路を混在させないでください'`。
7. `sessions` 未構成 → `503 'ログイン設定を確認してください'` (本番では起動時検査により到達しない)。
8. `sessions.check(id)` (§7.3)。例外時は `Set-Cookie: __Host-aedilis_meeting_session=; Max-Age=0; Path=/; HttpOnly; Secure; SameSite=Strict` を積んでから再送出 (`MeetingError` ならその status、他は汎用 503。guest へ降格しない)。
9. `meetingAuth = { userId: user.id, displayName: user.displayName, role: user.role, projectKey: 'aedilis', isAdmin: false }`。
10. `operation = meetingOperation(method, path)` (§2.5)。未分類は `403 '許可された操作ではありません'` (8 の remote check の後に判定される)。
11. `body` = `GET`/`HEAD` なら `''`、他は本文全体 (UTF-8 として復号した文字列)。
12. `sessions.run(id, { action: operation.action, resource: pathname + search, body, requestId: randomUUID() }, operation.risk, authorize, execute)` (§7.4)。`resource` は WHATWG URL で正規化した pathname と search (`?` 付き、空クエリなら空文字)。
13. `authorize()`:
    - `actor = actorFor(db, c)`。`actor.userId !== user.id` → false。
    - `operation.meetingId` があれば: `repo.requireReadable(meetingId, actor)` (読めなければ `404 '会議が見つかりません'` を投げる → その 404 が応答になる)、`row = repo.get(meetingId)`、`operation.owner` かつ `!owns(actor, row.owner_id)` → false、`operation.responseId` があれば `SELECT owner_id FROM meeting_response WHERE id=? AND meeting_id=?` が無いか `!owns(actor, owner_id)` → false。
    - それ以外 true。
14. `execute(authorizeCurrent)`: DB トランザクション (§3.3) を開始し、その中で `authorizeCurrent()` (= session がまだ現行 かつ `authorize()` かつ session がまだ現行) が false → `403 '対象を操作する権限がありません'`。true ならハンドラを実行。ハンドラが例外 (応答はエラー JSON) を出したら同じ例外を再送出してロールバックする。
15. `run` 内の失敗の応答:
    - `current(id)` が無い → `401 'ログインが失効しました'`。
    - permit 準備・authorize・consume の失敗、`authorizeResource` が false (`Error('Service resource access denied')`) → 汎用 503。
    - `authorize()` が `MeetingError` を投げた → その status。
    - execute 直前に session が現行でない → `401 'ログインが失効しました'`。
    - COMMIT 失敗 → 汎用 503 (ハンドラが積んだ `Set-Cookie` は残る)。

本 middleware が成功した場合も、トランザクション中にハンドラの応答が確定し、COMMIT 後にそのまま返る。

#### 2.3.1 GET `/api/meetings/config`

- M1 (本文なし)、M2 (`Cache-Control: no-store` のみ)、M3 免除。
- 200: `{"publicUrl":"<AEDILIS_PUBLIC_URL の origin>","googleClientId":"<AEDILIS_GOOGLE_CLIENT_ID を trim、無ければ ''>","discordEnabled":<Discord bot token があれば true>,"cernereUrl":"<cernerePublicUrl>","cernereClientId":"<CERNERE_PROJECT_CLIENT_ID を trim、無ければ ''>"}`。
- secret・token は返さない。meetings-core 領域の仕様と重複する場合は同一内容とする。

#### 2.3.2 POST `/api/meetings/session`

- 本文は読まない (ただし M2 で `content-type: application/json` 必須)。
- guest (session Cookie なし):
  1. `actor = actorFor(db, c)` (§7.6)。
  2. `ensureActor(db, c, actor, secure)` (§7.7): `actor.current` が無ければ identity を作り、`actor.userId` が null なら端末 Cookie を発行。
  3. 200 `{"linked":<!!actor.userId>,"notifications":<actor.identities のいずれかの notify === 1>}`。
- scoped: M3 の `meetings.session.ensure` / `important` で包み、同じ処理をトランザクション内で行う。`linked` は true。
- `Set-Cookie` (guest で新規端末のとき): `aedilis_meeting_device=<uuid>.<secret>; Max-Age=15552000; Path=/api/meetings; HttpOnly; Secure; SameSite=Lax` (`AEDILIS_PUBLIC_URL` が https でなければ `; Secure` を付けない)。

#### 2.3.3 POST `/api/meetings/session/login/start`

- M2: session 経路なので Origin 例外なし。M3 免除。本文は読まない。
- `requireSessions()`: `sessions` が無い、または `AEDILIS_PUBLIC_URL` の origin が `https:` で始まらない → `503 'HTTPSとCernereログイン設定を確認してください'`。
- `previous` = Cookie `__Host-aedilis_login_nonce` の値。`sessions.beginLogin(previous)` (§7.2):
  - `cancelLogin(previous)`、期限切れの掃除、試行数 ≥ 10000 → `429 '時間をおいてログインしてください'`。
  - nonce = 32 byte 乱数の base64url (43 文字)、期限 `now + 300000`。
- 200 `{"nonce":"<nonce>"}`、`Set-Cookie: __Host-aedilis_login_nonce=<nonce>; Max-Age=300; Path=/; HttpOnly; Secure; SameSite=Strict`。

#### 2.3.4 POST `/api/meetings/session/login/complete`

- M3 免除。評価順: `requireSessions()` (503) → 本文 JSON 解析 (`400 '入力形式が不正です'`: 不正 JSON・空本文・null・配列・非オブジェクト) → 以下。
- 本文: `{ "nonce": string, "code": string, "verifier": string }`。他のキーは無視。
- 手順:
  1. `nonce` = Cookie `__Host-aedilis_login_nonce`。Cookie が無い、`body.nonce !== nonce` (厳密一致)、`code` が文字列でない、`verifier` が文字列でない → `403 'ログインをやり直してください'`。
  2. `sessions.logout(<Cookie __Host-aedilis_meeting_session の値>)` (nonce なし)。既存 session があれば remote revoke。revoke 失敗 → 汎用 503 (この時点で nonce 試行は未消費のまま)。
  3. `sessions.completeLogin(nonce, code, verifier)` (§7.2)。
  4. 成功時 `Set-Cookie` を次の順で積む:
     - `__Host-aedilis_login_nonce=; Max-Age=0; Path=/; HttpOnly; Secure; SameSite=Strict`
     - `__Host-aedilis_meeting_session=<session.id>; Max-Age=<max(1, floor((session.expiresAt - now) / 1000))>; Path=/; HttpOnly; Secure; SameSite=Strict`
  5. 200 `{"ok":true}`。
- `completeLogin` の失敗 status:
  - `403 'ログインをやり直してください'`: 試行が無い・claim 済み・取消済み・期限切れ、`verifier` が `^[A-Za-z0-9._~-]{43,128}$` に不一致、`code` が空、`code.length > 2048`。
  - `401 'ログインが中断されました'`: 交換の後に試行が取り消された・期限切れ・置き換えられた。
  - `401 'ログインが失効しました'`: bind 後に試行が現行でない、`grant.projectKey !== 'aedilis'`、`grant.user.id !== exchanged.user.id`、期限が数値でない・`≤ now`・`> now + 900000`。
  - `429 '時間をおいてログインしてください'`: 掃除後も session 数 ≥ 10000。
  - 汎用 503: Cernere 交換・bind・project 認証の通信失敗、非 2xx、応答形式不正。
  - `400 '入力形式が不正です'`: Cernere 応答本文が JSON でない (偶発的だが現行挙動)。
  - bind 済みで 401/429 になった場合、grant を remote revoke する (失敗は無視)。ローカル session は公開しない。
- 失敗時は Cookie を変更しない。

#### 2.3.5 POST `/api/meetings/session/link`

- 本文は読まない。
- `actor = actorFor(db, c)`、`linkActor(db, c, actor, secure)`:
  1. `actor.userId` が null → `401 'Cernereへのログインが必要です'`。
  2. `device = deviceIdentity(db, Cookie aedilis_meeting_device)` (meetingId なし。§7.8)。
  3. `device` があればトランザクション内で: `device.user_id` があり `≠ actor.userId` → `409 '別のアカウントに登録済みです'`。それ以外は `UPDATE meeting_identity SET user_id = ? WHERE id = ?` と `DELETE FROM meeting_device WHERE owner_id = ?`。
  4. 端末 Cookie を削除: `aedilis_meeting_device=; Max-Age=0; Path=/api/meetings; HttpOnly; Secure; SameSite=Lax` (`secure` が false なら `; Secure` なし)。端末 Cookie が無くても削除ヘッダは出す。409 のときは出さない。
- 200 `{"ok":true}`。
- 直接経路で `actor.userId` を持てるのは scoped session だけなので、実質 scoped (`meetings.session.link` / `important`) で到達する。

#### 2.3.6 POST `/api/meetings/session/logout`

- M3 免除。本文は読まない。
- `requireSessions()` (503) → `Set-Cookie` を順に積む:
  - `__Host-aedilis_meeting_session=; Max-Age=0; Path=/; HttpOnly; Secure; SameSite=Strict`
  - `__Host-aedilis_login_nonce=; Max-Age=0; Path=/; HttpOnly; Secure; SameSite=Strict`
- `sessions.logout(<要求の session Cookie>, <要求の nonce Cookie>)` (§7.2)。remote revoke の失敗 → 汎用 503 (上の削除 Cookie は付いたまま。ローカル失効は済んでいる)。
- 200 `{"ok":true}`。

#### 2.3.7 POST `/api/meetings/session/notifications`

- 評価順: `actor = actorFor(db, c)` → 本文 JSON 解析 (400) → 以下。
- 本文: `{ "enabled": boolean }`。
- `actor.userId` が null → `401 'Cernereにログインしてください'`。
- `typeof enabled !== 'boolean'` → `400 '通知設定が不正です'`。
- `enabled` が true:
  - Discord bot token が無い → `503 'Discord通知は管理者による設定待ちです'`。
  - `discordIdentity(client, actor.userId)` (§4.2): 照会失敗 → `503 'CernereのDiscord連携権限を確認できません'`、`discord_id` が `^\d{10,25}$` でない → `409 'CernereでDiscordアカウントを連携してください'`。
- `UPDATE meeting_identity SET notify=? WHERE user_id=?` (`1`/`0`, userId)。
- 200 `{"ok":true}`。
- scoped 時はこの全体 (Cernere WS 照会を含む) が DB トランザクション内で走る (§10.5 の R1)。

#### 2.3.8 GET `/api/meetings/session/notifications`

- `actor.userId` が null → `401 'Cernereにログインしてください'`。
- SQL (§3.2 の N2) の結果をそのまま返す。200 `{"items":[{"id":"…","event":"…","status":"…","attempts":<数値>,"error":<文字列 または null>}, …]}` (最大 20 件、`created_at` 降順)。
- `attempts` は JSON の数値 (PostgreSQL の int8 を数値へ変換。2^53 超は Node 版では例外 → 汎用 503)。

#### 2.3.9 POST `/api/meetings/session/notifications/retry`

- 本文は読まない。
- `401 'Cernereにログインしてください'` → bot token なし `503 'Discord通知は管理者による設定待ちです'` → `discordIdentity` (503 / 409) → SQL N3 → 200 `{"ok":true}`。

#### 2.3.10 POST `/api/meetings/:id/discord-handoff`

- `requireReadable` は走らない。session Cookie があると M3 の 10 で `403 '許可された操作ではありません'` (remote check の後)。
- `meetingId` = パス変数 (Hono は `%` を含むと `decodeURIComponent`、失敗時は §2.4 の tryDecode と同じ規則)。形式検査なし。
- 手順:
  1. `requireGuestMeeting`: 会議が無い → `404 '会議が見つかりません'`。`state !== 'open'` または `guest_responses !== 1` または公開範囲 (`readAudience`) が `public` でない → `403 'この予定ではDiscordからの回答を受け付けていません'`。
  2. 本文 JSON 解析 (400 `'入力形式が不正です'`)。`code` が文字列で `^[A-Za-z0-9_-]{43}$` に一致しない → `400 'Discordの回答ボタンから新しいリンクを取得してください'`。
  3. Concordia 未設定 (`discordHandoffUrl` または `discordHandoffGuildId` が空) → `503 'Discord本人確認は設定待ちです'`。
  4. Concordia へ消費要求 (§4.3)。通信失敗・時間切れ・リダイレクト → `503 '本人確認を完了できませんでした。Discordで新しいリンクを取得してください'` (再試行しない)。非 2xx → `403 'リンクが期限切れ・使用済み、または組織への所属を確認できません。Discordで取得し直してください'`。
  5. 応答本文 JSON 解析 (不正 JSON は `400 '入力形式が不正です'`、オブジェクトでない → `400 '入力形式が不正です'`)。§7.12 の検査に落ちる → `403 'Discordの本人確認結果を検証できませんでした'`。
  6. `requireGuestMeeting` を再実行 (通信中に閉じた・非公開化した会議を拒否)。
  7. `establishDiscordRespondent` (§7.9) をトランザクションで実行し、Cookie `aedilis_discord_respondent=<uuid>.<secret>; Max-Age=43200; Path=/api/meetings/<meetingId>; HttpOnly; Secure; SameSite=Lax` を発行 (`secure` false なら `; Secure` なし)。
  8. 200 `{"linked":true,"displayName":"<proof.displayName をそのまま (trim しない)>"}`。

#### 2.3.11 DELETE `/api/meetings/:id/discord-session`

- `requireReadable` は走らない。session Cookie があると `403 '許可された操作ではありません'`。本文は読まない (M2 により `content-type: application/json` は必須)。
- `cookie` = Cookie `aedilis_discord_respondent`。`deviceIdentity(db, cookie, :id)` が identity を返した場合のみ `DELETE FROM meeting_device WHERE id=?` (Cookie 値の `.` より前)。
- 常に `Set-Cookie: aedilis_discord_respondent=; Max-Age=0; Path=/api/meetings/<:id>; HttpOnly; Secure; SameSite=Lax` を積み 200 `{"ok":true}`。
- `:id` (復号後) に `;`・CR・LF が含まれると Hono の Cookie 直列化が例外 → 汎用 503 (DB 削除は済んでいる可能性がある)。

#### 2.3.12 POST `/api/meetings/:id/glab-event/finalize` (直接経路)

前段: M1 → M2 (`x-glab-booking-context` と検証済み利用者があれば Origin 免除) → M3 → `requireReadable(:id, actorFor)` (無い・読めない → `404 '会議が見つかりません'`) → GLAB 由来確認 (`bookingPrincipal(c).source !== 'glab'` → `403 'GLABから操作してください'`) → ハンドラ。

- 直接経路での利用者 identity は、`x-glab-booking-context` がある場合だけ `readIdentity` (Cernere PASETO の Bearer または `cernere_token` Cookie、auth 領域) から得る。ヘッダが無ければ 403 で終わる。session Cookie との同時提示は M3 で 403。
- 本文: `{ "slotId": string (trim 後 1..64 文字), "revision": 安全整数 ≥ 1 }`。評価順は 本文 JSON 解析 → `text(slotId, 64, true)` (`400 '文字数・必須項目を確認してください（最大64文字）'`) → `revision(revision)` (`400 '版番号が不正です'`) → `actorFor`。
- `finalizeForGlab` (§7.13) の戻り値 snapshot を 200 で返す: `{"meetingId":"…","title":"…","description":"…","createdBy":"<Cernere user id>","slot":<候補オブジェクト>,"facilityId":<文字列 または null>,"reservationId":<文字列 または null>}`。
- 同じ slot での再試行は保存済み snapshot をそのまま返す (C++ では保存テキストを再直列化せず返すことを推奨)。

#### 2.3.13 POST `/api/meetings/:id/glab-event/cancel` (直接経路)

- 前段は 2.3.12 と同じ。本文は読まない。
- トランザクション内で: 会議が無い → `404 '会議が見つかりません'`、`!owns(actor, owner_id)` → `403 'この端末・アカウントには編集権限がありません'`、handoff 行が無い → `409 'GLABへの引き継ぎがありません'`、`state !== 'cancelled'` なら `repo.cancel(id, row.revision, actor, true)` (§7.13)。
- 200 `{"ok":true}` (中止済みでも 200。冪等)。

#### 2.3.14 GLAB 委譲経路 (#14・#15)

- 前段 (glab-delegation 領域、`server/glab/request-gate.ts`・`meeting-target.ts`):
  - `Cache-Control: private, no-store` (会議ルーター M2 で `no-store` に上書きされる)。
  - 分類: `meetings.glab-event.finalize` / `meetings.glab-event.cancel`、risk `important`、`owner: true`、本文上限 64 KiB、`x-glab-booking-context` 必須。パスの `:id` は `^[0-9a-f-]{36}$` (大文字小文字無視)。
  - `Authorization: Cernere-Delegation <43 文字>` と `x-cernere-request-id` (1..128 文字、`,` なし) 必須、`cookie` ヘッダがあれば拒否 → `401 {"error":"scoped_delegation_required"}`。
  - 委譲の消費に成功したら `auth` = 委譲元利用者。外側トランザクション内で `registeredActor` → `requireReadable` (404) → `requireOwner` (`403 'この端末・アカウントには編集権限がありません'`) → 会議ルーター (2.3.12/2.3.13 と同じ連鎖) → 応答が非 2xx ならロールバックして応答は保持。
- 会議ルーター内では M3 の legacy 検査はヘッダありで省略、Cookie は無いので guest 扱いで通過し、`actorFor` は `auth` から利用者を得る。

### 2.4 Cookie

| 名前 | 値 | 属性 | 設定 | 削除 |
|---|---|---|---|---|
| `__Host-aedilis_login_nonce` | 43 文字 base64url | `Max-Age=300; Path=/; HttpOnly; Secure; SameSite=Strict` | login/start | login/complete 成功時、logout |
| `__Host-aedilis_meeting_session` | 43 文字 base64url (session ID) | `Max-Age=<1..900>; Path=/; HttpOnly; Secure; SameSite=Strict` | login/complete 成功時 | logout、M3 の check 失敗時 |
| `aedilis_meeting_device` | `<小文字 UUID>.<43 文字 base64url>` | `Max-Age=15552000; Path=/api/meetings; HttpOnly; [Secure;] SameSite=Lax` | `ensureActor` (guest で identity 新規作成時) | `linkActor` |
| `aedilis_discord_respondent` | 同上 | `Max-Age=43200; Path=/api/meetings/<meetingId>; HttpOnly; [Secure;] SameSite=Lax` | discord-handoff 成功時 | discord-session |

直列化 (Hono `serialize` と同一):
- 形式 `<name>=<encodeURIComponent(value)>` の後に属性を `; Max-Age=<n>`、`; Path=<path>`、`; HttpOnly`、`; Secure`、`; SameSite=<Strict|Lax>` の順で付ける (`Domain`・`Expires` は使わない)。本領域の値はすべて非予約文字なので符号化で変化しない。
- 削除は値を空、`Max-Age=0` にした同じ属性列。
- `Set-Cookie` は 1 Cookie につき 1 ヘッダで追加する (連結しない)。
- `__Host-` 名は `Secure` かつ `Path=/` でなければ例外 (実装上は常に満たす)。
- `Path`・`SameSite` に `;`・CR・LF を含むと例外 (→ 汎用 503)。

解析 (Hono `getCookie(c, name)` と同一。C++ で再現する):
1. `Cookie` ヘッダが無い・空 → 無し。
2. ヘッダ文字列に `name` が部分文字列として現れない → 無し。
3. `;` で分割した各片について: `=` が無ければ飛ばす。`=` より前を空白 (U+0020)・タブで両端 trim した名前が `name` と異なれば飛ばす。値を同様に trim し、先頭が `"` かつ末尾が `"` なら両端 1 文字ずつ除く (1 文字 `"` は空になる)。値が `^[ !#-:<-[\]-~]*$` に一致すれば採用して終了。一致しなければ次の片を見る。
4. 採用値に `%` があれば `decodeURIComponent`。失敗したら `(?:%[0-9A-Fa-f]{2})+` の連なりごとに復号を試み、失敗した連なりはそのまま残す。
- `Cookie` ヘッダが複数ある場合は値を `; ` で連結した 1 本として扱う (Node の `http` が受信時に連結する)。

### 2.5 scoped 要求の操作分類 (`meetingOperation(method, path)`)

`path` は §2.3.0 の 1 で求めたもの。まず完全一致表:

| `method path` | action | risk |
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

一致しなければ正規表現 `^\/([^/]+)(?:\/(finalize|responses)(?:\/([^/]+))?)?$` を当て、`meetingId`=1 群、`kind`=2 群、`responseId`=3 群とする。`method + ' ' + (kind ?? '')` を次で引く:

| キー | action |
|---|---|
| `GET ` | `meetings.read` |
| `PATCH ` | `meetings.update` |
| `DELETE ` | `meetings.cancel` |
| `POST finalize` | `meetings.finalize` |
| `POST responses` | `meetings.response.create` |
| `PATCH responses` | `meetings.response.update` |
| `DELETE responses` | `meetings.response.delete` |

- 採用条件: action があり、`kind === 'responses'` なら (`POST` は `responseId` 無し、他は有り)、それ以外は `responseId` 無し。
- 結果: `{ action: 'meetings.' + name, risk: method === 'GET' ? 'sensitive_read' : 'important', meetingId, owner: (kind 無し かつ method ≠ GET) または kind === 'finalize', responseId }`。
- どれにも当たらない → `403 '許可された操作ではありません'`。例: `HEAD` 全般、`POST /:id/discord-handoff`、`DELETE /:id/discord-session`、`/:id/glab-event/*`、`POST /finalize`。`GET /session` は `meetingId='session'` の `meetings.read` になる (その後 `requireReadable` が 404)。
- action と risk は Cernere の permit 応答の `risk` と一致しなければならない (§7.4)。この表が Cernere の管理者 `service_operations` 設定の原典。

## 3. 永続化

### 3.1 所有テーブル (PostgreSQL)

PostgreSQL の表はデータ移行 (`scripts/site/postgres-transfer.mjs`) が SQLite スキーマから生成する (INTEGER→`BIGINT` (int8)、TEXT→`TEXT`、外部キーは `DEFERRABLE INITIALLY DEFERRED`、UNIQUE 制約は `<table>_transfer_unique_<n>` の一意索引)。C++ は表を作らず、起動時に必須列を照合する (段階 2)。例外として `meeting_glab_handoff` だけは Node 版と同じく起動時に次の文を実行する:

```sql
CREATE TABLE IF NOT EXISTS meeting_glab_handoff (
  meeting_id TEXT PRIMARY KEY REFERENCES meeting_poll(id), snapshot_json TEXT NOT NULL
)
```

基準となる SQLite DDL (`server/meetings/schema.ts`・`discord-respondent.ts`、照合用の正本):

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
CREATE TABLE IF NOT EXISTS meeting_outbox (
  id TEXT PRIMARY KEY, meeting_id TEXT NOT NULL REFERENCES meeting_poll(id) ON DELETE CASCADE,
  recipient_id TEXT NOT NULL REFERENCES meeting_identity(id), event TEXT NOT NULL,
  status TEXT NOT NULL DEFAULT 'pending', attempts INTEGER NOT NULL DEFAULT 0,
  due_at INTEGER NOT NULL, last_error TEXT, message_id TEXT, created_at INTEGER NOT NULL
);
CREATE INDEX IF NOT EXISTS meeting_outbox_due ON meeting_outbox(status, due_at);
CREATE TABLE IF NOT EXISTS meeting_discord_respondent (
  meeting_id TEXT NOT NULL REFERENCES meeting_poll(id) ON DELETE CASCADE,
  discord_user_id TEXT NOT NULL, guild_id TEXT NOT NULL, display_name TEXT NOT NULL,
  owner_id TEXT NOT NULL UNIQUE REFERENCES meeting_identity(id),
  PRIMARY KEY(meeting_id,guild_id,discord_user_id)
)
```

必須列照合 (`information_schema.columns` の `table_schema='public'`、`udt_name`):

| 表 | 列: udt_name |
|---|---|
| `meeting_identity` | `id`: text, `user_id`: text, `notify`: int8, `created_at`: int8 |
| `meeting_device` | `id`: text, `owner_id`: text, `salt`: text, `digest`: text, `expires_at`: int8 |
| `meeting_outbox` | `id`, `meeting_id`, `recipient_id`, `event`, `status`: text, `attempts`: int8, `due_at`: int8, `last_error`, `message_id`: text, `created_at`: int8 |
| `meeting_discord_respondent` | `meeting_id`, `discord_user_id`, `guild_id`, `display_name`, `owner_id`: text |
| `meeting_glab_handoff` | `meeting_id`, `snapshot_json`: text |

本領域が所有する ALTER ADD COLUMN は無い (`meeting_poll`・`meeting_response` の追加列は meetings-core 領域)。

値の不変条件:
- `meeting_identity.notify` は 0 か 1。`user_id` が null の identity は端末または Discord 回答者。
- `meeting_device.salt` は 32 文字の小文字 16 進 (データ移行が `^[a-f0-9]{32}$` を要求)、`digest` は 64 文字の小文字 16 進。照合は任意文字列の salt を受け付ける (§9 のテスト)。
- `meeting_outbox.status` は `pending`・`sent`・`skipped`・`failed`。`event` は §7.11 の 6 種。`last_error` は `discord_http_<status>` または `identity_or_delivery_unavailable` だけ (相手の応答・token・本文は保存しない)。
- `meeting_glab_handoff.snapshot_json` は一度書いたら更新・削除しない (中止後も墓標として残す)。

### 3.2 SQL 文 (ソースのまま。PostgreSQL では `?` を出現順に `$1, $2, …` へ置換。文字列・識別子・コメント内の `?` は置換しない)

identity.ts
- I1 `SELECT id, user_id, notify FROM meeting_identity WHERE user_id = ? ORDER BY created_at`
- I2 `INSERT INTO meeting_identity(id,user_id,created_at) VALUES(?,?,?)` (uuid, userId または NULL, now)
- I3 `UPDATE meeting_identity SET user_id = ? WHERE id = ?`
- I4 `DELETE FROM meeting_device WHERE owner_id = ?`

device-identity.ts
- D1 `SELECT owner_id,salt,digest FROM meeting_device WHERE id=? AND expires_at>?` (id, now)
- D2 `SELECT meeting_id FROM meeting_discord_respondent WHERE owner_id=?`
- D3 `SELECT id,user_id,notify FROM meeting_identity WHERE id=?`
- D4 `DELETE FROM meeting_device WHERE expires_at<=?` (now)
- D5 `INSERT INTO meeting_device(id,owner_id,salt,digest,expires_at) VALUES(?,?,?,?,?)` (uuid, ownerId, salt, digest, now + lifetime×1000)

discord-respondent.ts
- R1 `SELECT display_name FROM meeting_discord_respondent WHERE meeting_id=? AND owner_id=?`
- R2 `SELECT owner_id FROM meeting_discord_respondent WHERE meeting_id=? AND guild_id=? AND discord_user_id=?`
- R3 `INSERT INTO meeting_identity(id,user_id,notify,created_at) VALUES(?,NULL,0,?)`
- R4 `INSERT INTO meeting_discord_respondent(meeting_id,discord_user_id,guild_id,display_name,owner_id) VALUES(?,?,?,?,?)`
- R5 `UPDATE meeting_discord_respondent SET display_name=? WHERE owner_id=?`

discord-handoff.ts
- H1 `DELETE FROM meeting_device WHERE id=?`

scoped-middleware.ts
- S1 `SELECT owner_id FROM meeting_response WHERE id=? AND meeting_id=?`

routes.ts (session 系)
- N1 `UPDATE meeting_identity SET notify=? WHERE user_id=?`
- N2 (改行と字下げもこのまま)
  ```sql
  SELECT o.id,o.event,o.status,o.attempts,o.last_error AS error FROM meeting_outbox o
        JOIN meeting_identity i ON i.id=o.recipient_id WHERE i.user_id=? ORDER BY o.created_at DESC LIMIT 20
  ```
- N3
  ```sql
  UPDATE meeting_outbox SET status='pending',attempts=0,due_at=?,last_error=NULL WHERE status='failed'
        AND recipient_id IN (SELECT id FROM meeting_identity WHERE user_id=? AND notify=1)
  ```
  (now, userId)

outbox.ts
- O1 `SELECT * FROM meeting_outbox WHERE status='pending' AND due_at<=? ORDER BY due_at LIMIT 5` (now)
- O2 `UPDATE meeting_outbox SET due_at=? WHERE id=? AND status='pending' AND due_at<=?` (now + 120000, id, now)。影響行数 0 ならその行を飛ばす
- O3 `SELECT user_id,notify FROM meeting_identity WHERE id=?` (recipient_id)
- O4 `UPDATE meeting_outbox SET status='skipped' WHERE id=?`
- O5 `SELECT i.user_id FROM meeting_poll p JOIN meeting_identity i ON i.id=p.owner_id WHERE p.id=?`
- O6 `UPDATE meeting_outbox SET status='sent',message_id=?,last_error=NULL WHERE id=?`
- O7 `UPDATE meeting_outbox SET attempts=?,status=?,due_at=?,last_error=? WHERE id=?`

glab-handoff-state.ts / glab-handoff.ts
- G1 `SELECT snapshot_json FROM meeting_glab_handoff WHERE meeting_id=?`
- G2 `INSERT INTO meeting_glab_handoff(meeting_id,snapshot_json) VALUES(?,?)`

本領域が呼ぶ他領域の SQL (参照のみ)
- `SELECT * FROM meeting_poll WHERE id = ?` (`repo.get`)
- `SELECT * FROM booking_audience WHERE resource_type=? AND resource_id=?` (`readAudience`。行が無ければ `public`)
- `SELECT reservation_id FROM meeting_facility_reservation WHERE meeting_id=?` (`linkedReservation`)
- outbox 行の生成 (`repo.enqueue`): `SELECT user_id FROM meeting_identity WHERE id=? AND notify=1` と `INSERT INTO meeting_outbox(id,meeting_id,recipient_id,event,due_at,created_at) VALUES(?,?,?,?,?,?)` (uuid, meetingId, owner, event, now, now)

### 3.3 トランザクションと advisory lock (Node 版 `PostgresDatabase` の挙動。C++ は同じ外形にする)

- 明示トランザクション: プールから接続を取り `BEGIN` → `SELECT pg_advisory_xact_lock(17502, 2)` → 作業 → `COMMIT`。失敗時 `ROLLBACK`。
- トランザクション内の各文は `SAVEPOINT aedilis_statement_<n>` → 文 → `RELEASE SAVEPOINT …` (失敗時 `ROLLBACK TO SAVEPOINT …` と `RELEASE`)。文の失敗でトランザクション全体は壊れない。
- 入れ子のトランザクションは `SAVEPOINT aedilis_nested_<n>` (成功 `RELEASE`、失敗 `ROLLBACK TO` + `RELEASE`)。
- トランザクション外の書き込み (`run`) は、それ 1 文だけの明示トランザクション (advisory lock 付き) になる。トランザクション外の読み取りはロックなしでプールに直接投げる。
- プロセス内では DB 作業がすべて 1 本の待ち行列で直列化される (トランザクション実行中は他要求の読み取りも待つ)。
- プール: 最大 4、接続待ち 5000 ms、idle 30000 ms、`statement_timeout` 10000 ms、`application_name` = `aedilis`。int8 は数値へ変換し、安全整数を超えたら例外。
- DB 例外は `Error('Database operation failed')` に置き換え、`code` だけ (`23505`→`SQLITE_CONSTRAINT_UNIQUE` など) を残す。本領域ではすべて汎用 503 になる。

本領域のトランザクション境界:

| 処理 | 境界 |
|---|---|
| scoped 要求 (M3) | remote `authorize`・`consume` の**後**にトランザクションを開始し、ACL 再照合とハンドラ全体を含める (Cernere 消費とは分散トランザクションではない) |
| `linkActor` | I3・I4 を 1 トランザクション (scoped 内では savepoint) |
| `establishDiscordRespondent` | R2→(R3+R4 または R5)→D4→D5 を 1 トランザクション |
| `finalizeForGlab` | 会議読取・`repo.finalize` (入れ子)・G2 を 1 トランザクション |
| glab-event/cancel | 会議読取・`repo.cancel` (入れ子) を 1 トランザクション |
| GLAB 委譲経路 | 外側トランザクションが ACL と会議ルーター全体を含み、非 2xx 応答でもロールバック |
| outbox ワーカー | トランザクションなし。O2・O4・O6・O7 は各 1 文トランザクション |
| `ensureActor` (guest)・`issueDeviceCookie` (guest) | トランザクションなし (I2・D4・D5 が各 1 文トランザクション) |

### 3.4 冪等性と重複

- login nonce: 一度限り。最初の外部呼び出しより前に claim し、結果不明でも再利用不可 (§7.2)。
- GLAB finalize: 同じ会議・同じ slot の再試行は保存 snapshot を返し、予約や通知を増やさない。別 slot は `409 '別の日程でGLABの予定に確定済みです'`。並行 2 要求はトランザクションと advisory lock で直列化され、後続は G1 で既存 snapshot を見る。
- GLAB cancel: 中止済みなら何もせず 200。
- Discord 回答者: (meeting_id, guild_id, discord_user_id) で既存 owner を引き、同じ identity を再利用 (表示名だけ更新)。端末行は追加発行し、古い端末行は期限切れまで残る。
- outbox: O2 の条件付き UPDATE で行を貸し出す (別プロセスでも二重送信しない)。貸出期限 120000 ms を過ぎると再取得される (再起動を跨ぐ)。Discord 側は `nonce` + `enforce_nonce` で短期間の重複を除くが、長い障害の後は重複配信があり得る (at-least-once)。
- 一意制約違反は汎用 503 (本領域に専用の重複応答は無い)。

### 3.5 メモリ上の状態 (DB に置かない)

| 状態 | 上限・期限 | 消える条件 |
|---|---|---|
| ログイン試行 (`attempts`: nonce → {expiresAt, claimed, cancelled, sessionId?}) | 10000 件、各 300000 ms | 掃除 (begin・bind 成功時)、成功しなかった complete の終了時、logout/begin による取消、`close()` |
| 自前 session (`sessions`: id → {id, grant, expiresAt}) | 10000 件、各 ≤ 900000 ms | 期限、check 失敗、logout、`cancelLogin`、`close()`、再起動 |
| レート制限表 (アドレス → {count, until}) | 10000 件、60000 ms | 書き込み系要求ごとの掃除 |
| Cernere project credential (composite) | `expiresIn - 60` 秒 | 期限、401 応答、`dispose()` |

session はプロセスごと。再起動・切り替えで利用者は再ログインになる (仕様どおり)。

## 4. 外部呼び出し

### 4.1 Cernere composite (固定 SDK `b2bc69cf2130c719fa4db3db9cdcf44f4c5f5836`)

基底 URL は `CERNERE_BASE_URL` (`cernereUrl`)。構築時に `https:`、または `http:` かつ host が `localhost`・`127.0.0.1`・`[::1]` で、userinfo・query・fragment なし、pathname が `/` でなければ起動失敗 (`'Cernere authority must be an HTTPS or loopback HTTP origin'`)。clientId・clientSecret・projectKey (`aedilis`) のどれかが空なら `'Composite project clientId, clientSecret and projectKey are required'`。

全呼び出し共通: `POST`、`redirect: 'error'` (3xx は失敗)、`dispose()` で中断。再試行しない。

| 呼び出し | URL | ヘッダ | 本文 (キー順) | 期限 |
|---|---|---|---|---|
| project 認証 | `/api/auth/login` | `content-type: application/json` | `{"grant_type":"project_credentials","client_id":…,"client_secret":…}` | 15000 ms |
| PKCE 交換 | `/api/auth/exchange` | `content-type: application/json`、`authorization: Bearer <credential>` | `{"code":…,"code_verifier":…}` | 15000 ms |
| service | `/api/auth/service/<action>` | 同上 | action ごと (下表) | 10000 ms |

- project 認証の応答検査: `tokenType === 'project'`、`accessToken` が文字列、`expiresIn` が有限数で 60 を超える、`project.key === 'aedilis'`。違反 → `'Invalid project credential response'`。非 2xx → `` `Cernere project authentication failed (${status})` ``。credential は `now + (expiresIn - 60) × 1000` まで保持。取得は単一飛行 (同時要求は同じ結果を待つ)。
- 交換・service が非 2xx: 401 なら credential を捨てる。`CompositeAuthorityError(status)` (メッセージ `` `Cernere service authority denied or unavailable (${status})` ``)。
- 交換の前に verifier を `^[A-Za-z0-9._~-]{43,128}$` で検査 (`'PKCE verifier is required'`)。応答検査: `projectToken` が空でない文字列、`accessToken` と `refreshToken` が存在しない、`user.id`・`user.role`・`user.displayName` が文字列、`user.email` が null または文字列。違反 → `'Invalid Cernere exchange response'`。戻り値は `{projectToken, user}`。

service action:

| action | 本文 | 応答の検査 |
|---|---|---|
| `bind` | `{"projectToken":…,"sessionBinding":<base64url(sha256(sessionId))>}` | §7.5 の metadata 検査 |
| `check` | `{"projectToken":…,"sessionBinding":…}` | metadata 検査 + `user.id`・`projectKey`・`user.role` が bind 時と同じ (`'Service session identity changed'`) |
| `revoke` | 同上 | `revoked === true` (`'Service session revocation was not confirmed'`) |
| `authorize` | `{"projectToken","sessionBinding","action","resource","requestId","contentDigest"}` | `permit` が `^[A-Za-z0-9_-]{43}$`、`expiresIn === 30`、`risk` が要求 risk と一致 (`'Invalid service operation permit or risk mismatch'`) |
| `consume` | authorize の本文 + `"permit"` (最後) | `allowed === true`、`requestId` 一致、`risk` 一致 (`'Service operation was not authorized'`) |

- `bind` 前検査: projectToken が空、session ID 長が 32 未満または 512 超 → `'A random service session ID is required'`。
- `check`・`revoke`・`authorize` 前検査: grant の `expiresAt` が数値化できない・過去 → `'Service session expired; sign in again'`。
- 1 回の scoped 要求で Cernere へ `check`・`authorize`・`consume` の 3 往復が直列に走る。

### 4.2 Cernere project WS (`CernereProjectClient`、service-runtime / persistence 領域が所有)

- 本領域の利用: `discordIdentity(client, userId)` → `client.request('managed_project', 'get_identity_claims', { userId, claims: ['discord_id'] })`。
- 送信フレーム: `{"type":"module_request","request_id":"aedilis-<Date.now()>-<連番>","module":"managed_project","action":"get_identity_claims","payload":{"userId":…,"claims":["discord_id"]}}`。
- 未接続は即失敗、応答待ち 10000 ms。`{"type":"error"}` 応答・切断・時間切れはすべて失敗 → `503 'CernereのDiscord連携権限を確認できません'`。
- 成功応答 `payload.discord_id` が文字列で `^\d{10,25}$` でなければ `409 'CernereでDiscordアカウントを連携してください'`。
- 接続は `wss://<host>/ws/project` (http→ws 置換)、`Sec-WebSocket-Protocol: bearer, <project JWT>`。JWT は `/api/auth/login` (`grant_type: project_credentials`) から取得。切断時は 5000 ms 固定間隔で再接続。`ping` に `{"type":"pong","ts":…}` で応える。

### 4.3 Concordia Discord 本人確認 (`AEDILIS_DISCORD_HANDOFF_ENABLED=true` のときだけ)

- `POST new URL('/v1/discord/meeting-handoffs/consume', CONCORDIA_URL)`、`Content-Type: application/json`、`redirect: 'error'`、期限 8000 ms。
- 本文: `{"code":"<43 文字>","meetingId":"<パス変数>","audience":"<AEDILIS_PUBLIC_URL の origin>"}`。
- 期待応答 (2xx): `{"meetingId":…,"audience":…,"guildId":…,"discordUserId":…,"displayName":…}` (§7.12)。
- 通信失敗後は消費済みの可能性があるため再試行しない。

### 4.4 Discord REST (`AEDILIS_DISCORD_BOT_TOKEN` があるときだけ。outbox からのみ)

各呼び出し: `POST`、ヘッダ `Authorization: Bot <token>`・`Content-Type: application/json`、期限 15000 ms、リダイレクトは fetch 既定 (追従)。

1. `https://discord.com/api/v10/users/@me/channels`、本文 `{"recipient_id":"<discord_id>"}`。応答 `id` が DM チャンネル ID。
2. `https://discord.com/api/v10/channels/<1 の id>/messages`、本文 `{"content":"<§7.11 の本文>","allowed_mentions":{"parse":[]},"nonce":"<hex(sha256(job.id)) の先頭 24 文字>","enforce_nonce":true}`。応答 `id` を `message_id` に保存。

応答処理 (各呼び出し):
- 非 2xx: 既定の遅延 60000 ms。429 のときだけ本文を JSON で読み `Math.max(1000, Math.min(3600000, Number(retry_after || 60) * 1000))` を遅延にする。`DiscordDeliveryError(status, delay)` (メッセージ `` `discord_http_${status}` ``)。
- 2xx で `id` が文字列でない → `Error('discord_invalid_response')`。
- 429 本文が JSON でない、時間切れ、通信失敗は `DiscordDeliveryError` ではない (`identity_or_delivery_unavailable` 扱い)。

### 4.5 常駐処理と停止

outbox ワーカー (`startMeetingOutbox`):
- Discord bot token が無ければ起動しない (停止関数は何もしない)。
- `setInterval(tick, 15000)` (`settings.notificationIntervalMs`)。最初の tick は起動 15 秒後。プロセス終了を妨げない (`unref`)。
- tick は再入しない (`running` 中・停止後は即戻る)。1 回で O1 の最大 5 件を順に処理し、停止が要求されたら残りを処理しない。
- 1 件の処理 (§7.11): O2 で貸出 → O3 → 必要なら O4 で `skipped` → 非公開会議なら O5 で主催者本人以外を `skipped` → `discordIdentity` → URL 組立 → `sendDiscord` → O6。
- 1 件の例外 (identity 照会・送信・URL 組立): O7 で `attempts`・`status`・`due_at`・`last_error` を更新し、`console.warn('[meetings] notification <job.id>: <code>')`。
- O7 自体や O1 の失敗など tick 全体の例外: `console.error('[meetings] outbox failure', <err.name または 'unknown'>)`。その batch の残りは処理しない。貸出済み行は 120000 ms 後に attempts 据え置きで再取得される。

停止順 (`server/index.ts` の `shutdown`): outbox 停止 (実行中の tick は待たない) → GLAB 用 composite 破棄 → 会議ルーター `dispose()` (試行を全取消・session 全消去・composite の通信中断) → project WS 切断 → HTTP サーバー停止 → DB 終了 (DB 待ち行列を空にしてからプールを閉じる)。

ログイン試行・session・レート表の掃除はタイマーを持たず、要求時に行う。

## 5. 暗号・乱数

| 用途 | アルゴリズム・形式 | 鍵・入力 | 比較 |
|---|---|---|---|
| login nonce | CSPRNG 32 byte → base64url (パディングなし、43 文字) | — | Cookie と本文の `nonce` を通常の文字列比較 |
| session ID | 同上 | — | メモリ表の検索 |
| session binding | `base64url(SHA-256(UTF-8(sessionId)))` | — | Cernere 側 |
| 操作本文 digest (`contentDigest`) | `base64url(SHA-256(UTF-8(body)))`。GET/HEAD は空文字の digest | 要求本文 (UTF-8 復号後の文字列を再符号化したもの) | Cernere 側 |
| request ID | UUID v4 (小文字) | — | Cernere が `consume` 応答で返す値と一致 |
| identity・端末・outbox の ID | UUID v4 (小文字) | — | — |
| 端末 secret | CSPRNG 32 byte → base64url (43 文字) | — | — |
| 端末 salt | CSPRNG 16 byte → 小文字 16 進 (32 文字) | — | — |
| 端末 digest | `hex(SHA-256(UTF-8(salt) ‖ ":" ‖ UTF-8(secret)))` 小文字 64 文字 (salt は 16 進文字列のまま連結) | 保存値 `digest` を 16 進復号 (Node `Buffer.from(hex)`: 不正文字以降は切り捨て) | 長さが違えば不一致、同じなら定数時間比較 (`timingSafeEqual`) |
| Discord nonce | `hex(SHA-256(UTF-8(outbox.id)))` の先頭 24 文字 | — | Discord 側 |
| GLAB 予約文脈 (booking-access 領域) | HMAC-SHA256、`<payload base64url>.<sig base64url>` | `GLAB_AEDILIS_CONTEXT_SECRET` (UTF-8 で 32 byte 以上) | 長さ確認 + 定数時間比較。`bodyHash` は `hex(SHA-256(body))` |
| PKCE (画面側、移植しない) | verifier = base64url(32 byte 乱数)、challenge = base64url(SHA-256(verifier))、state = base64url(32 byte) | — | サーバーは verifier の形式検査と Cernere への受け渡しだけ |

- Cernere の project token・grant・project credential はメモリにだけ置き、Cookie・応答・ログに出さない。ブラウザに渡すのは不透明な session ID だけ。
- 直接経路の会議認証に PASETO は使わない (`cernere_token`・Bearer は 401)。GLAB の旧直接経路だけ auth 領域の PASETO 検証を経由する。

## 6. 環境変数と設定

| 変数 | 既定 | 検査 (起動時) | 用途 |
|---|---|---|---|
| `AEDILIS_PUBLIC_URL` | 必須 (欠落は起動停止) | `http:`/`https:`、userinfo なし (`'Meeting integration URLs must be HTTP(S), without credentials'`) | origin 照合、`secure` 判定 (`https:` か)、`/config.publicUrl`、outbox のリンク、Concordia の `audience` |
| `CERNERE_BASE_URL` | 必須 | 上と同じ + composite の origin 検査 (§4.1) | composite の基底 URL、project WS |
| `CERNERE_PROJECT_CLIENT_ID` | 必須 | trim 後に空なら `'Meeting login requires CERNERE_PROJECT_CLIENT_ID and CERNERE_PROJECT_CLIENT_SECRET'` | composite、`/config.cernereClientId` |
| `CERNERE_PROJECT_CLIENT_SECRET` | 必須 | 同上 | composite (メモリのみ) |
| `AEDILIS_CERNERE_PUBLIC_URL` | `settings.cernerePublicUrl` (`""`) | 空でなければ HTTP(S)・userinfo なし | `/config.cernereUrl` (画面の popup 先) |
| `AEDILIS_DISCORD_ENABLED` | 未設定なら `settings.discordEnabled` (`false`) | `true`/`false` 以外 → `'AEDILIS_DISCORD_ENABLED must be true or false'` | 通知機能の有効化 |
| `AEDILIS_DISCORD_BOT_TOKEN` (`settings.discordBotTokenSecret`) | なし | 有効時に trim 後空 → `'Discord enabled without AEDILIS_DISCORD_BOT_TOKEN'` | Discord REST |
| `AEDILIS_DISCORD_HANDOFF_ENABLED` | 未設定 = 無効 | `true`/`false` 以外 → `'AEDILIS_DISCORD_HANDOFF_ENABLED must be true or false'` | Discord 回答者 |
| `CONCORDIA_URL` | — | handoff 有効時に必須 (`'Discord handoff requires CONCORDIA_URL and AEDILIS_DISCORD_GUILD_ID'`)。trim 後、userinfo・query・fragment なし、pathname `/`、`https:` または loopback (`localhost`・`127.0.0.1`・`[::1]`) の `http:` (`'Discord handoff issuer must be an HTTPS or loopback HTTP origin'`) | Concordia 消費 |
| `AEDILIS_DISCORD_GUILD_ID` | — | handoff 有効時に必須、trim 後 `^\d{17,20}$` | proof の `guildId` 照合 |
| `AEDILIS_GOOGLE_CLIENT_ID` | `''` | なし | `/config.googleClientId` |
| `GLAB_AEDILIS_CONTEXT_SECRET` | なし | 要求ごとに読む (起動時検査なし)。ヘッダ付き要求で 32 byte 未満・未設定なら検証失敗 | `bookingPrincipal` |
| `VESTIGIUM_LOGS_DIR` | `<cwd>/logs` | — | Augur 観測の出力先 |
| `AUGUR_CONTRACT_LOG_RETENTION_DAYS` | 7 | 0 以上の整数以外は既定 | Augur 観測の保管日数 |

`server/meetings/settings.json` (非 secret の固定値): `cernerePublicUrl: ""`、`discordEnabled: false`、`discordBotTokenSecret: "AEDILIS_DISCORD_BOT_TOKEN"`、`notificationIntervalMs: 15000`、`notificationMaxAttempts: 8`。運用文書 (`spec/setup/meeting-integrations.md`) が `discordEnabled`・`cernerePublicUrl` の編集を案内しているため、C++ 版も同じファイルを起動時に読む (大きさ上限・型検査付き) ことを推奨する。

検査順 (`meetingConfig` → `requireMeetingAuthConfig` → composite 構築): handoff 値 → handoff 必須値と origin → `AEDILIS_DISCORD_ENABLED` 値 → token → URL 3 種 → client ID/secret → composite origin。

## 7. 純粋関数と不変条件

C++ では I/O を持たない関数・クラスとして切り出し、時計と乱数は注入する。

### 7.1 経路と資格情報の判定
- `meetings_relative_path(pathname)`: 先頭 `/api/meetings` を 1 回除去、空なら `/`。
- `is_scoped_exempt(path)`: `/config`・`/session/login/start`・`/session/login/complete`・`/session/logout`。
- `has_legacy_credential(headers, auth_set)`: `authorization` が存在 (空でも) または `cookie` が `/(?:^|;\s*)cernere_token=/` に一致 または `auth_set`。`x-glab-booking-context` が空でないときは判定しない。
- `is_direct_session_path(pathname)`: `/\/session(?:\/|$)/`。
- `classify_operation(method, path)`: §2.5。

### 7.2 ログイン試行の状態機械 (`MeetingSessions`)
状態: `attempts: nonce → {expiresAt, claimed, cancelled, sessionId?}`、`sessions: id → {id, grant, expiresAt}`。定数 `ATTEMPT_TTL=300000`、`SESSION_MAX=900000`、`CAP=10000`。

- `beginLogin(previous?)`: `cancelLogin(previous)` → `sweep()` → `attempts.size >= 10000` なら 429 → nonce 生成、`{expiresAt: now+300000, claimed:false, cancelled:false}` を登録して返す。
- `cancelLogin(nonce?)`: 試行があれば `cancelled=true`、`sessionId` があればその session をローカルだけ削除 (remote revoke しない)、試行を削除。
- `completeLogin(nonce, code, verifier)`:
  1. 試行が無い・claimed・cancelled・`expiresAt <= now`・verifier 形式違反・`code` が空・`code.length > 2048` → 403。外部呼び出し前に判定。
  2. `claimed = true` (外部呼び出しの前。結果不明でも戻さない)。`startedAt = now`、`id = opaque()`。
  3. `exchange(code, verifier)`。戻ったら「試行が現行か」(= 表の値が同じオブジェクト、未取消、未期限) を確認、違えば 401 `ログインが中断されました` (bind しない)。
  4. `bind(projectToken, id)`。`expiry = Date.parse(grant.expiresAt)`。試行が現行でない・`grant.projectKey !== 'aedilis'`・`grant.user.id !== exchanged.user.id`・expiry が有限でない・`<= now`・`> now + 900000` → 401 `ログインが失効しました`。
  5. `sweep()` → `sessions.size >= 10000` → 429。
  6. `session = {id, grant, expiresAt: min(expiry, startedAt + 900000)}` を登録、`attempt.sessionId = id`、返す。
  7. 3〜6 の例外時、grant があれば remote revoke (失敗は無視) して再送出。
  8. 終了時 (成功・失敗とも) `sessionId` が無ければ試行を削除。成功時は試行を期限まで残す (応答到着前の logout が新 session を失効できるように)。
- `current(id)`: session があり `expiresAt > now` なら返す。無ければ削除して無し。
- `check(id)`: `current` が無ければ 401。remote check。戻ったら `current(id)` が同じ session でない、`checked.projectKey !== 'aedilis'`、`Date.parse(checked.expiresAt) > Date.parse(grant.expiresAt)` → 401。`expiresAt = min(expiresAt, Date.parse(checked.expiresAt))`、`grant = checked`。どの例外でも session を削除して再送出 (延長しない・復活しない)。
- `logout(id?, nonce?)`: 先に `published = attempts[nonce].sessionId`、`pendingSession = sessions[published]`、`session = sessions[id]` (期限を見ない) を取り出す → `cancelLogin(nonce)` → `sessions.delete(id)` → `session` があれば revoke (失敗は送出) → `pendingSession` が `session` と別なら revoke。ローカル失効が先、revoke 失敗で復元しない。
- `run(id, operation, risk, authorize, execute)`: `current` が無ければ 401 → §7.4。`authorizeResource` = 「session が同一」かつ `authorize()` かつ「session が同一」。`execute` 前に session 同一でなければ 401、`execute(authorizeCurrent)` に同じ 3 段の確認関数を渡す。
- `sweep()`: 期限切れの試行と session を削除。`close()`: 全試行を取消して両表を空にする。

並行性の不変条件: 1 つの nonce から公開される session は高々 1。logout が成功応答より先に届いても、その session は失効する。並行 check の成功が、他の check 失敗や logout で消えた session を再挿入しない。

### 7.3 Cookie の Max-Age
- session: `max(1, floor((session.expiresAt - now) / 1000))`。
- nonce: 300。端末: 15552000 (= 180 × 86400)。Discord 回答者: 43200 (= 12 × 3600)。

### 7.4 オンライン操作の手順 (`CompositeServiceSessions.run`)
1. risk が `read`/`sensitive_read`/`important` 以外、action が空、resource が空 → `'Classified service action, resource and risk are required'`。
2. grant 期限切れ → `'Service session expired; sign in again'`。
3. `requestId` (指定が無ければ UUID)、`contentDigest` を作り `authorize`。
4. `consume`。
5. `authorizeResource({risk, requestId})` が false → `'Service resource access denied'`。
6. `execute()` を 1 回だけ呼ぶ (例外でも再実行しない)。
外部呼び出し (3・4) と DB トランザクション (6 の中) を重ねない。

### 7.5 Cernere metadata 検査 (`readServiceMetadata`)
`projectKey` が文字列、`expiresAt` が文字列で数値化でき `> now`、`user.id`・`user.role`・`user.displayName` が文字列、`user.email` が null または文字列。違反 → `'Invalid service authority response'`。`Date.parse` は ECMAScript Date Time String Format (例 `2026-12-10T12:34:56.789Z`、`±HH:mm`) を受ける。

### 7.6 actor の決定 (`actorFor`)
1. `meetingAuth` が無いときだけ Discord 回答者 (`discordRespondentActor`) を試す: 現在の経路のパス変数 `id` が `^[0-9a-f-]{36}$` (大文字小文字無視) でなければ無し。Cookie `aedilis_discord_respondent` を `deviceIdentity(…, id)` で照合し、identity があり `user_id` が null、かつ R1 で行がある → `{current: identity, identities:[identity], userId:null, groups:[], discord:{displayName}}` を返して終了。
2. `principal = bookingPrincipal(c)`: 直接経路 (pathname が `/api/meetings` で始まり、ヘッダなし) なら `meetingAuth`、それ以外は `auth ?? readIdentity(c)`。`groups` は `verifyBookingContext` の結果 (ヘッダなしは `[]`)、`source` はヘッダがあれば `glab`。
3. `auth` = 直接経路なら `meetingAuth`、それ以外は `meetingAuth ?? auth ?? readIdentity(c)`。
4. `userId` = `auth.projectKey === 'aedilis'` なら `auth.userId`、そうでなく `principal.source === 'glab'` なら `principal.userId`、それ以外 null。
5. `identities` = `userId` があれば I1 の結果 (作成順)、無ければ空。
6. 端末 Cookie `aedilis_meeting_device` を `deviceIdentity(…)` (meetingId なし) で照合し、identity があり `user_id` が null で、まだ含まれていなければ末尾に追加。
7. `{identities, current: identities[0] ?? null, userId, groups: principal.groups}`。

`registeredActor(db, userId, groups)` は 5 と同じ結果 (`current = identities[0] ?? null`)。`owns(actor, owner)` は `actor.identities` に `id === owner` があるか。

### 7.7 identity の確保 (`ensureActor`)
`actor.current` があればそのまま。無ければ UUID で I2、`notify=0` の identity を作り、`userId` が null のときだけ端末 Cookie を発行 (`issueDeviceCookie`、名前 `aedilis_meeting_device`、Path `/api/meetings`、寿命 15552000 秒)。`current` と `identities` の末尾に追加した actor を返す。

### 7.8 端末 Cookie (`deviceIdentity` / `issueDeviceCookie`)
- 照合: 値が `^[0-9a-f-]{36}\.[A-Za-z0-9_-]{43}$` (ID は小文字のみ) でなければ無し → `.` で分割 → D1 (期限内) → digest 照合 (§5) → D2 で Discord 回答者の所属会議を引く → 「所属会議があるなら要求の meetingId と等しい、無いなら meetingId が指定されていない」でなければ無し → D3 の identity (無ければ無し)。
- 発行: D4 (全体の期限切れ削除) → D5 → Cookie 設定。
- 不変条件: Discord 回答者の端末値を `aedilis_meeting_device` に入れても、別会議のパスに置いても受け付けない。secret は salt 付きハッシュでだけ保存する。

### 7.9 Discord 回答者の確立
R2 で既存 owner を探す。無ければ UUID を owner とし R3・R4、あれば R5 (表示名更新)。続けて端末 Cookie を発行 (名前 `aedilis_discord_respondent`、Path `/api/meetings/<meetingId>`、寿命 43200 秒)。この identity は `user_id` を持たず、会議の作成・管理・非公開会議の閲覧・ログイン必須回答には使えない。

### 7.10 レート制限
```
now = 現在時刻
until <= now の項目を全削除
key = 接続元アドレス (無ければ 'unknown')
key が無く件数 >= 10000 → 429 '時間をおいて再度お試しください'
rate = 既存 または {count:0, until: now + 60000}
rate.count += 1; 保存
rate.count > 120 → 429 '操作が多すぎます。1分後にお試しください'
```
窓は最初の要求から固定 60 秒。対象は GET/HEAD/OPTIONS 以外。逆プロキシ越しではプロキシ全体で 1 つの枠になる。

### 7.11 outbox の判断
- 文言 (`labels`):
  - `response_added` → `参加者の回答が届きました`
  - `response_changed` → `参加者の回答が変更されました`
  - `response_deleted` → `参加者の回答が削除されました`
  - `meeting_changed` → `会議の候補が変更されました。回答を確認してください`
  - `meeting_finalized` → `会議の開催日時が確定しました`
  - `meeting_cancelled` → `会議が中止されました`
  - それ以外 → `会議が更新されました`
- 本文: `"Aedilis: " + label + "\n" + url`。`url` = `new URL('/meeting/' + encodeURIComponent(meeting_id), AEDILIS_PUBLIC_URL)` に `searchParams.set('meeting', meeting_id)` (form 符号化) したもの。UUID なら `<origin>/meeting/<id>?meeting=<id>`。公開 URL のパス部分は捨てられる。自由記述 (題名・回答・コメント) は入れない。
- 配信可否: 受信 identity に `user_id` があり `notify` が真であること。会議の公開範囲が `public` でなければ、主催者 identity の `user_id` と受信者の `user_id` が等しい場合だけ配信 (背景配信では所属の新しい証明が無いため)。それ以外は `skipped`。
- 失敗時:
  - `attempts' = attempts + 1`
  - `permanent` = `DiscordDeliveryError` かつ status ∈ {400, 401, 403, 404}
  - `retryAfter` = `DiscordDeliveryError` なら `retryAfterMs`、それ以外 0
  - `delay = max(retryAfter, min(3600000, 15000 × 2^attempts'))` (attempts' = 1→30000、2→60000、3→120000、4→240000、5→480000、6→960000、7→1920000、8 以上→3600000)
  - `status` = `permanent` または `attempts' >= 8` なら `failed`、他は `pending`
  - `due_at = now + delay`、`last_error` = `discord_http_<status>` または `identity_or_delivery_unavailable`
- 429 の `retry_after` が数値化できないと `delay` が NaN になり、O7 が失敗する (Node 版)。結果として tick 全体の例外となり、行は貸出期限後に attempts 据え置きで再取得される (§10.5 の R3)。
- 生成 (`repo.enqueue`): 宛先 identity のうち、要求者自身の identity を除き、`notify=1` かつ `user_id` を持つものだけ、同じ `user_id` は 1 回だけ、`due_at = created_at = now` で `pending` として挿入。変更と同じトランザクションで確定する。
- 手動再送 (N3): 本人の `notify=1` の identity 宛ての `failed` だけを `pending`・`attempts=0`・`due_at=now`・`last_error=NULL` に戻す。

### 7.12 Discord 本人確認の検査
- 要求: `code` が `^[A-Za-z0-9_-]{43}$`。
- 会議条件 (`requireGuestMeeting`): `state === 'open'` かつ `guest_responses === 1` かつ公開範囲 `public`。
- proof: `meetingId === パスの meetingId`、`audience === AEDILIS_PUBLIC_URL の origin`、`guildId === AEDILIS_DISCORD_GUILD_ID`、`discordUserId` が文字列で `^\d{17,20}$`、`displayName` が文字列で `trim()` 後に空でなく、`displayName.length <= 80` (UTF-16、trim 前の長さ)。保存・応答する表示名は trim しない値。

### 7.13 GLAB 引き渡し (`finalizeForGlab(db, id, slotId, expected, actor)`)
1 トランザクションで次の順に判定する。
1. 会議が無い → `404 '会議が見つかりません'`。
2. `!owns(actor, row.owner_id)` → `403 'この端末・アカウントには編集権限がありません'`。
3. `actor.userId` が無い → `401 'ログインしてください'`。
4. `state === 'cancelled'` → `409 '中止済みの会議です'`。
5. G1 で snapshot があれば、`snapshot.slot.id !== slotId` → `409 '別の日程でGLABの予定に確定済みです'`、同じなら snapshot を返す (版番号は見ない)。
6. 公開範囲が `public` でない → `400 'GLABの予定へ確定する調査は公開範囲をPublicにしてください'`。
7. `row.revision !== expected` → `409 '別の端末で変更されました。再読込してください'`。
8. `state !== 'finalized'` または `selected_slot !== slotId` なら `repo.finalize(id, slotId, expected, actor)` (入れ子トランザクション。候補が無い `400 '候補を選択してください'`、会場の予定重複 `409 'その会場は予定が重複しています'`、施設予約、`state='finalized'`、`revision+1`、`meeting_finalized` の outbox) を行い、会議を読み直す。
9. `slots_json` から `id === selected_slot` の候補 → 無ければ `409 '確定した候補が見つかりません'`。
10. `venues_json` から `name === slot.venue` の会場。
11. snapshot = `{meetingId: id, title, description, createdBy: actor.userId, slot, facilityId: venue?.facilityId ?? null, reservationId: facilityId があれば linkedReservation(id) (無ければ null)、無ければ null}`。`slot` は保存 JSON の候補オブジェクトをキー順ごとそのまま埋め込む (作成時は `startAt, endAt, id, venue` の順)。
12. `facilityId` があり `reservationId` が null → `409 '施設予約が確認できません'`。
13. G2 で `JSON.stringify(snapshot)` を保存して返す。

関連する不変条件:
- handoff 済みの会議は通常経路で編集・中止できない (`requireLocalMeeting` → `409 'GLABの予定に引き継いだ会議です。中止はGLABの予定から行ってください'`、meetings-core の `update`・`finalize`・`cancel` が呼ぶ)。
- glab-event/cancel は `repo.cancel(id, row.revision, actor, true)` (`fromGlab=true` で `requireLocalMeeting` を省略。owner・版・中止済みの検査、施設予約の解放、`state='cancelled'`、`selected_slot=NULL`、`revision+1`、`meeting_cancelled` の outbox)。

## 8. Augur 契約 (`augur.contracts.json`)

| ID | criterion (原文) | 対象 | 述語モジュール |
|---|---|---|---|
| C-5 | `C-5 MeetingSessions.completeLogin(nonce,code,verifier): PKCEを一度交換し原期限内の自前sessionをbindする` | `server/meetings/scoped-sessions.ts` `MeetingSessions.completeLogin` | `server/contracts/meeting-login.contract.ts` |
| C-6 | `C-6 MeetingSessions.run(id,operation,risk,authorize,execute): オンライン許可消費後に現在sessionと対象ACLを確認し一度だけ操作する` | `MeetingSessions.run` | `server/contracts/meeting-operation.contract.ts` |

どちらも `mode: observe`、`sample: 1`、事後条件 (`post`) だけ。結果が返ったときだけ判定する (例外・reject は記録しない)。

- C-5 の post (`result, nonce, code, verifier`) がすべて真であること:
  - `verifier` が `^[A-Za-z0-9._~-]{43,128}$`
  - `result.id` が `^[A-Za-z0-9_-]{43}$`
  - `result.grant.projectKey === 'aedilis'`、`result.grant.user.id` が空でない
  - `result.grant.sessionBinding === base64url(sha256(result.id))`
  - `Date.parse(result.grant.expiresAt) >= result.expiresAt`
  - `result.expiresAt` が有限、`> now`、`<= now + 900000`
- C-6 の post (`result, sessionId, operation, risk`): `sessionId.length >= 32`、`operation.action` と `operation.resource` が空でない、`operation.body` が文字列、`risk` が `read`・`sensitive_read`・`important` のいずれか。
- 記録: `contracts.jsonl` (`VESTIGIUM_LOGS_DIR` または `<cwd>/logs`) に `{"time":<ISO>,"msg":"contract observed"|"contract violated"|"contract predicate threw","ctx":{"contract":"C-5","id":"80cffb7f","where":"server/meetings/scoped-sessions.ts:33","observed_at":<ISO>,"phase":"ok"|"post"[,"reason":…]}}`。C-6 は `id` `418fa5f1`、`where` `server/meetings/scoped-sessions.ts:98`。日付境界は JST、古い日は `archive/contracts-YYYY-MM-DD.jsonl` へ移し保管日数を過ぎたら削除。引数・結果は記録しない。
- C++ 版は Actio の `cpp/include/augur/contract_runtime.hpp` と同じ runtime で 2 関数を包む。`contractId` は C-5・C-6 のまま、`id`・`where` は Augur の注入で C++ の位置に更新する。

## 9. 既存テストが固定している振る舞い

| テストファイル | ドメイン |
|---|---|
| `test/meeting-scoped-sessions.test.ts` | `meeting-scheduling` |
| `test/meeting-scoped-routes.test.ts` | `meeting-scheduling` |
| `test/meeting-scoped-identity.test.ts` | `meeting-scheduling` |
| `test/fixtures/meeting-authority.ts` (フィクスチャ) | `meeting-scheduling` |
| `test/meetings.test.ts` | `meeting-scheduling` |
| `test/meeting-participation.test.ts` | `meeting-scheduling` |
| `test/meeting-pkce-browser.test.ts` (画面。移植しない) | `meeting-scheduling` |
| `test/meeting-create-route.test.ts` | 未所属 |
| `test/discord-respondent.test.ts` | 未所属 |
| `test/glab-handoff.test.ts` | 未所属 |
| `test/glab-meeting-target.test.ts` | `glab-delegation` |

フィクスチャ `meeting-authority.ts` の権威の振る舞い (CTest の偽 Cernere として再現する): 利用者 `{id:'cr-organizer', role:'general', displayName:'Organizer', email:null}`、grant 期限 `now+600000`。`revoke` は token を失効させ `{revoked:true}`、失効 token の他操作は例外。`bind` は token ごとに最初の binding を記録し、別 binding なら例外。`check`・`authorize`・`consume` は binding 不一致で例外。risk は `meetings.facilities.read` → `read`、`.read` で終わる → `sensitive_read`、他 → `important`。`authorize` は `{permit:'p'×43, expiresIn:30, risk}`、`consume` は `{allowed:true, requestId, risk}`。交換は code `fixture-user:<id>` で別利用者になる。

### 9.1 `meeting-scoped-sessions.test.ts`
1. 固定 SDK の各ファイルの SHA-256 が `source-lock.json` と一致し、commit が `b2bc69cf2130c719fa4db3db9cdcf44f4c5f5836`。C++ では「同じ HTTP 契約 (§4.1) を実装していること」の検査に置き換える。
2. begin → complete(`'code'`, `'v'×43`) → `session.id` が `^[A-Za-z0-9_-]{43}$`、`grant.sessionBinding = base64url(sha256(id))`。同じ nonce の 2 回目は失敗、交換は 1 回だけ `('code', verifier)` で呼ばれる。
3. 交換が保留中に同じ nonce で 2 回目 → 即失敗。交換が `'outcome unknown'` で失敗 → 1 回目は `unknown` を含む例外。3 回目も失敗。交換は 1 回だけ。
4. complete 成功後に `logout(undefined, nonce)` → `current(id)` 無し、`check(id)` 失敗、同じ nonce の complete 失敗。
5. 交換中に `logout(undefined, nonce)` → 交換が成功しても complete は失敗し、Cernere service 呼び出しは 0 回 (bind しない)。
6. bind 中に logout → complete は失敗し、service 呼び出しは `['bind', 'revoke']` の順。
7. verifier `'short'` → 失敗し交換は呼ばれない。bind 応答の `projectKey: 'other'` → 失敗。bind 応答の期限 `now+901000` → 失敗。begin から 300001 ms 後の complete → 失敗し交換は呼ばれない。
8. check A が保留中に check B が `'unavailable'` で失敗 → B は `unavailable`、その後 A が成功応答を受けても失敗し、`current(id)` は無し。
9. `run(id, {action:'meetings.update', resource:'/api/meetings/one', body:'{"revision":1}', requestId:'request-one'}, 'important', acl, exec)` → 呼び出し順 `['authorize','consume','acl','execute']`、結果 7。consume 本文に `action`・`resource`・`sessionBinding`・`requestId:'request-one'`・`contentDigest = base64url(sha256('{"revision":1}'))`。
10. ACL が false → 失敗。permit の risk `read` に対し要求 `sensitive_read` → 例外メッセージに `risk` を含む。action 空 → 失敗。いずれも execute は呼ばれない。`meetingOperation('POST','/unknown/new-action')` は例外。
11. execute が `'DB outcome unknown'` で失敗 → `unknown` を含む例外、execute は 1 回。consume 中に logout → 失敗し execute は追加で呼ばれない。
12. 交換が 401/403/409/410/503 → 失敗。HTTP は `/api/auth/login` → `/api/auth/exchange` の 2 回だけ (再試行なし)。交換本文 `{code:'code', code_verifier:verifier}`、`authorization: Bearer credential`。

### 9.2 `meeting-scoped-routes.test.ts` (publicUrl `https://ae.example`、接続元 `127.0.0.1`)
1. `POST /api/meetings/session/login/start` を `origin: https://evil.example` → 403。正しい origin → 200 `{nonce}` と nonce Cookie。complete に `nonce:'wrong'` → 403 (交換なし)。正しい nonce → 200、session Cookie は `Secure`・`HttpOnly`・`SameSite=Strict`・`Path=/` を含み、`Domain=` と `project-token` を含まない。その Cookie で `POST /session` → `{linked:true}`、Cernere `authorize` が `action: 'meetings.session.ensure'` で呼ばれる。revoke を失敗させた `POST /session/logout` → 503。その後同じ Cookie の `POST /session` → 401。古い nonce Cookie で complete → 200 以外。
2. `GET /mine` (scoped) の `authorize` が保留中でも、別の DB 書き込み (`INSERT INTO meeting_identity …`) が 50 ms 以内に完了する (remote 待ちの間 DB トランザクションを持たない)。解放後 200。
3. `cookie: cernere_token=v4.public.legacy` または `authorization: Bearer v4.public.legacy` を付けた `POST /session`・`GET /mine`・`POST ''` (=`/api/meetings`) → すべて 401 で `Set-Cookie` なし。資格情報なしの `POST /session` → 200 `{linked:false}`、`Set-Cookie` に `aedilis_meeting_device=` を含み、Cernere は呼ばれない。
4. 会議作成 (201) 後、`meetings.update` の consume 中に identity の `user_id` を書き換える → PATCH は 200 以外、題名は変わらない。Cernere `check` 失敗時の `GET /mine` → 503。

### 9.3 `meeting-scoped-identity.test.ts` (`readIdentity` は常に `generic` を返すモック)
1. `/api/meetings/private` で `auth=generic`、`meetingAuth=null` → `principal.userId` null、`actor.userId` null、`current` null。`readIdentity` は呼ばれない。
2. 同じパスで `meetingAuth.userId='scoped'` → `principal.userId='scoped'`、`actor.current.id='scoped-owner'`。`readIdentity` は呼ばれない。
3. `/api/meet/poll` で `auth=generic` → `principal.userId='generic'`、`actor.current.id='generic-owner'`。

### 9.4 `discord-respondent.test.ts`
- `establishDiscordRespondent(…, secure=true)` の `Set-Cookie` は `HttpOnly`・`Secure`・`Path=/api/meetings/<id>`・`Max-Age=43200` を含む。
- その Cookie での `discordRespondentActor` → `userId` null、identity 1 件。同じ値を meetingId なしの `deviceIdentity` に渡すと null。別会議のパスでは null。
- 回答保存後に同じ proof で再確立 → 新しい Cookie でも同じ `current.id`。`repo.view` は `canManage:false`、自分の回答は `canEdit:true`。主催者向け view に `discordUserId` を含まない。回答者として `repo.cancel` は失敗。
- `migrateMeetings` を 2 回呼んでも壊れない (SQLite のみ。C++ では対象外)。

### 9.5 `glab-handoff.test.ts`
1. 匿名の `POST /api/meetings/<id>/glab-event/finalize`・`/cancel` (正しい origin・JSON、公開会議) → 403。
2. 施設付き会議が `private` のとき finalize → `Public` を含むエラー、状態は `open` のまま。`public` にして同時 2 回 finalize → 同じ snapshot、`reservation` は 1 行。その後 `repo.update`・`repo.cancel` → `GLAB` を含むエラー。別 slot → `別の日程`。他人 actor → `権限`。`repo.cancel(…, fromGlab=true)` 後の finalize → `中止`。予約の状態は `cancelled`。

### 9.6 `meetings.test.ts` (本領域分)
- `meeting_device` に `(id, 'participant', 'salt', sha256hex('salt:'+secret), now+10000)` → `deviceIdentity('<id>.<secret>')` は `participant`。secret 違い → null。`expires_at=0` → null。
- 回答保存 (主催者は `notify=1`) で `meeting_outbox` が 1 行。版番号違いで失敗した回答編集の後も 1 行のまま。

### 9.7 `meeting-participation.test.ts` (本領域分)
- `GET /api/meetings/config` → `publicUrl` が `https://ae.example.com`。
- 資格情報なしの `POST /session` で得た端末 Cookie だけで `POST /api/meetings` → 401、会議 0 件。
- 端末 Cookie の guest は `guestResponses:true` の会議に回答 201、そうでない会議に 401。scoped (`cr-member`) は 201。

### 9.8 `meeting-create-route.test.ts`
- scoped Cookie で画面の `request('/session','POST',{})` → 成功。`POST /api/meetings/` (末尾スラッシュ) → 404。

### 9.9 `glab-meeting-target.test.ts` (本領域分)
- GLAB 委譲経路の `POST /session`・`POST /session/login/complete`・`GET /config`・`GET /facilities`・`HEAD` → 403、委譲は消費されない。
- `/:id/finalize` 後の `/:id/glab-event/finalize` → 200、同じ本文で再実行 → 同じ JSON。委譲元利用者を別人にすると 403。`/:id/glab-event/cancel` (本文 `{}`) → 200、状態 `cancelled`。

### 9.10 テストが無い振る舞い (C++ で CTest を新設する)
- outbox: 貸出 (O2 影響 0 件で飛ばす)、`skipped` の 2 条件、成功時の `message_id`、Discord 400/401/403/404 で即 `failed`、429 の `retry_after`、8 回目で `failed`、本文と nonce の形式、停止。
- `discord-handoff`: code 形式、Concordia 未設定 503、通信失敗 503、非 2xx 403、proof 各項目の 403、会議条件の再検査、Cookie 属性、`displayName` を trim せず返すこと。
- `discord-session`: 一致時だけ端末行を削除し常に 200。
- `session/link`: 409 と端末 Cookie 削除。`session/notifications` 3 経路の 401/400/503/409 と SQL。
- M2 のレート制限 (121 回目、10000 件)。M1 の 413 (Content-Length 判定)。

## 10. C++ 移植メモ

### 10.1 モジュール分割案 (src と tests を対に置く)

| 区分 | 内容 |
|---|---|
| 純粋 | `meetings/session/login_table` (§7.2、時計・乱数・Cernere 呼び出しを注入)、`operation_policy` (§2.5)、`device_digest` (§7.8)、`outbox_policy` (§7.11)、`discord_proof` (§7.12)、`glab_snapshot` (§7.13 の判定列)、`rate_limiter` (§7.10)、`cookie_codec` (§2.4) |
| adapter (外部 HTTP/WS) | `cernere_composite_client` (§4.1)、`discord_rest_client` (§4.4)、`concordia_handoff_client` (§4.3)、`cernere_project_ws` (§4.2、service-runtime と共有) |
| adapter (DB) | identity・device・respondent・outbox・handoff の各 repository (§3.2 の SQL をそのまま) |
| HTTP | 会議ルーター共通ミドルウェア (M1〜M3・E)、session 系・discord 系・glab-event のハンドラ、outbox ワーカー |

### 10.2 必要な Portus / Lorica 機能

- Portus `HttpServer`・`RouteDef`・`Reply`・`Middleware` (ルート表に 15 経路を明記。`meta` に操作分類や本文上限を持たせる)。
- Portus `fetch` (`net.hpp`): 期限 (`timeout_ms`)、リダイレクト禁止 (Cernere・Concordia。Discord は追従だが、`return_redirects` で 3xx を受け取り再要求するか、追従しない仕様変更を決める)。`max_response_bytes` は 64 KiB 程度に下げる。
- Portus `crypto.hpp`: `random_bytes`・`sha256`・`hex`・`base64url_encode`・`hmac_sha256`。`id.hpp`: `uuidv4`。
- Portus `json.hpp`: 解析 (同名キーは後勝ちで位置は最初、Node と同じ)。
- Portus `db.hpp` + Actio から移す PostgreSQL 接続層 (段階 0)。
- Portus `ws.hpp`: project WS。
- Lorica: `input_budget` (要求ごと)、`byte_view`、`checked_add`/`checked_multiply`、`sealed_value` (上限値)、`bounded_text` (Cookie・Discord 本文の組み立て)。
- Augur C++ runtime (`contract_runtime.hpp`、Actio と同じ版)。

### 10.3 Portus の不足 (具体)

1. `portus/crypto.hpp` に定数時間比較が無い → `bool timing_safe_equal(std::string_view a, std::string_view b)` (長さ確認 + `CRYPTO_memcmp`) を追加。端末 digest と GLAB 予約文脈の署名比較に必要。
2. `portus/crypto.hpp` に 16 進復号が無い → `bool hex_decode(std::string_view, std::string&)` を追加 (Node の `Buffer.from(hex)` は不正文字以降を切り捨てるため、互換が要るなら「復号できた先頭部分」を返す版も用意する)。
3. Cookie の解析・直列化が無い → `portus/cookie.hpp` を新設し、§2.4 の規則 (`getCookie` の最初の有効値・tryDecode、`serialize` の属性順と `__Host-` 検査、`;`/CR/LF 拒否) を実装。
4. `portus/util.hpp` に ISO 8601 の解析が無い (`iso_time` は書式化だけ) → `std::optional<std::int64_t> parse_iso_time(std::string_view)` (ECMAScript Date Time String Format) を追加。grant 期限の比較に必要。
5. `portus/util.hpp` の `trim` は JavaScript の空白定義と一致しない可能性 → `js_trim` と `utf16_length` を追加 (`text()`・`displayName` 検査)。
6. `portus/ws.hpp` の `connect_websocket(loop, url, max_payload)` は `Sec-WebSocket-Protocol` を送れない (`src/ws/client.cpp` のハンドシェイクは固定ヘッダ) → 部分プロトコル列 (と応答の照合) を引数に追加。Cernere project WS の `bearer, <JWT>` に必須。
7. `portus/db.hpp` の `DbConnection::query` は行だけを返し影響行数 (`PQcmdTuples`) を返さない → 影響行数を返す API を追加するか、O2 を `… RETURNING id` にして行の有無で判定する (後者は SQL が Node 版と変わるため本書に差分として記録する)。
8. `portus/json.hpp` の `json_quote` は `\b`・`\f` を `\u0008`・`\u000c`、DEL を `\u007f` と書き、`JSON.stringify` (それぞれ `\b`・`\f`・生の DEL) と異なる。小数は `%.17g` で、JS の最短表現と異なる。題名・説明・表示名をそのまま返す応答と `snapshot_json` のバイト互換のため、JS 互換の直列化モードを追加する。
9. `portus/http.hpp` の本文上限はサーバー全体の `max_body_bytes` (既定 1 MiB) と固定の 413 応答だけ → 経路ごとの上限と独自本文 (`{"error":"入力が大きすぎます"}`) を、本文を読み切る前 (`Content-Length` 判定) に返せる仕組みが要る。サーバー全体の上限は写真など最大の経路に合わせ、会議経路は middleware で 131072 を課す。
10. Hono の HEAD→GET 振り替え、パス変数の `%` 復号 (`tryDecodeURIComponent`) を Portus `Router` が行うか未確認 → 同じ結果になるよう確認・補完する。
11. `fetch` に外部からの中断手段が無い → `dispose()` で通信中の Cernere 呼び出しを打ち切る現行挙動は、期限 (10–15 秒) 待ちに置き換わる。停止時間の上限として許容するか、中断 API を足す。

### 10.4 外部入力の境界 (Lorica を適用する箇所)

| 入力 | 上限・検査 |
|---|---|
| 要求本文 | `input_budget` で 131072 byte (GLAB 委譲経路は前段で 65536)、JSON の深さと要素数を `consume`。`object()` 相当の型検査 |
| `Cookie` ヘッダ | `byte_view` で走査、各値は §2.4 の文字集合。session/nonce は 43 文字、端末値は 80 文字の形式に一致したものだけを照会に使う |
| `origin`・`sec-fetch-site`・`content-type`・`authorization`・`x-glab-booking-context` | 完全一致または前方一致だけ。予約文脈は 32768 文字以下 (booking-access 領域) |
| パス変数 `:id` | Discord 系は Cookie Path に入るため `;`・CR・LF を拒否 (現行は汎用 503) |
| `code` (login) | 2048 UTF-16 単位以下、`verifier` 43–128 文字の正規表現 |
| Cernere・Concordia・Discord の応答 | 応答サイズ上限、`input_budget` 付き JSON 解析、各フィールドの型・形式検査 (§4) |
| Cernere WS フレーム | `max_payload`、`request_id` 照合 |
| DB の JSON (`slots_json`・`venues_json`・`snapshot_json`) | 信頼済みだが `input_budget` 付きで解析し、`slot` はキー順を保ったまま埋め込む |
| 時刻計算 | `now + 900000`、`now + 300000`、`now + lifetime × 1000`、`now + delay`、`15000 × 2^attempts` は `checked_add`/`checked_multiply` (指数は 8 以上を 3600000 に丸めてから計算) |

### 10.5 リスクと曖昧な点

- R1 scoped 要求の `POST /session/notifications` (enabled=true) と `/session/notifications/retry` は、DB トランザクション (advisory lock `17502, 2`) を持ったまま Cernere WS 照会 (最大 10 秒) を行う。プロセス内の DB 作業も全体が待つ。互換のため順序は保つが、C++ では照会をトランザクション前に移すことを推奨する (エラーの優先順位は変わらない: 401/400/503 の判定は DB 書き込みより前)。採否は実装 PR で決める。
- R2 Node 版はプロセス内の DB 作業を 1 本の待ち行列で直列化している。C++ でプールと複数ワーカーを使うと、トランザクション外の読み取りがトランザクションと並行する。PostgreSQL の MVCC で正しさは保たれるが、`GET /mine` などの観測順が変わり得る。書き込みは advisory lock で直列化を維持する。
- R3 Discord 429 の `retry_after` が数値でない場合、Node 版は `due_at=NaN` の UPDATE が失敗して batch を中断し、貸出期限後に再取得する。C++ では同じ結果 (attempts 据え置き・120 秒後再取得・`[meetings] outbox failure` を記録) にするか、60000 ms として扱うかを決める。後者を推奨し差分として記録する。
- R4 `SyntaxError` は発生源を問わず `400 '入力形式が不正です'` になる (Cernere・Concordia の不正 JSON 応答を含む)。利用者入力の誤りと区別できないが現行互換として保つ。
- R5 `registeredActor` の `ORDER BY created_at` と N2 の `ORDER BY o.created_at DESC` は同時刻で順序が不定。PostgreSQL では SQLite と違う順になり得る (`current` の選択が変わる)。照合テストでは同時刻を作らない。
- R6 session はプロセスごとのメモリ。切り替え (段階 9b) で全利用者が再ログインになる。Node 版と C++ 版を同時に動かす期間は session を共有できない。
- R7 `cancelLogin` (logout の nonce 経路・新しい login/start) は公開済み session をローカルでだけ消し、Cernere の grant は revoke しない (grant の期限で消える)。現行どおりとする。
- R8 直接経路の glab-event (`/api/meetings/:id/glab-event/*` + `x-glab-booking-context` + Cernere PASETO) は GLAB が委譲経路へ移った後も到達可能。C++ でも auth 領域の PASETO 検証で維持する。廃止するなら GLAB 側の利用停止を確認してから別 PR にする。
- R9 outbox は at-least-once。Discord の nonce 重複排除は短時間だけで、長い障害の後は重複配信があり得る。旧版停止前に `pending` の貸出中行が無いことを確認する (親仕様の切り替え条件)。
- R10 Augur の観測は成功時だけ。C++ の例外経路も記録しない。
- R11 同名ヘッダの扱い: Node は値を `, ` で連結する。`origin` の重複は不一致 (403)、`Cookie` の重複は値が崩れる。C++ も連結して同じ結果にする。
- R12 `resource` (pathname + search) は WHATWG URL の正規化後の文字列。Cernere 側は authorize と consume の一致だけを見るため、正規化の差は permit の成否に影響しないが、`service_operations` が resource を見る設定になった場合は正規化を揃える必要がある。
- R13 `contentDigest` は本文を UTF-8 として復号・再符号化した文字列の digest。不正な UTF-8 本文では生バイトの digest と異なる。C++ では不正 UTF-8 本文を JSON 解析段階で 400 にする場合、旧版との差として記録する。
- R14 Discord DM チャンネル ID (`dm.id`) を検査せずパスへ入れている。C++ では数字列 (`^\d+$`) 以外を `discord_invalid_response` 相当として扱うことを推奨する。
- R15 `settings.json` の読み方 (同じファイルを読むか、C++ の固定値にするか) は段階 1 で決める。本書は同じファイルを読む案を推奨する。
