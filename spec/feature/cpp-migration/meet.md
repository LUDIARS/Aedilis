# C++ 移植仕様: Managed Meet (`server/meet/**`)

親文書: [Aedilis サーバーの C++ 移行](../cpp-migration.md) (`AE-CPP-BACKEND`)。段階 7 (Managed Meet) と、段階 8 (GLab 委譲) のうち Managed Meet ルーターを共有する部分を扱う。
基準ソース: Aedilis main `5289e15` (本 worktree と同一)。Node 側の実行時ライブラリは Hono 4.13.5 (main checkout の `node_modules`) で挙動を確認した。

この文書だけで、TypeScript を読まずに同じ HTTP 応答・DB 更新・外部呼び出しを再現できることを目標にする。識別子・パス・SQL・JSON キー・ステータス・エラー文言は原文どおりに写している。エラー文言は 1 文字でも違うと画面表示が変わるため、§2.11 の表からそのまま使うこと。

---

## 1. 対象ファイル一覧

| ファイル | 行数 | 所有ドメイン (`spec/domains/*.domain.json`) | 役割 |
|---|---:|---|---|
| `server/meet/api.ts` | 32 | `meeting-scheduling` | Google Meet REST v2 (スペース作成・設定・共同主催者) |
| `server/meet/config.ts` | 41 | `meeting-scheduling` | `MeetConfig`、`ORGANIZER_SCOPES`、GLab 戻り先リストの解析 |
| `server/meet/google-http.ts` | 15 | `meeting-scheduling` | Google 呼び出し共通部 (15 秒期限・リダイレクト拒否・エラー変換) |
| `server/meet/oauth.ts` | 158 | `meeting-scheduling` | Google OAuth (PKCE、state、Ae 画面用と外部フロントエンド用の 2 系統) |
| `server/meet/operation.ts` | 30 | `meeting-scheduling` | GLab 委譲の要求単位スコープ `MeetOperation` |
| `server/meet/organizers.ts` | 49 | `meeting-scheduling` | 代表アカウント (Ae 単一・組織別) の読み書き |
| `server/meet/provision.ts` | 95 | `meeting-scheduling` | スペース作成の状態機械 (重複作成防止) |
| `server/meet/routes.ts` | 151 | `meeting-scheduling` | HTTP ルーター、`glabRelay` 判定、同一サイト検査 |
| `server/meet/schema.ts` | 20 | `meeting-scheduling` | SQLite DDL (PostgreSQL では何もしない) |
| `server/meet/space-store.ts` | 45 | `meeting-scheduling` | `meeting_meet` / `meet_external_space` の保存口 |
| `server/meet/tokens.ts` | 47 | `meeting-scheduling` | Cernere 上の Google トークン取得・保存・更新 |
| 小計 | 683 | | |

この領域から呼ぶ / この領域を呼ぶ周辺ファイル (仕様は該当領域の文書が正本。ここでは Meet に効く部分だけ書く):

| ファイル | 行数 | ドメイン | 関係 |
|---|---:|---|---|
| `server/lib/google-oauth-config.ts` | 12 | `meeting-scheduling` (明示。`persistence` の `server/lib/**` にも一致) | `AEDILIS_GOOGLE_CLIENT_ID` / `AEDILIS_GOOGLE_CLIENT_SECRET` を読む |
| `server/glab/managed-meet-target.ts` | 62 | `glab-delegation` | `/api/integrations/glab/meet` に同じ Meet ルーターを載せ、`withMeetOperation` を張る |
| `server/index.ts` | 205 | `service-runtime` | `migrateMeet(db)`、`managedMeetRoutes(db, cernereProjectClient, meetConfig(AUDIENCE))` を 1 つ作り `/api/meet` と GLab 委譲の両方に渡す |
| `server/lib/database-bootstrap.ts` | 46 | `persistence` (`server/lib/**`) | `verifyPostgres` が `migrateMeet` の参照スキーマで必須列を照合 |
| `server/lib/cernere-project-client.ts` | 349 | `persistence` (`server/lib/**`) | `request('managed_project', ...)` (WS) |
| `server/auth.ts` | 153 | `identity-access` | `requireAuth`・`readIdentity`・`getIdentity` |
| `server/booking-access/{request,context,policy}.ts`, `server/meetings/{identity,repository,validation,types,device-identity,discord-respondent}.ts` | — | 各領域 | `bookingPrincipal`・`verifyBookingContext`・`readAudience`・`actorFor`・`MeetingRepository`・`object`・`MeetingError` |
| `scripts/site/transfer-format.mjs` | 128 | `service-runtime` | 移行対象表に Meet の 5 表。`meet_oauth_state` に行があると `site_credentials_require_separate_migration` |
| `public/src/meetings/managed-meet.ts` | 52 | `meeting-scheduling` | 画面側の呼び出し元 (移植しない。契約確認用) |

テスト: `test/managed-meet.test.ts` (154)、`test/meet-oauth.test.ts` (99)、`test/meet-routes.test.ts` (45)、`test/meet-glab-relay.test.ts` (209) は `meeting-scheduling`、`test/glab-managed-meet-target.test.ts` (174) は `glab-delegation`、`test/google-oauth-config.test.ts` (35) は `meeting-scheduling`。`test/meeting-scoped-identity.test.ts` の 3 件目と `test/data-transfer.test.mjs` の 1 件も Meet に触れる。

---

## 2. 経路表

### 2.0 マウントと共通の処理順

Node では `managedMeetRoutes(...)` を **1 回だけ** 作り、同じインスタンスを 2 か所に載せる。C++ でも `MeetProvisioner` (作成中の集合) と `MeetTokens` (更新の共有) を 1 つにして両方から使うこと (`SPEC-AE-GLAB-MANAGED-MEET-DELEGATION-001`「Both mounts borrow one provisioning owner with one active set」)。

| マウント | 前段 | 対象 |
|---|---|---|
| `/api/meet` | 全体 CORS (`origin: *`、`GET/POST/PATCH/DELETE/OPTIONS`) | §2.1〜§2.8 |
| `/api/integrations/glab/meet` (`GLAB_MANAGED_MEET_PREFIX`) | 全体 CORS → GLab 委譲ゲート (§2.10) → `withMeetOperation` | 同じルーター。分類表にある 6 形だけ到達 |

Meet ルーター内のミドルウェアは、どの経路でも次の順で動く (Hono の `app.use('*', ...)` 登録順)。

1. **本文上限 8192 バイト** (`bodyLimit({ maxSize: 8192 })`)。
   - 本文が無い要求は素通り。
   - `Content-Length` があり `Transfer-Encoding` が無い場合: `parseInt(Content-Length)` が 8192 を超えたら即失敗。
   - それ以外 (chunked 等): 読みながら累計が 8192 を超えたら失敗。
   - 失敗は Hono の `HTTPException(413)` だが、Meet ルーターの `onError` は `MeetingError` 以外を **503** にするため、応答は **`503 {"error":"Meet連携に失敗しました。再読込してください"}`** になる (413 ではない)。この時点では 2. のヘッダはまだ付かない。
2. **ヘッダと GLab 中継判定**
   - `Cache-Control: no-store`、`Referrer-Policy: no-referrer` を付ける (以後のすべての応答・エラー応答に残る)。
   - `glabRelay = relayedByGlab(c)`:
     - 要求ヘッダ `x-glab-booking-context` が無いか空文字なら `null`。
     - あれば `bookingPrincipal(c)` を呼ぶ。本人は `c.get('auth')` (GLab 委譲ゲートが設定済みならそれ)、無ければ `readIdentity(c)` (Cernere トークンを検証。失敗は `null`)。本文は GET/HEAD なら `''`、それ以外は本文を UTF-8 文字列として読んだもの。`verifyBookingContext(assertion, process.env.GLAB_AEDILIS_CONTEXT_SECRET, userId, method, pathname + search, body)` (仕様は booking-access 領域。v1、HMAC-SHA256、30 秒、`source: 'glab'`、groups ≤ 200 件)。
     - 検証で例外 (本人 `null`・秘密が 32 バイト未満・署名不一致・期限切れ・path/method/bodyHash 不一致など) → **`403 {"error":"GLabからの依頼を確認できません"}`**。
     - 成功: `principal.userId && principal.source` なら `{ source: 'glab', groups }` (`RelayCaller`)、そうでなければ `null` (実際には成功時は常に非 null)。
   - 同一サイト検査: `method !== 'GET'` かつ 「(`glabRelay` が null かつ `Origin` ヘッダ ≠ `new URL(AEDILIS_PUBLIC_URL).origin`) または `Content-Type` ヘッダが `application/json` で**始まらない** (大文字小文字を区別、無ければ不一致)」なら **`403 {"error":"同じサイトから操作してください"}`**。
     - `HEAD` は `GET` ではないのでこの検査に掛かる (Hono は HEAD を GET の経路で処理するが `c.req.method` は `HEAD`)。
     - `OPTIONS` は全体 CORS が 204 で先に返すため Meet ルーターには来ない。
3. **認証**
   - 要求に `MeetOperation` (GLab 委譲の要求単位スコープ, §2.10) が張られていれば `await operation.assertCurrent()` を呼んで次へ (`requireAuth` は通さない)。
   - それ以外は `requireAuth`: `Authorization: Bearer <token>` (接頭辞は大文字小文字無視、値は trim) か Cookie `cernere_token` (`decodeURIComponent`)。無ければ **`401 {"error":"unauthorized"}`**、PASETO 検証失敗は **`401 {"error":"invalid_token"}`**。成功で `auth = { userId, role, displayName, projectKey, isAdmin }` (`isAdmin` は `AEDILIS_ADMIN_IDS` に `userId` があるか)。
4. **プロジェクト検査**: `auth.projectKey !== 'aedilis'` なら **`403 {"error":"Aeへログインしてください"}`**。
5. 経路ハンドラ。

エラー応答の形 (`app.onError`): `MeetingError` は `status` と `{"error": message}`、それ以外の例外 (DB 例外・JSON 構文エラー・`TypeError` 等) は **`503 {"error":"Meet連携に失敗しました。再読込してください"}`**。応答は `Content-Type: application/json`、本文は `JSON.stringify` (非 ASCII はそのまま UTF-8)。既に付けたヘッダ (CORS、`Cache-Control`、`Referrer-Policy`、Cookie 削除の `Set-Cookie`) はエラー応答にも残る。

JSON 本文の読み方 (`object(await c.req.json())`): 本文を `JSON.parse`。構文エラー (空本文を含む) は上記のとおり **503 汎用文言**。結果が `null`・非オブジェクト・配列なら **`400 {"error":"入力形式が不正です"}`**。同じキーは後勝ち。

`RelayCaller` = `{ source: 'glab', groups: BookingGroup[] }`、`BookingGroup` = `{ kind: 'organization' | 'team', id: string, name: string, representative?: true }` (`representative` は organization のときだけ許される)。

### 2.1 `GET /api/meet/status`

- 入力: なし (本人と `glabRelay` のみ)。
- 処理順:
  1. `token = tokens.get(userId)` (Cernere `managed_project.get_oauth_token`。失敗は **`503 {"error":"CrのGoogle連携情報を取得できません"}`**)。
  2. `organizer = singletonOrganizer(db)` (§3.2 S1)。
  3. `organizations`: `glabRelay?.groups ?? []` のうち `kind === 'organization' && representative === true` のものを順序どおり、各々 `representative = organizationOrganizer(db, group.id)` (S2) を引き `{ id: group.id, name: group.name, organizerConnected: !!representative, isOrganizer: representative === userId }`。
  4. `MeetOperation` があれば `assertCurrent()`。
- 応答 200 (キー順固定):
  ```json
  {"configured":<!!clientId && !!clientSecret>,"isAdmin":<auth.isAdmin>,"organizerConnected":<!!organizer>,"isOrganizer":<organizer === userId>,"organizations":[...],"googleConnected":<!!token?.metadata?.emailVerified>,"email":<token?.metadata?.email || null>}
  ```
  - `googleConnected` は JS の真偽 (`emailVerified` が真値なら true)。`email` は真値ならそのまま (型を問わない)、偽値なら `null`。
  - 未設定 (`configured:false`) でも Cernere 問い合わせは行う。

### 2.2 `POST /api/meet/oauth/start`

- 入力 (JSON オブジェクト):

  | キー | 型・制約 |
  |---|---|
  | `mode` | 必須。`'creator'` か `'organizer'` のどちらか (完全一致) |
  | `organizationId` | 任意。指定時は中継要求・`mode === 'organizer'`・非空文字列・長さ ≤ 200 (UTF-16 単位) |
  | `redirectUri` | 中継要求では必須の文字列。非中継要求では指定禁止 |
  | `returnPath` | 任意。非中継要求のみ使用。文字列以外は `''` 扱い |

- 処理順:
  1. `input = object(json)`。
  2. `authorizationTarget(input, glabRelay)`:
     - `mode` が `'creator'`/`'organizer'` 以外 → **`400 {"error":"認可の種類を選んでください"}`**。
     - `organizationId === undefined` → `{ mode }`。
     - それ以外 (`null` も含む) で、`glabRelay` が null・`mode !== 'organizer'`・文字列でない・空・長さ > 200 のいずれか → **`400 {"error":"組織の指定が不正です"}`**。
     - → `{ mode: 'organizer', organizationId }`。
  3. `input.redirectUri !== undefined || glabRelay` なら外部フロー:
     - `glabRelay` が null、または `redirectUri` が文字列でない → **`403 {"error":"この戻り先からのGoogle認可は許可されていません"}`**。
     - `url = oauth.beginExternal(auth, target, redirectUri, glabRelay, operation)` (§2.2.2) → **`200 {"url":"<authorization URL>"}`**。Cookie は出さない。
  4. それ以外は Ae 画面フロー: `url = oauth.begin(c, auth, target.mode, returnPath)` (§2.2.1) → **`200 {"url":"..."}`** と Cookie。

#### 2.2.1 Ae 画面フロー `begin`

1. 戻り先 `destination`: `returnPath` が `/^\/meeting\/[0-9a-f-]{36}$/i` に一致すればそれ、それ以外は `'/meetings'` (`'//evil.example'` は `'/meetings'`)。
2. `authorizationUrl(auth, { mode }, destination, callback, groups=[])` (§2.2.3)。`callback = new URL('/api/meet/oauth/callback', AEDILIS_PUBLIC_URL).href` (例 `https://ae.ai-run-do.com/api/meet/oauth/callback`)。
3. `Set-Cookie: aedilis_meet_oauth=<state>; Max-Age=600; Path=/api/meet/oauth; HttpOnly; Secure; SameSite=Lax`
   - `Secure` は `AEDILIS_PUBLIC_URL` (trim 済み) の文字列が `https:` で始まるときだけ付く。属性の順序は上記のとおり。値は base64url なのでエンコードで変わらない。

#### 2.2.2 外部フロー `beginExternal`

1. `allowedExternal('glab', redirectUri)`:
   - `new URL(redirectUri)` が失敗 → **`400 {"error":"戻り先が不正です"}`**。
   - 正規化した `href` が `externalRedirectUris.glab` (§6 の解析済みリスト) に**完全一致**しなければ **`403 {"error":"この戻り先からのGoogle認可は許可されていません"}`**。
2. `authorizationUrl(auth, target, 'external:glab:' + normalizedHref, normalizedHref, glabRelay.groups, operation)`。

この順序のため、Google クライアント未設定でも戻り先が不正なら 400/403 が先に出る。

#### 2.2.3 共通 `authorizationUrl`

1. `clientId` か `clientSecret` が空 → **`503 {"error":"管理者によるGoogle API設定が必要です"}`**。
2. `requireAllowed(auth, target, groups)` (文言置換なし):
   - `organizer` かつ `organizationId` あり: `groups` に `kind === 'organization' && id === organizationId && representative === true` が無ければ **`403 {"error":"組織の代表者のみ設定できます"}`**。
   - `organizer` で `organizationId` なし: `!isAdmin` なら **`403 {"error":"管理者のみ設定できます"}`**。
   - `creator`: `isAnyOrganizer(db, userId)` (S1 で単一代表と一致、または S3 に行がある) なら **`409 {"error":"代表アカウントは代表用のGoogle再認可を利用してください"}`**。
3. `state = base64url(random 32 bytes)` (43 文字)、`verifier = base64url(random 32 bytes)` (43 文字)。
4. `assertCurrent()` → S4 (`DELETE FROM meet_oauth_state WHERE expires_at<? OR user_id=?`、`now`, `userId`) → `assertCurrent()` → S5 (`INSERT INTO meet_oauth_state VALUES(?,?,?,?,?,?)`、`sha256hex(state)`, `userId`, `encodeMode(target)`, `verifier`, `now + 600000`, `storedPath`)。利用者ごとに未完了の state は常に 1 つ。
5. URL (§4.4)。

### 2.3 `POST /api/meet/oauth/complete`

- 前提: `glabRelay` が null → **`403 {"error":"GLabからの依頼を確認できません"}`** (本文を読む前)。
- 入力: `{ state, code }` (JSON オブジェクト。型は後で検査)。
- 処理 `completeExternal(auth, input.state, input.code, glabRelay, operation)`:
  1. `state` が文字列でない、または `/^[A-Za-z0-9_-]{43}$/` 不一致 → **`403 {"error":"Google認可をやり直してください"}`**。
  2. `assertCurrent()`。
  3. `row = takeState(state, auth)` (S6: `DELETE ... RETURNING *`。行は消費される)。
  4. `row` が無い、または `row.return_path` が `'external:glab:'` で始まらない → **`403 {"error":"Google認可が失効しました"}`**。
  5. `redirectUri = allowedExternal('glab', row.return_path.slice('external:glab:'.length))` (設定が変わっていれば 400/403)。
  6. `bind(row, auth, typeof code === 'string' ? code : undefined, redirectUri, glabRelay.groups, operation)` (§2.4.1)。
- 応答 200: `{"mode":"creator"}` または `{"mode":"organizer"}` または `{"mode":"organizer","organizationId":"<id>"}` (`decodeMode(row.mode)`、`organizationId` が真値のときだけキーを出す)。

### 2.4 `GET /api/meet/oauth/callback`

Google からのブラウザ遷移。GLab 委譲マウントでは分類外 (403) で到達しない。

- 入力: クエリ `state`、`code`、`error` (先に現れた値。`+` は空白、`%xx` は復号)。Cookie `aedilis_meet_oauth` (Cookie ヘッダを `;` で分割し、名前を空白・タブ trim して完全一致する最初の値。値は trim、両端の `"` を外し、`/^[ !#-:<-[\]-~]*$/` に合う場合だけ採用して `%` を含めば復号)。
- 処理 `complete(c, auth)`:
  1. `state = query('state') || ''`、`cookie = getCookie('aedilis_meet_oauth') || ''`。どちらかが `/^[A-Za-z0-9_-]{43}$/` 不一致、または定数時間比較で不一致 → **`403 {"error":"Google認可をやり直してください"}`** (行は消費しない。Cookie も消さない)。
  2. `row = takeState(state, auth)` (S6。別ユーザーなら一致せず行は残る)。
  3. Cookie 削除: `Set-Cookie: aedilis_meet_oauth=; Max-Age=0; Path=/api/meet/oauth; HttpOnly; Secure; SameSite=Lax` (`Secure` は §2.2.1 と同じ条件)。以後のエラー応答にも付く。
  4. `row` が無い、または `return_path` が `'external:'` で始まる → **`403 {"error":"Google認可が失効しました"}`**。
  5. `query('error')` が空でない文字列 → **`400 {"error":"Google認可がキャンセルされました"}`** (state は既に消費済み)。
  6. `bind(row, auth, query('code'), callback, groups=[])` (§2.4.1)。
  7. **302**、`Location: <row.return_path>` (`/meetings` か `/meeting/<uuid>`)、本文なし。

#### 2.4.1 `bind` (Ae 画面・外部フロー共通)

1. `target = decodeMode(row.mode)`、`organizer = target.mode === 'organizer'`。
2. `requireAllowed(auth, target, groups, refusal='Google認可が失効しました')`: §2.2.3 の 2 と同じだが、**403 の 2 つの文言だけ** `Google認可が失効しました` に置き換わる。409 (`代表アカウントは代表用のGoogle再認可を利用してください`) は置き換わらない。
3. `code` が無い・空・長さ > 4096 (UTF-16 単位) → **`400 {"error":"Google認可がキャンセルされました"}`**。
4. `assertCurrent()` → トークン交換 (§4.2 G1)。応答が `access_token` 偽値、または `expires_in` が有限の number でない、または ≤ 0 → **`503 {"error":"Googleの認可応答が不正です"}`** (応答 JSON が `null` 等で属性参照が例外になると 503 汎用文言)。
5. `assertCurrent()` → userinfo (G2)。`sub` 偽値・`email` 偽値・`email_verified !== true` → **`403 {"error":"確認済みのGoogleメールアドレスが必要です"}`**。
6. `organizer` のとき、`hd` が偽値、または `reply.scope` を `' '` で分割した中に `https://www.googleapis.com/auth/meetings.space.created` と `https://www.googleapis.com/auth/meetings.space.settings` の両方が無い → **`403 {"error":"Workspace管理アカウントでMeetの作成・設定権限を許可してください"}`**。
7. `old = tokens.get(userId)` (失敗 503 `CrのGoogle連携情報を取得できません`)。
8. `refreshToken = reply.refresh_token || (old?.metadata?.subject === user.sub ? old.refreshToken : null)`。
9. `organizer && !refreshToken` → **`409 {"error":"管理アカウントでオフラインアクセスを再認可してください"}`**。
10. S7 (`SELECT 1 FROM meeting_meet WHERE creator_id=? OR organizer_id=? LIMIT 1`) に行があり、かつ `old?.metadata?.subject !== user.sub` → **`409 {"error":"作成済みMeetに紐づくGoogleアカウントは変更できません"}`**。`meet_external_space` は見ない (現行どおり)。
11. `assertCurrent()` → `tokens.store(userId, {...})` (§4.3 C2。失敗 **`503 {"error":"CrにGoogle認可を保存できません"}`**)。`expiresAt = new Date(now + expires_in*1000).toISOString()`、`tokenType: 'Bearer'`、`scope: reply.scope || 'openid email'`、`metadata: { subject: user.sub, email: user.email, emailVerified: true, meetOrganizer: organizer }`。
12. `assertCurrent()` → `organizationId` があれば S8 (`saveOrganizationOrganizer`)、無く `organizer` なら S9 (`saveSingletonOrganizer`)。

Google の ID は Cernere ログインの代わりにはならない (既に Cr 認証済みの `userId` に Google アカウントを結び付けるだけ)。トークンは応答にもログにも出さない。

### 2.5 `GET /api/meet/external/:kind/:id`

- `glabRelay` が null → **`403 {"error":"GLabからの依頼を確認できません"}`**。
- `kind !== 'glab-event'` または `id` が `/^[A-Za-z0-9_-]{1,100}$/` 不一致 (パス変数は復号後) → **`404 {"error":"予定が見つかりません"}`**。
- `store = externalSpace(db, 'glab-event', id)` (`source` は `` `${relay.source}-event` ``)。
- 応答 200: `view(S10 の行)` (§7.10)。

### 2.6 `POST /api/meet/external/:kind/:id`

- §2.5 と同じ前提検査 (403 → 404 の順)。
- 入力 `{ organizationId? }`: 指定時 (`undefined` 以外) は文字列で、かつ `glabRelay.groups` に `kind === 'organization' && id === organizationId` があること (代表フラグは不要)。満たさなければ **`403 {"error":"所属する組織を選んでください"}`**。
- `provision.ensureSpace(store, userId, { creatorGoogle: 'optional', organizer: () => (organizationId ? organizationOrganizer(db, organizationId) : null) ?? singletonOrganizer(db), operation })` (§7.11)。`creatorOnly` は付けない (中継元が権限を決める)。
- 応答 200: `{"status":"ready","url":"https://meet.google.com/..."}` など (§7.10)。

### 2.7 `GET /api/meet/:id`

- `actor = actorFor(db, c)` (meetings 領域。Meet での要点は §7.14)。
- `repo.requireReadable(id, actor)`: `SELECT * FROM meeting_poll WHERE id = ?` が無ければ **`404 {"error":"会議が見つかりません"}`**。`canReadBooking(readAudience('meeting', id), { userId: actor.userId, groups: actor.groups ?? [] }, owns(actor, row.owner_id))` が偽でも **404 同文言**。
- `row = repo.get(id)` (再読込)。`row.state === 'cancelled'` → **`200 {"status":"cancelled"}`** (スペースが ready でもリンクを出さない)。
- それ以外 → **200** `view(S11 の行)`。

### 2.8 `POST /api/meet/:id`

- 本文は読まない (`Content-Type: application/json` と 8192 バイト以下だけが条件。`{}` で可。中継要求は署名検証のため本文の文字列ハッシュが使われる)。
- 処理順:
  1. `row = repo.get(id)` → 無ければ **`404 {"error":"会議が見つかりません"}`**。直接経路では `requireReadable` は呼ばない。
  2. `actor = actorFor(db, c)`、`repo.requireOwner(row, actor)`: `actor.identities` に `row.owner_id` が無ければ **`403 {"error":"この端末・アカウントには編集権限がありません"}`**。
  3. `!row.online_allowed || row.state === 'cancelled'` → **`409 {"error":"オンライン参加を有効にした会議で作成できます"}`**。
  4. `provision.ensure(row.id, userId, { creatorGoogle: glabRelay ? 'optional' : 'required', operation })` (§7.11、`creatorOnly: true`、`organizer: organizerForMeeting(db, id)`)。
- 応答 200: §7.10 の形。

### 2.9 表に無い `/api/meet/*`

Hono ではミドルウェア 1〜4 を通った後、親アプリの `notFound` が `404 {"error":"not_found"}` を返す (例: 認証済みの `GET /api/meet/oauth/start`)。未認証なら 401 が先。`POST /api/meet/status` は `POST /:id` に一致して `404 {"error":"会議が見つかりません"}`。`/:id` は 1 セグメントだけに一致する。§10.5 R11 も参照。

### 2.10 GLab 委譲マウント `/api/integrations/glab/meet`

ゲートの詳細は glab-delegation 領域の文書が正本。Meet から見える要点だけ書く。

| メソッドとパス | Cr action | risk | 本文上限 |
|---|---|---|---|
| `GET /api/integrations/glab/meet/status` | `meet.status.read` | `sensitive_read` | 0 |
| `POST /api/integrations/glab/meet/oauth/start` | `meet.oauth.start` | `important` | 8192 |
| `POST /api/integrations/glab/meet/oauth/complete` | `meet.oauth.complete` | `important` | 8192 |
| `GET /api/integrations/glab/meet/{meetingId}` (`/^[0-9a-f-]{36}$/i`) | `meet.read` | `sensitive_read` | 0 |
| `POST /api/integrations/glab/meet/{meetingId}` | `meet.create` | `important` | 8192 |
| `POST /api/integrations/glab/meet/external/glab-event/{eventId}` (`/^[1-9][0-9]{0,15}$/`) | `meet.external.create` | `important` | 8192 |

- 分類外 (`/oauth/callback`、`GET /external/...`、未知パス・メソッド、`HEAD`) → `403 {"error":"unclassified_glab_operation"}` (証明の消費前)。
- 全応答に先に `Cache-Control: private, no-store` が付き、Meet ルーターまで届いた応答は `no-store` に上書きされる。
- `Authorization: Cernere-Delegation <43 文字 base64url>`、`x-cernere-request-id` (1〜128 文字、`,` 不可)、Cookie ヘッダ無し、`x-glab-booking-context` 必須。欠けると `401 {"error":"scoped_delegation_required"}`。
- 証明の消費・確認ができない → `503 {"error":"current_delegation_unconfirmed"}`。本文の上限超過・期限切れ・切断 → `{"error":"delegated_request_ended_or_invalid"}` (413/408/400)。
- 実行中は `auth = { userId: decision.user.id, role, displayName, projectKey: 'aedilis', isAdmin: adminIds.has(id) }` を設定し、`withMeetOperation(c, Date.parse(decision.expiresAt), authorize, next)` で Meet ルーターを動かす (§7.13)。`authorize` は呼ばれるたびに: ゲート期限・切断の確認 → 本人が変わっていないこと (`403 {"error":"本人確認が変更されました"}`) → `verifyBookingContext` (本文は fatal UTF-8 復号) → `registeredActor` → `meetingId` があれば `requireReadable` (404)、POST なら `requireOwner` (403) と `online_allowed`/`cancelled` (409 `オンライン参加を有効にした会議で作成できます`) → 期限の再確認。
- `withMeetOperation` 自身の前後の `assertCurrent()` で出た例外は GLab ルーターの `onError` が受ける: `MeetingError` は `{"error": message}` とその status、それ以外は `503 {"error":"current_meet_operation_unconfirmed"}`。`DelegatedBodyError` はゲートが `{"error":"delegated_request_ended_or_invalid"}` と status (408) に置き換える。Meet ルーター内部で起きた例外は §2.0 の Meet 側 `onError` が先に受ける。

### 2.11 エラー文言一覧 (Meet ルーター由来)

| status | `error` | 発生箇所 |
|---|---|---|
| 400 | `入力形式が不正です` | JSON がオブジェクトでない |
| 400 | `認可の種類を選んでください` | `/oauth/start` の `mode` |
| 400 | `組織の指定が不正です` | `/oauth/start` の `organizationId` |
| 400 | `戻り先が不正です` | `redirectUri` が URL として解釈不能 |
| 400 | `Google認可がキャンセルされました` | callback の `error`、`code` 欠落・4096 超 |
| 401 | `unauthorized` / `invalid_token` | `requireAuth` |
| 403 | `GLabからの依頼を確認できません` | 署名不正、非中継で `/oauth/complete`・`/external/*` |
| 403 | `同じサイトから操作してください` | Origin / Content-Type |
| 403 | `Aeへログインしてください` | `projectKey` |
| 403 | `この戻り先からのGoogle認可は許可されていません` | 戻り先 |
| 403 | `組織の代表者のみ設定できます` | 組織代表でない (開始時) |
| 403 | `管理者のみ設定できます` | 管理者でない (開始時) |
| 403 | `Google認可をやり直してください` | state / Cookie 不正 |
| 403 | `Google認可が失効しました` | state 行なし・系統違い、完了時の権限喪失 |
| 403 | `確認済みのGoogleメールアドレスが必要です` | userinfo |
| 403 | `Workspace管理アカウントでMeetの作成・設定権限を許可してください` | 代表の `hd`・scope |
| 403 | `所属する組織を選んでください` | 外部イベントの `organizationId` |
| 403 | `この端末・アカウントには編集権限がありません` | 会議の所有者でない |
| 403 | `Meetを作成したCrアカウントで操作してください` | 既存スペースの作成者でない |
| 404 | `会議が見つかりません` | 会議なし・閲覧不可 |
| 404 | `予定が見つかりません` | 外部イベントの kind / id |
| 409 | `代表アカウントは代表用のGoogle再認可を利用してください` | 代表が creator 連携 |
| 409 | `管理アカウントでオフラインアクセスを再認可してください` | 代表の refresh token なし |
| 409 | `作成済みMeetに紐づくGoogleアカウントは変更できません` | 紐づき済みの Google 変更 |
| 409 | `オンライン参加を有効にした会議で作成できます` | 会議がオンライン不可・中止 |
| 409 | `Meetを設定中です。少し待って再読込してください` | 同じスペースを処理中 |
| 409 | `Meet作成結果が不明です。重複作成を防ぐため管理者の確認が必要です` | `creating`/`uncertain` で `space_name` なし |
| 409 | `組織の代表者または管理者によるGoogle認可が必要です` | 代表が決まらない |
| 409 | `Googleアカウントを確認してください` | 作成者・代表の Google 連携なし |
| 409 | `管理アカウントのGoogle認可が必要です` | 代表トークンに `meetOrganizer` なし |
| 409 | `管理アカウントでGoogleを再認可してください` | 代表の refresh token なし (更新時) |
| 503 | `管理者によるGoogle API設定が必要です` | client ID/secret 未設定 |
| 503 | `Googleへの接続結果を確認できませんでした` | Google 通信失敗・期限切れ・中断・リダイレクト |
| 503 | `Googleの認可・設定を確認してください（HTTP <status>）` | Google 非 2xx (括弧は全角 `（` `）`) |
| 503 | `Googleの応答を確認できませんでした` | Google 応答が JSON でない |
| 503 | `Googleの認可応答が不正です` | 認可コード交換の応答 |
| 503 | `Google認可の更新に失敗しました` | refresh の応答 |
| 503 | `Meet作成結果を確認できません` | スペース作成応答の形 |
| 503 | `Meetの保存結果を確認できません` | 作成後に `space_name` が読めない |
| 503 | `CrのGoogle連携情報を取得できません` | Cernere get 失敗 |
| 503 | `CrにGoogle認可を保存できません` | Cernere store 失敗 |
| 503 | `Meet連携に失敗しました。再読込してください` | その他すべて (本文上限超過、JSON 構文、DB 例外など) |

---

## 3. 永続化

C++ 版は PostgreSQL だけを扱う。Node の `migrateMeet` は PostgreSQL では何もしない (`isPostgres(db)` で return)。表は移行手順 (`scripts/site/postgres-transfer.mjs`) が SQLite の定義から作る。C++ も DDL を発行せず、起動時の必須列照合 (§3.5) だけを行う。

### 3.1 表定義

SQLite 原本 (`server/meet/schema.ts`、照合の参照スキーマ):

```sql
CREATE TABLE IF NOT EXISTS meet_organizer (singleton INTEGER PRIMARY KEY CHECK(singleton=1), user_id TEXT NOT NULL);
CREATE TABLE IF NOT EXISTS meet_group_organizer (group_kind TEXT NOT NULL, group_id TEXT NOT NULL, user_id TEXT NOT NULL, updated_at INTEGER NOT NULL, PRIMARY KEY(group_kind, group_id));
CREATE TABLE IF NOT EXISTS meet_oauth_state (state_hash TEXT PRIMARY KEY, user_id TEXT NOT NULL, mode TEXT NOT NULL, verifier TEXT NOT NULL, expires_at INTEGER NOT NULL, return_path TEXT NOT NULL);
CREATE TABLE IF NOT EXISTS meet_external_space (
  source TEXT NOT NULL, resource_id TEXT NOT NULL, organizer_id TEXT NOT NULL,
  creator_id TEXT NOT NULL, space_name TEXT, meeting_uri TEXT,
  status TEXT NOT NULL, updated_at INTEGER NOT NULL, PRIMARY KEY(source, resource_id)
);
CREATE TABLE IF NOT EXISTS meeting_meet (
  meeting_id TEXT PRIMARY KEY REFERENCES meeting_poll(id), organizer_id TEXT NOT NULL,
  creator_id TEXT NOT NULL, space_name TEXT, meeting_uri TEXT,
  status TEXT NOT NULL, updated_at INTEGER NOT NULL
);
```

移行手順が PostgreSQL に作る形 (`INTEGER`→`BIGINT`、`TEXT`→`TEXT`。CTest の隔離 DB はこれで用意する):

```sql
CREATE TABLE IF NOT EXISTS public."meet_organizer" ("singleton" BIGINT,"user_id" TEXT NOT NULL,PRIMARY KEY ("singleton"),CHECK (singleton=1));
CREATE TABLE IF NOT EXISTS public."meet_group_organizer" ("group_kind" TEXT NOT NULL,"group_id" TEXT NOT NULL,"user_id" TEXT NOT NULL,"updated_at" BIGINT NOT NULL,PRIMARY KEY ("group_kind","group_id"));
CREATE TABLE IF NOT EXISTS public."meet_oauth_state" ("state_hash" TEXT,"user_id" TEXT NOT NULL,"mode" TEXT NOT NULL,"verifier" TEXT NOT NULL,"expires_at" BIGINT NOT NULL,"return_path" TEXT NOT NULL,PRIMARY KEY ("state_hash"));
CREATE TABLE IF NOT EXISTS public."meet_external_space" ("source" TEXT NOT NULL,"resource_id" TEXT NOT NULL,"organizer_id" TEXT NOT NULL,"creator_id" TEXT NOT NULL,"space_name" TEXT,"meeting_uri" TEXT,"status" TEXT NOT NULL,"updated_at" BIGINT NOT NULL,PRIMARY KEY ("source","resource_id"));
CREATE TABLE IF NOT EXISTS public."meeting_meet" ("meeting_id" TEXT,"organizer_id" TEXT NOT NULL,"creator_id" TEXT NOT NULL,"space_name" TEXT,"meeting_uri" TEXT,"status" TEXT NOT NULL,"updated_at" BIGINT NOT NULL,PRIMARY KEY ("meeting_id"),FOREIGN KEY ("meeting_id") REFERENCES public."meeting_poll" ("id") ON DELETE NO ACTION ON UPDATE NO ACTION DEFERRABLE INITIALLY DEFERRED);
```

追加の索引・ALTER ADD COLUMN はこの領域に無い。列の並び (位置) は上記どおりで、Node の位置指定 INSERT (S5・S9) はこの順に依存する。

時刻列はすべて UNIX エポックのミリ秒 (`Date.now()`、int8)。`updated_at` は書くだけで読まない。

### 3.2 SQL 文 (原文)

`?` は Node の `postgresParameters` が `$1, $2, ...` に置き換える (文字列リテラル内の `?` は置換しない)。値は node-pg がテキストで送り、型は列から推論される。C++ (libpq) でも型 OID 0 のテキスト引数で同じにする。

| ID | 呼び出し | SQL | 引数 | 経路 |
|---|---|---|---|---|
| S1 | `singletonOrganizer` (get) | `SELECT user_id FROM meet_organizer WHERE singleton=1` | なし | 読み |
| S2 | `organizationOrganizer` (get) | `SELECT user_id FROM meet_group_organizer WHERE group_kind='organization' AND group_id=?` | `organizationId` | 読み |
| S3 | `isAnyOrganizer` (get) | `SELECT 1 FROM meet_group_organizer WHERE user_id=? LIMIT 1` | `userId` (S1 と一致すれば S3 は省略) | 読み |
| S4 | `authorizationUrl` (run) | `DELETE FROM meet_oauth_state WHERE expires_at<? OR user_id=?` | `now`, `userId` | 書き |
| S5 | `authorizationUrl` (run) | `INSERT INTO meet_oauth_state VALUES(?,?,?,?,?,?)` | `sha256hex(state)`, `userId`, `encodeMode(target)`, `verifier`, `now+600000`, `storedPath` | 書き |
| S6 | `takeState` (**get**) | `DELETE FROM meet_oauth_state WHERE state_hash=? AND user_id=? AND expires_at>? RETURNING *` | `sha256hex(state)`, `userId`, `now` | 書き (読み経路で実行) |
| S7 | `bind` (get) | `SELECT 1 FROM meeting_meet WHERE creator_id=? OR organizer_id=? LIMIT 1` | `userId`, `userId` | 読み |
| S8 | `saveOrganizationOrganizer` (run) | `INSERT INTO meet_group_organizer(group_kind,group_id,user_id,updated_at) VALUES('organization',?,?,?)`<br>`    ON CONFLICT(group_kind,group_id) DO UPDATE SET user_id=excluded.user_id,updated_at=excluded.updated_at` | `organizationId`, `userId`, `now` | 書き |
| S9 | `saveSingletonOrganizer` (run) | `INSERT INTO meet_organizer VALUES(1,?) ON CONFLICT(singleton) DO UPDATE SET user_id=excluded.user_id` | `userId` | 書き |
| S10 | `externalSpace.row` (get) | `SELECT * FROM meet_external_space WHERE source=? AND resource_id=?` | `source`, `resourceId` | 読み |
| S11 | `meetingSpace.row` (get) | `SELECT * FROM meeting_meet WHERE meeting_id=?` | `meetingId` | 読み |
| S12 | `meetingSpace.insert` (run) | `INSERT INTO meeting_meet(meeting_id,organizer_id,creator_id,status,updated_at) VALUES(?,?,?,?,?)` | `meetingId`, `organizerId`, `creatorId`, `'creating'`, `now` | 書き |
| S13 | `meetingSpace.created` (run) | `UPDATE meeting_meet SET space_name=?,meeting_uri=?,status='configuring',updated_at=? WHERE meeting_id=?` | `spaceName`, `meetingUri`, `now`, `meetingId` | 書き |
| S14 | `meetingSpace.status` (run) | `UPDATE meeting_meet SET status=?,updated_at=? WHERE meeting_id=?` | `'ready'`/`'uncertain'`, `now`, `meetingId` | 書き |
| S15 | `externalSpace.insert` (run) | `INSERT INTO meet_external_space(source,resource_id,organizer_id,creator_id,status,updated_at) VALUES(?,?,?,?,?,?)` | `source`, `resourceId`, `organizerId`, `creatorId`, `'creating'`, `now` | 書き |
| S16 | `externalSpace.created` (run) | `UPDATE meet_external_space SET space_name=?,meeting_uri=?,status='configuring',updated_at=? WHERE source=? AND resource_id=?` | `spaceName`, `meetingUri`, `now`, `source`, `resourceId` | 書き |
| S17 | `externalSpace.status` (run) | `UPDATE meet_external_space SET status=?,updated_at=? WHERE source=? AND resource_id=?` | `status`, `now`, `source`, `resourceId` | 書き |
| S18 | `organizerForMeeting` → `readAudience` (get) | `SELECT * FROM booking_audience WHERE resource_type=? AND resource_id=?` | `'meeting'`, `meetingId` | 読み |

`SELECT *` は C++ では列名を明示する (`meeting_meet`/`meet_external_space` は `organizer_id, creator_id, space_name, meeting_uri, status` があれば足りる。S6 は `mode, verifier, return_path`)。位置指定 INSERT (S5・S9) も列名を明示してよい (結果は同じ)。

`/:id` 経路は meetings 領域の SQL も使う: `SELECT * FROM meeting_poll WHERE id = ?`、`SELECT id, user_id, notify FROM meeting_identity WHERE user_id = ? ORDER BY created_at`、device / Discord 回答者 Cookie の照会 (meetings 領域の文書を参照)。

### 3.3 トランザクションと advisory lock

- この領域は明示的なトランザクションを持たない。
- Node の PostgreSQL 層では、`run` (書き) は 1 文ごとに `BEGIN` → `SELECT pg_advisory_xact_lock(17502, 2)` → 文 → `COMMIT` で包まれる (`server/persistence/postgres.ts`)。`get`/`all` (読み) は包まない。**S6 (`DELETE ... RETURNING`) は `get` で呼ばれるため lock を取らない autocommit 文**。単文なので消費は原子的。
- Node は同一プロセス内の DB 操作を 1 本の待ち行列で直列化している。C++ は接続プール (Portus へ移す Actio の接続層) で並列に動くため、Meet の正しさが直列化に依存しないことを §10.4 で確認した。
- PostgreSQL の例外は Node では `Database operation failed` に丸められ、Meet では 503 汎用文言になる。int8 が JS の安全整数を超えると例外 (503)。C++ も DB 例外は 503 汎用文言にし、接続文字列や詳細を出さない。
- Google HTTP の間に DB トランザクションを持ち越さない (`SPEC-AE-GLAB-MANAGED-MEET-DELEGATION-001`)。

### 3.4 重複・冪等の扱い

- **OAuth state**: 1 利用者につき 1 行。開始時に S4 でその利用者の行と全利用者の期限切れ行を消す (定期 GC は無い)。完了は S6 で 1 回だけ消費。期限は 10 分 (`expires_at > now` が有効)。`state` は SHA-256 の 16 進で保存し、`verifier` は平文で保存する。
- **スペース作成**: Google のスペース作成は冪等でないため、Google 呼び出しの**前に** S12/S15 で `status='creating'` の行を作る。作成応答を受けたら S13/S16 で `space_name`・`meeting_uri` と `configuring` を保存。作成呼び出しか保存で例外が出たら S14/S17 で `uncertain`。`space_name` の無い既存行 (`creating`/`uncertain`) は自動で再作成せず 409。
- **状態**: `creating` → `configuring` → `ready`、例外時 `uncertain`。`ready` 以外ではリンクを返さない (§7.10)。
- **同時要求**: プロセス内の `active` 集合 (キー `meeting:<meetingId>` / `external:glab-event:<id>`) で同じスペースの並行処理を 409 にする。別プロセス間では S12/S15 の主キー衝突が Google 呼び出し前に起き、負けた側は 503 汎用文言になる (Google は 1 回だけ)。
- **共同主催者**: 設定を繰り返すときは必ず members 一覧から探し、見つからなければ追加する (失われた追加応答を回復し、重複追加しない)。
- **代表**: S8/S9 は UPSERT。代表が替わっても既存スペースの `organizer_id` は最初の試行で固定 (§7.11)。

### 3.5 起動時の必須列 (C++ に固定する表)

`verifyPostgres` は参照スキーマの全列について `information_schema.columns` (`table_schema='public'`) に `(table_name, column_name, udt_name)` があるかを見る。Meet 分:

| table | column: udt_name |
|---|---|
| `meet_organizer` | `singleton: int8`, `user_id: text` |
| `meet_group_organizer` | `group_kind: text`, `group_id: text`, `user_id: text`, `updated_at: int8` |
| `meet_oauth_state` | `state_hash: text`, `user_id: text`, `mode: text`, `verifier: text`, `expires_at: int8`, `return_path: text` |
| `meet_external_space` | `source: text`, `resource_id: text`, `organizer_id: text`, `creator_id: text`, `space_name: text`, `meeting_uri: text`, `status: text`, `updated_at: int8` |
| `meeting_meet` | `meeting_id: text`, `organizer_id: text`, `creator_id: text`, `space_name: text`, `meeting_uri: text`, `status: text`, `updated_at: int8` |

不足時は `Ae PostgreSQL schema is incomplete; apply the approved service migration before starting` で起動しない (persistence 領域の照合に含める)。

---

## 4. 外部呼び出し

### 4.1 共通 `googleJson(url, init)`

- 期限: `AbortSignal.timeout(15000)`。`MeetOperation` があればその `signal` と `AbortSignal.any` で合成 (早い方で中断)。トークン更新 (G3) は `MeetOperation` の signal を受け取らない。
- `redirect: 'error'` (3xx は例外)。再試行なし。
- 送信自体の例外 (DNS・TLS・切断・期限・中断・リダイレクト) → **`503 Googleへの接続結果を確認できませんでした`**。
- `!response.ok` (2xx 以外) → 本文を捨てて **`503 Googleの認可・設定を確認してください（HTTP <status>）`**。
- 2xx で JSON 解析失敗 → **`503 Googleの応答を確認できませんでした`**。応答サイズの上限は Node には無い (C++ では設ける, §10.3)。
- Node の fetch は `accept`/`user-agent`/`accept-encoding` 等を自動で付けるが、Google 側の契約には関係しない。

### 4.2 Google への呼び出し

| ID | 用途 | メソッドと URL | ヘッダ | 本文 | 応答の扱い |
|---|---|---|---|---|---|
| G1 | 認可コード交換 | `POST https://oauth2.googleapis.com/token` | `Content-Type: application/x-www-form-urlencoded;charset=UTF-8` | `grant_type=authorization_code&code=…&code_verifier=…&client_id=…&client_secret=…&redirect_uri=…` (この順、§7.3 の form 符号化) | `access_token`, `refresh_token?`, `expires_in`, `scope?` (§2.4.1) |
| G2 | 本人確認 | `GET https://openidconnect.googleapis.com/v1/userinfo` | `Authorization: Bearer <access_token>` | なし | `sub`, `email`, `email_verified`, `hd` |
| G3 | トークン更新 | `POST https://oauth2.googleapis.com/token` | G1 と同じ | `grant_type=refresh_token&refresh_token=…&client_id=…&client_secret=…` | §7.12 |
| M1 | スペース作成 | `POST https://meet.googleapis.com/v2/spaces` | `Authorization: Bearer <代表の access token>`、`Content-Type: application/json` | `{"config":{"accessType":"RESTRICTED"}}` | `name` が `/^spaces\/[A-Za-z0-9_-]+$/`、`meetingUri` が `/^https:\/\/meet\.google\.com\/[a-z-]+$/` に一致しなければ **`503 Meet作成結果を確認できません`** (欠落も同じ) |
| M2 | 設定 | `PATCH https://meet.googleapis.com/v2/<space_name>?updateMask=config.moderation,config.artifactConfig.transcriptionConfig.autoTranscriptionGeneration` | M1 と同じ | `{"config":{"moderation":"ON","artifactConfig":{"transcriptionConfig":{"autoTranscriptionGeneration":"ON"}}}}` | 本文は使わない (JSON であること) |
| M3 | 参加者一覧 | `GET https://meet.googleapis.com/v2/<space_name>/members?pageSize=100` (次頁は `&pageToken=<encodeURIComponent(token)>`) | M1 と同じ (GET でも `Content-Type: application/json` を付ける) | なし | `members[]` (`name`, `email`, `role`)、`nextPageToken` |
| M4 | 役割変更 | `PATCH https://meet.googleapis.com/v2/<member.name>?updateMask=role` | M1 と同じ | `{"role":"COHOST"}` | 本文は使わない |
| M5 | 参加者追加 | `POST https://meet.googleapis.com/v2/<space_name>/members` | M1 と同じ | `{"email":"<作成者メール>","role":"COHOST"}` | 本文は使わない |

Meet の各呼び出しの直前に `MeetOperation.assertCurrent()` を呼ぶ。M2〜M5 の手順は §7.9。

### 4.3 Cernere (`managed_project`) への呼び出し

Cernere project WS (`server/lib/cernere-project-client.ts`、lib 領域が正本)。送信形 `{"type":"module_request","request_id":"aedilis-<Date.now()>-<seq>","module":"managed_project","action":<action>,"payload":<payload>}`、応答待ち 10 秒、未接続なら即失敗。成功応答は `payload ?? {}` (Cernere が `null` を返すと `{}` になる)。

| ID | action | payload | 失敗時 |
|---|---|---|---|
| C1 | `get_oauth_token` | `{"userId":<id>,"provider":"google"}` | **`503 CrのGoogle連携情報を取得できません`** |
| C2 | `store_oauth_token` | `{"userId":<id>,"provider":"google",...token}` | **`503 CrにGoogle認可を保存できません`** |

`GoogleToken` (C1 の応答として期待する形): `{ accessToken: string|null, refreshToken: string|null, expiresAt: string|null, tokenType: string|null, scope: string|null, metadata: { email?, subject?, emailVerified?, meetOrganizer? } }`。暗号化保存は Cernere 側。Ae の DB には Google トークン・メールを一切保存しない。

C2 の本文:
- `bind` から: `userId`, `provider`, `accessToken`, `refreshToken` (null 可), `expiresAt` (`YYYY-MM-DDTHH:mm:ss.sssZ`), `tokenType: "Bearer"`, `scope`, `metadata: { subject, email, emailVerified: true, meetOrganizer }` (この順)。
- 更新 (G3) から: C1 で受けたオブジェクトを**そのまま展開**し、`accessToken`・`refreshToken` (`reply.refresh_token || token.refreshToken`)・`expiresAt` だけ差し替える。C1 応答に未知のキーがあれば一緒に送り返す (C++ でも受けたオブジェクトを保持して差し替えるだけにする)。

### 4.4 ブラウザに渡す認可 URL (サーバーは呼ばない)

```
https://accounts.google.com/o/oauth2/v2/auth?client_id=<f>&redirect_uri=<f>&response_type=code&state=<state>&code_challenge_method=S256&code_challenge=<challenge>&scope=<f>&access_type=<offline|online>&prompt=<f>
```

`<f>` は §7.3 の form 符号化。値:

| 項目 | `organizer` | `creator` |
|---|---|---|
| `scope` | `openid email https://www.googleapis.com/auth/meetings.space.created https://www.googleapis.com/auth/meetings.space.settings` → `openid+email+https%3A%2F%2Fwww.googleapis.com%2Fauth%2Fmeetings.space.created+https%3A%2F%2Fwww.googleapis.com%2Fauth%2Fmeetings.space.settings` | `openid email` → `openid+email` |
| `access_type` | `offline` | `online` |
| `prompt` | `consent select_account` → `consent+select_account` | `select_account` |

`redirect_uri` は Ae 画面なら `https://ae.ai-run-do.com/api/meet/oauth/callback` → `https%3A%2F%2Fae.ai-run-do.com%2Fapi%2Fmeet%2Foauth%2Fcallback`、GLab なら許可リストの正規化済み URI。

### 4.5 背景処理・タイマー

この領域に常駐タイマーは無い。要求の中だけ:
- `withMeetOperation` の期限タイマー (`max(1, expiresAt - now)` ms で中断)。終了時に必ず解除。
- Google 呼び出しの 15 秒期限。
- トークン更新は呼ばれたときだけ (期限 60 秒前から更新)。`meet_oauth_state` の掃除は開始時の S4 のみ。

Cernere WS の再接続 (5 秒間隔) と PASETO 公開鍵の 6 時間更新は lib / identity 領域。

---

## 5. 暗号・乱数

| 用途 | 方式 | 符号化・形式 |
|---|---|---|
| OAuth `state` | CSPRNG 32 バイト | base64url パディングなし (43 文字、`[A-Za-z0-9_-]`) |
| PKCE `verifier` | CSPRNG 32 バイト | base64url パディングなし (43 文字) |
| PKCE `code_challenge` | SHA-256(`verifier` の ASCII バイト) | base64url パディングなし、`code_challenge_method=S256` |
| `state_hash` (DB) | SHA-256(`state` の UTF-8) | 小文字 16 進 64 文字 |
| state と Cookie の照合 | 両方を `/^[A-Za-z0-9_-]{43}$/` で検査してから**定数時間比較** (`timingSafeEqual`、同じ長さ) | — |
| GLab 中継の署名 | HMAC-SHA256 (`GLAB_AEDILIS_CONTEXT_SECRET`)、本文 SHA-256 16 進、定数時間比較 | booking-access 領域 |
| Cr トークン | PASETO v4.public (Ed25519) | auth 領域 (段階 0 の Portus 部品) |

鍵材料はこの領域に無い。Google の client secret は env からメモリに読むだけで、応答・ログ・DB に出さない。Google トークンは Cernere にだけ保存する。

---

## 6. 環境変数

| 変数 | 既定 | 読み方・検証 | 用途 |
|---|---|---|---|
| `AEDILIS_PUBLIC_URL` | 必須 (C-1) | trim。`new URL(...)` で origin と callback を作る。`https:` で始まるか (生の文字列で判定) で Cookie の `Secure` | 同一サイト検査、callback、Cookie |
| `AEDILIS_GOOGLE_CLIENT_ID` | `''` | `?.trim() || ''` | 認可 URL、G1、G3、`configured` |
| `AEDILIS_GOOGLE_CLIENT_SECRET` | `''` | `?.trim() || ''` | G1、G3、`configured` |
| `AEDILIS_MEET_GLAB_REDIRECT_URIS` | 未設定 | §7.1。**未設定 (undefined) のときだけ**次の旧名を読む。空文字が設定されていれば空リストで、旧名は読まない (`??`) | GLab 戻り先の許可リスト |
| `AEDILIS_MEET_EXTERNAL_REDIRECT_URIS` | 未設定 | 旧名。上記が未設定のときだけ | 同上 |
| `GLAB_AEDILIS_CONTEXT_SECRET` | 未設定 | 要求ごとに読む。32 バイト未満・未設定なら中継は常に 403 | GLab 中継の署名検証 |
| `AEDILIS_ADMIN_IDS` | `''` | `,` 区切り、trim、空除去 | `isAdmin` (代表の認可) |
| `CERNERE_BASE_URL`, `CERNERE_PROJECT_CLIENT_ID`, `CERNERE_PROJECT_CLIENT_SECRET` | 必須 (C-1) | lib 領域 | Cernere WS (C1/C2)、PASETO |

Google の 2 変数は必須ではない (未設定なら `/status` が `configured:false`、開始は 503)。他サービスの `GOOGLE_CLIENT_ID` は読まない。catalog の値: `AEDILIS_MEET_GLAB_REDIRECT_URIS: http://localhost:5187/api/x/facility/meet/oauth/callback,https://glab.ai-run-do.com/api/x/facility/meet/oauth/callback`。

---

## 7. 純粋関数と不変条件

I/O を持たない関数として `cpp/src/meet/` に置き、CTest で直接試す。

### 7.1 `parse_external_redirect_uris(value)`

1. 未設定・空 → `[]`。
2. `,` で分割 → 各要素を trim → 空を除く。
3. 各要素を WHATWG URL として解釈。失敗は捨てる。
4. `loopback = protocol === 'http:' && hostname ∈ {'127.0.0.1', '[::1]', 'localhost'}`。
5. `(protocol !== 'https:' && !loopback) || username || password || search || hash` なら捨てる (`search`/`hash` は `?`/`#` だけなら空文字なので通り、`href` に `?`/`#` が残る)。
6. `url.href` を採用し、最初の出現順で重複を除く。

例: `` ` ${R}, http://127.0.0.1:5187/cb ,http://glab.example/cb,https://a.example/cb?x=1,nope, ${R}` `` (`R = https://glab.example/api/x/facility/meet/oauth/callback`) → `[R, 'http://127.0.0.1:5187/cb']`。

### 7.2 `normalize_href(uri)` / `allowed_external(list, uri)`

`new URL(uri).href` 相当: スキームとホストを小文字、既定ポート (`:443`/`:80`) を省略、空パスは `/`、ドット区間の解決、前後の C0 制御文字・空白の除去と途中のタブ・改行の除去、特別スキームでの `\` → `/`、パス・クエリの百分率符号化。解釈不能は 400 `戻り先が不正です`、リスト外は 403。

### 7.3 form 符号化 (`URLSearchParams.toString()` 互換)

`[A-Za-z0-9*-._]` はそのまま、空白は `+`、他は UTF-8 の各バイトを `%XX` (16 進大文字)。`key=value` を `&` で連結し、順序は挿入順。`encodeURIComponent` (Portus `percent_encode_component`) とは `!~'()` と空白の扱いが違うので流用しない。

### 7.4 `encode_mode(target)` / `decode_mode(text)`

- encode: `organizer` かつ `organizationId` あり → `'organizer:organization:' + organizationId`、それ以外は `target.mode` (`'creator'`/`'organizer'`)。
- decode: `'organizer:organization:'` で始まる → `{ mode: 'organizer', organizationId: 残り }`、`'organizer'` → `{ mode: 'organizer' }`、それ以外すべて → `{ mode: 'creator' }`。

### 7.5 `return_path` の組み立て

- Ae 画面: `destination` (`/^\/meeting\/[0-9a-f-]{36}$/i` 一致時はその値、他は `'/meetings'`)。
- 外部: `'external:' + source + ':' + normalizedHref` (`source` は現状 `glab` だけ)。
- 不変条件: Ae の callback は `'external:'` で始まる行を完了しない。外部完了は `'external:<自分の source>:'` で始まる行しか完了しない。

### 7.6 `valid_state(s)`

`/^[A-Za-z0-9_-]{43}$/`。

### 7.7 `authorization_target(input, has_relay)` と `require_allowed(target, is_admin, groups, is_any_organizer, refusal?)`

§2.2 と §2.2.3 の判定表そのまま。`require_allowed` は 403 の文言だけ `refusal` で置換し、409 は置換しない。組織代表の判定は `kind === 'organization' && id === organizationId && representative === true`。

### 7.8 `bind` の判定

- 交換応答: `access_token` が真値、`expires_in` が number かつ有限かつ > 0。
- userinfo: `sub` 真値、`email` 真値、`email_verified === true` (真偽値の true のみ)。
- 代表: `hd` 真値、`scope.split(' ')` に Meet の 2 scope (`https:` で始まる `ORGANIZER_SCOPES`) が両方ある。
- refresh token の選択: `reply.refresh_token || (old.metadata.subject === user.sub ? old.refreshToken : null)`。
- Google 変更禁止: `meeting_meet` に作成者または代表として現れる利用者は、保存済み `subject` と同じ `sub` でなければ 409。
- `expiresAt`: `now_ms + expires_in*1000` を JS の Date と同じく切り捨てて ISO 化。Date の範囲 (±8.64e15 ms) を超えると Node では `RangeError` → 503 汎用文言 (C++ は `checked_*` で検出して同じ 503 を返す)。

### 7.9 共同主催者の決定 (`configure`)

1. M2 を必ず実行。
2. `cohost = (!email || organizerEmail.toLowerCase() === email.toLowerCase()) ? null : email`。null なら終了 (代表と同じアカウントは既に主催者)。
3. `pageToken=''` から M3 を繰り返し、`member.email.toLowerCase() === cohost.toLowerCase()` の最初の参加者を探す。見つかり `role !== 'COHOST'` なら M4。見つかったら終了。`nextPageToken || ''` が空になるまで続ける。
4. 見つからなければ M5。

`member.email` が欠けていると Node は `TypeError` → 503 汎用文言 (C++ も同じ扱い)。

### 7.10 `view(row)`

`row.status === 'ready' && row.meeting_uri` が真値 → `{"status":"ready","url":<meeting_uri>}`、それ以外 → `{"status": row?.status || 'none'}` (`creating`/`configuring`/`uncertain`/`none`)。

### 7.11 `ensure_space` の状態機械

入力: `store`, `creatorId`, `options = { operation?, creatorGoogle: 'required'|'optional', organizer: () -> string|null, creatorOnly: bool }`。`ensure(meetingId, ...)` は `creatorOnly: true` と `organizer: organizerForMeeting(meetingId)` を既定にし、呼び出し側の `creatorGoogle`・`operation` を重ねる。

1. `active` に `store.key` があれば **409 `Meetを設定中です。少し待って再読込してください`**。無ければ追加し、終了時 (成功・失敗とも) に必ず外す。
2. `assertCurrent()`。`row = store.row()`。
3. `row && creatorOnly && row.creator_id !== creatorId` → **403 `Meetを作成したCrアカウントで操作してください`** (ready でも先にこれ)。
4. `row.status === 'ready'` → `view(row)` を返す (Google 呼び出しなし)。
5. `row && !row.space_name` → **409 `Meet作成結果が不明です。重複作成を防ぐため管理者の確認が必要です`**。
6. `organizerId = row ? row.organizer_id : options.organizer()`。空 → **409 `組織の代表者または管理者によるGoogle認可が必要です`**。
7. `email = tokens.email(creatorId)` (§7.12)。`optional` のときは 409 だけ握りつぶして `null` (503 は通す)。
8. `assertCurrent()` → `token = tokens.access(organizerId)` → `assertCurrent()` → `organizerEmail = tokens.email(organizerId)`。
9. `row` が無ければ: `assertCurrent()` → `store.insert(organizerId, creatorId)` (`creating`) → [`api.create(token)` (内部で `assertCurrent()` → M1) → `store.created(name, uri)` (`configuring`)] のどこかで例外なら `store.status('uncertain')` して再送出 → `row = store.row()`。
   - 注意: `api.create` 内の `assertCurrent()` が失敗した場合も (Google 未送信なのに) `uncertain` になる。現行どおり再現する。
10. `row.space_name` が無い → **503 `Meetの保存結果を確認できません`**。
11. `api.configure(token, space_name, cohost 判定用 email)` (§7.9。各呼び出し前に `assertCurrent()`)。ここでの失敗は `configuring` のまま (リンクは出さない、次回同じスペースで再開)。
12. `assertCurrent()` → `store.status('ready')` → `view(store.row())`。

代表の決定 (`organizerForMeeting`): S18 の `group` が `kind === 'organization'` で、その組織の代表 (S2) がいればそれ、いなければ Ae の単一代表 (S1)。team や公開予約は Ae の代表。外部イベントは `organizationId` 指定時その組織の代表、いなければ Ae の代表。一度決まった `organizer_id` は以後変えない。

### 7.12 トークン (`MeetTokens`)

- `email(userId)`: C1。`metadata.emailVerified`・`metadata.subject`・`metadata.email` のどれかが偽値 → **409 `Googleアカウントを確認してください`**。返すのは `metadata.email`。
- `access(userId)`: 同じ `userId` の更新が進行中ならその結果を共有 (single-flight)。終わったら外す。呼び出し側の中断は共有中の更新を止めない。
- `refresh(userId)`:
  1. C1。`!metadata.meetOrganizer` → **409 `管理アカウントのGoogle認可が必要です`**。
  2. `accessToken` が真値かつ `Date.parse(expiresAt || '') > now + 60000` → そのまま返す (`Date.parse` が NaN なら更新へ)。
  3. `refreshToken` が偽値 → **409 `管理アカウントでGoogleを再認可してください`**。
  4. G3 (15 秒、operation の signal なし)。`access_token` 偽値・`expires_in` 不正 → **503 `Google認可の更新に失敗しました`**。
  5. C2 (§4.3 の更新形)。返すのは新しい `access_token`。

### 7.13 `MeetOperation` / `with_meet_operation(c, expiresAt, authorize, execute)`

- 同じ要求に既にある、`expiresAt` が有限でない、`expiresAt <= now` → `DelegatedBodyError(408)`。
- 中断源: `max(1, expiresAt - now)` ms のタイマー、要求の切断。
- `assertCurrent()` = 中断済みまたは期限切れなら 408 → `authorize()` → 再度 408 判定。
- `assertCurrent()` → `execute()` → `assertCurrent()`。終了時に登録解除・タイマー解除・リスナー解除・中断。
- スコープはブラウザの資格でもデータ ACL の代わりでもない。要求ヘッダから作れてはならない (C++ では `RequestContext` の非公開状態に置き、ゲートだけが張る)。

### 7.14 `actorFor` の Meet での要点 (meetings 領域と共有)

- 直接会議経路 (`/api/meetings`) ではないので、本人は `meetingAuth ?? auth ?? readIdentity(c)`。`projectKey === 'aedilis'` なら `userId`、そうでなく GLab 署名があれば署名の `userId`。
- 識別子: `meeting_identity` の `user_id = userId` の行 (作成順) + Cookie `aedilis_meeting_device` の端末 ID (未連携のもの)。Cookie `aedilis_discord_respondent` は `:id` が UUID 形で有効なら Discord 回答者として扱う (meetings 領域)。ブラウザはこれらの Cookie を `/api/meet` に送らない (Path が `/api/meetings`) が、C++ でも同じ関数を共有して差を作らない。
- `groups` は GLab 署名の groups (無ければ `[]`)。

### 7.15 同一サイト検査 (`same_site_ok(method, has_relay, origin, content_type, public_origin)`)

`method == "GET" || ((has_relay || origin == public_origin) && content_type.starts_with("application/json"))`。

### 7.16 `/status` の組織一覧

`groups` から `kind == organization && representative == true` を順に抽出 (他の組織・team は出さない)。

---

## 8. Augur 契約

`augur.contracts.json` の C-1〜C-6、`contracts/`、`server/contracts/` に Managed Meet を対象にした契約は**無い**。関係するのは C-1 だけ:

- C-1 `assertRequiredEnv(env)`: 「C-1 assertRequiredEnv(env): 必須4変数が非空なら成功し、不足時は変数名のみのエラーで停止する。管理者IDは任意」。必須は `CERNERE_BASE_URL`, `AEDILIS_PUBLIC_URL`, `CERNERE_PROJECT_CLIENT_ID`, `CERNERE_PROJECT_CLIENT_SECRET`。Google の 2 変数・`AEDILIS_MEET_GLAB_REDIRECT_URIS`・`GLAB_AEDILIS_CONTEXT_SECRET` は含まれない (未設定でも起動する)。

C-5/C-6 は会議のスコープ付きセッション (`server/meetings/scoped-sessions.ts`) で、Managed Meet の OAuth とは別物。

---

## 9. 既存テストが固定している振る舞い

注意: `test/meet-oauth.test.ts` は自前の Hono アプリで `onError` を**すべて 400** にしている。下の「実際」は本番ルーターでのステータス。CTest は実際の値で書く。

### 9.1 `test/managed-meet.test.ts` (提供者 `MeetProvisioner` + `MeetApi` + `MeetTokens`)

前提: `meeting_poll('poll', owner='owner')`、`meet_organizer(1,'organizer')`。Cernere モックは全員に有効期限 +1h のトークンを返し、`organizer` のメールは `host@example.com`・`meetOrganizer:true`、他は `creator@gmail.com`。

| # | 入力 | 期待 |
|---|---|---|
| 1 | `ensure('poll','creator')`、Google は M1 成功 → M2 `{}` → M3 `{members:[]}` → M5 | `{status:'ready', url:'https://meet.google.com/abc-defg-hij'}`。2 回目の送信本文が `{config:{moderation:'ON', artifactConfig:{transcriptionConfig:{autoTranscriptionGeneration:'ON'}}}}`、4 回目が `{email:'creator@gmail.com', role:'COHOST'}`。再度 `ensure` しても Google 呼び出しは計 4 回。`meeting_meet` の内容に `secret-` も `creator@gmail.com` も含まれない。`ensure('poll','other')` は `Cr` を含むエラー (403 `Meetを作成したCrアカウントで操作してください`) |
| 2 | M1 成功、M2 が通信例外 | エラーに `Google` (503 `Googleへの接続結果を確認できませんでした`)。`get('poll')` は `{status:'configuring'}`。新しい provisioner で M2 `{}`、M3 に既に COHOST の作成者 → `ready`。POST は M1 の 1 回だけ (M5 なし) |
| 3 | M1 が例外 | エラーに `Google`、`get` は `{status:'uncertain'}`。再起動後の `ensure` は `重複` を含む 409。Google 呼び出し計 1 回 |
| 4 | M1 を保留したまま 2 本目の `ensure` | 2 本目は `設定中` を含む 409。1 本目は ready、`/spaces` は 1 回、計 4 回。その後の `ensure` は Google 呼び出しなしで ready |
| 5 | 作成者の C1 が `null` | 既定 (`required`) は `Google` を含む 409 (`Googleアカウントを確認してください`)。`creatorGoogle:'optional'` なら ready、Google 呼び出しは M1・M2 の 2 回 (M3/M5 なし) |
| 6 | M1 の送信中に権限喪失 (`assertCurrent` が 403 `Resource revoked`) | エラー `revoked`。Google 1 回。`meeting_meet` は `{space_name:'spaces/abc', status:'configuring'}`、`get` は `configuring`。権限回復後の `ensure` は同じスペースで ready、`/spaces` は 1 回 |
| 7 | 作成者のメール取得直後に権限喪失 | `revoked`。Google 呼び出しなし、`meeting_meet` は空 (意図の保存前に止まる) |
| 8 | 要求中断 | Google への `init.redirect === 'error'`、signal は最初は未中断で、要求の中断が伝わる。エラーに `Google`、`uncertain`、呼び出し 1 回 |

### 9.2 `test/meet-oauth.test.ts`

| # | 入力 | 期待 |
|---|---|---|
| 1 | 管理者が `begin(organizer, returnPath='//evil.example')` → callback | URL に `code_challenge_method=S256`。Cookie なしの callback は失敗 (実際 403 `Google認可をやり直してください`)。Cookie ありで `{path:'/meetings'}` (実際は 302 `Location: /meetings`)。C2 が `userId:'cr-user'`, `provider:'google'`, `refreshToken:'private-refresh'`, `metadata.emailVerified:true`, `metadata.meetOrganizer:true` で呼ばれる。同じ callback の再送は失敗 (実際 403 `Google認可が失効しました`)。`meet_oauth_state` は 0 行。`meet_organizer` に `private-` が含まれない |
| 2 | 非管理者の `begin(organizer)` | 失敗 (実際 403 `管理者のみ設定できます`)、Google 呼び出しなし |
| 3 | 組織代表 `owner` が GLab 経由 `beginExternal({organizer, org-1})` | 完了時に groups が `[]` → `Google認可が失効しました`、Google 呼び出しなし。正しい groups で完了 → `{mode:'organizer', organizationId:'org-1'}`、`meet_group_organizer` = `[{group_kind:'organization', group_id:'org-1', user_id:'owner'}]`、`meet_organizer` は空。その後 `beginExternal({creator})` は `代表用` を含む 409 |
| 4 | 別の Cr 利用者で callback を再送 | 失敗 (実際 403 `Google認可が失効しました`)、Google 呼び出しなし |

### 9.3 `test/meet-routes.test.ts` (`/api/meet` に載せたルーター、認証はヘッダのモック)

前提: `meeting_identity('owner', user 'creator')`、`meeting_poll('poll', online_allowed=1)`。

| 入力 | 期待 |
|---|---|
| `POST /api/meet/poll` 本人なし (Origin・Content-Type 正) | 401 |
| `POST /api/meet/poll` Origin `https://evil.example` | 403 |
| `POST /api/meet/poll` 本人 `outsider` | 403 (所有者でない) |
| `GET /api/meet/poll` `projectKey` が `another` | 403 (`Aeへログインしてください`) |
| `POST /api/meet/oauth/start` `{mode:'organizer'}` 非管理者 | 403。Cernere 呼び出しなし |
| 会議を `cancelled` にして `GET` | `{status:'cancelled'}` |
| 同 `POST` | 409 |

### 9.4 `test/meet-glab-relay.test.ts` (署名付き中継、`GLAB_AEDILIS_CONTEXT_SECRET` 設定、戻り先 `https://glab.example/api/x/facility/meet/oauth/callback`)

| # | 入力 | 期待 |
|---|---|---|
| 1 | 中継 `POST /api/meet/poll` (代表未設定) | 409 (同一サイト検査を通過し、代表なしで止まる)。別パス用の署名 → 403。署名なし・Origin なし → 403 |
| 2 | 中継の管理者 `oauth/start {organizer, redirectUri}` | 200、`set-cookie` なし、`redirect_uri` が許可値、`S256`。別の戻り先 → 403。非中継で `redirectUri` → 403。中継の非管理者 → 403 |
| 3 | 中継 creator の開始 → Ae callback に Cookie=state | 403 (行は消費される)。続く中継 `complete` → 403。新しい state を別利用者 `attacker` が `complete` → 403。非中継の `complete` → 403 |
| 4 | `parseExternalRedirectUris` | §7.1 の例どおり。`undefined` → `[]` |
| 5 | 外部イベント (Ae 代表 `ae-admin`、org-1 代表 `owner`) | 非中継 POST → 403。所属外 `org-2` → 403。`/external/other/42` → 404。`org-1` 所属メンバーの POST `/42` → 200 `{status:'ready', url:'https://meet.google.com/abc-x'}`。組織なし `/43` → 200。表は `(glab-event,42,owner)`, `(glab-event,43,ae-admin)`。別利用者の再 POST `/42` → 200 で新規作成なし (計 2 スペース)。中継 GET `/42` → 同じ ready。非中継 GET → 403 |
| 6 | 組織代表の開始 | 代表フラグなし → 403。別組織の代表 → 403。org-1 代表 → 200、`access_type=offline`。組織なしの organizer (非管理者) → 403。非中継で `organizationId` → 400。team に `representative:true` → 403 (署名検証で不正) |
| 7 | `GET /api/meet/status` (org-1 代表、org-2 は一般) | `organizations` = `[{id:'org-1', name:'GLab', organizerConnected:true, isOrganizer:true}]` |
| 8 | `externalRedirectUris: {}` | 戻り先ありの中継開始 → 403、戻り先なしの中継開始 → 403 (Ae の callback に落ちない) |
| 9 | 代表の選択 | 組織予約 `org-poll` → `owner`、team 予約 → `ae-admin`、公開 → `ae-admin` |

### 9.5 `test/glab-managed-meet-target.test.ts` (GLab 委譲マウント、glab-delegation 領域)

| # | 期待 |
|---|---|
| 1 | `/oauth/callback`、`GET /external/glab-event/1`、`/unknown` → 403。`HEAD /status` は分類外。旧 Bearer + Cookie → 401。署名ヘッダ欠落 → 401。いずれも証明消費 0 回、Cernere 呼び出しなし |
| 2 | `GET .../status` → 200、`email` が `owner@fixture.invalid`、消費 1 回。同じ証明の再使用 → 503。証明を外して `/api/meet/status` → 401 |
| 3 | 自分の非公開会議 GET → 200、他人の非公開 → 404、他人の公開会議に POST → 403。Cernere 呼び出しなし |
| 4 | 委譲で creator 開始 → 200、Cookie なし、`redirect_uri` と `S256`。別利用者での完了 → 403、C2 なし。organizer (非管理者) 開始 → 403 |
| 5 | 認可サービス不調 → 503、`source` 違い → 503、本文改変 → 503。Cernere 呼び出しなし |
| 6 | 委譲で開始 → 完了 200 `{mode:'creator'}`、C2 1 回、Google 2 回 (G1・G2。どちらも `redirect: 'error'`)。同じ完了の再送 → 403、追加呼び出しなし |

### 9.6 `test/google-oauth-config.test.ts`

- `AEDILIS_GOOGLE_CLIENT_ID=' shared-client '`、`AEDILIS_GOOGLE_CLIENT_SECRET=' server-only-secret '` → `meetConfig(...).clientId === 'shared-client'` (会議設定の `googleClientId` と同じ)、`clientSecret === 'server-only-secret'`。
- 両方空で `GOOGLE_CLIENT_ID='other-service-client'` → `clientId === ''`。

### 9.7 その他

- `test/meeting-scoped-identity.test.ts` 3 件目: `/api/meet/poll` では汎用 `auth` (`generic`) が本人になり、`actor.current.id === 'generic-owner'`。
- `test/data-transfer.test.mjs`: `meet_oauth_state` に行がある移行束は `site_credentials_require_separate_migration` で拒否 (移行スクリプトは現行のまま使う)。

---

## 10. C++ 移植メモ

### 10.1 使う部品

| 用途 | 部品 |
|---|---|
| ルート・応答 | Portus `HttpServer` / `RouteDef` / `Reply` (`http.hpp`)。Meet の 8 経路と GLab 委譲の 6 経路を表に書き、`RouteDef::meta` に `{"group":"meet"}` を付けてミドルウェアと `onError` 相当を分ける |
| Google・HTTP | Portus `fetch` (`net.hpp`)。`timeout_ms`・リダイレクト禁止・`max_response_bytes` |
| JSON | Portus `Json` (`json.hpp`)。オブジェクトは挿入順を保つので応答のキー順を再現できる |
| 乱数・ハッシュ | Portus `random_bytes`, `sha256`, `hex`, `base64url_encode`, `hmac_sha256` (`crypto.hpp`) |
| 時刻 | Portus `now_ms`, `iso_time` (`util.hpp`) |
| DB | 段階 0 で Portus へ移す PostgreSQL 接続層 (書きは advisory lock `(17502, 2)` 付きの 1 文トランザクション) |
| Cernere WS | lib 領域の C++ 版 project client (Portus `ws.hpp` のクライアント) |
| PASETO | 段階 0 の Portus 共通認証部品 |
| 境界 | Lorica `input_budget`, `byte_view`, `checked_add`/`checked_multiply`, `bounded_text`, `sealed_value` |

### 10.2 Portus に足りないもの (具体)

| 不足 | 場所 | 必要な理由 |
|---|---|---|
| 定数時間比較 `bool timing_safe_equal(std::string_view, std::string_view)` | `portus/crypto.hpp` (OpenSSL `CRYPTO_memcmp`) | state と Cookie の照合、GLab 署名・device digest の照合 |
| WHATWG URL の `href` 正規化・相対解決 (`resolve(base, "/api/meet/oauth/callback")`)・`username`/`password`/`pathname`/`search`/`hash` の分離 | `portus/url.hpp` | `parse_url` は空白・制御文字を含むと即失敗、パスを正規化しない、`target` にクエリを混ぜ fragment を黙って捨てる。§7.1・§7.2・callback・origin の再現に要る |
| `URLSearchParams` 互換の form 符号化 `std::string form_urlencode(const std::vector<std::pair<std::string,std::string>>&)` | `portus/util.hpp` | 認可 URL・G1・G3 の本文。`percent_encode_component` は符号化集合が違う |
| ISO 8601 の解析 `std::optional<std::int64_t> parse_iso_time(std::string_view)` (JS `Date.parse` の ISO 形式互換) | `portus/util.hpp` | `expiresAt` の鮮度判定 |
| 先勝ちのクエリ取得 (`query_first(target, key)`) | `portus/http.hpp` | `parse_query_string` は後勝ちで、`RequestContext::query` は本文・パス変数と混ざる。Hono の `c.req.query` は先勝ち |
| Cookie ヘッダの解析と `Set-Cookie` の組み立て (Hono と同じ属性順 `Max-Age; Path; HttpOnly; Secure; SameSite=Lax`) | `portus/http.hpp` | `aedilis_meet_oauth` |
| 経路グループごとの本文上限 | `portus/http.hpp` (`HttpServerOptions::max_body_bytes` は全体共通 1 MiB、超過は `413 text/plain "payload too large."`) | Meet は 8192 で、超過応答は 503 JSON。当面はミドルウェアで `ctx.body.size() > 8192` を 503 にし、1 MiB 超は Portus の 413 になる差を受け入れるか、`RouteDef::meta` の上限を Portus が読むようにする |
| 要求の切断通知 (handler から見える abort フラグ) | `portus/http.hpp` `RequestContext` | `MeetOperation` の中断源。無ければ期限タイマーだけになる |
| `fetch` の取り消し (外部の期限・取消トークン) | `portus/net.hpp` `FetchRequest` | Node は 15 秒と操作期限の早い方で中断する。当面は `timeout_ms = min(15000, expiresAt - now)` で近似し、切断による中断はできない |
| `json_quote` の互換 | `portus/json.hpp` | Portus は 0x7F を `\u007f`、0x08/0x0C を `\u0008`/`\u000c` にする。`JSON.stringify` は 0x7F をそのまま、`\b`/`\f` を使う。組織名・メールなど外部由来の文字列で差が出る |
| 未一致経路の JSON 404 | `portus/http.hpp` (`text("not found.", 404)`) | Node は `/api/*` で `{"error":"not_found"}` (全体領域で対応) |

### 10.3 外部入力面と Lorica

| 入力 | 上限・検査 |
|---|---|
| JSON 本文 (`/oauth/start`, `/oauth/complete`, `/external/*` POST) | 8192 バイト。要求ごとの `input_budget` で解析前に `consume`、深さは `permits_depth` (例 16)。`mode`/`organizationId` (≤200)/`redirectUri`/`returnPath`/`state` (43)/`code` (≤4096) は `bounded_text` 相当で長さを先に確かめる |
| クエリ (`state`, `code`, `error`) と Cookie ヘッダ | Portus のヘッダ上限 16 KiB の内側。`byte_view` で範囲を表し、正規表現の前に長さを確認 |
| パス変数 `:id`, `:kind` | `:id` は会議 ID (DB 照会のみ)、外部は `[A-Za-z0-9_-]{1,100}` |
| `x-glab-booking-context` | 32768 文字以下 (booking-access 領域) |
| Google の応答 (G1・G2・M1〜M5) | Node は無制限。C++ は `max_response_bytes` を 1 MiB 程度にし、JSON 解析も `input_budget` を通す。超過は `Googleの応答を確認できませんでした` とする (Node と差が出るのは異常応答だけ) |
| M3 の頁送り | Node は `nextPageToken` が続く限り無制限。C++ は頁数に上限 (例 100 頁) を置き、超えたら 503 `Googleの応答を確認できませんでした` |
| M4 の `member.name` | Node は検証せず URL に埋める。C++ は `/^spaces\/[A-Za-z0-9_-]+\/members\/[A-Za-z0-9_-]+$/` で確かめ、外れたら 503 `Meet作成結果を確認できません` (異常応答だけの差) |
| Cernere C1 の応答 | オブジェクトを丸ごと保持 (C2 の更新で送り返すため)。`metadata` の各値は JS の真偽判定で読む |
| `expires_in * 1000 + now` | `checked_multiply`/`checked_add` (int64)。JS Date 範囲外は 503 汎用文言 |
| 定数 | `8192`, `600000` (state 期限 ms), `600` (Cookie 秒), `15000` (Google 期限), `60000` (更新の余裕), `4096` (code 長), `100` (pageSize), `200` (組織 ID 長) は `constexpr` か `lorica::sealed_value` |

### 10.4 並行性 (Portus はハンドラをワーカースレッドで動かす)

- `MeetProvisioner::active`: `std::mutex` と `std::unordered_set<std::string>`。挿入できなければ 409、RAII で必ず消す。直接マウントと GLab マウントで 1 つを共有する。
- `MeetTokens::refreshes`: `userId` → `std::shared_future<std::string>` の single-flight。更新は呼び出し側の期限・中断を受け取らない (15 秒固定)。完了後に表から外す。
- Node はプロセス内の DB 操作を 1 本に直列化しているが、Meet の正しさは (a) `active` 集合、(b) S12/S15 の主キー、(c) S6 の単文消費、に依っているため、C++ の並列 DB でも同じ結果になる。S6 は Node では lock を取らないが、C++ では書きとして lock を取ってもよい (外から見える差は無い)。
- 複数プロセス (AWS) 間の更新の重複は Node と同じく防げない (Google は通常 refresh token を回さないので実害は小さい)。

### 10.5 リスクと曖昧点

| ID | 内容 | 推奨 |
|---|---|---|
| R1 | 本文 8192 超過が 413 ではなく 503 汎用文言になる (Hono の `HTTPException` を Meet の `onError` が 503 にする) | 互換のため 503 を再現。仕様として残すかは別途判断 |
| R2 | JSON 構文エラー (空本文含む) が 400 ではなく 503 | 同上 |
| R3 | `HEAD` が同一サイト検査に掛かる | Portus の HEAD の経路付けを確認し、GET として扱うなら Node と差が出る (HEAD は画面から使わないため影響は小さい) |
| R4 | `api.create` 内の `assertCurrent()` 失敗でも `uncertain` になり、管理者対応が必要になる | 現行どおり再現。改善するなら Node と同時に別 PR |
| R5 | Google 変更禁止 (S7) は `meeting_meet` だけを見て `meet_external_space` を見ない | 現行どおり。仕様上の穴として記録 |
| R6 | 代表を替えても既存スペースは旧代表のトークンで設定を続ける | 仕様どおり (最初の試行で固定) |
| R7 | WHATWG URL 正規化の完全互換は重い | 許可リストとの完全一致にだけ使うので、スキーム・ホストの小文字化、既定ポート、空パス、ドット区間、前後空白・タブ改行の除去、`\` の置換を実装し、それ以外の特殊入力は 403 側に倒す (GLab は設定どおりの URI を送るので実害なし) |
| R8 | `code.length > 4096` は UTF-16 単位 | UTF-8 を復号して UTF-16 単位で数える (ASCII なら同じ) |
| R9 | `toLowerCase()` は Unicode 対応、C++ は ASCII だけになりやすい | メールの比較に ICU 相当が無ければ ASCII 小文字化とし、非 ASCII メールで差が出ることを記録 |
| R10 | `bookingPrincipal` は本文を UTF-8 文字列 (不正バイトは置換、先頭 BOM は除去) にしてからハッシュする | booking-access 領域と同じ実装を共有する |
| R11 | 未一致の `/api/meet/*` は Node では認証後に `404 {"error":"not_found"}`、Portus の表駆動ルータでは認証前に 404 | 全体領域で JSON 404 を揃える。認証の有無による 401/404 の差は受け入れる |
| R12 | Meet API の members (M3〜M5) が `v2` で提供されているかは Google 側の状態に依る (本調査では外部に接続していない) | URL は現行どおり `https://meet.googleapis.com/v2` を使い、段階 9b の実経路確認で確かめる |
| R13 | `/status` は Google 未設定でも Cernere を呼ぶ | 現行どおり |
| R14 | C2 (更新) は C1 応答の未知キーを送り返す | 受けた JSON を保持して 3 キーだけ差し替える |
| R15 | Portus `fetch` は切断による中断ができない | 期限だけで近似。切断後も Google 呼び出しが最大 15 秒続き得るが、結果は保存してから止まる (`SPEC-AE-GLAB-MANAGED-MEET-DELEGATION-001` の「Persist its returned space identifier」と整合) |

### 10.6 置き場所の案 (`spec/domains` の境界に合わせ、src と tests を対にする)

```
cpp/src/meet/
  config.{hpp,cpp}           MeetConfig, parse_external_redirect_uris (§7.1)
  oauth_rules.{hpp,cpp}      encode/decode_mode, valid_state, return_path, require_allowed, authorization_url (§7.3〜7.8)
  oauth_service.{hpp,cpp}    begin / begin_external / complete / complete_external / bind (DB・Google・Cernere の adapter を受け取る)
  google_client.{hpp,cpp}    google_json (§4.1)
  meet_api.{hpp,cpp}         create / configure (§4.2, §7.9)
  tokens.{hpp,cpp}           MeetTokens (§7.12)
  organizers.{hpp,cpp}       S1〜S3, S8, S9, organizer_for_meeting
  space_store.{hpp,cpp}      S10〜S17
  provisioner.{hpp,cpp}      ensure_space (§7.11)
  operation.{hpp,cpp}        MeetOperation (§7.13)
  routes.{hpp,cpp}           RouteDef 表とミドルウェア (§2)
cpp/tests/meet/              §9 の各表を CTest に (Google・Cernere は差し替え可能な adapter で偽物を注入)
```

段階 7 の受入: 戻り先の完全一致 (§7.1・§7.2)、state の照合と 1 回消費 (§2.4・§2.3)、トークンを応答・ログ・DB に出さないこと (§9.1 #1、§9.2 #1) を CTest で固定する。
