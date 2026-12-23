# Portus C++ の API 面と Aedilis 移植に対する不足

要件 `AE-CPP-BACKEND` の調査資料 (2026-12-10)。親文書は [Aedilis サーバーの C++ 移行](../cpp-migration.md)。

- 出典: Portus `main` (`a3cf04637f5d0f5cb96d41ae541ef5d468af7fae`) の `cpp/` (`README.md`、`CMakeLists.txt`、`include/portus/*.hpp`、`src/`、`tests/`、`examples/hello_server.cpp`)、`spec/feature/shared-http-websocket.md`、`spec/feature/msvc-hardening.md`、`docs/db-port.md`、`docs/cpp-review.md`
- 取り込み例: Actio の `cpp/CMakeLists.txt`、`cpp/include/actio/postgres.hpp`、`cpp/src/db/postgres_*`
- 突合した Aedilis: 本 worktree (`5289e15`) の `server/`、`public/src/`、`package.json`、`lib/vestigium` (本体 checkout 側)
- 読み取りだけで作成した。ビルド・テスト・サーバー起動は行っていない

## 1. 全体像

Portus C++ は静的ライブラリ `libportus` (CMake ターゲット `portus` / 別名 `portus::portus`、名前空間 `portus`)。

| 層 | スレッド | 中身 |
|---|---|---|
| イベントループ (1 本、`poll` / `WSAPoll`) | ループスレッド | 接続の受け入れ・読み書き、HTTP の解析とルーティング、WebSocket フレーム、タイマー |
| ワーカー (`HttpServerOptions::worker_threads`、既定 4) | ワーカースレッド | ミドルウェアとハンドラ、ボディの結合 (`merge_body`)。ブロックしてよい |
| ログ書き込み (`AsyncSink`、1 本) | 専用スレッド | 出力先への書き込み |

- 接続の状態はループスレッドだけが触る。他スレッドからは `EventLoop::post` / `dispatch` で渡す (Portus `CLAUDE.md`)
- ハンドラは同期関数。`fetch` などは完了まで戻らない呼び出しで、ワーカーから呼ぶ (イベントループからは呼ばない)
- 非同期 I/O の Promise に当たるものは無い。複数の外部呼び出しを並べる (Node の `Promise.all`) 場合は、呼び出し側が `ThreadPool` に分けて合流させる

ヘッダ一覧と Aedilis での要否:

| ヘッダ | 中身 | Aedilis |
|---|---|---|
| `portus/http.hpp` | `Reply`、`RouteDef`、`RequestContext`、`Router`、`HttpServerOptions`、`HttpServer` | 使う |
| `portus/http_message.hpp` | `Headers`、`RequestHead`、ヘッダ部の解析、`status_text` | 使う |
| `portus/http_websocket.hpp` | HTTP と同じ待ち受けでの WebSocket 切り替え | 使わない (Node 版に WebSocket サーバーは無い) |
| `portus/ws.hpp` | WebSocket サーバー / クライアント | クライアントを使いたいが不足あり (§5.2) |
| `portus/net.hpp` | `fetch` / `fetch_json` | 使う |
| `portus/json.hpp` | `Json` | 使う |
| `portus/crypto.hpp` | OpenSSL の薄い包み | 使う。Ed25519 等が不足 (§7) |
| `portus/log.hpp` | 構造化ロガー | 使う。Vestigium 形式が不足 (§8) |
| `portus/id.hpp` | `uuidv4` | 使う |
| `portus/env.hpp` | `get_env` など | `get_env` だけ使う |
| `portus/util.hpp` `portus/url.hpp` | 文字列処理、`parse_url` | 使う |
| `portus/event_loop.hpp` `portus/thread_pool.hpp` | ループ、ワーカー | 使う |
| `portus/tcp_conn.hpp` `portus/socket.hpp` | 非ブロッキング接続、ソケットの包み | 直接は使わない |
| `portus/db.hpp` `portus/keyset.hpp` | ドライバ非依存の DB 契約、keyset ページング | 使う。PostgreSQL 実装は Actio から移設予定 |
| `portus/push.hpp` `portus/aws.hpp` `portus/redis.hpp` `portus/mqtt.hpp` `portus/ai.hpp` `portus/file_follow.hpp` | Web Push、S3、Redis、MQTT、AI API、ファイル追従 | 使わない |

## 2. ビルドと取り込み

### 2.1 Portus 側の CMake (`cpp/CMakeLists.txt`)

| 項目 | 値 |
|---|---|
| 最低 CMake | `cmake_minimum_required(VERSION 3.24)`、`project(portus VERSION 0.1.0 LANGUAGES CXX)` |
| 言語規格 | ディレクトリ既定は `CMAKE_CXX_STANDARD 17` (拡張なし)。`portus` ターゲットは `target_compile_features(portus PRIVATE cxx_std_23)` で C++23 としてビルドする。公開ヘッダは C++17 で読める書き方 |
| オプション | `PORTUS_BUILD_TESTS` (既定 `ON`)、`PORTUS_BUILD_EXAMPLES` (既定 `ON`) |
| 依存の探索 | `find_package(Lorica 0.1 CONFIG REQUIRED)`、`find_package(OpenSSL 3.0 REQUIRED)`、`find_package(Threads REQUIRED)`。ビルド時の取得 (`FetchContent`・サブモジュール・vcpkg マニフェスト) はしない方針 |
| リンク | `PUBLIC OpenSSL::SSL OpenSSL::Crypto Threads::Threads`、`PRIVATE Lorica::boundary`。`WIN32` では `PUBLIC ws2_32` |
| 堅牢化 | `lorica_harden_target(portus)` (例・テストの実行ファイルにも適用) |
| MSVC | `PRIVATE /W4`、`PUBLIC $<$<COMPILE_LANGUAGE:CXX>:/utf-8>` (公開ヘッダが UTF-8 のため、リンクする側の C++ にも `/utf-8` が付く) |
| MSVC 以外 | `PRIVATE -Wall -Wextra -Wpedantic` |
| インクルード | `PUBLIC include`、`PRIVATE src/paging` (Augur の `augur/contract_runtime.hpp` はここにあり、利用側には公開されない) |
| インストール | `install()` / export は無い。`find_package(Portus)` では使えず、ソースを `add_subdirectory` で取り込む |
| テスト | `portus_tests` 1 本 (`tests/main.cpp` ほか `keyset` `db` `core` `file_follow` `log` `http` `server` `ws` `http_websocket` `redis` `mqtt` `net` `push` `aws`)。`add_test(NAME portus_tests COMMAND portus_tests)`。外部サービス不要 |

Portus の手順 (Portus `CLAUDE.md` と `README.md`):

```
cmake -S cpp -B cpp/build -DCMAKE_BUILD_TYPE=Release
cmake --build cpp/build
ctest --test-dir cpp/build --output-on-failure
```

サニタイザは別のビルドディレクトリで `-DCMAKE_CXX_FLAGS="-fsanitize=address,undefined"` と `-DCMAKE_CXX_FLAGS="-fsanitize=thread"`。Lorica を標準以外へ入れた場合は `-DCMAKE_PREFIX_PATH=<インストール先>`。

動作確認の記載 (`README.md`): Linux (gcc 13 / clang 18) は全テストと ASan+UBSan・TSan を通過。Windows (Winsock) は「MinGW-w64 で OpenSSL に依存しないファイルの構文・型検査のみ実施。実機でのビルドと実行は未確認」と書かれている。一方 `spec/feature/msvc-hardening.md` は MSVC で Lorica の警告のエラー化を有効にした構成でのビルドを対象にしており、Actio の CMake も Windows の libpq DLL 経路を持つ。README の表が古い可能性があり、HQ (Windows) での実行実績は段階 1 で確かめる。

### 2.2 利用側の取り込み (Actio の形)

Actio `cpp/CMakeLists.txt` の該当部分:

```cmake
cmake_minimum_required(VERSION 4.2)
project(actio_backend LANGUAGES CXX)
find_package(Lorica CONFIG REQUIRED COMPONENTS boundary)
find_package(PostgreSQL REQUIRED)
find_package(Threads REQUIRED)

set(PORTUS_SOURCE_DIR "" CACHE PATH "Path to the Portus cpp source distribution")
if(NOT EXISTS "${PORTUS_SOURCE_DIR}/include/portus/db.hpp")
    message(FATAL_ERROR "Set PORTUS_SOURCE_DIR to the Portus cpp directory with portus/db.hpp")
endif()
set(PORTUS_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(PORTUS_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
add_subdirectory("${PORTUS_SOURCE_DIR}" portus-build EXCLUDE_FROM_ALL)
```

- `PORTUS_SOURCE_DIR` は Portus の `cpp` ディレクトリを指すキャッシュ変数。必要な機能のヘッダが在ることを確かめて、古い Portus を早く弾く
- テスト・例は `FORCE` で切り、`EXCLUDE_FROM_ALL` で必要なターゲットだけをビルドする
- 各ターゲットは `target_compile_features(... cxx_std_23)` と `lorica_harden_target(...)`。MSVC では自前ターゲットにも `/utf-8` を付けている

Aedilis の推奨案 (段階 1。Portus 側の追加が入った後の形):

```cmake
cmake_minimum_required(VERSION 4.2)
project(aedilis_server LANGUAGES CXX)
find_package(Lorica CONFIG REQUIRED COMPONENTS boundary)
find_package(Threads REQUIRED)

set(PORTUS_SOURCE_DIR "" CACHE PATH "Path to the Portus cpp source distribution")
# 段階 0 で Portus に足すヘッダ (静的配信・PASETO・PostgreSQL) の在否で版を確かめる
if(NOT EXISTS "${PORTUS_SOURCE_DIR}/include/portus/http.hpp")
    message(FATAL_ERROR "Set PORTUS_SOURCE_DIR to the Portus cpp directory")
endif()
set(PORTUS_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(PORTUS_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
add_subdirectory("${PORTUS_SOURCE_DIR}" portus-build EXCLUDE_FROM_ALL)

add_executable(aedilis_server src/main.cpp)
target_compile_features(aedilis_server PRIVATE cxx_std_23)
target_link_libraries(aedilis_server PRIVATE portus::portus Lorica::boundary)
lorica_harden_target_tree(aedilis_server)   # Lorica の cmake/LoricaHardening.cmake に定義あり
```

- `/utf-8` は `portus::portus` から伝わるが、Portus に依存しない自前ライブラリには Actio と同じく明示する
- PostgreSQL 接続層を Portus へ移すときは、libpq を必須にすると Memoria・Vestigium など DB を使わない利用者にも libpq が要る。`PORTUS_WITH_POSTGRES` のような既定 `OFF` のオプションと別ターゲット (例 `portus::postgres`) に分けることを推奨する

## 3. HTTP サーバー (`http.hpp` / `http_message.hpp`)

### 3.1 応答 `Reply`

```cpp
struct Reply {
	int status = 200;
	std::string body;
	HeaderList headers;                 // using HeaderList = std::vector<std::pair<std::string, std::string>>;

	Reply() = default;
	Reply(int status_, std::string body_ = "", HeaderList headers_ = {});
	Reply(const char* text_body);       // 200 text/plain
	Reply(std::string text_body);       // 200 text/plain
	Reply(const Json& data);            // 200 JSON

	static Reply no_content() { return Reply(204); }
	static Reply bytes(std::string data);	//application/octet-stream
};

Reply json(const Json& data, int status = 200, HeaderList headers = {});
Reply text(std::string body, int status = 200, HeaderList headers = {});
Reply html(std::string body, int status = 200, HeaderList headers = {});
```

- `json` は `content-type: application/json; charset=utf-8`、`text` は `text/plain; charset=utf-8`、`html` は `text/html; charset=utf-8` を先頭に足す。渡した `headers` に `content-type` を入れると 2 本になる。独自の型 (静的ファイル) は `Reply(status, body, headers)` で組む
- Hono の `c.json` は `application/json` (charset なし)、`c.text` / `c.html` は `charset=UTF-8`。ヘッダの照合は値の表記差を許す形にする
- `HeaderList` は重複を許すので、`set-cookie` を複数返せる
- リダイレクト用の補助は無い。`Reply(308, "", {{"location", "/meeting/<id>"}})` のように組む (Hono の `c.redirect(url)` の既定は 302)

送信時の扱い (`src/http/server.cpp` の `serialize`):

- ヘッダ名は小文字にして送る。`content-length` `connection` `transfer-encoding` `x-request-id` はハンドラが入れても捨て、サーバーが付け直す
- 全応答に `x-request-id` (要求ごとの UUID v4) と `connection: keep-alive` / `connection: close` が付く (Node 版には無い)
- 名前・値が不正 (改行など) なら応答を `500` `internal error.` に差し替え、`handler failed` をエラーログに出す
- `204` と `304` は本文と `content-length` を送らない。`HEAD` は本文を省くが、`HEAD` のルートを表に書いた場合だけ到達する (§3.4)
- 応答は全体を 1 つのバイト列にしてから送る。ストリーミング・chunked 応答・SSE は無い

### 3.2 ハンドラ・ミドルウェア・ルート定義

```cpp
struct RequestContext;
using Handler = std::function<Reply(RequestContext&)>;
using Next = std::function<Reply()>;
using Middleware = std::function<Reply(RequestContext&, const Next&)>;
using HandlerTable = std::map<std::string, Handler>;   // "モジュール#関数" → 実体

struct RouteDef {
	std::string method;
	std::string path;
	Handler handler;
	std::string handler_ref;
	Json meta = Json::object();	//ミドルウェアが参照する任意の印 (認証要否など)
	std::string note;

	RouteDef(std::string method_, std::string path_, Handler handler_, Json meta_ = Json::object(), std::string note_ = "");
	RouteDef(std::string method_, std::string path_, const char* handler_ref_, Json meta_ = Json::object(), std::string note_ = "");
	RouteDef(std::string method_, std::string path_, std::string handler_ref_, Json meta_ = Json::object(), std::string note_ = "");

	std::string handler_name() const { return handler_ref.empty() ? "fn" : handler_ref; }
};
```

- `handler_ref` は `[A-Za-z0-9_]+#[A-Za-z0-9_]+`。違えば `std::invalid_argument` (`invalid handler "<ref>" (expected "module#function")`)。表に名前があって `HandlerTable` に無いときは要求時に `404` `handler not found.`
- メソッドは英大文字だけ。空なら `route method is empty`、それ以外は `invalid method "<m>"`
- ミドルウェアは登録順に外側から重なる。`next()` を呼ばずに `Reply` を返せば打ち切り。`next()` を 2 回呼ぶと `std::logic_error` (`next() called multiple times`) で、結果は `500`
- ミドルウェアは**ルートが一致した要求だけ**に走る。一致しない要求は、ミドルウェアを通らずに `404` `not found.` (text/plain) になる (§3.4、§13 の G2・G3)
- 応答後の加工 (Hono で `await next()` の後に `c.header(...)` する形) は、`Reply r = next(); r.headers.emplace_back(...); return r;` で書ける
- `RouteDef::meta` で認証要否・本文上限などの印をルートごとに持たせ、共通ミドルウェアが `ctx.route->meta` を読む形が Portus の想定

### 3.3 要求の文脈 `RequestContext`

```cpp
struct RequestContext {
	std::string req_id;              // UUID v4。応答の x-request-id と同じ
	std::string method;
	std::string path;                // 生のパス (クエリを除く)。パーセント復号しない
	std::string remote_addr;         // 接続元 IP (getnameinfo の数値表記。ポートは含まない)
	Headers headers;
	std::shared_ptr<const RouteDef> route;
	Json params = Json::object();	//パス変数だけ
	Json query = Json::object();	//クエリ + ボディ (JSON オブジェクト / フォーム) + パス変数。同じキーはパス変数が勝つ
	std::string body;				//生のボディ (POST / PUT / PATCH / DELETE 以外は空)
	Json state = Json::object();	//ミドルウェア間の受け渡し
	Logger log;                      // scope "<親>.req"、固定フィールド reqId
};
```

- 生の要求ターゲット (パス + クエリ文字列) は持たない。`path` はクエリを落とした生のパスで、クエリは `query` に混ぜた後の形でしか読めない (§13 の G10)
- 接続が相手から切られたことをハンドラが知る手段は無い (Node の `c.req.raw.signal`) (§13 の G12)
- `state` は `Json` なので、認証結果 (`AuthIdentity` 相当) は Json で持つか、ハンドラ側で別の型に詰め直す

ヘッダ:

```cpp
class Headers {
public:
	void add(std::string_view name, std::string_view value);       // 名前は小文字にして持つ
	const std::string* find(std::string_view lower_name) const;	//最初の 1 つ。無ければ nullptr
	std::string get(std::string_view lower_name, const std::string& fallback = "") const;
	std::size_t count(std::string_view lower_name) const;
	const std::vector<std::pair<std::string, std::string>>& all() const { return items_; }
};

bool header_has_token(std::string_view value, std::string_view token);   // "a, B ,c" 形式に token (小文字) が含まれるか
bool is_valid_header_value(std::string_view value);
bool is_valid_header_name(std::string_view name);
bool parse_content_length(const Headers& headers, std::uint64_t& out);
const char* status_text(int status);
```

- 値は前後の空白を落として持つ。同名ヘッダは別要素のまま並ぶ。`get` は最初の 1 つだけを返し、Fetch API の `Headers.get` のような `", "` 連結はしない (GLAB 委譲の `headers.get(name)` を使う digest と揃えるには連結の補助が要る。§13 の G21)
- `status_text` は Aedilis が返す全ステータス (200・201・204・302・308・400・401・403・404・408・409・413・429・500・503) を持つ。表に無い値は理由句 `Status` になる
- Cookie の解析・`Set-Cookie` の組み立ては無い (§13 の G7)

### 3.4 ルーティング (`Router`)

```cpp
Json parse_query_string(std::string_view qs);
void merge_body(Json& dst, std::string_view text, const Json& skip = Json::object());

class Router {
public:
	explicit Router(std::vector<RouteDef> defs);	//不正なメソッド・ハンドラ名は std::invalid_argument
	std::optional<RouteMatch> match(std::string_view method, std::string_view url) const;
	std::vector<RouteDef> list() const;
};
struct RouteMatch { std::shared_ptr<const RouteDef> def; Json params; Json query; };
```

- 表に書いたものだけが一致し、上から順に最初の一致を使う。親ルートへのフォールバックやワイルドカード (`/*`) は無い (Portus の鉄則「ルーティングにフォールバックを入れない」)
- パス変数は `{name}` (文字列) と `{name:number}` (`-?[0-9]+(\.[0-9]+)?`、`std::strtod` で double)。`{name:string}` も可
- パスは `/` で区切ってから区切りごとに `percent_decode_strict` で復号する (`%2F` は区切りにならない)。不正な `%` 列・不正な UTF-8 はどのルートにも一致しない
- **空の区切りは捨てる。** `/meetings` と `/meetings/`、`/meeting/{id}` と `/meeting/{id}/`、`/api//facilities` と `/api/facilities` は同じルートに一致する。Hono (既定は末尾スラッシュを区別) との差で、Aedilis の `/meetings/` → `308` と `/meeting/:id/` → `308` は、1 本のルートの中で `ctx.path` の末尾 `/` を見て分ける
- `.` / `..` の区切りは正規化せずリテラルとして比べる (Node は WHATWG URL で正規化する)。`..` を含む要求はどのルートにも一致せず `404` になる
- メソッドは完全一致。`GET` のルートは `HEAD` を受けない (Hono の `app.get` は `HEAD` も受ける)。`OPTIONS` も表に書かない限り `404`
- 一致しないときの応答は `404` `not found.` 固定で差し替えられない
- `HttpServer::set_routes` で動作中に表を差し替えられる (次の要求から。不正な表は例外で前の表のまま)

### 3.5 クエリとボディの解釈

- `parse_query_string`: `&` で区切り、`+` を空白にし、不正な `%` 列は残す (`percent_decode_form`)。値は全て文字列。同じキーは**後勝ち** (Hono の `c.req.query(key)` は最初の値を返すとみられる。段階 4 以降の突合で確かめる)。`__proto__` `constructor` `prototype` は捨てる
- ボディはヘッダ部の `content-length` 分を全て受け切ってからハンドラへ渡す。`transfer-encoding` 付きの要求は `411` `length required.` (chunked の要求ボディは受けない)
- `ctx.body` には `POST` `PUT` `PATCH` `DELETE` のときだけ生のボディが入る
- `merge_body` はワーカーで走り、ボディを `Json::parse` でオブジェクトとして読めればそのキーを、読めなければ `x-www-form-urlencoded` として読んで `ctx.query` に足す。`Content-Type` は見ない。足すときは既存キー (クエリ) を上書きし、パス変数のキーは上書きしない。JSON がオブジェクト以外 (配列など) なら何も足さない
- 優先順は パス変数 > ボディ > クエリ。認可に関わる値を `ctx.query` から読むと、クエリとボディのすり替えが効く (`docs/cpp-review.md` の 4)。Aedilis では JSON 本文は `Json::parse(ctx.body)`、クエリは別に解析した値を読む
- multipart/form-data は解析しない。multipart の本文 (最大約 10MiB) も `merge_body` がフォームとして読もうとし、意味の無いキーを `ctx.query` に足す (§13 の G8)

### 3.6 `HttpServerOptions` と既定の安全動作

```cpp
struct HttpServerOptions {
	std::vector<RouteDef> routes;
	HandlerTable handlers;
	std::vector<Middleware> middlewares;
	Logger log;

	std::size_t max_body_bytes = 1024 * 1024;	//超えたら 413
	std::size_t max_header_bytes = 16 * 1024;	//超えたら 431
	std::size_t max_connections = 1024;			//超えた接続は受けてすぐ閉じる
	std::size_t worker_threads = 4;				//0 ならループスレッドで直接動かす
	std::size_t max_pending = 1024;				//ワーカー待ちの上限。溢れたら 503
	int request_timeout_ms = 30000;				//要求を受け切るまでの上限
	int keep_alive_timeout_ms = 5000;			//応答後、次の要求を待つ時間
	int write_timeout_ms = 30000;				//応答の送信がまったく進まないまま待つ上限

	std::vector<std::string> allowed_hosts;     //空でなければ Host (ポート除く) が無い要求を 421
	std::optional<WebSocketUpgradeOptions> websocket_upgrade;
};
```

要求を最後まで読まずに返す応答 (`reject`、全て text/plain、接続は閉じる。ミドルウェア・CORS は通らない):

| 条件 | ステータス | 本文 |
|---|---|---|
| ヘッダ部が `max_header_bytes` 超過 | 431 | `header too large.` |
| ヘッダ行が 100 行超、要求行・ヘッダの書式違反 (名前の後ろの空白、折り返し、不正な文字、`HTTP/1.0` `HTTP/1.1` 以外、ターゲットが `/` で始まらない) | 400 | `bad request.` |
| `transfer-encoding` あり | 411 | `length required.` |
| `content-length` が数字でない・食い違う重複 | 400 | `bad request.` |
| `allowed_hosts` 不一致 | 421 | `misdirected request.` |
| `content-length` > `max_body_bytes` | 413 | `payload too large.` |
| WebSocket 切り替え要求が不正 | 400 | `invalid websocket upgrade.` |

その他の固定応答: ルート不一致 `404` `not found.`、ワーカー待ち溢れ `503` `server busy.`、ハンドラの例外 `500` `internal error.` (エラーログ `handler failed` に `reqId` `method` `path` `handler` `err`)。

- `request_timeout_ms` を過ぎた接続は応答を返さずに閉じる (Node 版 GLAB 委譲の 15 秒 `408` `{"error":"delegated_request_ended_or_invalid"}` とは異なる)
- `max_body_bytes` はサーバー全体で 1 つ。ルートごとの上限は無く、上限の判定は認証・ルート一致より前 (§13 の G9)
- `listen` の既定ホストは `127.0.0.1`。`@hono/node-server` の `serve({ fetch, port })` はホストを指定しておらず全アドレスで待ち受けている。AWS・HQ の前段 (リバースプロキシ・トンネル) が loopback 接続なら同じ動作になるが、会場 LAN から直接届く経路があるかを段階 1 で確かめて `listen(port, host)` の `host` を決める
- `allowed_hosts` を設定すると Node 版に無い `421` が増える。移行時は空 (Node 版と同じ) を推奨し、必要なら後で別変更として足す

### 3.7 `HttpServer`

```cpp
class HttpServer {
public:
	HttpServer(EventLoop& loop, HttpServerOptions options);
	~HttpServer();                    // close()
	int listen(int port, const std::string& host = "127.0.0.1");	//待ち受けたポートを返す (port = 0 で空きポート)
	void set_routes(std::vector<RouteDef> routes);
	std::vector<RouteDef> routes() const;
	void close();
};
```

- `EventLoop` より先に `close` (または破棄) する
- `close()` は待ち受けを止め、全接続を**すぐ**閉じ、ワーカープールを破棄して実行中のハンドラの終了を待つ。実行中のハンドラの応答は送らない (`closed` を見て捨てる)。DB の更新は完了しても相手には届かない「結果不明」になる。送信中の応答を送り切ってから止める仕組み (drain) は無い (§13 の G18)
- アクセスログは 1 要求 1 行の `access` (`reqId` `method` `path` `handler` `status` `ms`)。ボディとクエリは出さない。起動時は `http server listening` (`host` `port` `routes`)

### 3.8 CORS・Cookie・ストリーミング

| 機能 | Portus | Aedilis の現行 |
|---|---|---|
| CORS | 無い。`OPTIONS` は表に書かない限り 404、ミドルウェアは不一致の要求に走らない | `cors({ origin: '*', allowMethods: ['GET', 'POST', 'PATCH', 'DELETE', 'OPTIONS'] })` を全経路 (`*`) に適用。404・リダイレクトにも `access-control-allow-origin: *` が付く |
| Cookie | 無い | `hono/cookie` の `getCookie` / `setCookie` / `deleteCookie` (`httpOnly` `secure` `sameSite` `maxAge` `path`)。`auth.ts` は正規表現で `cernere_token` を読み `decodeURIComponent` |
| 要求のストリーミング | 無い (全量を受けてから渡す) | GLAB 委譲の `captureOperationBody` が読みながら上限と 15 秒を見る |
| 応答のストリーミング | 無い | 使っていない |

## 4. WebSocket (`http_websocket.hpp` / `ws.hpp`)

### 4.1 共有待ち受け

```cpp
struct WebSocketUpgradeOptions {
	std::string path = "/ws";
	std::size_t max_payload = kDefaultMaxPayload;    // 1MiB
	std::size_t max_buffered = kDefaultMaxBuffered;  // 16MiB
	std::function<std::optional<Json>(const RequestHead& request, std::string_view remote_addr)> authorize;
	std::function<void(const std::shared_ptr<WebSocket>& ws, const RequestHead& request,
		const Json& authorization)> on_connection;
};
```

`HttpServerOptions::websocket_upgrade` に入れると、生のパスが完全一致し `Upgrade: websocket` を含む要求だけを切り替える。`authorize` が `std::nullopt` なら `403` `forbidden.`、例外なら `500`。両コールバックはループ上で同期実行。HTTP と WebSocket の同時接続数は `max_connections` を共用する。Node 版 Aedilis は WebSocket サーバーを持たないので使わない。

### 4.2 WebSocket クライアント

```cpp
std::shared_ptr<WebSocket> connect_websocket(EventLoop& loop, const std::string& url, std::size_t max_payload = kDefaultMaxPayload);

class WebSocket : public std::enable_shared_from_this<WebSocket> {
public:
	enum State { CONNECTING = 0, OPEN = 1, CLOSING = 2, CLOSED = 3 };
	std::function<void()> on_open;
	std::function<void(std::string_view data, bool is_binary)> on_message;
	std::function<void(std::string_view data)> on_ping;
	std::function<void(std::string_view data)> on_pong;
	std::function<void(int code, std::string_view reason)> on_close;
	std::function<void(const std::string& message)> on_error;
	void send(std::string_view text);
	void send_binary(std::string_view data);
	void ping(std::string_view data = "");
	void close(int code = 1000, std::string_view reason = "");
	void terminate();
	State ready_state() const;
	// attach / receive / fail_connect は接続処理用
};
```

- `ws://` だけ。`wss://` は `std::invalid_argument` (`wss:// is not supported (terminate TLS at a reverse proxy)`)
- ハンドシェイクで送るヘッダは `Host` `Connection` `Upgrade` `Sec-WebSocket-Version` `Sec-WebSocket-Key` だけで、`Sec-WebSocket-Protocol` などを足す引数が無い
- 接続 (`connect` からハンドシェイクまで) は 10 秒で打ち切り。ホスト名の解決はループスレッドで行い、その間ループが止まる
- コールバックはループスレッドで呼ばれる。`send` などはどのスレッドからでも呼べる

Aedilis の `CernereProjectClient` は `CERNERE_BASE_URL` の `http` を `ws` に置き換えた `/ws/project` へ、`Sec-WebSocket-Protocol: bearer, <project JWT>` で接続する (`new WebSocket(url, ['bearer', token])`)。Portus のクライアントではこの見出しを送れず、`CERNERE_BASE_URL` が `https` なら接続自体ができない (§13 の G13)。

## 5. 外向き HTTP (`net.hpp`)

```cpp
struct FetchRequest {
	std::string method = "GET";
	HeaderList headers;
	std::string body;
	int timeout_ms = 120000;	//接続から応答を読み切るまでの合計
	std::size_t max_response_bytes = 16 * 1024 * 1024;
	std::string ca_file;		//https の検証に使う CA (PEM)。空なら OS / OpenSSL の既定
	bool return_redirects = false;  // true なら 3xx (304 以外) の status と headers だけを返す
};
struct FetchResponse { int status = 0; Headers headers; std::string body; bool ok() const; };
class FetchError : public std::runtime_error { using std::runtime_error::runtime_error; };
FetchResponse fetch(const std::string& url, const FetchRequest& request = {});

class HttpError : public std::runtime_error {
public:
	HttpError(const std::string& message, int status_, std::string body_);
	int status;
	std::string body;	//先頭 500 バイトまで
};
struct JsonRequest {
	std::string method;			//空なら body の有無で POST / GET
	HeaderList headers;
	std::optional<Json> body;
	int timeout_ms = 120000;
	std::string ca_file;
};
Json fetch_json(const std::string& url, const JsonRequest& request = {});   // 2xx 以外は HttpError、空の応答は null
std::string path_segment(const std::string& value, const std::string& name); // [A-Za-z0-9._:-]{1,128}
```

- `http://` と `https://` だけ。URL に認証情報があれば `std::invalid_argument` (`url must not contain credentials`)。URL が解釈できなければ `invalid url`
- TLS: `TLS_client_method`、最低 TLS 1.2、`SSL_VERIFY_PEER`、SNI と `SSL_set1_host` でホスト名まで検証。既定の CA は `SSL_CTX_set_default_verify_paths` (`SSL_CERT_FILE` / `SSL_CERT_DIR` で差し替え可)。Windows では OpenSSL 3.2 以上のとき `org.openssl.winstore://` (OS の ROOT ストア) も読む。3.2 未満の Windows では公開サーバーへの https が全て検証失敗になるため、HQ の OpenSSL の版を確かめる
- 時間: `timeout_ms` は接続・TLS ハンドシェイク・送信・応答の読み切りまでの合計。名前解決 (`getaddrinfo`) には個別の期限が無い
- リダイレクトに従わない。3xx (304 以外) は `FetchError` (`redirect not allowed (<status>)`)。Node の `fetch` の既定 (`redirect: 'follow'`) と異なり、`redirect` を指定していない Cernere 公開鍵取得 (`auth.ts`)・プロジェクトログイン (`cernere-project-client.ts`)・Memoria 通知 (`notify.ts`) では転送先に従わなくなる
- 応答: `100` 系は読み飛ばす。chunked・`content-length`・切断までの 3 形式を読む。`max_response_bytes` 超過は `response too large`。`Accept-Encoding` を送らない (圧縮応答を受けない)。毎回 `Connection: close` で接続を使い回さない。`HTTPS_PROXY` などのプロキシ設定は見ない
- `fetch_json` は `Accept: application/json` と、本文があれば `Content-Type: application/json` を足す。2xx 以外は `HttpError` (`<host> responded <status>`)、JSON でなければ `FetchError` (`response is not json: ...`)
- 実行中の呼び出しを外から取り消す手段 (Node の `AbortSignal`) は無い。停止時は各呼び出しの `timeout_ms` まで待つことになる

Aedilis の外向き呼び出しの対応:

| 呼び出し元 | 宛先 | Node の期限・転送 | Portus での指定 |
|---|---|---|---|
| `auth.ts` `refreshPublicKeys` | `${CERNERE_BASE_URL}/.well-known/cernere-public-key` | 期限なし・転送に従う | `fetch_json`、`timeout_ms` を明示 (無期限は不可) |
| `cernere-project-client.ts` `fetchProjectToken` | `${CERNERE_BASE_URL}/api/auth/login` | 期限なし・転送に従う | `fetch_json` POST |
| `vendor/cernere-composite/composite.ts` | Cernere `/api/auth/exchange`、`/api/auth/service/<action>`、`/api/auth/login` | 10〜15 秒、`redirect: "error"` | `timeout_ms` 10000〜15000。3xx は `FetchError` で同じ扱い |
| `meet/google-http.ts` ほか | `https://meet.googleapis.com/v2...`、`https://oauth2.googleapis.com/token`、`https://openidconnect.googleapis.com/v1/userinfo` | 15 秒、`redirect: 'error'` | `timeout_ms` 15000。トークン交換の本文は `URLSearchParams` 形式なので `percent_encode_component` で組む (空白の表記が `+` と `%20` で異なるが、受け手は同じに解釈する) |
| `meetings/discord.ts` | `https://discord.com/api/v10...` | 15 秒 | `timeout_ms` 15000 |
| `meetings/discord-handoff.ts` | Concordia `/v1/discord/meeting-handoffs/consume` | 8 秒、`redirect: 'error'` | `timeout_ms` 8000 |
| `checkin/notify.ts` | `MEMORIA_WEBHOOK_URL` | 待たない (`void fetch`)、期限なし | 背景用の `ThreadPool` に投げ、期限を付ける |

## 6. JSON (`json.hpp`)

```cpp
class JsonError : public std::runtime_error { using std::runtime_error::runtime_error; };

class Json {
public:
	using Array = std::vector<Json>;
	using Member = std::pair<std::string, Json>;
	using Object = std::vector<Member>;

	Json();  Json(std::nullptr_t);  Json(bool);  Json(const char*);  Json(std::string);  Json(std::string_view);  Json(Array);
	template <class T, class = std::enable_if_t<std::is_arithmetic<T>::value && !std::is_same<T, bool>::value>>
	Json(T n);   // double に変換して持つ

	static Json object(std::initializer_list<Member> members = {});
	static Json array(std::initializer_list<Json> items = {});
	static Json from_members(Object members);	//キーの重複が無いことは呼び出し側が保証する

	bool is_null() const; bool is_bool() const; bool is_number() const;
	bool is_string() const; bool is_array() const; bool is_object() const;

	bool as_bool(bool fallback = false) const;
	double as_number(double fallback = 0) const;
	const std::string& as_string() const;	//文字列でなければ空文字列
	const Array& items() const;				//配列でなければ空
	const Object& members() const;			//オブジェクトでなければ空

	const Json* find(std::string_view key) const;	//無ければ nullptr
	const Json& at(std::string_view key) const;		//無ければ null
	void set(std::string key, Json value);			//同じキーは置き換え
	void push_back(Json value);

	std::string dump() const;
	static Json parse(std::string_view text, std::size_t max_depth = 64);	//失敗時 JsonError
	bool operator==(const Json& other) const;  bool operator!=(const Json& other) const;
};
std::string json_quote(std::string_view s);
```

- 値は `std::variant<std::nullptr_t, bool, double, std::string, Array, Object>`。数値は全て double (JS の `number` と同じ精度)。整数型を別に持たない
- オブジェクトは挿入順を保つ (JS と同じ)。`find` / `set` は線形探索。`parse` と `merge_body` は索引を使って 2 乗時間を避ける
- `parse`: 深さ 64 まで (`too deep`)。同じキーは後勝ち (JS と同じ)。前ゼロ・末尾の余分な文字を拒否。対にならないサロゲートは U+FFFD に置き換える (JS は残す。段階 0 で、残す指定 `JsonLoneSurrogate` を足した)。失敗の文言は `invalid json: <理由> at <位置>`
- `as_*` は型が違うと既定値を返し、例外を出さない。外部入力の検査では `is_*` で型を先に確かめる (JS の `typeof` 検査の写し)

`dump` と `JSON.stringify` の差 (Node 版との応答照合で効く点):

| 値 | Portus `dump` | `JSON.stringify` |
|---|---|---|
| 整数で絶対値 2^53 未満 | `%lld` (例 `1765350000000`) | 同じ |
| それ以外の有限値 | `%.17g` (例 `0.1` → `0.10000000000000001`、`35.6812` → `35.681199999999997`) | 最短の往復表記 (`0.1`、`35.6812`) |
| 2^53 以上の整数 | `%.17g` (例 `1e+16`) | `10000000000000000` |
| NaN / ±Infinity | `null` | `null` |
| 制御文字 `\b` `\f` | `\u0008` `\u000c` | `\b` `\f` |
| DEL (0x7F) | `\u007f` | そのまま |
| 不正な UTF-8 バイト列 | そのまま出す | (JS 文字列は常に UTF-16 として妥当) |

PostgreSQL の `float8` 列 (例 `gps_checkin_photo.distance_m`) や施設の座標を応答に含めると、値は同じでも表記が変わる。§13 の G14 で `std::to_chars` の最短表記に直すことを推奨する。照合は解析後の JSON 値で比べ、バイト列では比べない。

## 7. 暗号 (`crypto.hpp`)

```cpp
std::string random_bytes(std::size_t n);
std::string sha1(std::string_view data);
std::string sha256(std::string_view data);
std::string hmac_sha256(std::string_view key, std::string_view data);
std::string hkdf_sha256(std::string_view salt, std::string_view ikm, std::string_view info, std::size_t length);
std::string aes128gcm_encrypt(std::string_view key, std::string_view nonce, std::string_view plaintext);   // 暗号文 + 16 バイトのタグ

struct P256KeyPair { std::string private_key; std::string public_key; };   // 32 バイト / 65 バイト非圧縮
P256KeyPair p256_generate();
std::string p256_public_from_private(std::string_view private_key);
std::string p256_ecdh(const P256KeyPair& own, std::string_view peer_public);
std::string p256_sign_sha256(const P256KeyPair& key, std::string_view message);	//64 バイト (r || s)
bool p256_verify_sha256(std::string_view public_key, std::string_view message, std::string_view signature);

std::string hex(std::string_view data);                        // 小文字
std::string base64_encode(std::string_view data);              // パディングあり
std::string base64url_encode(std::string_view data);			//パディング無し
bool base64_decode(std::string_view text, std::string& out);	//標準 / URL 安全のどちらも受ける。不正なら false
```

- バイト列は `std::string`。失敗は `std::runtime_error` (`crypto: <what>`)。プリミティブは OpenSSL (libcrypto) を呼ぶだけ (自作しない方針)
- `base64_decode` は緩い: 末尾の `=` を何個でも落とし、`+` `/` `-` `_` を混在して受け、余りビットが 0 かを見ない。長さが 4n+1 のときと不明な文字だけ拒否する。Node の `Buffer.from(s, 'base64')` は不明な文字を読み飛ばすので、Portus の方が拒否が多い (正常な入力の結果は同じ)
- `uuidv4` (`id.hpp`) の乱数もここ (`random_bytes`、OpenSSL CSPRNG)

Aedilis の暗号の用途と対応:

| 用途 (Aedilis) | Node の実装 | Portus |
|---|---|---|
| Cernere トークン検証 | `paseto` の `V4.verify` (Ed25519) | **無い** (G4・G5) |
| ゲートウェイ attestation・位置宣言の検証 | `createPublicKey({ key: pem, format: 'pem' })` + `crypto.verify(null, ...)` (Ed25519、SPKI PEM) | **無い** (G4) |
| ゲートウェイ登録時の鍵検査 | `createPublicKey(...).asymmetricKeyType === 'ed25519'` | **無い** (G4) |
| 予約アクセス文脈 (GLAB) の HMAC | `createHmac('sha256', secret)`、`timingSafeEqual` | `hmac_sha256` は在る。定数時間比較は**無い** (G6) |
| ゲートウェイトークン・会議の端末秘密・OAuth state の比較 | `timingSafeEqual` | **無い** (G6) |
| 本文・写真・トークンのハッシュ (`hex` / `base64url`) | `createHash('sha256')` | `hex(sha256(x))`、`base64url_encode(sha256(x))` |
| 乱数トークン | `randomBytes(32).toString('base64url')` | `base64url_encode(random_bytes(32))` |
| 予約 ID など | `randomUUID()` | `uuidv4()` |
| base64url の復号 (署名・PASETO) | `Buffer.from(s, 'base64url')` | `base64_decode` (緩い。厳密版は無い。G6) |

## 8. ログ (`log.hpp`)

```cpp
enum class LogLevel { Debug = 10, Info = 20, Warn = 30, Error = 40 };
LogLevel parse_level(std::string_view text, LogLevel fallback);
const char* level_name(LogLevel level);

struct LogRecord { std::string time; LogLevel level = LogLevel::Info; std::string scope; std::string msg; Json fields; };
Json redact(const Json& value, int depth = 0);
std::string format_json(const LogRecord& rec);		//JSON Lines
std::string format_pretty(const LogRecord& rec);

class LogSink { public: virtual ~LogSink() = default; virtual void write(const LogRecord& rec) = 0; virtual void flush() {} };
using SinkList = std::vector<std::shared_ptr<LogSink>>;
class ConsoleSink : public LogSink { public: explicit ConsoleSink(bool json); ... };
class DailyFileSink : public LogSink { public: explicit DailyFileSink(std::string dir, std::string prefix = "app"); ... };
class AsyncSink : public LogSink { public: explicit AsyncSink(SinkList sinks, std::size_t max_queue = 8192); ... };

class Logger {
public:
	Logger();	//出力先なし
	Logger(std::string scope, LogLevel threshold, SinkList sinks);
	Logger child(const std::string& scope, const Json& fields = Json::object()) const;
	void set_level(LogLevel level);
	void set_sinks(SinkList sinks);
	void flush();
	void debug(std::string_view msg, const Json& fields = Json::object()) const;
	void info(...) const;  void warn(...) const;  void error(...) const;
	void log(LogLevel level, std::string_view msg, const Json& fields = Json::object()) const;
};

struct LoggerOptions {
	std::string scope;
	LogLevel level = LogLevel::Info;
	bool json = false;			//true で JSON Lines、false で人が読む形式
	std::string dir;			//指定するとそのディレクトリへ日別ファイルも書く
	std::string file_prefix;	//既定は scope
	bool async = true;			//専用スレッドで書く
};
Logger create_logger(const LoggerOptions& options);
Logger logger_from_env(const std::string& scope);   // LOG_LEVEL / LOG_FORMAT (pretty|json) / LOG_DIR
void install_terminate_handler(const Logger& log);  // 捕捉されない例外を "uncaught exception" で残して abort
```

- 1 行の JSON は `{"time":<ISO UTC ms>,"level":"info","scope":"<scope>","msg":"<msg>", <fields を平坦に展開>}`。`time` は `iso_time(now_ms())`
- `DailyFileSink` は `<dir>/<prefix>-YYYY-MM-DD.log` に JSON Lines で追記。日付は `time` の先頭 10 文字 (UTC)。開けない・書けないときは捨てる。Windows では `dir` と `prefix` を UTF-8 として `_wfsopen(..., _SH_DENYNO)` で開く
- `ConsoleSink` は `warn` 以上を標準エラー、他を標準出力へ。pretty 形式は制御文字をエスケープして 1 レコード 1 行を保つ
- `AsyncSink` は待ち行列 8192 件を超えた分を捨て、後で捨てた件数を 1 行書く
- `redact` は次のキー (小文字で完全一致) の値を `[REDACTED]` にする: `session` `token` `password` `pass` `auth` `authorization` `p256dh` `secret` `apikey` `api_key` `key` `cookie` `set-cookie` `x-api-key` `access_token` `refresh_token` `privatekey` `private_key`。深さ 6 以上は `[Depth]`。部分一致 (例 `cernere_token`、`clientSecret`) は隠さないので、秘密は呼び出し側で入れない

Vestigium (Node 版の現行) との差:

| 項目 | Vestigium (`lib/vestigium`、`installVestigium({ serviceCode: 'ae', captureConsole: true, pinoTransport: false })`) | Portus `DailyFileSink` |
|---|---|---|
| 置き場所 | `VESTIGIUM_LOGS_DIR` (無ければ `<cwd>/logs`) の下の `ae/YYYY-MM-DD.jsonl` | `LOG_DIR` の下の `<prefix>-YYYY-MM-DD.log` |
| 日付境界 | UTC | UTC |
| 1 行の形 | `{"ts":<epoch ms 数値>,"level":"info","service":"ae","channel":"app","msg":"...","pid":<数値>,"ctx":{...}}` | `{"time":"<ISO>","level":"info","scope":"...","msg":"...",...}` |
| レベル | `trace` `debug` `info` `warn` `error` `fatal` | `debug` `info` `warn` `error` |
| チャンネル | `console.warn` / `console.error` は `stderr`、他は `app` | 無い |
| `msg` の上限 | 64KiB で切り詰め (`…(truncated N)`) | 無い |

Concordia の Vestigium 読み取りは `ts` (数値)・`service`・`msg` を必須として読むため、Portus の日別ファイルは読めない。親文書の「日次ファイルの形式と置き場所は現行に合わせる」を満たすには、Vestigium 形式の `LogSink` が要る (§13 の G16)。`LogSink` は公開の仮想インターフェースなので、Portus を変えずに Aedilis 側で実装することもできる。

Augur: Portus 自身の契約観測 (`src/paging/augur/contract_runtime.hpp`) も `VESTIGIUM_LOGS_DIR` (無ければ `<cwd>/logs`) の `contracts.jsonl` に追記する。Node 版 Aedilis の `server/lib/contract-runtime.ts` と同じファイルで、日付境界は JST (`DAY_OFFSET_MS`)。

## 9. ID・環境変数・文字列・URL

```cpp
// id.hpp
std::string uuidv4();   // 小文字 16 進、8-4-4-4-12。乱数はスレッドごとに 1024 バイトずつ取り置き

// env.hpp
std::vector<std::pair<std::string, std::string>> parse_env(std::string_view text);
void load_env(const std::string& file = ".env");          // Aedilis では呼ばない (dotenv 禁止)
std::string get_env(const char* name, const std::string& fallback = "");

// util.hpp
std::string to_lower(std::string_view s);
std::string_view trim(std::string_view s);                // 空白・タブ・CR・LF
std::vector<std::string> split(std::string_view s, char sep);
bool starts_with(std::string_view s, std::string_view prefix);
bool ends_with(std::string_view s, std::string_view suffix);
bool utf8_valid(std::string_view s);
bool percent_decode_strict(std::string_view s, std::string& out);   // decodeURIComponent 相当
std::string percent_decode_form(std::string_view s);
std::string percent_encode_component(std::string_view s);           // encodeURIComponent 相当
bool is_safe_key(std::string_view key);
std::int64_t now_ms();
std::string iso_time(std::int64_t epoch_ms);	//2026-01-02T03:04:05.678Z

// url.hpp
struct Url {
	std::string scheme; std::string userinfo; std::string host; int port = 0; std::string target;
	std::string host_header() const;
	std::string origin() const;
};
bool parse_url(const std::string& text, Url& out);
```

- `get_env` は未設定と空文字を区別しない (どちらも `fallback`)。Node 版の必須検査 (`!env[key]?.trim()`) と同じく、空白だけの値も欠落として扱う処理は呼び出し側で書く。Windows では `_dupenv_s` で読むため、非 ASCII の値 (日本語を含むパス) は UTF-8 ではなく ANSI コードページの文字列になる
- `iso_time` は `Date.prototype.toISOString` と同じ形 (0〜9999 年)。逆向き (ISO 8601 の解析、`Date.parse`) は無い。Aedilis は `positionAt` (`Date.parse(raw)`) と PASETO の `exp` / `iat` / `nbf` で使う (§13 の G15)
- JS の `Number(string)` と同じ規則の数値解析も無い (`std::strtod` は 16 進・`inf`・`nan` を受け、前後の空白の扱いも異なる)。`lat` `lon` `accuracyM` など multipart の数値欄に要る (§13 の G15)

## 10. イベントループ・ワーカー

```cpp
class EventLoop {
public:
	using IoHandler = std::function<void(unsigned events)>;
	using Task = std::function<void()>;
	void add(socket_t fd, unsigned interest, IoHandler handler);
	void set_interest(socket_t fd, unsigned interest);
	void remove(socket_t fd);
	std::uint64_t set_timer(int delay_ms, Task task, bool repeat = false);
	void cancel_timer(std::uint64_t id);
	void post(Task task);			//ループスレッドで実行させる
	void dispatch(Task task);		//ループスレッド上 (または未起動) ならその場で、違えば post
	void dispatch_sync(Task task);	//dispatch して完了を待つ
	void run();		//stop が呼ばれるまで戻らない
	void stop();
	bool in_loop_thread() const;
};
class LoopThread { public: LoopThread(); ~LoopThread(); EventLoop& loop(); };   // ループを専用スレッドで回す

class ThreadPool {
public:
	explicit ThreadPool(std::size_t threads, std::size_t max_queue = 1024);
	~ThreadPool();	//受け付け済みの仕事を終えてから合流する
	bool submit(std::function<void()> task);   // 待ち行列が満杯・終了中なら false
};
```

- `add` / `set_interest` / `remove` / `set_timer` / `cancel_timer` はループスレッド (または `run` 前) からだけ呼ぶ。`post` / `stop` はどのスレッドからでもよい。ワーカーからタイマーを張るときは `loop.post([&]{ loop.set_timer(...); })`
- `set_timer` の遅延は `int` ミリ秒。公開鍵の 6 時間周期 (`REFRESH_INTERVAL_MS = 6 * 60 * 60 * 1000` = 21,600,000) は収まる。繰り返しは実行のたびに同じ間隔で積み直す (Node の `setInterval` と同じく重なり防止は無い)
- タイマーのタスクはループスレッドで走る。`fetch` や DB などブロックする処理は、タイマーから背景用の `ThreadPool::submit` に渡す。`HttpServer` 内のワーカープールは外から使えないので、背景仕事用に別の `ThreadPool` を持つ
- `ThreadPool` のタスクが例外を投げると捕まえる場所が無く `std::terminate` になる。背景仕事は全例外を捕まえてログに残す
- Node の `timer.unref()` に当たるものは不要 (プロセスの終了は `loop.stop()` で決まる)

Aedilis の背景仕事と Portus での形:

| 仕事 (Node) | 周期・期限 | Portus での形 |
|---|---|---|
| Cernere 公開鍵の取得 (`startAuth`) | 起動時 + 6 時間ごと | `set_timer(..., true)` → 背景 `ThreadPool` で `fetch_json` → 鍵集合を差し替え (§13 の G5) |
| 会議 outbox (`startMeetingOutbox`) | `config.notificationIntervalMs` ごと、`running` で重なり防止 | 繰り返しタイマー → 背景 `ThreadPool`。実行中なら飛ばすフラグを atomic で持つ |
| Cernere プロジェクト WebSocket の再接続 | 切断後 5 秒 (`DEFAULT_RECONNECT_DELAY_MS`)、要求の応答待ち 10 秒 | ループ上のタイマー + WebSocket クライアント (§4.2 の不足あり) |
| Memoria 通知 (`notifyAttendance`) | 待たない | 背景 `ThreadPool::submit`。満杯なら捨てて警告 |
| GLAB 委譲の本文受信 15 秒、Managed Meet の操作期限 | 要求ごと | 本文は受け切ってから渡されるため本文受信の期限は `request_timeout_ms` に吸収される。操作期限はハンドラ内で `steady_clock` の期限を見る |

## 11. DB (`db.hpp`・`keyset.hpp`)

```cpp
using DbDeadline = std::chrono::steady_clock::time_point;
using DbText = std::optional<std::string_view>;
using DbRow = std::vector<std::optional<std::string>>;
inline constexpr std::size_t db_max_sql_bytes = 64 * 1024;
inline constexpr std::size_t db_max_params = 64;
inline constexpr std::size_t db_max_value_bytes = 1024 * 1024;
inline constexpr std::size_t db_max_rows = 1024;
inline constexpr std::size_t db_max_columns = 128;
inline constexpr std::size_t db_max_result_bytes = 16 * 1024 * 1024;

struct DbQuery {
    std::string_view sql;
    std::vector<DbText> params;
    std::size_t max_rows;
};
class DbTimeout : public std::runtime_error { ... };       // 待ち・接続・文の期限切れ
class DbDisconnected : public std::runtime_error { ... };  // 転送の喪失。書き込みの結果が不明になりうる

class DbResult {            // ドライバが行を写す先。query の間だけ有効
public:
    void append(const std::vector<DbText>& fields);
};
class DbConnection {        // ワーカー側の排他的な貸し出し。破棄で返却
public:
    virtual ~DbConnection() = default;
    std::vector<DbRow> query(const DbQuery& request, DbDeadline deadline);
    virtual void begin(DbDeadline deadline) = 0;
    virtual void commit(DbDeadline deadline) = 0;
    virtual void rollback(DbDeadline deadline) = 0;
private:
    virtual void execute(const DbQuery& request, DbDeadline deadline, DbResult& result) = 0;
};
class DbPool {
public:
    virtual ~DbPool() = default;
    virtual std::unique_ptr<DbConnection> acquire(DbDeadline deadline) = 0;
};

// keyset.hpp
std::size_t page_fetch_count(std::size_t limit, std::size_t maximum);   // 1 <= limit <= maximum なら limit + 1、それ以外 0
template<class Row> struct KeysetPage { std::vector<Row> rows; bool has_more; };
template<class Row, class Fetch>
KeysetPage<Row> read_keyset_page(std::size_t limit, std::size_t maximum, Fetch&& fetch);
```

- パラメータは NULL 可の UTF-8 テキストだけ (`$1` 形式は SQL 側)。数値はテキストにしてから渡す。結果も全列テキスト (`std::nullopt` が SQL NULL) で、列は SELECT 順に `row.at(index)` で読む。列名は返らない
- `query` は前検査で SQL 空・64KiB 超・NUL 含み・パラメータ 64 超・`max_rows` 1024 超を `std::invalid_argument` (`invalid DB query`)、期限切れを `DbTimeout` (`DB deadline expired`) にする。結果は行数・列数・値・累計バイトを写す前に検査し、超過は `std::length_error` (`DB result dimensions exceeded` / `DB result byte limit exceeded`)
- 行の返らない更新は `max_rows` 0。影響行数 (pg の `rowCount`) を受け取る口は無い
- 使い方の想定 (`docs/db-port.md`): 有界の `ThreadPool::submit` で DB 仕事を渡し、取得したワーカーで全操作と返却を終え、結果を `EventLoop::post` で戻す。HTTP ハンドラは既にワーカーで動くので、ハンドラ内で `acquire` → `begin` → `query` → `commit` と書ける

Actio の PostgreSQL 実装 (移設対象):

```cpp
// Actio cpp/include/actio/postgres.hpp
std::unique_ptr<portus::DbPool> makeInjectedPostgresPool();                 // DATABASE_URL を読む
std::unique_ptr<portus::DbPool> makePostgresPool(std::string database_url); // postgres:// か postgresql:// 、16KiB 以下

// Actio cpp/src/db/postgres_policy.hpp
struct PostgresPolicy {
    std::size_t capacity;
    std::chrono::seconds acquire_timeout;
    std::chrono::milliseconds statement_timeout;
    std::chrono::seconds keepalive_idle;
    std::chrono::seconds idle_timeout;
};
PostgresPolicy postgresPolicy();   // {10, 10s, 7000ms, 15s, 30s} 固定
```

- 貸し出しは遅延接続。接続は別スレッドで行い (libpq の同期名前解決のため)、期限内に終わらなければ `DbTimeout` (`PostgreSQL connect deadline expired`)。待ちの期限切れは `PostgreSQL pool wait expired`
- 返却時、接続が `CONNECTION_OK` でないか取引が `PQTRANS_IDLE` でなければ捨てる。遊休 30 秒で閉じる
- 文の失敗は SQLSTATE `57014` (取り消し) だけ `DbTimeout` (`PostgreSQL statement canceled`)、他は `std::runtime_error` (`PostgreSQL statement rejected`) で、SQLSTATE を外へ出さない。応答の途中喪失は接続を捨てて `DbDisconnected`
- `PQcmdStatus` は内部で `BEGIN` `COMMIT` `ROLLBACK` の確認にだけ使い、影響行数は返さない

Node 版 Aedilis の PostgreSQL 層 (`server/persistence/postgres.ts`) との差:

| 項目 | Node 版 (`pg`) | Actio 実装のまま移した場合 |
|---|---|---|
| 接続数・期限 | `max: 4`、`connectionTimeoutMillis: 5000`、`idleTimeoutMillis: 30_000`、`statement_timeout: 10_000` | 10 本、取得 10 秒、文 7000ms、遊休 30 秒 (固定) |
| `application_name` | `aedilis` | Actio の設定 |
| 接続先の env | `AEDILIS_DATABASE_URL` | `makeInjectedPostgresPool` は `DATABASE_URL` を読む (`makePostgresPool(url)` を使えば回避可) |
| 制約違反の判別 | SQLSTATE `23505` `23503` `23514` `23502` を `SQLITE_CONSTRAINT_UNIQUE` などに写し、重複検知に使う | 区別できない |
| 影響行数 | `result.rowCount` を `changes` として返す (`server/db.ts` の `info.changes > 0`、`server/meetings/outbox.ts` の `lease.changes` が業務判断に使う) | 無い (`RETURNING` で数える必要) |
| 書き込みの直列化 | `BEGIN` → `SELECT pg_advisory_xact_lock(17502, 2)` → 文ごとに `SAVEPOINT aedilis_statement_<n>` | `begin` / `commit` / `rollback` と `query` で同じ手順を書ける。失敗した文の後の `ROLLBACK TO SAVEPOINT` は、`rejected` 時に接続を捨てない実装なので可能 |
| `int8` | `Number` へ。安全整数を超えたら `Database integer exceeds supported range` | テキストで受け、呼び出し側で解析 |
| 列名 | 行オブジェクト (`SELECT *` の結果を応答にそのまま展開する箇所あり。例 `GET /api/checkin` の `{ ...row, vantanProfile }`) | 列名なし。C++ では列を明示して JSON のキー順を Node 版 (表の列順) に合わせる |
| 行数 | 無制限 (主な一覧は `LIMIT 500` / `LIMIT 200`) | 1 文 1024 行まで。`LIMIT` の無い一覧 (ゲートウェイ一覧など) が超えると `500` |

## 12. Aedilis で multipart は要るか

要る。`POST /api/checkin/gps` (`server/routes/checkin.ts`) は `c.req.parseBody()` で `multipart/form-data` を読む。

- 欄: `locationStatement` `lat` `lon` `accuracyM` `positionAt` (文字列) と `photo` (ファイル。`photo.type` が `image/jpeg` か `image/heic`、0 バイト超 `MAX_PHOTO_BYTES` = `10 * 1024 * 1024` 以下、先頭の magic が型と一致)
- 本文全体の上限は `GPS_BODY_LIMIT_BYTES = MAX_PHOTO_BYTES + 64 * 1024` (10,551,296 バイト)。超過は `413` `{"error":"photo_invalid"}`。解析失敗は `400` `{"error":"invalid_input"}`
- 順序: `requireAuth` (401) → 利用者単位のレート制限 `GPS_RATE_LIMIT = { limit: 5, windowMs: 60000 }` (`429` `{"error":"rate_limited"}`) → 本文上限 → 解析
- 送り手: `public/src/` の画面は写真を送らない (`public/src/` に `FormData` や `checkin/gps` の参照は無い)。GLAB の出席プラグインが利用者のトークンのまま中継する (`checkin-spike/CONTRACTS.md` §6 G3、`spec/interface/rest-api.md`)。テスト `test/gps-checkin-route.test.ts` は `FormData` で送っている
- 他の経路は JSON 本文。会議系は `content-type` が `application/json` で始まらなければ `400` (`JSON形式で送信してください`)

Portus にこれを満たす部品は無い。必要なのは (a) multipart の解析器 (境界・`Content-Disposition` の `name` / `filename`・部分ごとの `Content-Type`)、(b) この経路だけ 10,551,296 バイトまで受け、他は小さい上限に留めるルート単位の本文上限、(c) 認証・レート制限を本文受信より前に判定するか、少なくとも上限超過の応答を Node 版の JSON に揃えること、(d) この経路で `merge_body` を走らせないこと (§13 の G8・G9)。Hono の `parseBody` は同名欄が複数あると最後の値を使うとみられ、段階 5 の突合で確かめる。

## 13. Aedilis 移植に対する不足 (GAPS)

「置き場所」は推奨。親文書の決定 (Ed25519・PASETO・静的配信・PostgreSQL 接続層は Portus) に合わせ、他の Portus 利用者 (Actio・Memoria など) も使う汎用部品は Portus、Aedilis 固有の業務規則は Aedilis に置く。シグネチャは提案で、未実装。

| ID | 不足 | Aedilis の該当箇所 | 推奨の置き場所 | 段階 |
|---|---|---|---|---|
| G1 | 静的配信 | `serveStatic({ root: './public' })`、`/` → `public/index.html`、`meetingPages` の `public/meetings.html` | Portus `http.hpp` (決定済み) | 0 |
| G2 | 一致しない要求の応答の差し替え | `notFound`: `/api/` 始まりは `404` `{"error":"not_found"}`、他は `302` で `/` へ | Portus `HttpServerOptions` | 0 |
| G3 | CORS (全経路の preflight と全応答への付与) | `cors({ origin: '*', allowMethods: [...] })` | Portus `HttpServerOptions` | 0 |
| G4 | Ed25519 検証 (生 32 バイト鍵、SPKI PEM 鍵、PEM の型判定) | `auth.ts`、`checkin/attestation.ts`、`checkin/location-statement.ts` | Portus `crypto.hpp` (決定済み) | 0 |
| G5 | PASETO v4.public 検証と公開鍵の定期取得 | `auth.ts` (`V4.verify`、6 時間ごとの取得) | Portus 共通認証部品 (決定済み、Actio と共用) | 0 |
| G6 | 定数時間比較、厳密な base64url 復号 | `timingSafeEqual` 4 か所 (`booking-access/context.ts`、`checkin/gateway-token.ts`、`meet/oauth.ts`、`meetings/device-identity.ts`)、`Buffer.from(s, 'base64url')` | Portus `crypto.hpp` | 0 |
| G7 | Cookie の解析と `Set-Cookie` の組み立て | `hono/cookie` (会議ログイン・端末識別・Managed Meet の state・Discord 回答者)、`cernere_token` | Portus `http.hpp` (推奨) | 3・6・7 |
| G8 | multipart/form-data の解析と、経路ごとの `merge_body` 抑止 | `POST /api/checkin/gps` | Portus (推奨。Lorica の `input_budget` を受け取る形) | 5 |
| G9 | ルート単位の本文上限と、上限超過・拒否応答の差し替え | GPS 10,551,296、会議 131072 (`入力が大きすぎます`)、Managed Meet 8192、GLAB 委譲 64KiB | Portus `RouteDef::meta` か専用欄 | 5〜8 |
| G10 | 生の要求ターゲット (パス + クエリ) を `RequestContext` に | `url.pathname + url.search` を GLAB の HMAC (`verifyBookingContext`)・委譲の `path` / `resource` に使う | Portus `RequestContext` | 3・8 |
| G11 | `HEAD` を `GET` のルートで受ける | Hono の `app.get` の既定動作 | Portus (選択式) | 1 |
| G12 | 相手の切断・取り消しをハンドラが知る手段 | `c.req.raw.signal` (GLAB 委譲・Managed Meet) | Portus (優先度低。期限で代替可) | 7・8 |
| G13 | WebSocket クライアントの `Sec-WebSocket-Protocol`・任意ヘッダ・`wss://` | `CernereProjectClient` (`bearer, <JWT>`) | Portus `ws.hpp` | 3 |
| G14 | JSON 数値の最短表記 | `float8` 列・座標を含む応答 | Portus `json.cpp` (`std::to_chars`) | 1 |
| G15 | ISO 8601 の解析、JS `Number()` 互換の数値解析 | `positionAt`、PASETO の `exp` / `iat` / `nbf`、multipart の数値欄 | Portus `util.hpp` (推奨) | 3・5 |
| G16 | Vestigium 形式の `LogSink` | `installVestigium({ serviceCode: 'ae', captureConsole: true })` | Portus `log.hpp` (推奨。他の移行サービスも使う) | 1 |
| G17 | 背景仕事の補助 (他スレッドから張れるタイマー、重なり防止付きの周期実行) | 公開鍵取得、outbox、再接続、Memoria 通知 | Aedilis 側の小さな部品で足りる。共通化は任意 | 1・3・6 |
| G18 | 正常停止 (シグナル受信と送信中の応答の送り切り) | `SIGTERM` / `SIGINT` → outbox 停止 → `server.close` → DB を閉じる | Portus `HttpServer` とシグナル補助 | 1・9b |
| G19 | PostgreSQL: SQLSTATE、影響行数、接続方針の引数化、接続先 URL の引数化、`application_name` | `server/persistence/postgres.ts` | Portus (Actio から移設するとき) | 0・2 |
| G20 | Augur の C++ 実行時が利用側に公開されていない | `augur.contracts.json` の C-1〜 | Aedilis (親文書の決定どおり Actio `cpp/include/augur` と同じ形) | 1 |
| G21 | 同名ヘッダの連結取得 | GLAB 委譲の `headers.get(name)` を使う digest | Portus `Headers` (小) | 8 |

### G1 静的配信

Node 版の動作:

- `app.use('/*', serveStatic({ root: './public' }))` の後に `app.get('/', serveStatic({ path: './public/index.html' }))`。`public/` の直下 (`index.html` `checkin.html` `meetings.html` `style.css` `meetings.css` `meetings-controls.css` `favicon.ico` `favicon.svg` `apple-touch-icon.png` `manifest.webmanifest`) と esbuild の出力 (`app.js` `checkin.js` `meetings.js` とそれぞれの `.map`) を返す
- `/checkin.html` `/checkin.js` に `Cache-Control: no-store`
- `/meetings` `/meetings/` `/meetings.html` `/meeting/*` `/meetings.js` `/meetings.css` `/meetings-controls.css` に `Referrer-Policy: no-referrer`、`X-Frame-Options: DENY`、`X-Content-Type-Options: nosniff`、`Cache-Control: no-store`
- `GET /meeting/:id` は UUID 形 (`/^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$/i`) なら `public/meetings.html`、違えば `404` `会議URLが不正です` (text)。`/meeting/:id/` は `308` で `/meeting/<id>` へ。`/meetings?meeting=<id>` と `/meetings.html` `/meetings/` も `308`
- `root: './public'` は `public/src/` 以下の TypeScript ソースも返す (現行の動作)

推奨する Portus の形 (提案):

```cpp
struct StaticFileOptions {
	std::filesystem::path root;                 // 起動時に正規化して固定
	std::vector<std::string> allowed;           // 返してよい相対パス (起動時に列挙して固定) 。空なら root 直下の通常ファイルだけ
	std::size_t max_file_bytes;                 // 超えるファイルは返さない
	std::map<std::string, std::string> mime;    // 拡張子 → Content-Type
	std::string index = "index.html";
};
// ルート表に載せる 1 本の GET ハンドラを作る (フォールバックではなく、明示した表の 1 行として使う)
Handler static_files(StaticFileOptions options);
```

- 返す集合を起動時に列挙して固定し、要求のパスは表引きだけにする。`..`・絶対パス・区切り文字・NUL・シンボリックリンク・ディレクトリ・`max_file_bytes` 超過を拒否する (親文書「`public/` 配下だけを返し、パス逸脱・シンボリックリンク・巨大ファイルを拒否する」)
- ルーターにワイルドカードが無いので、(a) ファイルごとにルートを生成して表に足す、(b) 「一致しない GET」を G2 の差し替え口で静的配信へ回す、のどちらかになる。(a) は「表に書いたものだけが到達可能」の方針に沿うので推奨する
- `public/src/` の TypeScript を返すかは方針の判断が要る。移行は契約を変えない方針なので段階 1 は現行どおり返し、閉じるなら別変更にすることを推奨する
- MIME は `@hono/node-server` の `serveStatic` が使う表と突合して固定する。`Range` (206) や `ETag` / `Last-Modified` への対応の有無も同じく突合する (未確認)
- 応答は全量を 1 つの文字列にして送るので、ファイルは起動時に読み込んでおくか、要求ごとに上限付きで読む

### G2・G3 未一致の応答と CORS

- Portus は一致しない要求をミドルウェアに通さず `404` `not found.` を返す。Node 版は `/api/` 始まりに `404` `{"error":"not_found"}`、他に `302` `Location: /` を返し、どちらにも CORS の見出しが付く
- 提案: `HttpServerOptions` に `std::function<Reply(const RequestHead&)> not_found;` (既定は現行の応答) と、CORS の設定 (`allow_origin`、`allow_methods`、`allow_headers` 省略時は要求の `Access-Control-Request-Headers` を返す) を足す。CORS は preflight (`OPTIONS` + `Access-Control-Request-Method`) をルート表より前に `204` で返し、通常応答・`not_found`・`reject` の応答にも `access-control-allow-origin` を付ける。Hono `cors` の既定の見出し (`Vary`、`Access-Control-Max-Age` の有無など) は段階 1 で突合する
- フォールバックを入れない方針とは、「一致しないものを別のルートで処理しない」点で両立する (応答の形を変えるだけ)

### G4・G5・G6 Ed25519・PASETO・比較

提案 (`crypto.hpp` に追加。OpenSSL の `EVP_PKEY_ED25519` を使う):

```cpp
bool ed25519_verify(std::string_view public_key, std::string_view message, std::string_view signature);  // 鍵 32 バイト、署名 64 バイト
std::optional<std::string> ed25519_public_from_spki_pem(std::string_view pem);  // Ed25519 以外・不正は nullopt。戻り値は生 32 バイト
bool constant_time_equal(std::string_view a, std::string_view b);               // 長さ違いは false。CRYPTO_memcmp
bool base64url_decode_strict(std::string_view text, std::string& out);          // '=' 不可、[A-Za-z0-9_-] だけ、余りビット 0
```

PASETO v4.public (提案。`portus/paseto.hpp` など):

```cpp
struct PasetoVerifyOptions {
	std::string audience;                  // 空なら aud を見ない
	std::int64_t now_ms;                   // 検査に使う現在時刻
	std::string implicit_assertion;        // Aedilis は空
};
struct PasetoVerified { Json payload; std::string footer; };
std::optional<PasetoVerified> paseto_v4_public_verify(std::string_view token, std::string_view public_key, const PasetoVerifyOptions& options);

// 公開鍵の集合。ワーカーから同時に読み、背景仕事が差し替える
class PasetoKeyRing {
public:
	void merge(std::vector<std::pair<std::string, std::string>> kid_and_key);  // 既存の kid は置き換え、消さない
	std::optional<PasetoVerified> verify_any(std::string_view token, const PasetoVerifyOptions& options) const;
	std::size_t size() const;
};
```

- 検証: 先頭 `v4.public.`、本体を base64url 復号して末尾 64 バイトを署名、残りをメッセージ `m`。フッタは任意。`PAE(h, m, f, i)` (各要素の長さを最上位ビットを落とした LE64 で前置し、全体の個数も LE64) に Ed25519 検証。`m` は JSON オブジェクトとして解析
- claim: `paseto` 3.x (npm) の `V4.verify(token, key, { complete: true, audience })` が行う検査 (`iat` `exp` `nbf` の ISO 8601 解釈と現在時刻との比較、`aud` の一致) を同じ条件で固定する。細目は `paseto` のソースと公式テストベクタで突合する (親文書の段階 0 の回帰確認)
- `kind` が `user_for_project` であること、`sub` が文字列であること、`role` `displayName` `projectKey` の取り出し、`AEDILIS_ADMIN_IDS` による `isAdmin` は Aedilis 側の規則に置く
- 鍵の取得: `GET ${CERNERE_BASE_URL}/.well-known/cernere-public-key` の `{"keys":[{"kid":"...","public_key":"<標準 base64>"}]}`。復号して 32 バイトでない鍵は `[auth] skipped kid=<kid> (length=<n>)` を出して飛ばす。取得失敗は `[auth] refresh failed: <msg> (cache=<n>)` を出して既存の鍵を使い続ける。鍵は消さない。検証は kid を選ばず全鍵を順に試す (Node 版と同じ)
- 取得部品は `fetch_json` と背景タイマーを組み合わせる。Portus 側に置く場合、取得先 URL と周期を引数にし、Cernere 固有の経路名は Actio と Aedilis の呼び出し側が渡す形を推奨する

### G7 Cookie

提案 (`http.hpp`):

```cpp
// Cookie ヘッダ (同名ヘッダが複数なら "; " で連結した上で) を名前→値にする。値に % があれば decodeURIComponent 相当で復号
std::map<std::string, std::string> parse_cookies(const Headers& headers);
struct SetCookieOptions {
	std::string path = "/";
	std::string domain;
	std::optional<std::int64_t> max_age;   // 秒
	bool http_only = false;
	bool secure = false;
	std::string same_site;                 // "Strict" / "Lax" / "None" / 空
};
std::string set_cookie_header(std::string_view name, std::string_view value, const SetCookieOptions& options);  // 値は encodeURIComponent 相当
std::string delete_cookie_header(std::string_view name, const SetCookieOptions& options);                       // Max-Age=0
```

属性の並び・`deleteCookie` の出力・`maxAge` の上限検査は `hono/cookie` の出力と突合して合わせる。

### G8・G9 multipart と本文上限

- multipart 解析器は、境界の長さ・部分の数・各部分のヘッダ長・欄の値の長さを Lorica の `input_budget` で確保前に消費させる形にする。写真は解析後もメモリ上だけで扱い、保存・ログ出力しない (親文書の段階 5)
- 本文上限は `RouteDef::meta` の印 (例 `"maxBodyBytes"`) をサーバーがヘッダ部の段階で読み、ルート一致後・本文受信前に判定する。超過時の応答は経路ごとに差し替えられるようにする (GPS は `413` `{"error":"photo_invalid"}`、会議は `413` `{"error":"入力が大きすぎます"}`、Managed Meet は Hono `bodyLimit` の既定応答)。`max_body_bytes` はサーバー全体の上限として残す
- ルート単位の上限が無いまま全体を 10,551,296 バイトに上げると、全経路が認証前に 10MiB の本文を受け、`max_connections` 1024 本で最大約 10GiB を抱えうる。Portus の改修が入るまで GPS 経路を移さない
- 認証とレート制限を本文受信より前に行う Node 版の順序は、ヘッダ部の段階でミドルウェアを走らせる仕組みが要る。難しければ、本文を受けた後でも 401 / 429 を先に判定して返すことで応答の契約は保てる

### G10・G11・G12 要求の情報

- `RequestContext` に `std::string target;` (要求行のパス + クエリをそのまま) を足す。GLAB の HMAC は `new URL(c.req.url)` の `pathname + search` に対して取られるので、WHATWG URL の直列化と生の要求行が一致しない入力 (非 ASCII・空白・`"` などを含むパスやクエリ、`.` `..` の区切り) の扱いを段階 3 で決める。GLAB が ASCII で正規化済みのターゲットだけを送るなら、生の値で一致する
- `HEAD` は `HttpServerOptions` の選択式で `GET` のルートに回し、本文を省く (`serialize` の `head_only` は既に在る)
- 取り消しは `std::shared_ptr<std::atomic<bool>>` のような印を `RequestContext` に持たせ、接続が閉じたらループが立てる形が最小

### G13 WebSocket クライアント

- 提案: `connect_websocket(EventLoop&, const std::string& url, const WebSocketClientOptions&)`。`WebSocketClientOptions` に `std::vector<std::string> protocols`、`HeaderList headers`、`max_payload`、`connect_timeout_ms` を持たせ、応答の `Sec-WebSocket-Protocol` が送ったものの 1 つであることを確かめる
- `wss://` は非ブロッキングの TLS が要るため Portus は意図的に持たない (`docs/cpp-review.md`)。`CERNERE_BASE_URL` が HQ・AWS とも loopback の `http://` なら `ws://` で足りる。`https://` の拠点があるなら、(a) Portus に TLS 付きクライアントを足す、(b) その拠点だけ loopback の Cernere 経路を使う、のどちらかを段階 3 で決める
- Cernere の `ping` (`{"type":"ping","ts":...}`) への `pong` 返信、`module_request` の `request_id` 対応表と 10 秒の期限、切断時の全保留失敗、5 秒後の再接続は Aedilis 側の部品に置く。ワーカー上のハンドラは応答を `std::future` などで待つ

### G14・G15 JSON と解析の補助

- `dump_number` を `std::to_chars` の最短表記に変え、JS と違う指数表記 (`1e-07` と `1e-7`、`1e+21` 以上) だけを JS に合わせる。Portus の既存利用者の出力も変わるため、Portus の PR で Node 版 Portus と照合する
- `util.hpp` に `std::optional<std::int64_t> parse_iso8601_ms(std::string_view)` と `std::optional<double> js_number(std::string_view)` (空白の除去、空文字は 0、16 進 `0x` の扱いなど `Number()` の規則) を足す。`Date.parse` は実装依存の形式も受けるので、Aedilis が実際に受ける形 (`positionAt` は端末の ISO 文字列、PASETO は ISO 8601) に絞って仕様を決める

### G16 Vestigium 形式のログ

- 提案: `class VestigiumSink : public LogSink` (`logs_dir`、`service_code` を受け、`<logs_dir>/<service_code>/YYYY-MM-DD.jsonl` に `{"ts":...,"level":...,"service":...,"channel":...,"msg":...,"pid":...,"ctx":{...}}` を書く)。`LogRecord::fields` を `ctx` に入れ、`warn` 以上を `channel` `stderr` にする。`service_code` は `^[a-z0-9][a-z0-9_-]{0,63}$`
- 置き場所は `VESTIGIUM_LOGS_DIR`、無ければ `<cwd>/logs` (Node 版と同じ)。標準出力への出力も残す (Vestigium は元の `console` にも書く)
- Vestigium の JSONL 仕様の正本は Vestigium の `DESIGN.md` §2.2。Portus に置く場合も仕様の変更は Vestigium と Concordia の読み取り側に合わせる

### G18 正常停止

- Portus に無いもの: (a) POSIX の `SIGTERM` / `SIGINT` と Windows のコンソール制御 (`SetConsoleCtrlHandler`) をまとめてループへ渡す補助。`examples/hello_server.cpp` は `std::signal` でループを止めるだけで、Windows の `SIGTERM` は外部プロセスからは届かない。(b) `HttpServer` の drain (待ち受けを止める → 新しい要求を読まない → 実行中の応答を期限付きで送り切る → 閉じる)
- Excubitor が HQ (Windows) でサービスをどう止めるか (コンソール制御・プロセス終了) を段階 9b の前に確かめ、受け取れる停止の合図に合わせる
- 停止の順序は Node 版に合わせる: outbox を止める → Composite・会議ルーターを破棄 → Cernere プロジェクトクライアントを閉じる → HTTP を drain → DB プールを閉じる → `Logger::flush`。外向き `fetch` は取り消せないので、停止の最長時間は各呼び出しの `timeout_ms` に縛られる。親文書の切り替え条件 (outbox の未送信と書き込み中の要求が無いことの確認) と合わせて運用する

### G19 PostgreSQL 接続層の移設時の要件

- 例外の型に SQLSTATE を持たせる (例 `class DbRejected : public std::runtime_error { std::string sqlstate; }`)。値・詳細文は含めない (Node 版も分類コードだけを残す)
- 影響行数を返す口 (例 `DbConnection::execute_count(const DbQuery&, DbDeadline) -> std::uint64_t`、`PQcmdTuples`)
- `PostgresPolicy` を引数にした `make_postgres_pool(std::string url, PostgresPolicy policy)`。Aedilis は Node 版の値 (4 本、取得 5 秒、文 10 秒、遊休 30 秒) を渡す。`application_name` も方針に含める
- env を読む工場関数 (`makeInjectedPostgresPool` の `DATABASE_URL`) は Portus に入れず、各サービスが自分の env 名 (`AEDILIS_DATABASE_URL`) で URL を渡す
- Actio 側の接続層テスト (`actio_postgres_boundary`) が移設後も通ること (親文書の段階 0)

## 14. リスク

- Windows: Portus `README.md` は Windows 実機のビルドと実行を「未確認」としている。HQ (Windows) で `WSAPoll`・Winsock・`org.openssl.winstore://` (OpenSSL 3.2 以上が必要)・`_wfsopen` を含む全経路を段階 1 で確かめる
- 全体の本文上限: G9 の改修前に GPS 経路のために `max_body_bytes` を上げると、全経路で認証前に大きな本文を受ける
- 応答の照合: JSON の数値表記 (§6)、`content-type` の charset、`x-request-id` と `connection` の追加、拒否応答の本文 (`payload too large.` など) が Node 版とバイト単位で異なる。照合は解析後の値とステータスで行う
- 経路の解釈差: 末尾スラッシュ・空の区切りの同一視、`HEAD` / `OPTIONS` の 404、クエリの同名キーの後勝ち、`..` の非正規化、ボディによるクエリの上書き
- 外向き通信の差: 転送に従わない (Node の既定は従う)、名前解決に期限が無い、取り消しが無い、接続を使い回さない、プロキシ設定を見ない
- 待ち受け: 既定の `127.0.0.1` と Node 版 (全アドレス) の差。会場ゲートウェイ (Ostiarius) の `POST /api/checkin/gateway-verify` / `POST /api/checkin/events-summary` が LAN から直接届く構成なら届かなくなる
- DB: 1 文 1024 行の上限、64 パラメータの上限、列名なし (`SELECT *` の展開をやめて列を明示)、SQLSTATE と影響行数が無い (G19)
- ログ: Portus の `redact` は完全一致のキーだけを隠す。Vestigium の現行は隠さないので、移行で増える隠し (`key` という名前の欄など) と、隠れないもの (`clientSecret` など) の両方を確認する
- 環境変数: Windows の `get_env` は ANSI コードページで返す。`AEDILIS_DATA` や `VESTIGIUM_LOGS_DIR` に非 ASCII のパスを使うとログやデータの置き場所が化ける
- `public/src/` の公開: 静的配信を厳密にすると現行で返している TypeScript ソースが 404 になる (G1)
- Augur の契約ログ: Portus 内部と Aedilis の C++ 実行時が同じ `contracts.jsonl` に書く。日付境界 (JST) と書き込みの競合の扱いを Node 版の `server/lib/contract-runtime.ts` と揃える
