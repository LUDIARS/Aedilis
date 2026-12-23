# C++ 移植仕様: GLab 委譲 (glab)

親文書: [Aedilis サーバーの C++ 移行](../cpp-migration.md) (`AE-CPP-BACKEND`) の段階 8「GLab 委譲 (予約・会議・Managed Meet の 3 経路)」。
対象ソース: local main `5289e15` と同一の `E:/Document/Ars/Aedilis-docs-cpp-migration-design`。
本書は TypeScript を読まない C++ 担当者が、Node 版とバイト互換の応答・更新を再現できる粒度で書く。識別子・パス・SQL・JSON キー・ステータス・エラー文字列は原文のまま引用する。

本領域は「GLab から Cernere の一回限りの委譲証明 (delegation capability) を受け取り、既存の施設・予約・会議・Managed Meet のハンドラへ、検証済みの利用者として 1 操作だけ通す」入口である。業務ハンドラ本体 (予約の重複検知、会議の版管理、Google 連携など) は各領域の仕様が持ち、本書は委譲経路で**追加・変化する**振る舞いと、委譲経路から見たハンドラの応答を固定する。

---

## 1. 対象ファイル一覧

| ファイル | 行数 | 所有ドメイン (`spec/domains/*.domain.json`) | 役割 |
|---|---:|---|---|
| `server/glab/request-gate.ts` | 69 | `glab-delegation` | 共通ゲート `glabRequestGate`。分類→資格ヘッダ検査→本文捕捉→Cernere 消費→実行 |
| `server/glab/operation-body.ts` | 55 | `glab-delegation` | `captureOperationBody` (本文の上限付き一回読み・再生) と `DelegatedBodyError` |
| `server/glab/reservation-target.ts` | 45 | `glab-delegation` | `/api/integrations/glab` 施設・予約 8 経路の分類と配線 |
| `server/glab/meeting-target.ts` | 91 | `glab-delegation` | `/api/integrations/glab/meetings` 会議 11 経路の分類と、1 トランザクション内の ACL+ハンドラ実行 |
| `server/glab/managed-meet-target.ts` | 62 | `glab-delegation` | `/api/integrations/glab/meet` Managed Meet 6 経路の分類と、要求単位の実行スコープ |
| `server/vendor/cernere-composite/delegation.ts` | 89 | なし (どのドメインの `pathPattern` にも一致しない) | `CompositeDelegations.run` (消費側) と `delegationHeadersDigest` |
| `server/vendor/cernere-composite/composite.ts` | 89 | なし | `CernereComposite` (プロジェクト資格情報の取得・Cernere への POST) |
| `server/vendor/cernere-composite/service-session.ts` | 97 | なし | `readServiceMetadata`・`isServiceOperationRisk`・`CompositeAuthorityError` |
| `server/vendor/cernere-composite/types.ts` | 34 | なし | `CompositeConfig`・`CernereUser` |
| `server/vendor/cernere-composite/service-identity.ts` | 65 | なし | 本領域からは未使用 (参照のみ) |
| `server/meet/operation.ts` | 30 | `meeting-scheduling` | `withMeetOperation`・`currentMeetOperation` (Managed Meet 委譲の要求スコープ。本領域専用の部品) |
| `test/glab-reservation-target.test.ts` | 201 | `glab-delegation` | 予約委譲の契約テスト |
| `test/glab-meeting-target.test.ts` | 193 | `glab-delegation` | 会議委譲の契約テスト |
| `test/glab-managed-meet-target.test.ts` | 174 | `glab-delegation` | Managed Meet 委譲の契約テスト |
| `test/glab-handoff.test.ts` | 67 | なし (どの test パターンにも一致しない) | GLab 引き継ぎ (`glab-event`) の不変条件。委譲経路のハンドラが使う |

`server/vendor/cernere-composite/source-lock.json` が、取り込み元 `https://github.com/LUDIARS/Cernere.git` commit `b2bc69cf2130c719fa4db3db9cdcf44f4c5f5836` の `packages/composite/src` と各ファイルの SHA-256 を固定している。C++ 版の委譲消費部品はこの版の振る舞いを写す。

関連仕様: `spec/feature/glab-reservation-delegation.md` (`SPEC-AE-GLAB-RESERVATION-DELEGATION-001`)、`spec/feature/glab-meeting-delegation.md` (`SPEC-AE-GLAB-MEETING-DELEGATION-001`)、`spec/feature/glab-managed-meet-delegation.md` (`SPEC-AE-GLAB-MANAGED-MEET-DELEGATION-001`)、`spec/feature/glab-poll-handoff.md`。

本領域を呼ぶ側: `server/index.ts` (マウントと `CernereComposite` の生成・破棄) のみ。本領域が呼ぶ側: `server/routes/facilities.ts`・`server/routes/reservations.ts`・`server/meetings/routes.ts` (と配下)・`server/meet/routes.ts` (と配下)・`server/booking-access/context.ts`・`server/meetings/identity.ts`・`server/meetings/repository.ts`・`server/persistence/database.ts`・`server/auth.ts` (`getIdentity`)。`DelegatedBodyError` は `server/meet/operation.ts` からも投げられる。

---

## 2. 経路表

### 2.1 マウントと照合順序 (`server/index.ts`)

```
app.use('*', cors({ origin: '*', allowMethods: ['GET','POST','PATCH','DELETE','OPTIONS'] }))   // 全経路の先頭
...
app.route('/api/meet', managedMeetRouter)                    // 直経路 (本領域外)
app.route('/api/meetings', meetingRouter)                    // 直経路 (本領域外)
app.route('/api/integrations/glab/meetings', makeGlabMeetingTarget(db, meetingRouter, glabComposite.delegations, ADMIN_IDS))
app.route('/api/integrations/glab/meet',     makeGlabManagedMeetTarget(db, managedMeetRouter, glabComposite.delegations, ADMIN_IDS))
app.route('/api/integrations/glab',          makeGlabReservationTarget(db, facilitySource, glabComposite.delegations, ADMIN_IDS))
app.route('/api/facilities', ...); app.route('/api/reservations', ...); app.route('/api', checkin) ...
```

- `meetingRouter` と `managedMeetRouter` は**直経路と同じインスタンス**を借用する (会議ルーターのレート制限表、Managed Meet の provisioning 所有者・active set が直経路と共有される)。
- Hono は一致した全ハンドラを登録順に合成する。`/api/integrations/glab/meetings...` には会議ゲートが最初に一致し、その配下の `router.all('*')` が必ず応答で打ち切るため、後に登録された予約ゲート (`/api/integrations/glab/*` に一致) には到達しない。`/api/integrations/glab/meet...` も同様。C++ では「最長一致の名前空間を先に評価し、名前空間内で一致しなければ 403 `unclassified_glab_operation`」と実装すれば等価。
- `'/api/integrations/glab/meetings/*'` のような末尾 `*` は接頭辞そのもの (`/api/integrations/glab/meetings`) にも一致する (テストで確認済み: 接頭辞そのものへの資格なし要求が 401 になる)。`/api/integrations/glab` そのもの・`/api/integrations/glab/meet` そのものも各ゲートに入り、分類不能で 403 になる。
- アプリ全体の `notFound` (`{"error":"not_found"}` 404) には `/api/integrations/glab` 配下の要求は到達しない (必ずいずれかのゲートか `all('*')` が応答する)。
- **OPTIONS**: 先頭の CORS ミドルウェアが常に 204 を返し、ゲートに到達しない。応答ヘッダ: `Access-Control-Allow-Origin: *`、`Access-Control-Allow-Methods: GET,POST,PATCH,DELETE,OPTIONS`、`Access-Control-Request-Headers` があればその値をカンマで分割・trim して `,` で連結した `Access-Control-Allow-Headers` と `Vary: Access-Control-Request-Headers`。`Content-Length`・`Content-Type` は消す。
- **HEAD**: Hono は GET としてルートを照合するが `c.req.method` は `HEAD` のまま。どの分類器も `HEAD` を受けないため 403 になり、本文は捨てられる (ヘッダは 403 JSON 応答のもの)。
- 全応答に `Access-Control-Allow-Origin: *` が付く。

### 2.2 共通ゲート `glabRequestGate` (全 25 経路に共通)

処理順 (この順で最初に該当したものを返す)。JSON 応答の `Content-Type` は `application/json` (charset なし)、本文は `JSON.stringify` と同じ空白なし表記。

| 順 | 条件 | 応答 |
|---|---|---|
| 0 | (前処理) `Cache-Control: private, no-store` をこの要求の応答ヘッダに設定 | — |
| 1 | 分類器 `classify(c.req.method, new URL(c.req.url).pathname)` が `null` | `403` `{"error":"unclassified_glab_operation"}` |
| 2 | 次のいずれか: (a) `authorization` ヘッダ値 (無ければ `''`) が `Cernere-Delegation ` (大文字小文字区別、空白 1 つ) で始まらない、または残り (先頭 19 文字を除いた部分) が `^[A-Za-z0-9_-]{43}$` に一致しない / (b) `x-cernere-request-id` が無い・空・長さ 128 超・`,` を含む / (c) `cookie` ヘッダが存在して空でない / (d) 分類結果の `requireBookingContext` が真で `x-glab-booking-context` が無いか空 | `401` `{"error":"scoped_delegation_required"}` |
| 3 | 本文捕捉 `captureOperationBody` が `DelegatedBodyError(status)` (§2.3) | `status` (400/408/413) `{"error":"delegated_request_ended_or_invalid"}` |
| 4 | Cernere `consume-delegation` の失敗・応答検査の失敗・`authorizeResource` 偽 (§4.1、§7.6) | `503` `{"error":"current_delegation_unconfirmed"}` |
| 5 | 消費成功後、`decision.expiresAt` を期限として記録し、直ちに `assertActive` (要求が切断済み、または期限 `<= now`) | `408` `{"error":"delegated_request_ended_or_invalid"}` |
| 6 | 認証文脈を設定: `auth = { userId: decision.user.id, role: decision.user.role, displayName: decision.user.displayName, projectKey: 'aedilis', isAdmin: ADMIN_IDS.has(decision.user.id) }` | — |
| 7 | 対象ごとの実行 (`execute`)。以後の例外の扱いは §2.4〜2.6 | — |
| 8 | 実行中・実行後に投げられ、ゲートまで伝わった `DelegatedBodyError` (対象ルーターの `onError` が先に応答化したものは除く。§2.4〜2.6) | 既に応答が確定していても**置き換えて** `status` `{"error":"delegated_request_ended_or_invalid"}`。置換時は直前の応答ヘッダ (Content-Type 以外。`Set-Cookie` は複数保持) を引き継ぐ |
| 9 | 実行開始後のそれ以外の例外 | ゲートは再送出し、対象ルーターの `onError` が処理 (§2.4〜2.6) |
| — | 終了時 | 期限記録を必ず消す (`finally`) |

ヘッダ値の取り方 (Fetch `Headers.get` と同じ): 名前は大文字小文字を区別しない。同名ヘッダが複数あれば出現順に `", "` で連結した 1 つの値。値の前後の HTTP 空白 (SP・HTAB) は除去済み。したがって `x-cernere-request-id` が 2 つあれば連結値に `,` が入り 401、`authorization` が 2 つあれば token 部が正規表現に一致せず 401。空の `Cookie:` ヘッダ (値が空文字列) は (c) に該当しない。

`auth.userId` は `decision.user.id` を**trim せずに**使う (§7.6 の `authorizeResource` は trim 後の長さだけを見る)。

### 2.3 本文捕捉 `captureOperationBody`

| 項目 | 規則 |
|---|---|
| 上限 | 分類結果の `maximumBodyBytes`。未指定なら `POST`/`PATCH` は `65536`、それ以外 (`GET`・`DELETE`) は `0`。上限が安全な整数でない・負・`65536` 超は実装誤り (`Error('Invalid route-owned body limit')`) → ゲート順 4 と同じ 503 |
| 宣言長 | `content-length` があり、`^\d+$` に一致しない、または数値が上限を超える → `413` |
| 切断 | 読み始める前に切断済み → `408` |
| 本文なし | `GET`/`HEAD` (Request に本文が無い) → 空バイト列を返す (宣言長検査は上で済んでいる) |
| 既読 | 本文が既に読まれている → `400` (通常は到達しない防御) |
| 読み取り | 15000 ms のタイマー (読み取り開始時から) と切断で読み取りを中止 → `408`。累計長が上限を超えた時点で中止 → `413` |
| 再生 | 上限 `> 0` の経路は、読んだバイト列を以後のハンドラが読む本文として置き換える (下流のパーサは同じバイト列を読む) |
| 後始末 | どの経路でもタイマー・切断監視を外し、読み取りを中止・解放する |

本文捕捉は Cernere への消費要求より**前**に完了する (上限超過は委譲証明を消費しない)。

### 2.4 施設・予約委譲 (`/api/integrations/glab`, 8 経路)

分類器 `reservationOperation(method, path)`: `relative = path.slice('/api/integrations/glab'.length)`。`path` が `'/api/integrations/glab/'` で始まらなければ `null`。

| # | メソッド | 完全パス | action | risk | 本文上限 | 署名ヘッダ (§5.1) を digest に含む | 署名ヘッダ必須 |
|---|---|---|---|---|---:|---|---|
| R1 | GET | `/api/integrations/glab/facilities` | `facility.list` | `read` | 0 | いいえ | いいえ |
| R2 | GET | `/api/integrations/glab/facilities/{id}` (`relative` が `^\/facilities\/[^/]+$`) | `facility.read` | `read` | 0 | いいえ | いいえ |
| R3 | GET | `/api/integrations/glab/reservations/capabilities` | `reservation.capabilities` | `read` | 0 | いいえ | いいえ |
| R4 | GET | `/api/integrations/glab/reservations` | `reservations.list` | `sensitive_read` | 0 | はい | いいえ |
| R5 | GET | `/api/integrations/glab/reservations/mine` | `reservations.own` | `sensitive_read` | 0 | はい | いいえ |
| R6 | POST | `/api/integrations/glab/reservations` | `reservations.create` | `important` | 65536 | はい | いいえ |
| R7 | PATCH | `/api/integrations/glab/reservations/{id}` (`relative` が `^\/reservations\/[0-9a-f-]{36}$` 大文字小文字無視) | `reservations.update` | `important` | 65536 | はい | いいえ |
| R8 | DELETE | `/api/integrations/glab/reservations/{id}` (同上) | `reservations.delete` | `important` | 0 | はい | いいえ |

上記以外 (例: `GET /reservations/{id}`、`GET /reservations/public`、`POST /facilities/{id}/overlap`、`PUT`、`HEAD`、`/meetings` を除く未知パス) は全て 403 `unclassified_glab_operation`。分類は生の (percent-decode しない) pathname に対して行う。照合後のハンドラが受け取る `:id` は percent-decode 済み。

**ミドルウェア連鎖**: 共通ゲート → (施設は `makeFacilityRouter`、予約は `makeReservationRouter`。両者に `authenticate` として `inherited` = `assertActive(c)` してから次へ、`assertActive` として同じ期限検査を注入。`requireAuth` は使わない) → ハンドラ。どちらにも一致しなければ `router.all('*')` → 403 `{"error":"unclassified_glab_operation"}`。

**ゲートの `execute`**: 既定 (`await next()` のみ)。外側のトランザクションは無い。

**応答ヘッダ**: 予約ルーターは `cache-control: private, no-store` を設定 (ゲートと同値)。施設ルーターは設定しないのでゲートの `Cache-Control: private, no-store` が残る。

**例外の扱い (重要・ルーターで異なる)**:
- 予約ルーター (`R3`〜`R8`): ルーターの `onError` が全例外を受ける。`ReservationConflict` → `409` `{"error":"reservation_conflict","code":"RESERVATION_CONFLICT"}`、`ReservationRangeError` → `400` `{"error":"bad_request","code":"startAt must precede endAt"}`、それ以外 (`inherited`/ハンドラ内 `assertActive` の 408 `DelegatedBodyError`、署名ヘッダ検証失敗、DB 失敗を含む) → `503` `{"error":"booking_access_unavailable"}`。
- 施設ルーター (`R1`・`R2`): `onError` が無く、アプリ全体の既定ハンドラが受ける → `500`、`Content-Type: text/plain; charset=UTF-8`、本文 `Internal Server Error` (サーバーログに例外を出す)。`inherited`/`syncAndView` 内の `assertActive` 失敗 (切断・期限切れ) もこれになる。

**各経路のハンドラ応答** (業務規則の詳細は施設・予約領域の仕様が持つ。ここでは委譲経路の値の出所を固定する):

| # | 成功 | 失敗 |
|---|---|---|
| R1 | `200` `{"items":[FacilityView...]}`。`FacilitySource.listFacilities()` の各施設を `facility_cache` へ同期 (各同期の直前に `assertActive`)、`allowOverlap` は cache の値。最後に `assertActive` | 上記 500 |
| R2 | `200` `{"facility":FacilityView}` (同期の直前と応答前に `assertActive`) | `404` `{"error":"facility_not_found"}`、上記 500 |
| R3 | `200` `{"groupContextVersion":1}` | 503 |
| R4 | `200` `{"items":[ReservationView...]}`。query `facility`・`from`・`to` (ISO 8601 → 分丸め)。主体 = `{ userId: auth.userId, groups: 署名ヘッダの groups (無ければ []) }`、所有者判定は `row.owner_user_id === auth.userId`。トランザクション内で一覧・可視判定・装飾の後、`assertActive` | `503` `{"error":"booking_access_unavailable"}` (署名ヘッダ不正を含む) |
| R5 | `200` `{"items":[ReservationView...]}`。所有者 = `auth.userId`。query は無視 (`?userId=another` を付けても本人分だけ)。応答前に `assertActive`。署名ヘッダは検証しない (digest には含まれる) | 503 |
| R6 | `201` `{"reservation":ReservationView}`。所有者は `auth.userId` (本文の `ownerUserId`・`isAdmin` は無視)。施設取得後・トランザクション内の書き込み直前に `assertActive` | `400` `{"error":"bad_json"}` / `403` `{"error":"invalid_booking_audience"}` / `400` `{"error":"bad_request","code":"facilityId required"}` / `400` `{"error":"bad_request","code":"startAt/endAt invalid"}` / `400` `{"error":"bad_request","code":"startAt must precede endAt"}` / `404` `{"error":"facility_not_found"}` / `409` `{"error":"reservation_conflict","code":"RESERVATION_CONFLICT"}` / 503 |
| R7 | `200` `{"reservation":ReservationView}`。本人のみ | `409` `{"error":"manage_reservation_from_meeting"}` / `404` `{"error":"not_found"}` / `403` `{"error":"forbidden","code":"owner only"}` / R6 と同じ 400・403・409 / 503 |
| R8 | `200` `{"reservation":ReservationView}` (本人) または `{"reservation":{"id":"…","state":"cancelled"}}` (本人以外の管理者。管理者判定は `auth.isAdmin` = `AEDILIS_ADMIN_IDS` に `decision.user.id` が含まれるか。本文の role は使わない)。書き込み直前に `assertActive`。署名ヘッダは検証しない | `409` `{"error":"manage_reservation_from_meeting"}` / `404` `{"error":"not_found"}` / `403` `{"error":"forbidden","code":"owner or admin only"}` / 503 |

`ReservationView` は予約行の全列 + `visibility`・`group` (`booking_audience`、無ければ `public`/`null`) + `meeting_id` + `facility_name` + `owner_display_name` の順 (施設・予約領域の仕様に従う)。

### 2.5 会議委譲 (`/api/integrations/glab/meetings`, 11 経路)

分類器 `glabMeetingOperation(method, path)`: `path` が接頭辞と等しいか `接頭辞 + '/'` で始まらなければ `null`。`relative = path.slice(接頭辞長) || '/'`。`uuid(x)` = `x` が `^[0-9a-f-]{36}$` (大文字小文字無視) に一致。全経路で `risk` は GET なら `sensitive_read`、それ以外 `important`。`booking: true`、`requireBookingContext: true`。本文上限は GET `0`、それ以外 `65536`。

| # | メソッド | 完全パス | action | owner 検査 | 対象 ID |
|---|---|---|---|---|---|
| M1 | GET | `/api/integrations/glab/meetings` (`relative === '/'`) | `meetings.list.read` | なし | — |
| M2 | GET | `/api/integrations/glab/meetings/mine` | `meetings.mine.read` | なし | — |
| M3 | POST | `/api/integrations/glab/meetings` (`relative === '/'`) | `meetings.create` | なし | — |
| M4 | GET | `/api/integrations/glab/meetings/{meetingId}` | `meetings.read` | なし | meetingId |
| M5 | PATCH | `/api/integrations/glab/meetings/{meetingId}` | `meetings.update` | あり | meetingId |
| M6 | DELETE | `/api/integrations/glab/meetings/{meetingId}` | `meetings.cancel` | あり | meetingId |
| M7 | POST | `/api/integrations/glab/meetings/{meetingId}/finalize` | `meetings.finalize` | あり | meetingId |
| M8 | POST | `/api/integrations/glab/meetings/{meetingId}/responses` | `meetings.response.create` | なし | meetingId |
| M9 | PATCH | `/api/integrations/glab/meetings/{meetingId}/responses/{responseId}` | `meetings.response.update` | なし (回答の所有を別途検査) | meetingId, responseId |
| M10 | POST | `/api/integrations/glab/meetings/{meetingId}/glab-event/finalize` | `meetings.glab-event.finalize` | あり | meetingId |
| M11 | POST | `/api/integrations/glab/meetings/{meetingId}/glab-event/cancel` | `meetings.glab-event.cancel` | あり | meetingId |

分類の分解: `relative` が `'/'` でも `'/mine'` でもないとき `parts = relative.slice(1).split('/')`、`parts[0]` が uuid でなければ `null`。`parts.length === 1` は GET/PATCH/DELETE だけ、`parts.length === 2` は `finalize`/`responses` の POST、`parts.length === 3` は `responses/{uuid}` の PATCH と `glab-event/{finalize|cancel}` の POST。それ以外は `null` → 403。除外される例: `/session`・`/session/login/*`・`/config`・`/facilities`・回答の DELETE・Discord 系・`HEAD`。

**末尾スラッシュ**: `/api/integrations/glab/meetings/` は `relative` が `'/'` になり M1/M3 に分類され、委譲証明が**消費される**。しかし Hono は strict 照合のため会議ルーターの `/` には一致せず `router.all('*')` が 403 `{"error":"unclassified_glab_operation"}` を返し、トランザクションはロールバックされる。C++ は末尾スラッシュを表に無いパスとして扱い、**消費せずに** 403 を返す (応答は同じ。`cpp/README.md` の「Node との差分」)。

**ミドルウェア連鎖** (この順):
1. 共通ゲート (§2.2)。
2. ゲートの `execute` (会議用、下記)。
3. 借用した会議ルーター (`makeMeetingRouter` のインスタンス) の連鎖。`onError` は会議ルーターのもの: `MeetingError` → `{"error":"<message>"}` + その status、`SyntaxError` → `400` `{"error":"入力形式が不正です"}`、それ以外 → `503` `{"error":"処理結果を確認できませんでした。再送前に現在の状態を確認してください"}`。
   1. `bodyLimit(131072)` (ゲートの 65536 が先に効くため実質無効)。
   2. `Cache-Control: no-store` を設定 (ゲートの値を上書き)。GET/HEAD/OPTIONS 以外では: 委譲経路は `x-glab-booking-context` があり、その検証で利用者が得られるので同一サイト検査 (403 `同じサイトから操作してください`) を通る。`content-type` を小文字化して `application/json` で始まらなければ `400` `{"error":"JSON形式で送信してください"}` (**DELETE も対象**)。レート制限: 接続元アドレス (`getConnInfo(c).remote.address`) ごとに 60000 ms 窓で 120 回を超えたら `429` `{"error":"操作が多すぎます。1分後にお試しください"}`、表のアドレス数が 10000 に達していて新しいアドレスなら `429` `{"error":"時間をおいて再度お試しください"}`。この表は直経路 `/api/meetings` と共有され、GLab からの要求は GLab サーバーの 1 アドレスに集約される。
   3. `scopedMeetings`: 委譲経路のパスは `/api/meetings` で始まらず、`x-glab-booking-context` があり、ゲートが Cookie を拒否済みなので、何もせず次へ (`meetingAuth = null`)。
   4. 経路ごとの中間処理とハンドラ (`/:id` と `/:id/*` は `requireReadable`、`/:id/glab-event/*` は署名元が `glab` であること → 違えば `403` `{"error":"GLABから操作してください"}`)。
4. 会議ルーターのどのハンドラにも一致しなければ `router.all('*')` → 403 `{"error":"unclassified_glab_operation"}`。

**会議用 `execute`** (`makeGlabMeetingTarget`):
1. `body = UTF-8 厳格復号(捕捉バイト列)`。不正 UTF-8 なら例外 → 下記「会議委譲の例外の扱い」により `503` `{"error":"current_meeting_operation_unconfirmed"}`。復号は先頭 BOM (EF BB BF) を除去する (`TextDecoder` 既定)。
2. **DB トランザクション開始** (§3.2)。以下 9 までが 1 トランザクション。
3. `groups = verifyBookingContext(x-glab-booking-context, GLAB_AEDILIS_CONTEXT_SECRET, auth.userId, c.req.method, pathname + search, body)` (§5.2)。失敗は例外。
4. `actor = registeredActor(db, auth.userId, groups)` (§3.1 Q1)。Cookie 由来の端末・Discord 本人は混ぜない。
5. `meetingId` がある経路: `requireReadable` (無い・読めない → `404` `会議が見つかりません`)、`get`、owner 経路は `requireOwner` (→ `403` `この端末・アカウントには編集権限がありません`)、`responseId` がある経路は Q5 を引き、無いか actor が所有しなければ `403` `回答を編集する権限がありません`。
6. `assertActive` (→ 408)。
7. 会議ルーターの連鎖を実行。
8. 処理済みエラーがあった (`c.error`) または応答が 2xx でない → **ロールバック**し、ハンドラが作った応答 (status・本文・ヘッダ) をそのまま返す。
9. `groups` を再検証 (期限 30 秒を過ぎていれば例外)、`assertActive` を再実行。成功ならコミット。

**会議委譲の例外の扱い** (`makeGlabMeetingTarget` の `onError`。ゲートの `execute` 内から出た例外に適用):
- `MeetingError` → `{"error":"<message>"}` + status (上記 5 の 404/403 など)。
- `DelegatedBodyError` → ゲート順 8 の 408 置換 (`{"error":"delegated_request_ended_or_invalid"}`)。
- それ以外 (署名ヘッダ不正、不正 UTF-8、コミット失敗、DB 不通) → `503` `{"error":"current_meeting_operation_unconfirmed"}`。ハンドラが成功応答を作った後に 9 で失敗した場合も、この 503 (または 408) が成功応答を置き換え、DB 変更は全てロールバックされる。

**各経路のハンドラ応答** (業務規則の詳細は会議領域の仕様。委譲経路から到達する文字列を列挙する):

| # | 成功 | 委譲経路で起こる主な失敗 (`{"error":…}` の値) |
|---|---|---|
| M1 | `200` `{"items":[view...]}` (更新日時降順 200 件のうち、所有者か明示 audience がある行で、現在の audience で読めるものを、1 件ずつ順に `view`) | 503 系 |
| M2 | `200` `{"items":[{"id","title","state","updated_at"}...]}` | 503 系 |
| M3 | `201` `{"id":"<uuid>"}`。actor に `meeting_identity` が無ければ `INSERT` (user_id = `auth.userId`、端末 Cookie は発行しない) | `400` `入力形式が不正です` (JSON 構文) / 入力検査の 400 群 (`候補は1〜100件、会場は30件以内です` 等) / `400` `施設が変更されています。施設一覧を再読込して選び直してください` / `403` `公開範囲と所属を確認してください` / `400` `ログインなしの回答は、公開範囲が「URLを知っている人」の会議だけ受け付けられます` |
| M4 | `200` view (`id,title,description,organizerName,onlineAllowed,guestResponses,slots,venues,state,selectedSlot,revision,canManage,glabHandoff,discordRespondent,responses` に audience を前置) | `404` `会議が見つかりません` |
| M5 | `200` `{"ok":true}` | `403` `この端末・アカウントには編集権限がありません` / `409` `別の端末で変更されました。再読込してください` / `409` `中止済みの会議です` / `409` `GLABの予定に引き継いだ会議です。中止はGLABの予定から行ってください` / `400` `版番号が不正です` / 入力検査の 400 群 / `403` `公開範囲と所属を確認してください` |
| M6 | `200` `{"ok":true}`。本文 `{"revision":<int>}` (本文必須、上限 65536) | M5 と同様の 403/409/400 |
| M7 | `200` `{"ok":true}`。本文 `{"slotId","revision"}` | `400` `候補を選択してください` / `409` `その会場は予定が重複しています` / 施設予約の `401` `施設の予約にはログインしてください`・`409` `施設一覧を更新して会場を選び直してください`・`400` `予約は1分以上にしてください`・`409` `その施設は既に予約されています` / 版・中止・引き継ぎの 409 |
| M8 | `201` `{"ok":true}`。本文 `{"name","comment","topic","answers","defaultOnline"?,"online"?,"meetingRevision"}` | `409` `この会議の回答受付は終了しています` / `409` `回答済みです。自分の回答を編集してください` / `409` `参加者の上限に達しました` / `401` `この会議に回答するにはCernereへのログインが必要です` (委譲経路では userId があるので通常起きない) / 入力検査の 400 群 |
| M9 | `200` `{"ok":true}`。本文に `revision` と `meetingRevision` | `403` `回答を編集する権限がありません` (execute) / `404` `回答が見つかりません` / 版の 409 |
| M10 | `200` スナップショット `{"meetingId","title","description","createdBy","slot","facilityId","reservationId"}`。既に引き継ぎ済みなら保存済みスナップショットをそのまま返す (冪等) | `409` `別の日程でGLABの予定に確定済みです` / `400` `GLABの予定へ確定する調査は公開範囲をPublicにしてください` / `409` `確定した候補が見つかりません` / `409` `施設予約が確認できません` / `409` `中止済みの会議です` |
| M11 | `200` `{"ok":true}` (中止済みでも 200) | `409` `GLABへの引き継ぎがありません` |

### 2.6 Managed Meet 委譲 (`/api/integrations/glab/meet`, 6 経路)

分類器 `glabManagedMeetOperation(method, path)`: `path` が `'/api/integrations/glab/meet/'` で始まらなければ `null`。`parts = path.slice(接頭辞長 + 1).split('/')`。全経路 `booking: true`、`requireBookingContext: true`、`risk` は GET `sensitive_read`・POST `important`、本文上限は GET `0`・POST `8192`、`owner = (method === 'POST')` (実際に効くのは `meetingId` がある経路だけ)。

| # | メソッド | 完全パス | action | 対象 |
|---|---|---|---|---|
| G1 | GET | `/api/integrations/glab/meet/status` | `meet.status.read` | — |
| G2 | POST | `/api/integrations/glab/meet/oauth/start` | `meet.oauth.start` | — |
| G3 | POST | `/api/integrations/glab/meet/oauth/complete` | `meet.oauth.complete` | — |
| G4 | GET | `/api/integrations/glab/meet/{meetingId}` (`^[0-9a-f-]{36}$` 大文字小文字無視) | `meet.read` | meetingId |
| G5 | POST | `/api/integrations/glab/meet/{meetingId}` (同上) | `meet.create` | meetingId (owner) |
| G6 | POST | `/api/integrations/glab/meet/external/glab-event/{eventId}` (`^[1-9][0-9]{0,15}$`) | `meet.external.create` | — |

除外: `GET /oauth/callback`、`GET /external/...`、未知パス、末尾スラッシュ (`parts` に空要素が入り不一致)、`HEAD`。

**ミドルウェア連鎖**:
1. 共通ゲート。
2. ゲートの `execute` (Managed Meet 用、下記)。
3. 借用した Managed Meet ルーター (`managedMeetRoutes` のインスタンス)。`onError`: `MeetingError` → `{"error":"<message>"}` + status、それ以外 → `503` `{"error":"Meet連携に失敗しました。再読込してください"}`。
   1. `bodyLimit(8192)` (ゲートと同値)。
   2. `Cache-Control: no-store`・`Referrer-Policy: no-referrer` を設定。署名ヘッダを検証し (失敗 → `403` `GLabからの依頼を確認できません`)、`glabRelay = { source: 'glab', groups }`。GET 以外で `content-type` が `application/json` で始まらなければ (**大文字小文字を区別**) `403` `同じサイトから操作してください`。
   3. 要求スコープがあるので `assertCurrent()` (下記の認可を再実行) してから次へ (`requireAuth` は使わない)。
   4. `auth.projectKey !== 'aedilis'` なら `403` `Aeへログインしてください` (委譲経路では常に `aedilis`)。
   5. ハンドラ。
4. どれにも一致しなければ `router.all('*')` → 403 `{"error":"unclassified_glab_operation"}`。

**Managed Meet 用 `execute`** (`makeGlabManagedMeetTarget`):
1. `body = UTF-8 厳格復号(捕捉バイト列)` (BOM 除去)。失敗 → `503` `{"error":"current_meet_operation_unconfirmed"}`。
2. `withMeetOperation(c, expiresAt = Date.parse(decision.expiresAt), authorize, next)`:
   - 既にこの要求にスコープがある、`expiresAt` が有限でない、`expiresAt <= now` → `408`。
   - 中止用コントローラを作り、`max(1, expiresAt - now)` ms のタイマーと要求切断で中止する。
   - `assertCurrent()` = 「中止済みか期限切れなら 408」→ `authorize()` →「中止済みか期限切れなら 408」。
   - 実行順: `assertCurrent()` → `next()` (ルーター連鎖) → `assertCurrent()`。`finally` でスコープ削除・タイマー解除・切断監視解除・コントローラ中止。
3. `authorize()` の中身 (呼ばれるたびに全て再実行): ゲートの `assertActive` (408) → `auth.userId` が最初と同じでなければ `403` `本人確認が変更されました` → `verifyBookingContext(...)` (失敗は例外) → `registeredActor(db, auth.userId, groups)` → `meetingId` があれば `requireReadable` (`404` `会議が見つかりません`)、owner (POST) なら `get`・`requireOwner` (`403` `この端末・アカウントには編集権限がありません`)・`!online_allowed || state === 'cancelled'` で `409` `オンライン参加を有効にした会議で作成できます` → `assertActive`。
4. 外側の DB トランザクションは**持たない** (Google への HTTP を跨いで保持しない)。各書き込みは個別トランザクション (§3.2)。

ハンドラ内の Google 送信・状態/トークン/organizer の書き込み・成功応答の直前にも `assertCurrent()` が呼ばれる (Managed Meet 領域)。

**例外の扱い**:
- `execute` の 1・2 の前段 (`next()` 前の `assertCurrent`) と後段 (`next()` 後の `assertCurrent`) からの例外は `makeGlabManagedMeetTarget` の `onError`: `MeetingError` → `{"error":"<message>"}` + status、`DelegatedBodyError` → ゲート順 8 の 408 置換、それ以外 → `503` `{"error":"current_meet_operation_unconfirmed"}`。後段で失敗した場合、ハンドラの成功応答は置き換えられるが、**DB 書き込み・Google 側の作成は取り消されない**。
- ルーター連鎖の中 (ミドルウェアの `assertCurrent`、ハンドラ) からの例外は Managed Meet ルーターの `onError` で応答化される (`DelegatedBodyError` もここでは `503` `Meet連携に失敗しました。再読込してください` になる)。その後に後段の `assertCurrent` が失敗すれば 408 がそれを置き換える。

**各経路のハンドラ応答** (詳細は Managed Meet 領域):

| # | 本文 | 成功 | 委譲経路で起こる主な失敗 |
|---|---|---|---|
| G1 | なし | `200` `{"configured","isAdmin","organizerConnected","isOrganizer","organizations":[{"id","name","organizerConnected","isOrganizer"}...],"googleConnected","email"}`。`isAdmin` = `auth.isAdmin`。`organizations` は署名ヘッダの groups のうち `kind === 'organization'` かつ `representative === true` のもの | Cr 連携の `503` `CrのGoogle連携情報を取得できません` |
| G2 | `{"mode":"creator"|"organizer","organizationId"?,"redirectUri":string}` | `200` `{"url":"https://accounts.google.com/o/oauth2/v2/auth?client_id=…&redirect_uri=…&response_type=code&state=…&code_challenge_method=S256&code_challenge=…&scope=…&access_type=…&prompt=…"}`。Cookie は発行しない | `400` `認可の種類を選んでください` / `400` `組織の指定が不正です` / `403` `この戻り先からのGoogle認可は許可されていません` (`redirectUri` 非文字列、または `AEDILIS_MEET_GLAB_REDIRECT_URIS` の完全一致リストに無い) / `400` `戻り先が不正です` / `503` `管理者によるGoogle API設定が必要です` / `403` `組織の代表者のみ設定できます` / `403` `管理者のみ設定できます` / `409` `代表アカウントは代表用のGoogle再認可を利用してください` |
| G3 | `{"state":string,"code":string}` | `200` `{"mode":"creator"|"organizer"}` (組織指定時は `"organizationId"` を追加) | `403` `Google認可をやり直してください` / `403` `Google認可が失効しました` (別利用者・別 source・使用済み state を含む) / `400` `Google認可がキャンセルされました` / `503` `Googleの認可応答が不正です` / `403` `確認済みのGoogleメールアドレスが必要です` / `403` `Workspace管理アカウントでMeetの作成・設定権限を許可してください` / `409` `管理アカウントでオフラインアクセスを再認可してください` / `409` `作成済みMeetに紐づくGoogleアカウントは変更できません` / `503` `Googleへの接続結果を確認できませんでした` / `503` `Googleの認可・設定を確認してください（HTTP <status>）` / `503` `Googleの応答を確認できませんでした` |
| G4 | なし | `200` `{"status":"cancelled"}` (中止済み) または provisioning の状態 | `404` `会議が見つかりません` |
| G5 | 任意の JSON オブジェクト (上限 8192) | `200` provisioning の結果 (`creatorGoogle: 'optional'`) | `403`/`404`/`409` (execute) / `409` `Meetを設定中です。少し待って再読込してください` / `409` `Meet作成結果が不明です。重複作成を防ぐため管理者の確認が必要です` / `409` `組織の代表者または管理者によるGoogle認可が必要です` / `503` `Meet作成結果を確認できません` / `503` `Meetの保存結果を確認できません` |
| G6 | `{"organizationId"?:string}` | `200` 外部予定 (`glab-event`:`{eventId}`) のスペース状態 | `403` `所属する組織を選んでください` / G5 と同じ provisioning の失敗 |

---

## 3. 永続化

本領域は**表を所有しない** (DDL・`ALTER ADD COLUMN` なし)。読む・書くのは他領域の表で、委譲経路で追加されるのは下記の参照と、会議委譲の外側トランザクションだけ。

### 3.1 本領域のコードが直接発行する SQL

プレースホルダは SQLite 形式 `?` で書かれ、PostgreSQL では `server/persistence/sql-parameters.ts` が出現順に `$1, $2, …` へ置換する (引用符・コメント内の `?` は置換しない)。

| ID | 発行元 | SQL (原文) |
|---|---|---|
| Q1 | `registeredActor` (`server/meetings/identity.ts`、会議・Managed Meet の execute) | `SELECT id, user_id, notify FROM meeting_identity WHERE user_id = ? ORDER BY created_at` (`userId` が空なら発行せず identities = []) |
| Q2 | `MeetingRepository.get` | `SELECT * FROM meeting_poll WHERE id = ?` (無ければ `MeetingError(404, '会議が見つかりません')`) |
| Q3 | `MeetingRepository.requireReadable` → Q2 + `readAudience` | `SELECT * FROM booking_audience WHERE resource_type=? AND resource_id=?` (`'meeting'`, id)。行が無ければ `{ visibility: 'public', group: null }` |
| Q4 | `MeetingRepository.requireOwner` | SQL なし (actor.identities に `row.owner_id` があるか) |
| Q5 | `makeGlabMeetingTarget` (M9) | `SELECT owner_id FROM meeting_response WHERE id=? AND meeting_id=?` (responseId, meetingId) |

`MeetingRepository` の生成時に `ensureBookingAccessSchema(db)` が呼ばれるが、PostgreSQL では何もしない (SQLite だけが `CREATE TABLE IF NOT EXISTS booking_audience …` を発行)。C++ 版は PostgreSQL のみなので発行不要。

参照のみの表 (DDL は他領域): `meeting_identity`、`meeting_poll`、`booking_audience`、`meeting_response`、`meeting_glab_handoff` (`CREATE TABLE IF NOT EXISTS meeting_glab_handoff (meeting_id TEXT PRIMARY KEY REFERENCES meeting_poll(id), snapshot_json TEXT NOT NULL)`、会議領域所有)、`reservation`、`facility_cache`、`meeting_facility_reservation`、`meet_oauth_state`、`meeting_meet` ほか。

### 3.2 トランザクション・ロック

`server/persistence/database.ts` / `postgres.ts` の PostgreSQL 経路 (C++ 版の唯一の経路):

- プロセス内で DB 操作は 1 本の直列キュー (`ConnectionQueue`) を通る。トランザクション外の単発文もトランザクションもこのキューで順番待ちし、トランザクション中は他の要求の DB 操作が全て待つ。
- 最外トランザクション: プールから接続を取り `BEGIN` → `SELECT pg_advisory_xact_lock(17502, 2)` → 作業 → `COMMIT`。例外時は `ROLLBACK` (失敗しても握りつぶす) して再送出。`BEGIN`/ロック/`COMMIT` 自体の失敗は `Error('Database operation failed')` (code `DATABASE_UNAVAILABLE` 等) に置き換える。
- トランザクション内の各文は `SAVEPOINT aedilis_statement_<n>` → 文 → `RELEASE SAVEPOINT …` (失敗時 `ROLLBACK TO SAVEPOINT …` + `RELEASE …`)。
- 入れ子の `transaction()` は `SAVEPOINT aedilis_nested_<n>` (成功で `RELEASE`、失敗で `ROLLBACK TO` + `RELEASE`)。
- トランザクション外の書き込み (`run`) は、それ自体を最外トランザクションで包む (同じ advisory lock を取る)。
- プール設定: `max: 4`、`connectionTimeoutMillis: 5000`、`idleTimeoutMillis: 30000`、`statement_timeout: 10000`、`application_name: 'aedilis'`。int8 (oid 20) は安全な整数でなければ例外。
- PostgreSQL のエラーは詳細を捨て、`23505`→`SQLITE_CONSTRAINT_UNIQUE`、`23503`→`SQLITE_CONSTRAINT_FOREIGNKEY`、`23514`→`SQLITE_CONSTRAINT_CHECK`、`23502`→`SQLITE_CONSTRAINT_NOTNULL`、その他→`DATABASE_UNAVAILABLE` の code だけを残す。

委譲経路ごとのトランザクション境界:

| 対象 | 境界 |
|---|---|
| 施設・予約 (R1〜R8) | 外側なし。各ハンドラが自分のトランザクションを持つ (R4 は一覧+装飾、R6/R7 は再検査+書き込み、R8 はハンドラ全体)。施設同期 (`upsertFacilityCache`) は単発書き込み |
| 会議 (M1〜M11) | **execute の 2〜9 が 1 つの最外トランザクション** (advisory lock を消費確認後に取得し、ハンドラ完了・事後検査まで保持)。ハンドラ内の `transaction()` は全て savepoint になる。非 2xx・事後検査失敗・切断でロールバック |
| Managed Meet (G1〜G6) | 外側なし。Google HTTP を跨いでトランザクションを保持しない |

冪等・重複: 委譲証明の一回性は Cernere 側が保証し、Aedilis は消費済みの証明を再利用せず、結果不明 (消費後の 503 等) を自動再送しない。GLab 引き継ぎ (M10) は `meeting_glab_handoff` の保存済みスナップショットを返すことで冪等 (新しい証明による再要求に同じ結果を返す)。M11 は既に中止済みでも 200。

---

## 4. 外部呼び出し

### 4.1 Cernere: 委譲証明の消費

`CernereComposite` は `server/index.ts` で起動時に 1 つ生成される (`glabComposite`)。生成時に通信はしない。

生成時検査 (失敗すると起動時例外でプロセスが落ちる): `clientId`・`clientSecret`・`projectKey` が空なら `Error('Composite project clientId, clientSecret and projectKey are required')`。`CERNERE_BASE_URL` (trim 済み) を URL として解析し、userinfo・query・fragment があるか、pathname が `/` でないか、`https:` でも「`http:` かつ hostname が `localhost`・`127.0.0.1`・`[::1]`」でもなければ `Error('Cernere authority must be an HTTPS or loopback HTTP origin')`。

**消費要求** (要求ごとに 1 回、再送なし):

| 項目 | 値 |
|---|---|
| URL | `new URL('/api/auth/service/consume-delegation', CERNERE_BASE_URL)` |
| メソッド | `POST` |
| ヘッダ | `content-type: application/json`、`authorization: Bearer <プロジェクト資格情報>` |
| 本文 | `{"delegationToken":<token>,"action":<action>,"method":<HTTP メソッド>,"path":<pathname+search>,"resource":<path と同値>,"requestId":<x-cernere-request-id>,"headersDigest":<§5.1>,"contentDigest":<§5.1>}` (この順) |
| リダイレクト | 従わない (3xx は失敗) |
| 期限 | 10000 ms、および Composite 破棄 (`dispose`) で中止 |
| 非 2xx | `CompositeAuthorityError(status)`。401 ならキャッシュ済み資格情報を捨てる (再試行はしない) |
| 2xx | 本文を JSON として解析し §7.6 で検査 |

送信前検査 (`envelope`): `action`・`path` が空、または `resource !== path` → 例外。`new URL(path, 'https://delegation.invalid')` の origin が変わる (`//` で始まる等)、`pathname + search !== path`、hash がある → 例外。いずれもゲート順 4 の 503。

**プロジェクト資格情報** (遅延取得、単一飛行):

| 項目 | 値 |
|---|---|
| URL | `new URL('/api/auth/login', CERNERE_BASE_URL)` |
| メソッド / ヘッダ | `POST`、`content-type: application/json` (authorization なし) |
| 本文 | `{"grant_type":"project_credentials","client_id":<CERNERE_PROJECT_CLIENT_ID>,"client_secret":<CERNERE_PROJECT_CLIENT_SECRET>}` |
| リダイレクト / 期限 | 従わない / 15000 ms + 破棄で中止 |
| 非 2xx | `Error('Cernere project authentication failed (<status>)')` |
| 応答検査 | `tokenType === 'project'`、`accessToken` が文字列、`expiresIn` が有限数で `> 60`、`project.key === 'aedilis'`。外れたら `Error('Invalid project credential response')` |
| キャッシュ | `expiresAt = now + (expiresIn - 60) * 1000` まで再利用。取得中の要求は同じ取得を待つ。破棄後は `Error('Composite is disposed')` |

資格情報・トークン・Cernere の応答詳細は応答本文やログに出さない (テストで `private authority detail` が 503 本文に含まれないことを固定)。

`server/meetings/routes.ts` も直経路ログイン用に**別の** `CernereComposite` を持つ (資格情報キャッシュは別)。本領域が使うのは `glabComposite` だけ。

### 4.2 委譲経路から到達する他領域の外部呼び出し (参照)

- Managed Meet (G1〜G6): Cernere project client (WS) の `get_oauth_token`・`store_oauth_token`、`https://oauth2.googleapis.com/token` (POST, form)、`https://openidconnect.googleapis.com/v1/userinfo`、`https://meet.googleapis.com/v2/...`。Google 呼び出しは 15000 ms と要求スコープの中止信号を合成し、`redirect: 'error'`。送信直前に `assertCurrent()`。共有のトークン更新は要求の中止信号を受け継がない。詳細は Managed Meet 領域。
- 施設 (R1/R2/R6/R7): `FacilitySource` (現行は JSON ファイル、外部 HTTP なし)。

### 4.3 タイマー・背景処理

| 種類 | 内容 | 開始 / 停止 |
|---|---|---|
| 本文捕捉タイマー | 15000 ms で読み取り中止 (408) | 本文読み取り開始 / 読み取り終了の `finally` |
| Managed Meet 要求スコープ | `max(1, expiresAt - now)` ms で中止 | `withMeetOperation` 開始 / `finally` |
| 背景ジョブ | なし。起動時の通信もなし | — |
| 停止処理 | `shutdown()` で `glabComposite.dispose()` (進行中の Cernere 要求を中止、資格情報を破棄) | SIGTERM / SIGINT |

---

## 5. 暗号・乱数

### 5.1 委譲の束縛 (vendored SDK `delegation.ts`)

**contentDigest**: 捕捉した本文バイト列 (GET は空) の SHA-256 を base64url (パディングなし) で表した 43 文字。

**headersDigest** (`delegationHeadersDigest(headers, additional)`):
1. `additional` が 32 個を超えたら例外。
2. 名前集合 = `["accept","accept-language","content-type","content-encoding","content-language","if-match","if-none-match","range","idempotency-key"]` ∪ `additional` (小文字化)。重複除去して UTF-16 コード単位順に整列。予約・会議・Managed Meet の `booking: true` 経路は `additional = ["x-glab-booking-context"]`、R1〜R3 は空。
   - 整列後 (booking 経路): `accept`, `accept-language`, `content-encoding`, `content-language`, `content-type`, `idempotency-key`, `if-match`, `if-none-match`, `range`, `x-glab-booking-context`。R1〜R3 は最後の 1 つを除いた 9 個。
3. 名前に `authorization`・`proxy-authorization`・`cookie`・`set-cookie` が含まれるか `x-cernere-` で始まるものがあれば例外。
4. `JSON.stringify(names.map(name => [name, headers.get(name)]))` を UTF-8 で SHA-256 し base64url (パディングなし)。値はヘッダが無ければ `null`、あれば §2.2 の結合・trim 済みの値。例: `[["accept",null],["accept-language",null],["content-encoding",null],["content-language",null],["content-type","application/json"],["idempotency-key",null],["if-match",null],["if-none-match",null],["range",null],["x-glab-booking-context","eyJ…"]]`。
   - 文字列の JSON 表記は `JSON.stringify` と同一にする: `"`→`\"`、`\`→`\\`、`\b`・`\f`・`\n`・`\r`・`\t` は短縮形、その他の 0x00〜0x1F は `\u00xx` (小文字 16 進)、0x7F 以上はそのまま。
   - Node はヘッダのバイト列を Latin-1 として文字列化してから UTF-8 で符号化する。0x80〜0xFF のバイトは 2 バイトの UTF-8 になる。
5. 対象ヘッダは捕捉後の要求ヘッダ (本文の置き換えではヘッダは変わらない)。中継で `accept`・`content-type` 等が書き換わると Cernere の照合に失敗する。

**委譲トークン形式**: `^[A-Za-z0-9_-]{43}$` (32 バイトの base64url を想定)。Aedilis は中身を解釈しない。

### 5.2 GLab 署名ヘッダ `x-glab-booking-context` (v1) の検証

`verifyBookingContext(assertion, secret, userId, method, path, body, now)` (`server/booking-access/context.ts`、booking-access 領域所有。委譲経路の execute と各ハンドラが呼ぶ):

1. `assertion` が無い (`undefined`/空) → `[]` を返す (検証しない)。
2. `userId` が空、`secret` が無い、`Buffer.byteLength(secret) < 32` (**環境変数文字列の UTF-8 バイト長**。base64 復号はしない)、`assertion.length > 32768` → `Error('Invalid booking context')`。
3. `assertion.split('.')` がちょうど 2 要素で両方空でないこと。
4. `expected = HMAC-SHA256(key = secret の UTF-8 バイト列, data = payload 文字列の UTF-8 バイト列)`。`supplied = base64url 復号(signature)` (Node の寛容な復号: 標準・URL 安全の両アルファベット、`=` と範囲外文字は無視)。長さが 32 でないか、**定数時間比較** (`timingSafeEqual`) で不一致 → 例外。
5. `value = JSON.parse(UTF-8 復号(base64url 復号(payload)))` (不正 UTF-8 は U+FFFD 置換、JSON 構文誤りは `SyntaxError`)。
6. 次を全て満たすこと: `value.version === 1`、`value.source === 'glab'`、`value.userId === userId` (委譲の `decision.user.id`)、`value.method === method` (実際の HTTP メソッド)、`value.path === pathname + search`、`value.bodyHash === hex(SHA-256(UTF-8(body)))` (小文字 16 進)、`value.expiresAt` が数値で `> now` かつ `<= now + 30000`、`value.groups` が配列で長さ `<= 200`。
7. 各 group: 真値のオブジェクト、`kind` が `organization` か `team`、`id` が空でない文字列で長さ `<= 200`、`name` が空でない文字列で長さ `<= 300` (長さは UTF-16 コード単位)、`representative` は無いか (`true` かつ `kind === 'organization'`)。出力は `{kind, id, name}` に、`representative === true` のときだけ `representative: true` を足す。

`body` の出所: 会議・Managed Meet の execute では捕捉バイト列の厳格 UTF-8 復号 (BOM 除去、不正 UTF-8 は例外)。ハンドラ内の再検証 (`bookingPrincipal`) と予約ハンドラでは `Request.text()` 相当 (BOM 除去、不正 UTF-8 は U+FFFD 置換)。GET/HEAD は常に `''`。

### 5.3 乱数

本領域は乱数を使わない (`requestId` は呼び出し側のヘッダ値)。委譲経路のハンドラは会議 ID・回答 ID・`meeting_identity.id` を `randomUUID()` (UUID v4)、OAuth の `state`・`verifier` を 32 バイト乱数の base64url で作る (他領域)。

---

## 6. 環境変数

| 変数 | 読む場所 | 既定 | 検査・扱い |
|---|---|---|---|
| `GLAB_AEDILIS_CONTEXT_SECRET` | `verifyBookingContext` 呼び出し時 (Node は要求ごとに `process.env` を読む) | なし | 起動時には検査しない。未設定・32 バイト未満のとき、署名ヘッダを検証する要求は失敗する (会議・Managed Meet は署名ヘッダ必須なので全要求 503、予約は署名ヘッダ付きの R4/R6/R7 が 503 `booking_access_unavailable`)。署名ヘッダなしの予約委譲と、署名ヘッダを検証しない R1〜R3・R5・R8 は影響なし。値は HMAC 鍵としてそのまま使う。C++ では起動時に 1 回読んで保持してよい (実行中に環境は変わらない) が、未設定で起動を止めてはいけない |
| `CERNERE_BASE_URL` | `server/index.ts` (`requireEnv`、trim) | なし (必須、C-1) | §4.1 の origin 検査に失敗すると起動時例外 |
| `CERNERE_PROJECT_CLIENT_ID` | 同上 | なし (必須、C-1) | `client_id` |
| `CERNERE_PROJECT_CLIENT_SECRET` | 同上 | なし (必須、C-1) | `client_secret`。ログ・応答に出さない |
| `AEDILIS_ADMIN_IDS` | `server/index.ts` | `''` | `,` で分割・trim・空要素除去した集合。`auth.isAdmin` (R8 の管理者取消、G1 の `isAdmin`、G2 の organizer 認可) に使う |
| `AEDILIS_MEET_GLAB_REDIRECT_URIS` (未設定時のみ旧名 `AEDILIS_MEET_EXTERNAL_REDIRECT_URIS`) | `server/meet/config.ts` (Managed Meet 領域) | `[]` | G2/G3 の戻り先の完全一致リスト。カンマ区切り・trim、`https:` か数値ループバック等の `http:` だけ、userinfo・query・fragment があれば捨てる、`URL.href` で正規化し重複除去 |

---

## 7. 純粋関数と不変条件

C++ では以下を I/O を持たない関数として `cpp/src/glab/` に置き、CTest で表駆動に固定する。

### 7.1 `classify_reservation(method, path) -> optional<Operation>`
§2.4 の表そのもの。境界:
- `GET /api/integrations/glab/facilities/` → `null` (`[^/]+` は空を許さず、`'/facilities'` とも不一致)。
- `GET /api/integrations/glab/facilities/a/b` → `null`。
- `GET /api/integrations/glab/reservations/{uuid}` → `null` (GET は分類しない)。
- `PATCH /api/integrations/glab/reservations/------------------------------------` (ハイフン 36 個) → `reservations.update` (形式上の uuid 検査は文字種と長さだけ)。
- `HEAD`・`PUT`・`OPTIONS` → `null`。

### 7.2 `classify_meeting(method, path)` / 7.3 `classify_managed_meet(method, path)`
§2.5・§2.6 の規則そのもの。返り値に `action`・`risk`・`booking`・`requireBookingContext`・`maximumBodyBytes`・`owner`・`meetingId`・`responseId` を持たせる。境界: 会議は接頭辞そのもの・末尾 `/` を一覧/作成に分類する。Managed Meet は接頭辞そのもの・末尾 `/`・`/external/glab-event/0`・`/external/glab-event/01`・17 桁以上を `null` にする。

### 7.4 `route_body_limit(method, override) -> size_t`
`override` があればそれ、無ければ POST/PATCH で 65536、それ以外 0。`override` が 0〜65536 の範囲外なら実装誤り。

### 7.5 `gate_precheck(headers, operation) -> {ok | 401}`
§2.2 順 2。`authorization` の接頭辞は大文字小文字区別で `Cernere-Delegation ` の 19 文字。

### 7.6 消費応答の検査 `validate_consume_response(value, requestId, now, route_risk) -> Decision | error`
1. `value` が null/非オブジェクト、またはキー `accessToken`・`refreshToken`・`projectToken`・`serviceToken`・`sessionToken` のいずれかを持つ → error。
2. `readServiceMetadata`: `projectKey` 文字列、`expiresAt` 文字列で日時として解析でき `> now`、`user` があり `user.id`・`user.role`・`user.displayName` が文字列、`user.email` は `null` か文字列 → 外れたら error。
3. `value.allowed === true`、`value.requestId === requestId`、`projectKey === 'aedilis'`、`value.sourceProject` が空でない文字列で `'aedilis'` と異なる、`value.risk` が `read`/`sensitive_read`/`important` のいずれかで `route_risk` と等しい → 外れたら error。
4. `lifetime(expiresAt)`: 解析でき、`> now` かつ `<= now + 30000` → 外れたら error。
5. `authorizeResource`: 要求が切断されていない、`sourceProject === 'glab'`、`projectKey === 'aedilis'`、`user.id.trim()` が空でない → 偽なら error。
error は全てゲート順 4 の 503。

### 7.7 会議委譲のコミット判定 `should_commit(handled_error, status)`
`handled_error` があるか `status` が 200〜299 でなければロールバックして応答を保持。2xx でも事後の署名再検証・期限検査に失敗すればロールバックして 503/408 で置換。

### 7.8 期限 `assert_active(aborted, deadline, now)`
`aborted || deadline 未設定 || deadline <= now` → 408。

### 不変条件
- 分類は Cernere 消費より前。分類不能・資格ヘッダ不備・本文上限超過は証明を消費しない (テストで消費回数 0 を固定)。
- 1 要求で消費は高々 1 回。消費後の失敗は自動再送しない。同じ証明の再提示は Cernere が拒否する (Aedilis は 503)。
- 利用者は Cernere の決定 (`decision.user`) からだけ決まる。本文の `ownerUserId`・`isAdmin`・role、Bearer、Cookie は使わない。管理者判定は `AEDILIS_ADMIN_IDS` だけ。
- 署名ヘッダの groups は、委譲の利用者・メソッド・完全パス・本文ハッシュ・30 秒期限が一致したときだけ採用する。委譲の封筒 (digest) が署名ヘッダを代替しない。
- 会議の ACL 確認とハンドラは同じトランザクション。Managed Meet は Google 送信を跨いでトランザクションを持たない。
- 予約 DELETE は本文 0 バイト、会議 DELETE は 65536 バイトまで (版番号を本文で受けるため)。

---

## 8. Augur 契約

`augur.contracts.json` (C-1〜C-6)、`contracts/`、`server/contracts/` に本領域 (`server/glab/**`、vendored SDK) を対象とする契約は**無い**。関係するものは次のとおり。

| ID | 基準 (原文) | 本領域との関係 |
|---|---|---|
| C-1 | `C-1 assertRequiredEnv(env): 必須4変数が非空なら成功し、不足時は変数名のみのエラーで停止する。管理者IDは任意` | 委譲消費に使う `CERNERE_BASE_URL`・`CERNERE_PROJECT_CLIENT_ID`・`CERNERE_PROJECT_CLIENT_SECRET` の存在を保証する。`GLAB_AEDILIS_CONTEXT_SECRET` は必須 4 変数に含まれない |
| C-5 | `C-5 MeetingSessions.completeLogin(nonce,code,verifier): PKCEを一度交換し原期限内の自前sessionをbindする` | 直経路の会議ログイン。委譲経路は使わない (Cookie を拒否し `scopedMeetings` を素通りする) |
| C-6 | `C-6 MeetingSessions.run(id,operation,risk,authorize,execute): オンライン許可消費後に現在sessionと対象ACLを確認し一度だけ操作する` | 直経路の同型の規則。委譲経路は同じ考え方を `CompositeDelegations.run` + 会議 execute で実現しているが、契約としては観測されていない |

C++ 移行で追加を推奨する観測 (任意、本書の決定ではない): 「C-x `glabRequestGate`: 分類不能・資格ヘッダ不備・本文上限超過の要求で consume-delegation を呼ばない」「C-x 会議委譲: 非 2xx・事後検査失敗で DB 変更を残さない」。

---

## 9. 既存テストが固定している振る舞い

テストは本物の vendored SDK (`CompositeDelegations`) を発行側 (`projectKey 'glab'`) と消費側 (`'aedilis'`) に使い、Cernere の応答だけを関数で差し替える。消費側の差し替えは「発行時の封筒 (`action`・`method`・`path`・`resource`・`requestId`・`headersDigest`・`contentDigest`) と一致し、未使用の token なら一度だけ許可」を模す。CTest でも同じ擬似 Cernere を HTTP サーバーとして立て、同じ入力で再現する。署名ヘッダはテスト内で HMAC を作る。

### 9.1 `test/glab-reservation-target.test.ts` (アプリは予約委譲だけをマウント)

| テスト | 入力 → 期待 |
|---|---|
| admits only eight existing route shapes and rejects legacy credentials before consuming | 資格なし GET `/reservations/public`・`/meetings`・`/facilities/room/overlap`・`/reservations/00000000-0000-0000-0000-000000000000` → 各 403。GET `/facilities` に `authorization: Bearer old-global` → 401 (テストは 401/403 を許容)、`cookie: cernere_token=old` → 401、`HEAD` → 403。ここまで消費 0。正しい証明で `facility.list` → 200、`cache-control: private, no-store`、消費 1。`/facilities/room` (`facility.read`) → 200。`/reservations/capabilities` → 本文 `{"groupContextVersion":1}`、消費累計 3 |
| checks current audience and signed groups without making private bookings group-readable | 本人 private・他人 private・他人 internal (`team`/`one-team`) を用意。署名 groups `[{"kind":"team","id":"one-team","name":"One team"}]` で `reservations.list` → 200、本人 private と internal を含み他人 private を含まない。internal を private に変えて再要求 → その行を含まない |
| keeps mutation ownership and local admin decisions, and consumes each proof once | 他人の予約を一般利用者が `reservations.delete` → 403 (`{"error":"forbidden","code":"owner or admin only"}`)、状態は `confirmed` のまま。同じ要求を再送 → 503。`AEDILIS_ADMIN_IDS` 相当に利用者を足して新しい証明 → 200、本文 `{"reservation":{"id":"<id>","state":"cancelled"}}` |
| creates and updates only the verified owner while preserving booking policies and conflict protection | `reservations.create` 本文 `{"facilityId":"room","startAt":"2028-01-01T10:00:00Z","endAt":"2028-01-01T11:00:00Z","ownerUserId":"spoofed","isAdmin":true,"visibility":"internal","group":{…}}` → 201、`owner_user_id` は `subject`、`visibility` は `internal`。`reservations.update` 本文 `{"purpose":"Revised","visibility":"private","group":null}` → 200、DB の purpose が `Revised`。同じ作成本文を再度 → 409 `{"error":"reservation_conflict","code":"RESERVATION_CONFLICT"}`。`/reservations/mine?userId=another` (`reservations.own`) → items の id が作成した 1 件だけ |
| binds semantic headers and exact body, and rejects an unavailable or different source authority | 発行後に `x-glab-booking-context` を外す → 503。発行時と本文が 1 空白違う → 503。Cernere が例外 → 503 かつ本文に `private authority detail` を含まない。`sourceProject` が `another-service` → 503。予約は 1 件も作られない |
| cannot write after facility lookup disconnects and bounds input before authority consumption | 施設取得中に切断 → 408 か 503 (実装では 503 `booking_access_unavailable`)、予約は作られない。本文 65537 バイト → 413、消費回数は増えない |
| a delegated envelope cannot replace the independently verified booking group signature | 証明発行後に Aedilis 側の鍵を別の値に変える → `reservations.list` は 503、本文に `internal-purpose` を含まない、消費 1 |

注意: このテストの `/meetings` が 403 なのは予約委譲だけをマウントしているため。本番のマウント表では `/api/integrations/glab/meetings` は会議委譲が受け、資格なしなら 401 `scoped_delegation_required`。C++ の CTest は本番のルート表で両方を確認する。

### 9.2 `test/glab-meeting-target.test.ts` (会議ルーターを薄い包みで挟んでマウント、接続元アドレスは `127.0.0.1` 固定)

| テスト | 入力 → 期待 |
|---|---|
| rejects old/session/guest/unknown routes and missing group context without consuming | 資格なしの `POST /session`・`POST /session/login/complete`・`GET /config`・`GET /facilities`・`HEAD` (接頭辞そのもの)・`POST /not-an-id/finalize` → 各 403。正しい証明から署名ヘッダだけ外す → 401。`authorization: Bearer old` + `cookie: cernere_token=old` → 401。消費 0 |
| reads only the current audience and keeps owner-only mutation independent of a readable public row | `owner` の private、`other` の private と public を用意。一覧 → 200、本人 private と他人 public を含み他人 private を含まない。他人 private の GET → 404。他人 public への PATCH (正しい版) → 403、版は 1 のまま。public を private に変えて GET → 404 |
| creates only the verified actor and accepts the revision body on DELETE with one-use consumption | 作成本文 (整形済み JSON、`ownerUserId: 'another'` 付き) → 201、所有 identity の `user_id` は `owner`。PATCH (title `Revised`) → 200。DELETE 本文 `{"revision":<現在>}` → 200、状態 `cancelled`。同じ DELETE を再送 → 503 |
| keeps GLAB handoff idempotency and requires the current owner for export/cancel | public の会議で `POST /{id}/finalize` `{"slotId":"slot","revision":1}` → 200。`glab-event/finalize` → 200 スナップショット、再要求 → 同一 JSON。別利用者 → 403。所有者で `glab-event/cancel` 本文 `{}` → 200、状態 `cancelled` |
| edits only the currently verified respondent while preserving meeting revisions | 回答者が `POST /{id}/responses` → 201。別利用者が `PATCH /{id}/responses/{rid}` → 403。回答者が同じ PATCH → 200、DB の name 更新 |
| rolls back handler writes when the request ends before commit and never runs with unknown authority | ハンドラ完了直後に切断 → 408、`meeting_poll`・`meeting_identity` とも 0 件。Cernere 例外 → 503、本文に `private authority` を含まない、0 件 |
| bounds DELETE input before authority and binds the exact revision bytes | DELETE 本文を発行時と 1 空白変える → 503。本文 65537 バイト → 413、消費回数不変、状態 `open` |
| preserves handled validation errors and rolls back their request transaction | 作成本文 `{` → 400 (`入力形式が不正です`)、`meeting_identity`・`meeting_poll` とも 0 件 |

### 9.3 `test/glab-managed-meet-target.test.ts` (直経路 `/api/meet` と委譲経路を同じインスタンスでマウント)

| テスト | 入力 → 期待 |
|---|---|
| refuses unknown methods/routes, old credentials and missing signed context before consumption | 資格なし GET `/oauth/callback`・`/external/glab-event/1`・`/unknown` → 各 403。`glabManagedMeetOperation('HEAD', …/status)` は `null`。`Bearer old` + Cookie で `/status` → 401。正しい証明から署名ヘッダを外す → 401。消費 0、Cr 呼び出し 0 |
| uses one consumed proof for status and never turns scoped identity into a direct reusable login | `/status` → 200、`email` は `owner@fixture.invalid`、消費 1。同じ要求の再送 → 503。同じヘッダ (署名ヘッダなし) で直経路 `/api/meet/status` → 401 (`Cernere-Delegation` は Bearer として扱われない) |
| requires current meeting audience and owner independently of a readable public row | 本人 private の GET → 200、他人 private の GET → 404、他人 public への POST `{}` → 403。Cr 呼び出し 0 |
| keeps external OAuth state bound to the same user and exact allowlisted source without exposing direct callbacks | `oauth/start` `{"mode":"creator","redirectUri":"https://glab.fixture.invalid/api/x/facility/meet/oauth/callback"}` → 200、`set-cookie` なし、URL の `redirect_uri` が一致、`code_challenge_method=S256`。別利用者が `oauth/complete` → 403、トークン保存なし。`mode: organizer` (非管理者) → 403 |
| fails closed on authority errors, wrong source or changed body before any Google/account access | Cernere 例外 → 503。`sourceProject` が `other` → 503。発行時 `{}` で送信 `{"mode":"creator"}` → 503。Cr・トークン保存とも 0 |
| completes a same-user external state once using the existing Google exchange and never returns credentials | (Google を差し替え) `oauth/start` → `oauth/complete` → 200 `{"mode":"creator"}`、トークン保存 1 回、Google 呼び出し 2 回 (token・userinfo、いずれも `redirect: 'error'`)。同じ state で新しい証明 → 403、呼び出し回数不変 |

### 9.4 `test/glab-handoff.test.ts` (隣接。直経路と `finalizeForGlab` を直接呼ぶ)

- 直経路 `/api/meetings/{id}/glab-event/finalize`・`/cancel` を署名ヘッダなしで POST → 403 (`GLABから操作してください`)。
- private の会議で `finalizeForGlab` → `Public` を含むエラー、状態 `open` のまま。public にして同時に 2 回 → 同一結果、`reservation` 1 件。引き継ぎ後の `update`・`cancel` (GLab 以外) → `GLAB` を含むエラー。別スロット → `別の日程`。他人 → `権限`。GLab 経由の中止後 → `中止`、予約の状態は `cancelled`。

---

## 10. C++ 移植メモ

### 10.1 配置案 (SRP・ファイル分割)

| C++ | 内容 |
|---|---|
| `cpp/src/glab/operation_classifier.{hpp,cpp}` | §7.1〜7.4 の分類器 (純粋) |
| `cpp/src/glab/request_gate.{hpp,cpp}` | §2.2 の順序制御、期限記録、408 置換 |
| `cpp/src/glab/operation_body.{hpp,cpp}` | §2.3 (Portus が本文を読み終えた後の上限・既読検査と、事前の宣言長検査) |
| `cpp/src/glab/reservation_target.{hpp,cpp}` / `meeting_target` / `managed_meet_target` | 各対象の配線、execute、`onError` 相当の応答化 |
| `cpp/src/cernere/composite_delegation.{hpp,cpp}` | `consume-delegation` の封筒・digest・応答検査 (§5.1, §7.6) |
| `cpp/src/cernere/composite_credential.{hpp,cpp}` | プロジェクト資格情報の単一飛行キャッシュ (§4.1) |
| `cpp/tests/glab/*` | §9 の再現、§7 の表駆動、擬似 Cernere |

`spec/domains/glab-delegation.domain.json` の `membership` に `cpp/src/glab/`・`cpp/tests/glab/` を、vendored SDK の C++ 版 (`cpp/src/cernere/composite_*`) をいずれかのドメイン (推奨: `glab-delegation`) に追加する。現状 `server/vendor/cernere-composite/**` と `test/glab-handoff.test.ts` はどのドメインにも属していない。

**推奨 (要決定)**: 設計確定文書の「前提部品」表に Composite 委譲の消費部品が無い。消費側は現在 Aedilis だけなので、まず Aedilis の `cpp/src/cernere/` に置き、2 つ目の利用者が出たら Portus の共通認証部品 (PASETO と同じ置き場) へ移す。挙動は `source-lock.json` の commit `b2bc69cf` に固定し、Cernere 側 SDK の更新時は追従を別 PR にする。

### 10.2 使う Portus / Lorica

- Portus: `HttpServer`・`RouteDef`・`Reply`・`Middleware` (`http.hpp`)、`fetch` (`net.hpp`、リダイレクト非追従・合計期限)、`sha256`・`hmac_sha256`・`base64url_encode`・`base64_decode`・`hex` (`crypto.hpp`)、`Json` (挿入順保持) (`json.hpp`)、`now_ms`・`utf8_valid` (`util.hpp`)、PostgreSQL 接続層 (Actio から移設予定のもの。`BEGIN` + `pg_advisory_xact_lock(17502, 2)`・savepoint・期限)。
- Lorica: 要求ごとの `input_budget` (本文バイト、署名ヘッダ、JSON 要素数・深さ)、本文と署名ヘッダを `byte_view` で表す、長さ計算は `checked_add`、上限 (`65536`・`8192`・`15000`・`30000`・`32768`・`200`・`300`・`128`・`43`) は `constexpr` か `lorica::sealed_value`。

### 10.3 Portus の不足 (具体)

1. `portus/crypto.hpp`: 定数時間比較が無い → `bool constant_time_equal(std::string_view a, std::string_view b)` (OpenSSL `CRYPTO_memcmp`、長さ不一致は false) を追加 (署名ヘッダの HMAC 比較に必須)。
2. `portus/crypto.hpp`: `base64_decode` は不正文字で false (厳格)。Node の `Buffer.from(x, 'base64url')` は範囲外文字・`=` を無視して復号する。GLab は正規の base64url しか送らないため実害は小さいが、バイト互換を取るなら `base64_decode_lenient` (Node 互換) を追加する。
3. `portus/util.hpp`: 日時の解析が無い (`iso_time` は整形だけ) → `std::optional<std::int64_t> parse_iso_time(std::string_view)` を追加。消費応答と資格情報の `expiresAt` の検査に必要。
4. `portus/http_message.hpp`: `Headers::get` は最初の 1 つだけ → Fetch 互換の結合値 `std::optional<std::string> Headers::combined(std::string_view lower_name)` (`", "` 連結・前後空白除去) を追加。headersDigest と `authorization`・`x-cernere-request-id` の重複検出に必要。
5. `portus/http.hpp` `Router`: ワイルドカード・接頭辞の経路が無く、不一致はミドルウェアより前に `text("not found.", 404)` になる → 末尾の残り全部に一致する変数 (例 `{rest:*}`) か接頭辞ルートを追加。無いと `/api/integrations/glab/...` の未知経路で 403 `{"error":"unclassified_glab_operation"}` を返せない。
6. `portus/http.hpp` `HttpServerOptions`: 本文上限は全体 1 つ (`max_body_bytes`、超過は `payload too large.` の text 413)、読み取り期限も全体 1 つ (`request_timeout_ms` 30000) → ヘッダ受信直後に経路ごとの判断を返せるフック (例 `std::function<std::optional<Reply>(const RequestHead&)> admit_body`) を追加し、宣言長超過を JSON 413 `{"error":"delegated_request_ended_or_invalid"}` で返す。経路ごとの本文読み取り期限 (15000 ms → JSON 408) も同じフックで扱えるようにする。
7. `portus/http.hpp` `RequestContext`: 要求の切断を知る手段が無い (処理中は読み取りを止めている) → `bool client_gone() const` 相当 (処理中のソケットの EOF/RST を監視) を追加。`assertActive` と Managed Meet の中止に必要。
8. `portus/net.hpp` `FetchRequest`: 送信中の要求を外から中止する手段が無い → 中止トークン (共有フラグ + ループ起床) を追加。Composite の `dispose` と Managed Meet の要求スコープ中止に必要。
9. `portus/json.hpp` / `src/core/json.cpp`: `json_quote` は 0x08・0x0C を `\u0008`・`\u000c`、0x7F を `\u007f` にし、`JSON.stringify` (`\b`・`\f`・0x7F はそのまま) と異なる。非整数は `%.17g` で JS の最短表記と異なる → headersDigest と封筒の生成に使う文字列化は `JSON.stringify` 互換にする (専用関数を足すか `json_quote` を直す)。
10. `HttpServer` の例外時応答は `text("internal error.", 500)`。施設委譲 (R1/R2) の失敗は Hono 既定の `500` `text/plain; charset=UTF-8` `Internal Server Error` なので、施設委譲は例外を自分で捕まえてこの応答を作る。
11. `HttpServer` は `Transfer-Encoding` 付き要求を 411 で拒否する。Node は chunked を受ける。GLab (undici) は文字列本文に `Content-Length` を付けるので実害は小さいが差異として記録する。
12. `portus/url.hpp`: WHATWG URL の正規化 (ドット区間の除去、`\` → `/`、パス・クエリの percent-encode 集合) が無い。Node は正規化後の `pathname + search` を分類・digest・署名照合に使う。GLab は正規化済みの URL しか送らないため、要求ターゲットが正規形でないときは正規化するか、正規形との差を 400 で拒否するかを決める (後者は Node と異なる)。
13. Latin-1 → UTF-8 変換 (ヘッダ値を digest・HMAC・JSON に入れる前)、UTF-16 コード単位での長さ (`groups` の `id`≤200・`name`≤300)、BOM 除去付き厳格 UTF-8 復号の小関数 (`util.hpp` に追加するか Aedilis 内に置く)。

### 10.4 外部入力の境界 (Lorica を通す箇所)

| 入力 | 上限・検査 |
|---|---|
| 要求本文 | 経路の上限 (0 / 8192 / 65536) を `input_budget` の bytes にし、宣言長で事前判定、読み取り後に再判定。`byte_view` で保持 |
| `authorization` | 19 + 43 文字の固定形 |
| `x-cernere-request-id` | 1〜128 文字、`,` なし (Latin-1 → UTF-8 で封筒へ) |
| `x-glab-booking-context` | 32768 文字以下、`.` で 2 分割、base64url 復号後のバイト数を budget に計上、JSON は深さと要素数 (groups ≤ 200) を budget で制限 |
| Cernere の応答 (consume / login) | `FetchRequest::max_response_bytes` を小さく (例 64 KiB)、JSON 深さを制限 |
| 要求パス | 分類器は文字列比較と固定形の正規表現だけ (確保を伴う分解は `parts` の上限 3 で打ち切る) |

### 10.5 リスク・曖昧点

1. **同じ切断・期限切れでもルーターで応答が違う**: 施設委譲は 500 text、予約委譲は 503 `booking_access_unavailable`、会議・Managed Meet は 408。統一すると互換が壊れるので現行どおり再現し、CTest で固定する。
2. **会議委譲のレート制限が GLab 全体で共有**: GLab サーバーの 1 アドレスに対し 1 分 120 回 (GET 以外)、直経路とも共有。意図かは不明だが互換のため再現する。C++ の接続元アドレス表記 (`::ffff:` 付きか) は鍵にしか使わないので不問。
3. **会議の `Content-Type` 検査は小文字化してから、Managed Meet は大文字小文字区別**。そのまま再現する。
4. **Managed Meet の後段失敗は副作用を戻さない**: Google 作成・トークン保存の後で期限切れ・権限変更になると 408/404/403 が成功応答を置き換える。provisioning 側が結果不明の状態を保存して重複作成を防ぐ (Managed Meet 領域)。
5. **会議委譲のトランザクションが DB を占有**: Node はプロセス内直列キュー + advisory lock なので、会議委譲のハンドラ実行中は他の全 DB 操作が待つ。C++ のプール + ワーカースレッドでは、少なくとも書き込みは advisory lock (17502, 2) で直列化されるが、読み取りの待ち方が変わる。可視の結果は同じだが待ち時間が変わる。
6. **`Date.parse` の寛容さ**: Node は ISO 8601 以外の書式も受ける。Cernere は `toISOString()` 形式を返す前提で、C++ は ISO 8601 拡張形式 (`Z` または `±HH:MM`) に限定してよいかを確認する (受けない書式は 503 になる)。
7. **JSON の深さ**: Node の `JSON.parse` に深さ上限は実質なく、C++ (`Json::parse` 既定 64) で深い入れ子を拒否すると、Node では入力検査の別メッセージになる入力が `入力形式が不正です` (会議) や `bad_json` (予約) になる。業務上の深さは 4 以下なので影響は小さいが差異として記録する。
8. **末尾スラッシュの会議委譲**は証明を消費した後に 403。C++ のルーターが末尾 `/` を寛容に照合すると M1/M3 が成功してしまうので、strict 照合にする。
9. **資格情報キャッシュの数**: Node は会議ログイン用と委譲用に `CernereComposite` を 2 つ持ち、それぞれ `/api/auth/login` を呼ぶ。C++ で 1 つに統合すると Cernere 側から見たログイン回数が変わる (利用者からは見えない)。統合するなら Cernere 側の監査の想定を確認する。
10. **ヘッダ書き換え**: 前段 (Cloudflare Tunnel 等) が `accept`・`accept-language`・`content-type`・`content-encoding` 等を書き換えると digest が合わず 503 になる。Node と C++ で同じだが、C++ サーバーが要求ヘッダを足したり正規化したりしないことを確認する。
11. **未確認の外部仕様**: Cernere 側の `consume-delegation` の一回性・期限 (≤ 30 秒)・`risk` 照合の実装はこのリポジトリに無い。C++ 版の受入では擬似 Cernere のほか、実 Cernere に対する照合を人間の許可した範囲で行う。
12. **秘密の扱い**: `GLAB_AEDILIS_CONTEXT_SECRET`・`CERNERE_PROJECT_CLIENT_SECRET`・プロジェクト資格情報・委譲トークンを診断・ログ・応答に出さない。Portus の構造化ログにヘッダや本文を載せない。
