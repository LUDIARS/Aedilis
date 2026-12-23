# Aedilis C++ 移行 — 領域仕様の索引と突合結果

- 親文書: [../cpp-migration.md](../cpp-migration.md) (段階表 0〜10、決定事項)
- 突合の基準: 本 worktree (`5289e15`、ローカル main と同じ) の `server/`、`contracts/`、`server/index.ts` のマウント表、Hono 4.13.5 / `@hono/node-server` 2.1.1 の実装
- 方針 (利用者の指示): **PostgreSQL のみで進める**。各仕様で案が分かれている点は、その仕様が「推奨」とした案を採る。仕様どうしで推奨が食い違う点は、親文書の決定事項 (「表に書いた経路だけを到達可能にする」等) に合う側を採る (§4 の各項目に記載)。
- 本書の位置付け: 経路表 (§2) とファイル担当表 (§3) は本書を正本とする。各領域仕様の記述と食い違う場合は §4 の指摘を先に直す。

## 1. 仕様ファイルの索引

| ファイル | 対象 | 主な段階 |
|---|---|---|
| [runtime.md](runtime.md) | 起動・env 検査、DB 起動検査、マウント表と照合順、CORS、`/api/health`、corpus マニフェスト、会議ページ (§2.6)、静的配信、notFound・既定 500、停止処理、PostgreSQL 接続層・直列キュー・トランザクション | 1・2 (会議ページは 6)・9b |
| [auth.md](auth.md) | Cernere PASETO v4.public 検証、管理者判定、`cernere_token`、Cernere project client、予約アクセス文脈 (HMAC)、`/api/me`、vendor `cernere-composite` | 3・4 |
| [reservation.md](reservation.md) | 施設マスタ (`FacilitySource`)、`/api/facilities`、`/api/reservations`、重複検知、`allow_overlap` の権威、`server/db.ts` | 4 |
| [checkin.md](checkin.md) | `/api/checkin/*`、`/api/admin/gateways`、Exif (JPEG・TIFF・HEIC)、GPS 判定、ゲートウェイトークン・attestation、レート制限、通知 | 5 |
| [meetings-core.md](meetings-core.md) | 会議ルーター本体 (`makeMeetingRouter`)、共通 middleware M1〜M5、会議の作成・閲覧・更新・確定・中止・回答、施設予約連動、設定 | 6 |
| [meetings-session.md](meetings-session.md) | スコープ付きセッション、PKCE ログイン、端末 identity、outbox・Discord 通知、Discord 回答者の引き渡し、GLab 予定への引き渡し (`glab-event`) | 6 |
| [meet.md](meet.md) | Managed Meet (`/api/meet/*`)、Google OAuth、スペース作成・設定、トークン保存 | 7 |
| [glab.md](glab.md) | GLab 委譲ゲート (`Cernere-Delegation`)、予約 8・会議 11・Managed Meet 6 の分類と実行 | 8 |
| [lib-portus.md](lib-portus.md) | Portus の現状 API と Aedilis に要る追加 (G1〜G21) | 0〜 |
| [lib-lorica.md](lib-lorica.md) | Lorica (`input_budget`、`byte_view`、`checked_add` 等) の使い方 | 1〜 |
| [lib-actio-cpp.md](lib-actio-cpp.md) | Actio C++ の PostgreSQL 接続層 (Portus へ移設するもの)、接続方針、契約 C-29 | 0・2 |

## 2. 経路表 (突合済み)

照合順は `server/index.ts` の登録順 (runtime.md §2.2)。段階は親文書の段階表による。パラメータは `:name` で書く。
GLab 委譲経路 (60〜84) は、ゲートが分類した操作だけが借用先ルーターへ進む (glab.md)。

### 2.1 明示ハンドラ (84 経路)

| # | メソッド | 完全パス | 担当仕様 (正) | 副次記載 | 段階 |
|---:|---|---|---|---|---:|
| 1 | GET | `/api/health` | runtime.md §2.4 | — | 1 |
| 2 | GET | `/.well-known/corpus-service.json` | runtime.md §2.5 | reservation.md (宣言経路) | 1 |
| 3 | GET | `/` | runtime.md §2.2 (順 16) | — | 1 |
| 4 | GET | `/meeting/:id` | runtime.md §2.6 | meetings-core.md (ページ表) | 6 |
| 5 | GET | `/meeting/:id/` | runtime.md §2.6 | meetings-core.md | 6 |
| 6 | GET | `/meetings` | runtime.md §2.6 | meetings-core.md | 6 |
| 7 | GET | `/meetings.html` | runtime.md §2.6 | meetings-core.md | 6 |
| 8 | GET | `/meetings/` | runtime.md §2.6 | meetings-core.md | 6 |
| 9 | GET | `/api/me` | auth.md | reservation.md §2.4 | 4 |
| 10 | GET | `/api/facilities` | reservation.md | — | 4 |
| 11 | GET | `/api/facilities/:id` | reservation.md | — | 4 |
| 12 | POST | `/api/facilities/:id/overlap` | reservation.md | — | 4 |
| 13 | GET | `/api/reservations/capabilities` | reservation.md | — | 4 |
| 14 | GET | `/api/reservations/public` | reservation.md | — | 4 |
| 15 | GET | `/api/reservations` | reservation.md | — | 4 |
| 16 | GET | `/api/reservations/mine` | reservation.md | — | 4 |
| 17 | POST | `/api/reservations` | reservation.md | — | 4 |
| 18 | PATCH | `/api/reservations/:id` | reservation.md | — | 4 |
| 19 | DELETE | `/api/reservations/:id` | reservation.md | — | 4 |
| 20 | POST | `/api/checkin/verify` | checkin.md (R1) | — | 5 |
| 21 | POST | `/api/checkin/gps` | checkin.md (R2) | — | 5 |
| 22 | POST | `/api/checkin/gateway-verify` | checkin.md (R3) | — | 5 |
| 23 | POST | `/api/checkin/events-summary` | checkin.md (R4) | — | 5 |
| 24 | GET | `/api/checkin/mine` | checkin.md (R5) | — | 5 |
| 25 | GET | `/api/checkin` | checkin.md (R6) | — | 5 |
| 26 | POST | `/api/admin/gateways` | checkin.md (R7) | — | 5 |
| 27 | GET | `/api/admin/gateways` | checkin.md (R8) | — | 5 |
| 28 | GET | `/api/meet/status` | meet.md | — | 7 |
| 29 | POST | `/api/meet/oauth/start` | meet.md | — | 7 |
| 30 | POST | `/api/meet/oauth/complete` | meet.md | — | 7 |
| 31 | GET | `/api/meet/oauth/callback` | meet.md | — | 7 |
| 32 | GET | `/api/meet/external/:kind/:id` | meet.md | — | 7 |
| 33 | POST | `/api/meet/external/:kind/:id` | meet.md | — | 7 |
| 34 | GET | `/api/meet/:id` | meet.md | meetings-session.md (`actorFor`) | 7 |
| 35 | POST | `/api/meet/:id` | meet.md | meetings-session.md (`actorFor`) | 7 |
| 36 | GET | `/api/meetings/config` | meetings-core.md (1) | meetings-session.md (1) | 6 |
| 37 | GET | `/api/meetings/facilities` | meetings-core.md (2) | — | 6 |
| 38 | POST | `/api/meetings/session` | meetings-session.md (2) | meetings-core.md (3) | 6 |
| 39 | POST | `/api/meetings/session/login/start` | meetings-session.md (3) | meetings-core.md (4) | 6 |
| 40 | POST | `/api/meetings/session/login/complete` | meetings-session.md (4) | meetings-core.md (5) | 6 |
| 41 | POST | `/api/meetings/session/link` | meetings-session.md (5) | meetings-core.md (6) | 6 |
| 42 | POST | `/api/meetings/session/logout` | meetings-session.md (6) | meetings-core.md (7) | 6 |
| 43 | POST | `/api/meetings/session/notifications` | meetings-session.md (7) | meetings-core.md (8) | 6 |
| 44 | GET | `/api/meetings/session/notifications` | meetings-session.md (8) | meetings-core.md (9) | 6 |
| 45 | POST | `/api/meetings/session/notifications/retry` | meetings-session.md (9) | meetings-core.md (10) | 6 |
| 46 | GET | `/api/meetings/mine` | meetings-core.md (11) | — | 6 |
| 47 | GET | `/api/meetings` | meetings-core.md (12) | — | 6 |
| 48 | POST | `/api/meetings` | meetings-core.md (13) | — | 6 |
| 49 | POST | `/api/meetings/:id/discord-handoff` | meetings-session.md (10) | meetings-core.md (14) | 6 |
| 50 | DELETE | `/api/meetings/:id/discord-session` | meetings-session.md (11) | meetings-core.md (15) | 6 |
| 51 | GET | `/api/meetings/:id` | meetings-core.md (16) | — | 6 |
| 52 | PATCH | `/api/meetings/:id` | meetings-core.md (17) | — | 6 |
| 53 | POST | `/api/meetings/:id/glab-event/finalize` | meetings-session.md (12) | meetings-core.md (18) | 6 |
| 54 | POST | `/api/meetings/:id/glab-event/cancel` | meetings-session.md (13) | meetings-core.md (19) | 6 |
| 55 | POST | `/api/meetings/:id/finalize` | meetings-core.md (20) | — | 6 |
| 56 | DELETE | `/api/meetings/:id` | meetings-core.md (21) | — | 6 |
| 57 | POST | `/api/meetings/:id/responses` | meetings-core.md (22) | — | 6 |
| 58 | PATCH | `/api/meetings/:id/responses/:responseId` | meetings-core.md (23) | — | 6 |
| 59 | DELETE | `/api/meetings/:id/responses/:responseId` | meetings-core.md (24) | — | 6 |
| 60 | GET | `/api/integrations/glab/facilities` | glab.md (R1) | reservation.md §GLab | 8 |
| 61 | GET | `/api/integrations/glab/facilities/:id` | glab.md (R2) | reservation.md | 8 |
| 62 | GET | `/api/integrations/glab/reservations/capabilities` | glab.md (R3) | reservation.md | 8 |
| 63 | GET | `/api/integrations/glab/reservations` | glab.md (R4) | reservation.md | 8 |
| 64 | GET | `/api/integrations/glab/reservations/mine` | glab.md (R5) | reservation.md | 8 |
| 65 | POST | `/api/integrations/glab/reservations` | glab.md (R6) | reservation.md | 8 |
| 66 | PATCH | `/api/integrations/glab/reservations/:id` | glab.md (R7) | reservation.md | 8 |
| 67 | DELETE | `/api/integrations/glab/reservations/:id` | glab.md (R8) | reservation.md | 8 |
| 68 | GET | `/api/integrations/glab/meetings` | glab.md (M1) | meetings-core.md | 8 |
| 69 | GET | `/api/integrations/glab/meetings/mine` | glab.md (M2) | meetings-core.md | 8 |
| 70 | POST | `/api/integrations/glab/meetings` | glab.md (M3) | meetings-core.md | 8 |
| 71 | GET | `/api/integrations/glab/meetings/:meetingId` | glab.md (M4) | meetings-core.md | 8 |
| 72 | PATCH | `/api/integrations/glab/meetings/:meetingId` | glab.md (M5) | meetings-core.md | 8 |
| 73 | DELETE | `/api/integrations/glab/meetings/:meetingId` | glab.md (M6) | meetings-core.md | 8 |
| 74 | POST | `/api/integrations/glab/meetings/:meetingId/finalize` | glab.md (M7) | meetings-core.md | 8 |
| 75 | POST | `/api/integrations/glab/meetings/:meetingId/responses` | glab.md (M8) | meetings-core.md | 8 |
| 76 | PATCH | `/api/integrations/glab/meetings/:meetingId/responses/:responseId` | glab.md (M9) | meetings-core.md | 8 |
| 77 | POST | `/api/integrations/glab/meetings/:meetingId/glab-event/finalize` | glab.md (M10) | meetings-session.md (14) | 8 |
| 78 | POST | `/api/integrations/glab/meetings/:meetingId/glab-event/cancel` | glab.md (M11) | meetings-session.md (15) | 8 |
| 79 | GET | `/api/integrations/glab/meet/status` | glab.md (G1) | meet.md | 8 |
| 80 | POST | `/api/integrations/glab/meet/oauth/start` | glab.md (G2) | meet.md | 8 |
| 81 | POST | `/api/integrations/glab/meet/oauth/complete` | glab.md (G3) | meet.md | 8 |
| 82 | GET | `/api/integrations/glab/meet/:meetingId` | glab.md (G4) | meet.md | 8 |
| 83 | POST | `/api/integrations/glab/meet/:meetingId` | glab.md (G5) | meet.md | 8 |
| 84 | POST | `/api/integrations/glab/meet/external/glab-event/:eventId` | glab.md (G6) | meet.md | 8 |

集計: 直経路 59 (1〜59。親文書の「HTTP 約 60 経路」と一致)、GLab 委譲 25 (予約 8・会議 11・Managed Meet 6)。

補足:
- 3 (`GET /`) は 静的配信 (`/*`) が先に `public/index.html` を返すため到達しない (runtime.md §2.2)。C++ でも経路表に載せるかは runtime.md の静的配信の決定に従う。
- 4〜8 の実体は `server/meetings/pages.ts` (会議領域) だが、仕様の本文は runtime.md §2.6 にある。実装の段階は親文書どおり 6。

### 2.2 横断の処理 (経路数に数えない)

| メソッド | 完全パス | 処理 | 担当仕様 | 段階 |
|---|---|---|---|---:|
| OPTIONS | `*` | CORS。**パスを問わず** `204` で終わる。`Access-Control-Allow-Methods: GET,POST,PATCH,DELETE,OPTIONS`、`Access-Control-Request-Headers` を返す (`Vary: Access-Control-Request-Headers`) | runtime.md §2.3 | 1 |
| 全 (OPTIONS 以外) | `*` | 全応答に `Access-Control-Allow-Origin: *` | runtime.md §2.3 | 1 |
| 全 | `/checkin.html`、`/checkin.js` | `Cache-Control: no-store` を付けて次へ | runtime.md §2.7 | 1 |
| 全 | `/meetings`、`/meetings/`、`/meetings.html`、`/meeting/*`、`/meetings.js`、`/meetings.css`、`/meetings-controls.css` | 会議ページのヘッダ付与 (`server/meetings/pages.ts:11`) | runtime.md §2.6 | 6 |
| 全 (OPTIONS 以外) | `/*` | 静的配信 `root: './public'` (`index.html`、`checkin.html`、`meetings.html`、`app.js`・`checkin.js`・`meetings.js` と `.map`、`style.css`、`meetings.css`、`meetings-controls.css`、`manifest.webmanifest`、`favicon.ico`、`favicon.svg`、`apple-touch-icon.png`、現行は `src/` も) | runtime.md §2.7 (公開範囲は §4 E3) | 1 |
| 全 | (一致なし) | `/api/` 始まりは `404` `{"error":"not_found"}`、他は `302` `Location: /` | runtime.md §2.8 | 1 |
| 全 | (未捕捉例外) | `500` `Internal Server Error` (`text/plain; charset=UTF-8`)。ルーター固有の `onError` があればそちらが先 | runtime.md §2.8・各領域 | 1 |
| 全 | `/api/integrations/glab/**` で未分類 | `403` `{"error":"unclassified_glab_operation"}` (例: `POST /api/integrations/glab/facilities/:id/overlap`、`GET /api/integrations/glab/reservations/public`、`GET /api/integrations/glab/meet/oauth/callback`、`GET /api/integrations/glab/meet/external/...`、`HEAD`、末尾スラッシュ) | glab.md | 8 |

ルーター内 middleware (会議 M1〜M5、Managed Meet の `bodyLimit(8192)`、チェックインのレート制限など) は各領域仕様が正本。

## 3. ファイル担当表 (正本)

`server/**` の 86 ファイルと `contracts/` の 4 ファイルは、すべてどれかの仕様の「対象ファイル」に載っている (未記載 0)。複数の仕様に載るファイルは下表の「正」を正本とし、他は参照扱いとする。

| ファイル | 正 | 副次記載 |
|---|---|---|
| `server/auth.ts` | auth.md | checkin.md (§2.0) |
| `server/booking-access/context.ts` | auth.md | reservation.md、glab.md |
| `server/booking-access/policy.ts` | auth.md | reservation.md |
| `server/booking-access/request.ts` | auth.md | reservation.md |
| `server/bootstrap.ts` | runtime.md | — |
| `server/checkin/attestation.ts` | checkin.md | — |
| `server/checkin/exif/heic.ts` | checkin.md | — |
| `server/checkin/exif/index.ts` | checkin.md | — |
| `server/checkin/exif/jpeg.ts` | checkin.md | — |
| `server/checkin/exif/tiff.ts` | checkin.md | — |
| `server/checkin/gateway-token.ts` | checkin.md | — |
| `server/checkin/geo.ts` | checkin.md | — |
| `server/checkin/gps-input.ts` | checkin.md | — |
| `server/checkin/gps-service.ts` | checkin.md | — |
| `server/checkin/location-statement.ts` | checkin.md | — |
| `server/checkin/notify.ts` | checkin.md | — |
| `server/checkin/rate-limit.ts` | checkin.md | — |
| `server/checkin/service.ts` | checkin.md | — |
| `server/contracts/meeting-login.contract.ts` | meetings-session.md | — |
| `server/contracts/meeting-operation.contract.ts` | meetings-core.md | — |
| `server/corpus.ts` | runtime.md | reservation.md |
| `server/db.ts` | reservation.md | auth.md (`user_display_cache`) |
| `server/facility/local.ts` | reservation.md | — |
| `server/facility/source.ts` | reservation.md | — |
| `server/glab/managed-meet-target.ts` | glab.md | meet.md、meetings-session.md |
| `server/glab/meeting-target.ts` | glab.md | meetings-session.md |
| `server/glab/operation-body.ts` | glab.md | — |
| `server/glab/request-gate.ts` | glab.md | — |
| `server/glab/reservation-target.ts` | glab.md | reservation.md |
| `server/index.ts` | runtime.md | reservation.md、meet.md、meetings-session.md |
| `server/lib/async-collection.ts` | runtime.md | reservation.md |
| `server/lib/cernere-project-client.ts` | auth.md | checkin.md、meet.md、meetings-session.md |
| `server/lib/contract-observer.ts` | runtime.md | — |
| `server/lib/contract-runtime.ts` | runtime.md | — |
| `server/lib/database-bootstrap.ts` | runtime.md | — |
| `server/lib/env-bootstrap.ts` | runtime.md | — |
| `server/lib/google-oauth-config.ts` | auth.md | meet.md |
| `server/meet/api.ts` | meet.md | — |
| `server/meet/config.ts` | meet.md | — |
| `server/meet/google-http.ts` | meet.md | — |
| `server/meet/oauth.ts` | meet.md | — |
| `server/meet/operation.ts` | meet.md | glab.md |
| `server/meet/organizers.ts` | meet.md | — |
| `server/meet/provision.ts` | meet.md | — |
| `server/meet/routes.ts` | meet.md | meetings-session.md |
| `server/meet/schema.ts` | meet.md | — |
| `server/meet/space-store.ts` | meet.md | — |
| `server/meet/tokens.ts` | meet.md | — |
| `server/meetings/cernere-login.ts` | meetings-session.md | meetings-core.md |
| `server/meetings/config.ts` | meetings-core.md | meetings-session.md、auth.md |
| `server/meetings/device-identity.ts` | meetings-session.md | — |
| `server/meetings/discord-handoff.ts` | meetings-session.md | — |
| `server/meetings/discord-respondent.ts` | meetings-session.md | — |
| `server/meetings/discord.ts` | meetings-session.md | — |
| `server/meetings/facilities.ts` | meetings-core.md | — |
| `server/meetings/facility-reservation.ts` | meetings-core.md | — |
| `server/meetings/glab-handoff-state.ts` | meetings-session.md | — |
| `server/meetings/glab-handoff.ts` | meetings-session.md | — |
| `server/meetings/identity.ts` | meetings-session.md | — |
| `server/meetings/operation-policy.ts` | meetings-core.md | — |
| `server/meetings/outbox.ts` | meetings-session.md | — |
| `server/meetings/pages.ts` | runtime.md (§2.6) | meetings-core.md |
| `server/meetings/participation-policy.ts` | meetings-core.md | — |
| `server/meetings/repository.ts` | meetings-core.md | — |
| `server/meetings/routes.ts` | meetings-core.md | meetings-session.md |
| `server/meetings/schema.ts` | meetings-core.md | — |
| `server/meetings/scoped-middleware.ts` | meetings-session.md | meetings-core.md (M3) |
| `server/meetings/scoped-sessions.ts` | meetings-session.md | meetings-core.md |
| `server/meetings/settings.json` | meetings-core.md | meetings-session.md (読み方は §4 E10) |
| `server/meetings/types.ts` | meetings-core.md | — |
| `server/meetings/validation.ts` | meetings-core.md | — |
| `server/persistence/database.ts` | runtime.md | — |
| `server/persistence/postgres.ts` | runtime.md | lib-actio-cpp.md、lib-portus.md (G19) |
| `server/persistence/queue.ts` | runtime.md | — |
| `server/persistence/sql-parameters.ts` | runtime.md | — |
| `server/routes/checkin.ts` | checkin.md | — |
| `server/routes/facilities.ts` | reservation.md | — |
| `server/routes/me.ts` | auth.md | reservation.md (§2.4) |
| `server/routes/reservations.ts` | reservation.md | — |
| `server/vendor/cernere-composite/LICENSE` | auth.md | — |
| `server/vendor/cernere-composite/composite.ts` | auth.md | glab.md、meetings-core.md |
| `server/vendor/cernere-composite/delegation.ts` | auth.md | glab.md |
| `server/vendor/cernere-composite/service-identity.ts` | auth.md | glab.md |
| `server/vendor/cernere-composite/service-session.ts` | auth.md | glab.md |
| `server/vendor/cernere-composite/source-lock.json` | auth.md | — |
| `server/vendor/cernere-composite/types.ts` | auth.md | glab.md |
| `contracts/startup-env.contract.ts` | runtime.md | — |
| `contracts/checkin-purpose.contract.ts` | checkin.md | — |
| `contracts/gps-checkin.contract.ts` | checkin.md | — |
| `contracts/location-purpose.contract.ts` | checkin.md | — |

`server/` 外で仕様が扱うもの: `facilities.json` (reservation.md)、`package.json`・`excubitor.catalog.yaml`・`excubitor.bootstrap.json`・`scripts/site/setup.mjs`・`lib/vestigium` (runtime.md)。

## 4. 既知の欠落・誤り

経路の欠落: 独立に数えた経路 (`server/index.ts` のマウントと各ルーターの登録) と各仕様の経路表を突き合わせた結果、**仕様に載っていない経路は無い**。パスの誤りは E1 の 1 件。マッパーの経路集合に無く独立列挙にだけある項目 (静的ファイル、GLab の未分類 403 になる複製パス、middleware 行) は、いずれも仕様本文で扱われている (§2.2)。

各仕様で 3 点以上を原文と照合した。以下に該当しなかった項目は原文と一致した。

| ID | 仕様 | 種別 | 内容 | 根拠 | 対処 |
|---|---|---|---|---|---|
| E1 | meetings-core.md (§2.1 の 5、57 行) | パス誤り | `/api/integrations/glab/managed-meet` と書いている。正しくは `/api/integrations/glab/meet` | `server/index.ts` の `GLAB_MANAGED_MEET_PREFIX`、runtime.md §2.2 順 8、glab.md §2.6 | 記述を `/api/integrations/glab/meet` に直す |
| E2 | lib-portus.md (G3、853 行の提案) と runtime.md §2.3・§10.2-2 | 仕様間の矛盾 | lib-portus は CORS preflight を「`OPTIONS` + `Access-Control-Request-Method`」のときだけ `204` で返す提案。Hono `cors` は `Access-Control-Request-Method` の有無を問わず**全ての OPTIONS** に `204` を返し、runtime.md もそう定める | `node_modules/hono/dist/middleware/cors/index.js`、runtime.md 108 行「OPTIONS はパスを問わず必ずここで終わる」 | runtime.md を正とし、lib-portus の提案を「全 OPTIONS をルート表より前に 204」に直す |
| E3 | lib-portus.md (G1、846・969 行) と runtime.md §10.4-5 (647 行) | 仕様間の矛盾 | 静的配信の公開範囲。lib-portus は「段階 1 は現行どおり `public/src/` も返す」を推奨、runtime.md は「GET/HEAD のみ、`src/` を返さない」を推奨 | 親文書 57 行「表に書いた経路だけを到達可能にする」、runtime.md 5 行「`public/src` は移植せず」 | 親文書の決定に合う runtime.md の推奨を採る (GET/HEAD のみ・`src/` を返さない・互換差として記録)。lib-portus G1 の記述を直す |
| E4 | lib-portus.md (§13 の G1〜G21) | 欠落 | 領域仕様が Portus に求める次の不足に G 番号が無い: (a) 経路の厳密一致 (`split_path` が空セグメントを捨て末尾スラッシュ・`//` を区別しない。runtime §10.2-3、meetings-core §10.3-1、glab §10.5-8、reservation G3)、(b) `Transfer-Encoding` 付き要求の `411` `length required.` (glab §10.3-11。lib-portus 本文 266・301 行には記載)、(c) `Reply` の既定 Content-Type (`application/json; charset=utf-8` / `text/plain; charset=utf-8` と Node の `application/json` / `text/plain; charset=UTF-8`。runtime §10.2-7)、(d) JSON 文字列の `\b`・`\f`・0x7F の出し方 (runtime §10.2-10(a)、reservation G7(b)。G14 は数値のみ)、(e) 未捕捉例外の `500` 本文 (`internal error.` と `Internal Server Error`。reservation G6)、(f) クエリ同名キーの先勝ち (reservation G1)、(g) `env.hpp` の未設定/空文字の区別 (runtime §10.2-12)、(h) `url.hpp` のホスト小文字化・WHATWG 正規化 (runtime §10.2-13、glab §10.3-12)、(i) WHATWG UTF-8 復号 (U+FFFD・BOM 除去)・UTF-16 単位の長さ・Latin-1→UTF-8 (reservation G10・G12、glab §10.3-13)。また runtime.md §2.2 (99 行) が引く「§10.2 の Portus 不足 3」に対応する G 番号が無い | 各仕様の §10 | lib-portus の G 表に追加し、各領域仕様から G 番号で参照する |
| E5 | reservation.md (§10.3 の G1〜G12) | 番号の衝突 | Portus 不足を独自の G1〜G12 で番号付けしており、lib-portus.md の G1〜G21 と別物 (例: reservation G3 = 厳密一致、lib-portus G3 = CORS) | reservation.md 955〜966 行、lib-portus.md 798〜818 行 | lib-portus の G 番号へ付け替える (対応: res G1→lp G10、G2→G2、G4→G9、G5→G11、G7(a)→G14、G8→G19、G9→G6、G11→G15、G3・G6・G7(b)〜(e)・G10・G12 は E4 で新設) |
| E6 | meetings-core.md (145 行) | 事実誤り | GLab 委譲経路で「session Cookie があれば 403 `認証経路を混在させないでください`」とある。委譲ゲートが `cookie` ヘッダ付きの要求を先に `401` `{"error":"scoped_delegation_required"}` で拒むため、この分岐には到達しない | `server/glab/request-gate.ts:35-36` | 「委譲経路では Cookie 付き要求はゲートで 401 `scoped_delegation_required`」に直す。`認証経路を混在させないでください` は直経路で `x-glab-booking-context` が付いた場合 (`scoped-middleware.ts:25`) だけ |
| E7 | meetings-core.md (§2.6 の 18、287 行) | 曖昧 | 「版不一致 409」と書き、文言が無い | `server/meetings/repository.ts` `requireRevision` | `409` `別の端末で変更されました。再読込してください` と明記する |
| E8 | checkin.md (§2.0、72 行) | 軽微な誤り | 「`bearer ` で始まれば 7 文字目以降を trim」。実装は `h.slice(7).trim()` で 8 文字目以降 (auth.md は正しく「8 文字目以降」) | `server/auth.ts` `extractToken` | 「8 文字目以降 (`slice(7)`)」に直す |
| E9 | meetings-core.md (643 行) と meetings-session.md (631 行、R15 927 行) | 仕様間の矛盾 | `server/meetings/settings.json` を、meetings-core は「C++ では `constexpr` 定数にする」、meetings-session は「同じファイルを起動時に読む (大きさ上限・型検査付き)」を推奨 | `server/meetings/config.ts:1` は実行時に JSON を読む (`import settings from './settings.json' with { type: 'json' }`)。`spec/setup/meeting-integrations.md` 51・77 行が `cernerePublicUrl`・`discordEnabled` の編集を案内 | 推奨と明記された meetings-session R15 を採る (起動時に読む)。meetings-core 643 行を直す |
| E10 | 複数 (runtime / meetings-core、meet / glab、auth / glab / meetings-core、ほか) | 担当の重複 | `server/meetings/pages.ts`、`server/meet/operation.ts`、`server/vendor/cernere-composite/*`、`server/index.ts`、`server/routes/me.ts`、`server/lib/cernere-project-client.ts`、`server/lib/google-oauth-config.ts`、`server/meetings/config.ts`・`settings.json`、`server/lib/async-collection.ts` が複数の仕様の対象ファイル表に載り、正本が決まっていない | 各仕様の対象ファイル表 | §3 の「正」を正本とする |
| E11 | meet.md (33 行) | 軽微な誤り | `server/index.ts` を 206 行としている。実際は 205 行 (runtime.md・reservation.md は 205) | `server/index.ts` の行数 | 205 に直す |

対処状況 (2026-12-10): E1・E6・E7・E8・E9・E11 は各仕様を修正済み。E2〜E5 は [段階 0 の決定](stage0-portus.md) で解消する (CORS・静的配信は D-3、Portus 不足は同書の P1〜P7 の表を正とする)。E10 は §3 の正本表に従う。

補足 (誤りではないが実装時に注意する点):
- 会議ページ (§2.1 の 4〜8 と §2.2 のヘッダ付与) は runtime.md に書かれているが、親文書では段階 6 (会議) に含まれる。段階 1 の受入 (runtime.md 596 行) に会議ページを含めるかは段階 1 の PR で決める。本書の段階表記は親文書に従い 6 とする。
- GLab 委譲の Managed Meet で `bodyLimit(8192)` 超過が `503` `Meet連携に失敗しました。再読込してください` になる点、JSON 構文エラーが 400 でなく 503 になる点は、meet.md R1・R2 の推奨どおり互換のため再現する。

## 5. 実装で決まったこと (段階 1〜8)

領域仕様の推奨案から選んだもの。Node との違いは [cpp/README.md](../../../cpp/README.md) の「Node との差分」を正とする。

| 項目 | 決定 | 場所 |
|---|---|---|
| DB 操作の順序 | プロセス内で受け付け順に 1 件ずつ。書き込みと、読み取りの一貫性が要る処理は `pg_advisory_xact_lock(17502, 2)` の下のトランザクション | `cpp/src/persistence/` |
| 接続プール | 4 本。取得 5 秒、1 文 10 秒、遊休 30 秒 | `cpp/src/persistence/database_limits.hpp` |
| 1 文が返す量 | 1024 行、16 MiB まで | 同上 |
| 本文の上限 | 経路ごと。超過は本文を受け取る前に断る | `cpp/src/runtime/body_limits.hpp` |
| Composite の資格情報 | 会議のログインと GLab 委譲で 1 つを共用する (glab.md §10 の未決) | `cpp/src/runtime/cernere_services.hpp` |
| 経路の一致 | 末尾の `/` や `//` を区別し、表に無いパスは処理しない | `cpp/src/runtime/service_routes.cpp` |
| `server/meetings/settings.json` | 起動時に同じファイルを読む。段階 10 で `server/` の外へ移す | `cpp/src/meetings/meeting_defaults.cpp` |

領域仕様の §10 にある「Portus に足りないもの」は、段階 0 の部品 ([stage0-portus.md](stage0-portus.md) の P1〜P7) で足した。関数名は仕様の提案と違うものがある。

| 仕様の提案 | 実際 |
|---|---|
| `parse_iso_time` | `portus::parse_iso8601_ms` (`portus/text.hpp`) |
| `js_number` (`util.hpp`) | `portus::js_number` (`portus/text.hpp`) |
| `base64_decode_lenient` を Aedilis に置く | `portus::base64_decode_lenient` (`portus/crypto.hpp`) |
| `iso_time` は書式化だけ | 同じ。範囲外の時刻は例外になる |

## 6. 切り替え前に確かめること

- HQ と AWS の `CERNERE_BASE_URL` がループバックの `http://` であること。C++ 版は https では起動しない。
- HQ と AWS のプロセスの時間帯。オフセットの無い日時はその時間帯で読む。
- AWS の DB に、起動時に検査する 21 表がそろっていること。
- `cpp/src/checkin/policy_summary.cpp` の連続記録の SQL が、実際の PostgreSQL で動くこと。
