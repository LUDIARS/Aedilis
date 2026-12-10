# 参照: Actio の C++ 実装 (Aedilis 移行の手本)

[Aedilis サーバーの C++ 移行](../cpp-migration.md) (`AE-CPP-BACKEND`) の下調べ。Actio の C++ 移行 (`AT-PORTUS-BACKEND`、[portus-backend.md](../../../../Actio/spec/feature/portus-backend.md)) の実装を、Aedilis が写す型として記録する。

- 調査時点: Actio `main` 41bc865 (2026-12-03)、Portus `main` a3cf046 (2026-11-26)、Lorica 8ca65b8 (2026-11-28)。
- 読み取りだけで調べた。ビルド・CTest・サーバー起動はしていない。以下の挙動はソースから読み取ったもので、実行では確かめていない。
- 対象: `Actio/cpp/` の `CMakeLists.txt`、`include/`、`src/main.cpp`、`src/db/postgres_*`、`src/http/*`、`contracts/*.hpp`、`include/augur/contract_runtime.hpp`、`tests/*.cpp`、`augur.contracts.json`、`augur.inject.json`。あわせて `Actio/package.json`、`Actio/scripts/test-cpp.mjs`、Portus の `cpp/include/portus/{db,http,json,env,util}.hpp`・`cpp/src/paging/db.cpp`・`cpp/src/http/{server,body}.cpp`、Lorica の `include/lorica/{byte_view,input_budget,checked_size}.hpp`・`cmake/LoricaHardening.cmake`、Revisor の `src/ci.mjs`。

## 0. 要点

1. PostgreSQL 接続層は Portus の抽象 (`portus::DbPool` / `portus::DbConnection` / `portus::DbResult`) を libpq で実装した 4 ファイル (`postgres_policy`・`postgres_wire`・`postgres_connection`・`postgres_pool`) と公開ヘッダ `include/actio/postgres.hpp` からなる。中身はほぼ汎用で、Actio 固有なのは **固定の上限値 (`{10, 10s, 7000ms, 15s, 30s}`) とそれを固定値で検査する契約 C-29、env 名 `DATABASE_URL`、名前空間** だけ。Portus へ移すときは上限値を呼び出し側の引数にする。
2. Aedilis の Node 版 (`server/persistence/postgres.ts`) は `max: 4`・`connectionTimeoutMillis: 5000`・`statement_timeout: 10_000`・`idleTimeoutMillis: 30_000`・`application_name: 'aedilis'` で、SQLSTATE `23505` などを `SQLITE_CONSTRAINT_UNIQUE` へ写して業務側が使う。Actio の接続層は **SQLSTATE を捨て (`57014` 以外は `std::runtime_error("PostgreSQL statement rejected")`)、更新件数も返さず、`application_name` も付けない**。移設時に足す必要がある (§2.11、§7)。
3. Augur 契約は「`cpp/contracts/*.hpp` に述語を `inline const auto` で書く → `cpp/augur.contracts.json` に登録 → `augur inject` が関数本体を `::augur::invoke_observed(...)` で包む」の 3 段。観測結果は `VESTIGIUM_LOGS_DIR` の `contracts.jsonl` に追記され、引数と戻り値は記録しない (§3)。
4. ルートは `options.routes.emplace_back(method, path, lambda)` で表に足し、共通ラッパ `LocalRoutes` が「認可 → 本文の解析 → DB 取得 → 業務処理 → 例外を JSON に写す」を受け持つ。DB の期限切れ・切断は 503、業務エラーは `WriteError{status}` で返す (§4)。
5. テストは 1 ファイル 1 実行ファイルの自前 `require()` 方式。`portus::DbPool` を差し替えた固定データのプールと `portus::Router` を直接呼ぶ形で、ソケットも DB も使わない (§5)。
6. `main.cpp` は env 検査 → ルート表 → `EventLoop` + `HttpServer` → `listen(port, "127.0.0.1")` → `loop.run()` の順。readiness 経路・CORS・静的配信・停止処理は無い。Aedilis は待ち受けアドレス、`allowed_hosts`、起動時の DB 検証 (`verifyPostgres`) で Actio と違う (§6)。

## 1. ビルドとテストの登録

### 1.1 `cpp/CMakeLists.txt`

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

| ターゲット | 種類 | ソース | リンク |
|---|---|---|---|
| `actio_health` | STATIC | `src/liveness.cpp` | PUBLIC `portus::portus` |
| `actio_postgres` | STATIC | `src/db/postgres_{policy,wire,connection,pool}.cpp` | PUBLIC `portus::portus`、PRIVATE `PostgreSQL::PostgreSQL` `Lorica::boundary` `Threads::Threads` (WIN32 は `ws2_32`) |
| `actio_concordia_http` | STATIC | `src/db/*` の業務処理 23 本と `src/http/{local_access,local_owner,concordia_catalog,concordia_routes,timetable,write_body}.cpp` | PUBLIC `portus::portus`、PRIVATE `Lorica::boundary`。MSVC は `/utf-8` |
| `actio_backend` | 実行ファイル | `src/main.cpp` | `actio_health` `actio_concordia_http` `actio_postgres` `Lorica::boundary` |
| `actio_*_test` (11 本) | 実行ファイル | `tests/*.cpp` | 各ライブラリ。`actio_postgres_test` だけ `PostgreSQL::PostgreSQL` と `src/db` を直接参照 |

- 業務ライブラリ `actio_concordia_http` は libpq にリンクしない。DB は `portus::DbConnection&` 経由だけで触るので、テストに libpq も DB も要らない。Aedilis もこの分離 (業務 + HTTP は Portus の抽象だけ、libpq は接続層だけ) を写す。
- 版は `file(READ "${CMAKE_CURRENT_SOURCE_DIR}/../package.json" package_json)` と `string(JSON actio_version GET "${package_json}" version)` で読み、`ACTIO_PACKAGE_VERSION` として埋め込む。実行時は `EXCUBITOR_SERVICE_VERSION` が優先 (§6)。Aedilis の版は現状 `server/corpus.ts` の `version: '0.2.0'` に固定で書かれており、package.json とは別。どちらを正本にするかは段階 1 で決める。
- 保護は **各ターゲットへ `lorica_harden_target(...)` を個別に適用**している。`lorica_harden_target_tree` は使っておらず、`tools/verify_binary.py` も呼んでいない。Aedilis の設計 (全ターゲットに `lorica_harden_target_tree`、ビルド後に `verify_binary.py`) は Actio より厳しいので、ここは Actio を写さない。
- Windows では `find_path(ACTIO_LIBPQ_DLL_DIR NAMES libpq.dll HINTS "${PostgreSQL_LIBRARY_DIRS}/../bin" REQUIRED)` で見つけた `libpq.dll` の場所を、`actio_postgres_boundary` だけ `ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:..."` で `PATH` の先頭に足す。実行ファイル `actio_backend` の配置で `libpq.dll` をどう見つけさせるかは未解決 (段階 6 の Excubitor 設定で扱う想定)。

### 1.2 `npm test` から CMake + CTest まで

`Actio/package.json`:

```json
"test": "vitest run",
"posttest": "node scripts/test-cpp.mjs",
```

npm の `posttest` は `test` が成功した時だけ走る。`scripts/test-cpp.mjs` の手順:

1. 作業場所 `LUDIARS_WORKSPACE` (既定は win32 で `E:/Document/Ars`、他は Actio の親) と `PORTUS_SOURCE_DIR` (既定 `<workspace>/Portus/cpp`) を決め、一時ディレクトリ `actio-ctest-*` を作る。
2. Windows の生成器は `-G "Visual Studio 18 2026" -A x64`。`PostgreSQL_ROOT` が未指定なら `%ProgramFiles%/PostgreSQL/<版>/include/libpq-fe.h` がある最新版を探して渡す (CMake の FindPostgreSQL が全版を探さないため)。
3. `Lorica_DIR` があればそれを使う。無ければ `LORICA_SOURCE_DIR` (既定 `<workspace>/Lorica`) を `-DLORICA_BUILD_PROTECTION=OFF -DLORICA_BUILD_CONTRACTS=OFF -DLORICA_BUILD_TESTS=OFF` で構成し、一時 prefix へ `cmake --install` して `-DCMAKE_PREFIX_PATH` で渡す。
4. `cmake -S cpp -B <tmp>/backend -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Release -DPORTUS_SOURCE_DIR=...` → `cmake --build ... --config Release` → `ctest --test-dir ... -C Release --no-tests=error --output-on-failure`。
5. 成否にかかわらず一時ディレクトリを消す。

Revisor は登録テスト (`name`・`command`・`args`・`cwd`・`timeoutMs`・`database`) を順に実行する (`Revisor/src/ci.mjs` の `runRegisteredTests`)。Actio の登録コマンドは `npm test` なので、Vitest と C++ の CTest が 1 行の登録テストとしてまとめて判定される。登録テストの環境からは本番向けの設定と DB の接続 URL が外され、`database: true` の印を付けた登録テストにだけテスト用の `TEST_DATABASE_URL` が渡る。Actio の CTest は DB を使わないので印は要らない。C++ のコード検査 (`cpp-code-check-ci.mjs`) は登録テストの前に別の行として走る。

Aedilis に写すときの注意:

- Aedilis の `npm test` は今 `vitest run` だけ。同じ `posttest` 方式なら Node 版のテストと C++ のテストが 1 行で判定される。段階 10 で Node 版を消した後も `npm test` を登録コマンドに残すなら、`test` 自体を C++ スクリプトにする。
- `LORICA_BUILD_PROTECTION=OFF` で Lorica を入れると `Lorica::protection` (`lorica::sealed_value`) が無い。設計どおり上限値に `sealed_value` を使うなら、この行を変える。
- 隔離 DB での Node 版との照合を登録テストにする場合は `database: true` の印が要る (照合の実行は人間の許可が前提)。

## 2. PostgreSQL 接続層 (a)

### 2.1 土台: Portus の `portus/db.hpp`

Actio の接続層は、Portus が定めた次の抽象を実装する。

| 名前 | 内容 |
|---|---|
| `DbDeadline` | `std::chrono::steady_clock::time_point`。すべての待ちに渡す絶対期限 |
| `DbText` | `std::optional<std::string_view>`。パラメーターとドライバーからの列値。`nullopt` が SQL NULL |
| `DbRow` | `std::vector<std::optional<std::string>>`。呼び出し側が受け取る所有権付きの行 |
| `DbQuery` | `{ std::string_view sql; std::vector<DbText> params; std::size_t max_rows; }`。借用は同期呼び出しの間だけ有効 |
| `DbTimeout` | 取得待ち・接続・文の実行が期限を超えた |
| `DbDisconnected` | 通信断。書き込みの結果が不明になり得る |
| `DbResult` | 1 クエリ分の受け皿。`append(const std::vector<DbText>&)` で行をコピーする。コピー不可、`DbConnection` だけが作れる |
| `DbConnection` | `query(const DbQuery&, DbDeadline)` (非仮想)、`begin`/`commit`/`rollback` (純粋仮想)、`execute` (private 純粋仮想) |
| `DbPool` | `acquire(DbDeadline)` が非 null の排他リースを返すか、期限内に例外を投げる |

上限 (定数): `db_max_sql_bytes = 64 * 1024`、`db_max_params = 64`、`db_max_value_bytes = 1024 * 1024`、`db_max_rows = 1024`、`db_max_columns = 128`、`db_max_result_bytes = 16 * 1024 * 1024`。

`DbConnection::query` (Portus `cpp/src/paging/db.cpp`) は、ドライバーへ渡す前に `valid_db_query` (Portus の契約 C-2) で SQL の空・長さ・NUL、パラメーター数・各値の長さと NUL、`max_rows <= db_max_rows` を検査し、不正なら `std::invalid_argument("invalid DB query")`、期限切れなら `DbTimeout("DB deadline expired")` を投げる。`DbResult::append` は行数が `max_rows` に達しているか列数が `db_max_columns` を超えると `std::length_error("DB result dimensions exceeded")`、値の長さか累計が上限を超えると `std::length_error("DB result byte limit exceeded")`。

注意: `max_rows` は「返ってくる行数の上限」で、0 にすると 1 行でも返った時点で `length_error` になる。`SELECT pg_advisory_xact_lock(...)` のように void を返す SELECT も 1 行返すので、Actio は `{key}, 1` と 1 を渡している。`LOCK TABLE` や行を返さない `INSERT`/`UPDATE`/`DELETE` は 0 でよい。

### 2.2 ファイルと公開 API

| ファイル | 公開する名前 | 役割 |
|---|---|---|
| `include/actio/postgres.hpp` | `std::unique_ptr<portus::DbPool> makeInjectedPostgresPool();` / `std::unique_ptr<portus::DbPool> makePostgresPool(std::string database_url);` | 外向けの唯一の入口 (名前空間 `actio`) |
| `src/db/postgres_policy.hpp/.cpp` | `struct PostgresPolicy { capacity; acquire_timeout; statement_timeout; keepalive_idle; idle_timeout; }`、`PostgresPolicy postgresPolicy();` | 上限値。名前空間 `actio::db` |
| `src/db/postgres_wire.hpp/.cpp` | `PgHandle` (`unique_ptr<PGconn, PQfinish>`)、`PgResult` (`unique_ptr<PGresult, PQclear>`)、`connectPostgres`、`requireTime`、`sendQuery`、`readResult`、`appendRow` | libpq の非同期 API と期限付きソケット待ち |
| `src/db/postgres_connection.hpp/.cpp` | `class PostgresConnection : public portus::DbConnection` | 1 物理接続上の文とトランザクション |
| `src/db/postgres_pool.cpp` | (無名名前空間) `PoolState`、`Lease`、`PostgresPool`、および `actio::makePostgresPool` / `actio::makeInjectedPostgresPool` の定義 | 遅延接続のプール |
| `contracts/postgres_policy.hpp` | `actio::contracts::postgres_policy` | 契約 C-29 の述語 |
| `tests/postgres.cpp` | — | CTest `actio_postgres_boundary` |

### 2.3 上限値 (`postgres_policy`)

```cpp
PostgresPolicy postgresPolicy() { ... return {10, 10s, 7000ms, 15s, 30s}; ... }
```

| 項目 | Actio | Aedilis の Node 版 (`server/persistence/postgres.ts`) |
|---|---|---|
| 接続数上限 `capacity` | 10 | `max: 4` |
| 取得 + 接続の期限 `acquire_timeout` | 10 秒 | `connectionTimeoutMillis: 5000` (接続確立だけ) |
| 文の上限 `statement_timeout` | 7,000 ms | `statement_timeout: 10_000` |
| TCP keepalive 開始 `keepalive_idle` | 15 秒 | 指定なし (pg の既定) |
| 待機接続の寿命 `idle_timeout` | 30 秒 | `idleTimeoutMillis: 30_000` |
| `application_name` | 付けない | `'aedilis'` |
| int8 の扱い | 文字列のまま返す (呼び出し側で変換) | `Number.isSafeInteger` でなければ `Database integer exceeds supported range` |

契約 C-29 (`contracts/postgres_policy.hpp`) は Actio の値そのものを検査する。

```cpp
inline const auto postgres_policy = augur::post_only([](const db::PostgresPolicy& policy) {
    using namespace std::chrono_literals;
    return policy.capacity == 10 && policy.acquire_timeout == 10s
        && policy.statement_timeout == 7s && policy.keepalive_idle == 15s;
});
```

### 2.4 通信 (`postgres_wire`)

- `connectPostgres(url, policy, deadline)`: `PQconnectStartParams` に `dbname=<URL>` (expand_dbname=1 なので URL として展開)、`options=-c statement_timeout=<ms>`、`keepalives=1`、`keepalives_idle=<秒>`、`client_encoding=UTF8` を渡す。`PQsetNoticeReceiver` で NOTICE を捨て、`PQconnectPoll` を `waitSocket` で回し、最後に `PQsetnonblocking(connection, 1)`。失敗はすべて `DbDisconnected("PostgreSQL connection failed")` で、接続文字列もサーバーのエラー文も例外に入れない。
- `requireTime(deadline)`: 期限を過ぎていれば `DbTimeout("PostgreSQL deadline expired")`。
- `waitSocket` (内部): Windows は `WSAPoll`、他は `poll`。残り時間をミリ秒に切り上げて 1 〜 `INT_MAX` に収め、`EINTR`/`WSAEINTR` は同じ絶対期限でやり直す。`PQsocket < 0` は `DbDisconnected("PostgreSQL socket unavailable")`、poll 失敗と `POLLNVAL` は `DbDisconnected("PostgreSQL socket poll failed")`。
- `sendQuery(connection, query, deadline)`: パラメーターを `std::optional<std::string>` にコピーして NUL 終端と NULL ポインターを作る。コピーの前に `lorica::input_budget({portus::db_max_result_bytes, portus::db_max_params, portus::db_max_params, 1})` へ値の長さ・1 要素・1 確保を `consume` し、超えたら `std::length_error("PostgreSQL parameter budget exceeded")`。`PQsendQueryParams` (全パラメーターをテキスト、結果もテキスト) と `PQsetSingleRowMode` に失敗したら `DbDisconnected("PostgreSQL command could not be sent")`。`PQflush` が残る間は書き込み待ちし、失敗は `"PostgreSQL command flush failed"`・`"PostgreSQL connection lost during send"`。
- `readResult`: `PQisBusy` の間 `waitSocket` → `PQconsumeInput` (失敗は `"PostgreSQL response read failed"`)。`PQgetResult` を返し、応答が尽きたら空の `PgResult`。
- `appendRow(row, result)`: 列数が `db_max_columns` を超えたら `std::length_error("PostgreSQL column limit exceeded")`。各列は `PQgetisnull` なら `nullopt`、そうでなければ長さを `db_max_value_bytes` と照合し (`"PostgreSQL field limit exceeded"`)、`lorica::byte_view::make(bytes.data(), bytes.size(), portus::db_max_value_bytes)` で範囲を表してから `string_view` にする。行全体を集めてから `result.append(fields)` でコピーするので、`PGresult` の寿命内に収まる。SQL NULL と空文字は区別される。

### 2.5 文とトランザクション (`PostgresConnection`)

```cpp
void PostgresConnection::run(const portus::DbQuery& query, portus::DbDeadline deadline,
                             portus::DbResult* rows, std::string_view command_tag) {
    deadline = std::min(deadline, std::chrono::steady_clock::now() + statement_timeout_);
    requireTime(deadline);
    if (!connection_) throw portus::DbDisconnected("PostgreSQL lease invalidated");
    auto outcome = Outcome::pending;
    try {
        sendQuery(*connection_, query, deadline);
        while (const auto response = readResult(*connection_, deadline)) {
            const auto seen = observeResult(*response, rows, command_tag);
            if (seen != Outcome::pending) outcome = seen;
        }
        if (PQstatus(connection_.get()) != CONNECTION_OK || outcome == Outcome::pending)
            throw portus::DbDisconnected("PostgreSQL response incomplete");
    } catch (...) {
        // A partially consumed response or uncertain write must never enter the idle pool.
        connection_.reset();
        throw;
    }
    if (outcome == Outcome::timed_out) throw portus::DbTimeout("PostgreSQL statement canceled");
    if (outcome == Outcome::rejected) throw std::runtime_error("PostgreSQL statement rejected");
}
```

- クライアント側の期限は「呼び出し側の期限」と「今 + `statement_timeout`」の早い方。サーバー側にも同じ値の `statement_timeout` を設定しているので、サーバーが先に取り消せば SQLSTATE `57014` が返る。
- `begin`: 物理接続が `PQTRANS_IDLE` でなければ `std::logic_error("PostgreSQL transaction already active")`。入れ子のトランザクション (SAVEPOINT) は扱わない。`BEGIN` を送り、応答タグが `BEGIN` であることを確かめる。
- `commit`: `PQTRANS_INTRANS` でなければ `std::logic_error("PostgreSQL transaction cannot commit")`。応答タグが `COMMIT` でなければ (中断済みトランザクションへの COMMIT はタグ `ROLLBACK` になる) `rejected` として `std::runtime_error` を投げる。「実際に確定した」ことだけを成功とする。
- `rollback`: `PQTRANS_IDLE` なら何もしない。

応答の分類 (`observeResult`) と接続の扱い:

| 状況 | 投げる例外 | 物理接続 |
|---|---|---|
| `PGRES_SINGLE_TUPLE` で受け皿が無い (BEGIN などに行が来た) | `DbDisconnected("Unexpected PostgreSQL transaction response")` | 破棄 |
| `PGRES_FATAL_ERROR` で SQLSTATE が `57014` | `DbTimeout("PostgreSQL statement canceled")` | 残す (応答を読み切っている) |
| `PGRES_FATAL_ERROR` でその他の SQLSTATE | `std::runtime_error("PostgreSQL statement rejected")` (SQLSTATE は捨てる) | 残す。トランザクション中なら中断状態 (`PQTRANS_INERROR`) |
| `PGRES_FATAL_ERROR` で SQLSTATE が無い | `DbDisconnected("PostgreSQL command response lost")` | 破棄 |
| `PGRES_COPY_*` などその他 | `DbDisconnected("Unsupported PostgreSQL command response")` | 破棄 |
| 送信・受信・期限切れ・`appendRow` の上限超過 | 各例外 (`DbTimeout`・`DbDisconnected`・`std::length_error`) | 破棄 (途中まで読んだ応答をプールに戻さない) |
| 応答後に `CONNECTION_OK` でない、または結果が確定しない | `DbDisconnected("PostgreSQL response incomplete")` | 破棄 |
| 破棄済みのリースで再度呼ぶ | `DbDisconnected("PostgreSQL lease invalidated")` | — |

仕様上の扱い ([portus-backend.md](../../../../Actio/spec/feature/portus-backend.md)): サーバーが応答を完了した SQL エラーは同じ接続でロールバックでき、通信断・クライアント側の期限切れ・応答上限超過は接続を破棄する。コミットの応答を受け取れなかったときは、対象 ID で結果を確かめてから再開する。

### 2.6 プール (`postgres_pool.cpp`)

- `PoolState`: `mutex`・`condition_variable`・待機接続の `vector<Idle{PgHandle, expires}>`・総数 `total_`。`policy` は構築時に `postgresPolicy()` から取る。
  - `checkout(deadline)`: `available_.wait_until(lock, deadline, 待機あり || total_ < capacity)`。期限切れは `DbTimeout("PostgreSQL pool wait expired")`。待機接続は後入れ先出しで取り、末尾が寿命切れなら残りも全部切れているとみなしてまとめて閉じ、枠を返す。待機接続が無ければ `++total_` して空の `PgHandle` を返す (接続はまだ作らない)。
  - `checkin(connection)`: `CONNECTION_OK` かつ `PQTRANS_IDLE` の接続だけを `now + idle_timeout` 付きで待機に戻す。それ以外 (トランザクション途中で手放したリースを含む) は閉じて `--total_`。`notify_one`。
- `Lease final : PostgresConnection`: 構築で `checkout`、破棄で `checkin`。`connect(deadline)` で `connectPostgres` を呼ぶ。
- `PostgresPool::acquire(deadline)`:

```cpp
deadline = std::min(deadline, Clock::now() + state_->policy.acquire_timeout);
requireTime(deadline);
auto lease = std::make_unique<Lease>(state_, deadline);
if (lease->connected()) return lease;

// libpq may resolve DNS synchronously. Keep its slot reserved until the
// connector exits, even when the caller's absolute deadline has passed.
std::packaged_task<std::unique_ptr<Lease>()> connect([lease = std::move(lease), deadline]() mutable {
    lease->connect(deadline);
    return std::move(lease);
});
auto result = connect.get_future();
std::thread(std::move(connect)).detach();
if (result.wait_until(deadline) != std::future_status::ready)
    throw portus::DbTimeout("PostgreSQL connect deadline expired");
requireTime(deadline);
return result.get();
```

  新しい物理接続は、切り離したスレッドで作る。libpq の名前解決が期限を超えても呼び出し側には期限時点で `DbTimeout` を返し、スレッドが終わるまで枠を占有する。遅れて成功した接続はリースの破棄で待機に入る。
- `makePostgresPool(database_url)`: 長さ 16 KiB (`database_url_limit = 16 * 1024`) 以下、NUL を含まない、`postgres://` か `postgresql://` で始まる、の 3 点だけを検査し、外れたら `std::invalid_argument("DATABASE_URL must be an injected PostgreSQL connection URL")`。ホスト・DB 名・ロールは見ない。接続はしない (遅延)。
- `makeInjectedPostgresPool()`: `makePostgresPool(portus::get_env("DATABASE_URL"))`。
- 閉じる API は無い。プールの破棄は `shared_ptr<PoolState>` の参照が切れた時点で、接続中のスレッドが残っていればそのスレッドが最後に解放する。

### 2.7 期限の流れ (Actio の HTTP 経路)

1. `concordia_routes.cpp` の `request_timeout = std::chrono::seconds(8)` で要求ごとの絶対期限 `Clock::now() + 8s` を作る。
2. `acquire` はその期限と `now + 10s` の早い方まで待つ (取得待ちと接続確立が同じ期限を共有)。
3. 各文は残り期限と `now + 7s` の早い方。サーバー側も 7,000 ms で取り消す。
4. 同じ期限を `begin`・各 `query`・`commit`・`rollback` に渡す。

### 2.8 env と設定の入力

| 入力 | 読む場所 | 扱い |
|---|---|---|
| `DATABASE_URL` | `main.cpp` (ローカルモード時) / `makeInjectedPostgresPool` | 空ならプールを作らず、DB を使う経路は 503。不正な形は起動失敗 |
| `ACTIO_LOCAL_MODE` | `readLocalMode` | 空・`0` で無効、`1` で有効、それ以外は起動失敗 |
| `PostgreSQL_ROOT` | ビルド時 (`test-cpp.mjs` が自動検出) | FindPostgreSQL の探索先 |
| `PORTUS_SOURCE_DIR`・`LORICA_SOURCE_DIR`・`Lorica_DIR`・`LUDIARS_WORKSPACE` | ビルド時 | §1.2 |

接続層自身が読む env は `DATABASE_URL` だけ。上限値はコードに固定。

### 2.9 汎用部分と Actio 固有部分

| 部分 | 汎用か | 理由・Actio との結合 |
|---|---|---|
| `postgres_wire` 全体 | 汎用 | libpq と Portus/Lorica だけに依存。`#include "postgres_policy.hpp"` で `PostgresPolicy` を受けるだけ |
| `PostgresConnection` | 汎用 | Actio の型・名前に依存しない |
| `PoolState`・`Lease`・`PostgresPool` | ほぼ汎用 | 上限値を `postgresPolicy()` から取る点だけが固定 |
| `postgresPolicy()` の値 `{10, 10s, 7000ms, 15s, 30s}` | Actio 固有 | Actio Node 版の `postgresOptions` に合わせた値 |
| 契約 C-29 | Actio 固有 | 値そのものを検査する |
| `makeInjectedPostgresPool()` の `DATABASE_URL` | Actio 固有 | Aedilis は `AEDILIS_DATABASE_URL` |
| 例外文の `"DATABASE_URL must be ..."` | Actio 固有 | env 名を含む |
| 名前 (`actio::`、`actio::db::`、camelCase) | Actio 固有 | Portus は `portus::` と snake_case (`get_env`、`db_max_rows`、`now_ms`) |
| `write_transaction.hpp` の `inWriteTransaction` | 汎用 | `begin` → 処理 → `commit`、失敗時は `rollback` を試みて元の例外を投げ直す。Portus に置ける |
| `write_transaction.hpp` の `lockTaskWrites` (`LOCK TABLE tasks ...`)、`planning_lock.hpp` の `lockTeamPlan` | Actio 固有 | 表名・ロックキーが Actio |

### 2.10 Portus へ移す場合の変更 (段階 0)

移すファイル:

| Actio (現在) | Portus (案) | 変更 |
|---|---|---|
| `cpp/include/actio/postgres.hpp` | `cpp/include/portus/postgres.hpp` | 公開 API を `portus::PostgresPolicy` (値は呼び出し側が渡す) と `make_postgres_pool(std::string url, PostgresPolicy policy)` にする。env を読む関数は置かない (Actio・Aedilis が各自の env 名で読む) |
| `cpp/src/db/postgres_policy.hpp/.cpp` | 公開ヘッダへ統合、または `cpp/src/db/postgres_policy.cpp` | 固定値の関数をやめ、妥当性 (`capacity >= 1`、各期限 > 0、`statement_timeout <= acquire` 等) の検査にする。`application_name` を項目に足す |
| `cpp/src/db/postgres_wire.hpp/.cpp` | `cpp/src/db/postgres_wire.*` | 名前空間・命名を Portus に合わせる。`application_name` を接続パラメーターへ |
| `cpp/src/db/postgres_connection.hpp/.cpp` | `cpp/src/db/postgres_connection.*` | SQLSTATE を持つ拒否例外 (後述) |
| `cpp/src/db/postgres_pool.cpp` | `cpp/src/db/postgres_pool.cpp` | `postgresPolicy()` の代わりに引数の policy。URL 検査の例外文から `DATABASE_URL` を外す |
| `cpp/contracts/postgres_policy.hpp` | Portus の契約 (`cpp/src/db/postgres_policy.contract.hpp` など、Portus の `augur.contracts.json` に新しい ID で登録) | 値の固定検査をやめ、妥当性の検査にする。Actio の C-29 は Actio 側の「Actio が渡す値」の契約として残すか廃止する |
| `cpp/src/db/write_transaction.hpp` の `inWriteTransaction` | `portus/db.hpp` か別ヘッダ | 汎用部分だけ。`lockTaskWrites` は Actio に残す |
| `cpp/tests/postgres.cpp` | `cpp/tests/postgres_test.cpp` (別実行ファイル) | Portus の `tests/test.hpp` の `TEST`/`CHECK` 形式に書き換える。libpq にリンクするため `portus_tests` とは別の実行ファイルにする |

CMake と依存:

- Portus は今 libpq に依存していない (`find_package(Lorica 0.1 CONFIG REQUIRED)`、`OpenSSL 3.0`、`Threads` のみ)。接続層を `portus` 本体に入れると、Portus を使う全リポに PostgreSQL の開発ヘッダと libpq が必要になる。`option(PORTUS_WITH_POSTGRES ...)` と別ターゲット (`portus_postgres` / 別名 `portus::postgres`) にして、Actio・Aedilis だけがリンクする形にする。Portus の方針 (ライブラリを同梱・ビルド時に取得しない) に沿って `find_package(PostgreSQL REQUIRED)` で事前導入物を使う。
- Portus の `CMakeLists.txt` は `CMAKE_CXX_STANDARD 17` で、ライブラリ自身は `target_compile_features(portus PRIVATE cxx_std_23)`。公開ヘッダは C++17 の利用者からも読まれる前提なので、Actio の接続層が使う `std::string::starts_with`・`contains` などは .cpp の中に閉じ、公開ヘッダには出さない。
- Portus の方針として ASan + UBSan と TSan の別ビルドでもテストを通す。プールは mutex・condition_variable・切り離したスレッドを使うので TSan の対象になる。
- Portus の Augur 実行時は `cpp/src/paging/augur/contract_runtime.hpp` の version=2、Actio は `cpp/include/augur/contract_runtime.hpp` の version=3 (`ContractSpec` に `double sample = 1.0` があり、標本抽出がある)。同じ実行ファイルに両方の版がリンクされると `augur::ContractSpec` などの定義が食い違う (ODR 違反)。Portus に契約を足す PR で `augur contracts runtime sync` により version=3 にそろえる。

Actio 側の追従 (独立 PR):

- `cpp/src/db/postgres_*` と `cpp/include/actio/postgres.hpp` を消し、`portus::postgres` にリンクする。`actio::makeInjectedPostgresPool()` / `makePostgresPool()` は「Actio の値 `{10, 10s, 7000ms, 15s, 30s}` を渡す薄い関数」として残すと、`main.cpp` と仕様の記述を変えずに済む。
- `actio_postgres_boundary` のうち、値の検査 (`policy.capacity == 10` ほか) は Actio に残し、合成行・期限切れ取得・設定不正の検査は Portus へ移す。
- 移設後も `actio_postgres_boundary` が通ることが、設計の段階 0 の回帰確認 (「Actio 側の接続層テストが移設後も通る」)。

Aedilis のために移設時に足すもの (§7 にも記載):

- 拒否された文の SQLSTATE (コードだけ。メッセージ・DETAIL は出さない) を例外で返す。Aedilis の `insertAttendance` は Node で `23505` → `SQLITE_CONSTRAINT_UNIQUE` を見て `'duplicate'` を返している。
- `application_name` (Node は `'aedilis'`)。
- 更新件数 (`PQcmdTuples`) は返さない。Aedilis は `server/db.ts:210` (`info.changes > 0`) と `server/meetings/outbox.ts:33` (`lease.changes`) で使うので、C++ では `RETURNING` で行を返させて数える。
- プールを閉じる手段 (停止時に待機接続を閉じ、切り離したスレッドの終了を待つ)。

## 3. Augur 契約の C++ 実行時 (b)

### 3.1 構成

| ファイル | 役割 |
|---|---|
| `cpp/augur.contracts.json` | 契約の台帳。`"version": 1`、`"contractsDir": "contracts"`、`"importFrom": "augur/contract_runtime.hpp"`。各契約は `id`・`criterion`・`symbol`・`file`・`module`・`mode` (`"observe"`)・`sample` (`1`) |
| `cpp/augur.inject.json` | `{"service": "actio", "include": ["src/**/*.cpp", "tests/task_read.cpp"], "rules": {"contract-wrap": true}, "importFrom": "augur/contract_runtime.hpp"}` |
| `cpp/contracts/<名前>.hpp` | 述語。名前空間 `actio::contracts` |
| `cpp/include/augur/contract_runtime.hpp` | ヘッダだけの実行時。先頭行 `// augur-contract-runtime version=3 sha256=...`。`augur contracts runtime sync` が Augur のテンプレートから生成するので手で直さない |

台帳の例:

```json
{
  "id": "C-29",
  "criterion": "C-29 postgresPolicy(): 接続上限 10、取得上限 10 秒、文実行上限 7 秒、TCP keepalive 開始 15 秒を返す",
  "symbol": "postgresPolicy",
  "file": "src/db/postgres_policy.cpp",
  "module": "contracts/postgres_policy.hpp",
  "mode": "observe",
  "sample": 1
}
```

### 3.2 述語の書き方

`augur::pre_only(pre)`・`augur::post_only(post)`・`augur::predicates(pre, post)` のどれかを `inline const auto` で置く。`pre` は引数、`post` は「戻り値, 引数...」を受ける (戻り値が void なら引数だけ)。返り値は `bool` (false で `"predicate failed"`)、`augur::Verdict` (`augur::pass()` / `augur::fail(reason)`)、文字列 (空文字は違反なし) のどれか。

```cpp
// contracts/liveness.hpp
namespace actio::contracts {
inline const auto live_status = augur::post_only(
    [](const portus::Json& body, const std::string& version, std::int64_t epochMs) {
        return body.at("status").as_string() == "ok"
            && body.at("service").as_string() == "actio"
            && body.at("version").as_string() == version
            && body.at("timestamp").as_string() == portus::iso_time(epochMs);
    });
}
```

Actio の述語は応答の形 (項目数・固定値・null か) を検査するものが多い。例: C-31 は `profile.members().size() == 8` と各項目、C-38 は `result.members().size() == 1 && result.at("ok") == portus::Json(true)`、C-30 は許可した要求に転送ヘッダーが無く `sec-fetch-site` が `none`/`same-origin` であること。

### 3.3 注入後のコード

元は普通の関数を書き、`augur inject` が次の形に書き換える (1 行に詰まるのは注入の出力で、手で整形しない)。

```cpp
#include "actio/liveness.hpp"
#include "portus/util.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:63e3bff0 */
#include "../contracts/liveness.hpp" /* augur-inject:contract-predicate:1f5e6426 */

namespace actio {
portus::Json liveStatus(const std::string& version, std::int64_t epochMs) { return ::augur::invoke_observed(::augur::ContractSpec{"C-28", "20bfcbd1", "src/liveness.cpp:5"}, actio::contracts::live_status, [&]() -> portus::Json { /* augur-inject:contract-wrap:20bfcbd1 */
    return portus::Json::object({
        {"status", "ok"}, {"service", "actio"},
        {"version", version}, {"timestamp", portus::iso_time(epochMs)}
    });
}, version, epochMs); /* augur-inject:contract-end:20bfcbd1 */ }
}
```

- `ContractSpec{契約 ID, 注入 ID, 位置}`。`invoke_observed` は本体ラムダを実行し、関数の引数を左辺値として述語へ渡し、戻り値をそのまま返す。
- `tests/` 内の補助関数にも契約を付けられる (C-55 `matchesTaskPageOrder` は `tests/task_read.cpp`)。`augur.inject.json` の `include` にそのファイルを挙げる。

### 3.4 観測と記録

- 記録先は `VESTIGIUM_LOGS_DIR` (未設定なら `<cwd>/logs`) の `contracts.jsonl`。1 行の形は `{"time":"<ISO>","msg":"contract observed"|"contract violated"|"contract predicate threw","ctx":{"contract":"C-28","id":"20bfcbd1","where":"src/liveness.cpp:5","observed_at":"<ISO>","phase":"ok"|"pre"|"post","reason":"..."}}`。`reason` は違反と述語の例外の時だけ。**引数と戻り値は記録しない** (資格情報を含み得るため)。
- 違反は常に記録。成功の記録だけが `sample` (0〜1) で間引かれる。範囲外の値は全件記録。
- 日次の切り替えは JST の日付境界。前日分は `archive/contracts-YYYY-MM-DD.jsonl` へ移り、`augur contracts report` は読まない。保存日数は `AUGUR_CONTRACT_LOG_RETENTION_DAYS` (既定 7)。
- 記録の失敗・述語の例外は呼び出し元へ伝えない。観測が業務処理を変えない。
- テスト用に `augur::testing::now_override()` (エポックミリ秒) と `augur::testing::random_override()` (標本抽出の乱数) がある。
- 本体が例外で抜けた呼び出しは観測されない (`fn(args...)` の後で `observe` するため)。`WriteError` で 4xx を返す経路の違反は契約では捕まらないので、HTTP の応答はテストで確かめる。

### 3.5 Aedilis に写すときの注意

- Aedilis の TypeScript 版は `augur.contracts.json` (リポ直下、C-1〜C-6、`"importFrom": "../lib/contract-observer.ts"`) を持つ。Actio は C++ 用に `cpp/augur.contracts.json` を別に置いた。ところが Actio ではリポ直下 (TS) と `cpp/` (C++) で C-46〜C-53 と C-55 の ID が重複している (意味は別の契約)。Aedilis は、移植する契約 (C-1 `assertRequiredEnv`、C-2/C-4 `processCheckin`、C-3 `processGpsCheckin`、C-5/C-6 `MeetingSessions`) を同じ ID で引き継ぐなら「同じ判定基準・Node 版と同時に本番で動かない」ことを台帳に書き、新しい契約は TS と重ならない番号にする。
- 実行時ヘッダは Actio と同じ version=3 を `cpp/include/augur/` に置く。Portus 側が version=2 のままだと §2.10 の ODR 違反になる。

## 4. ルート・認可・JSON 入力 (c)

### 4.1 ルート表

ルートは `portus::HttpServerOptions::routes` に `RouteDef(method, path, handler)` を足す。パス変数は `{id}`、数値だけなら `{id:number}`。表に無いものは 404 で、親ルートへのフォールバックは無い。ハンドラは既定でワーカースレッド (`worker_threads = 4`) で動くので、DB の同期呼び出しをしてよい。

```cpp
void addConcordiaReadRoutes(portus::HttpServerOptions& options, bool localMode,
                            std::shared_ptr<portus::DbPool> pool) {
    auto reader = std::make_shared<LocalRoutes>(localMode, std::move(pool));
    options.routes.emplace_back("GET", "/api/auth/me", [reader](portus::RequestContext& request) {
        return reader->read(request, nullptr, "No token provided");
    });
    options.routes.emplace_back("GET", "/api/teams", [reader](portus::RequestContext& request) {
        return reader->read(request, listOwnerTeams, "Authentication required");
    });
    ...
    options.routes.emplace_back("GET", "/api/tasks/categories", ...);   // 固定パスを
    options.routes.emplace_back("GET", "/api/tasks/{id}", ...);         // 変数パスより先に置く
```

領域ごとに `addTeamAdminRoutes`・`addBacklogPlanRoutes`・`addGroupEventRoutes`・`addSprintWriteRoutes` へ分けて登録する。ただし `src/http/concordia_routes.cpp` は 494 行あり、単一責任の観点では大きい。Aedilis は Node のルーター単位 (`facilities`・`reservations`・`me`・`checkin`・`meetings`・`meet`・`glab/*`) で `add<領域>Routes` のファイルを分ける。

### 4.2 共通ラッパ `LocalRoutes`

```cpp
constexpr auto request_timeout = std::chrono::seconds(8);

portus::Reply privateJson(const portus::Json& body, int status = 200) {
    return portus::json(body, status, {{"Cache-Control", "no-store"}});
}

portus::Reply error(std::string_view message, int status) {
    return privateJson(portus::Json::object({{"error", message}}), status);
}

struct LocalRoutes {
    bool enabled;
    std::shared_ptr<portus::DbPool> pool;
    std::atomic<bool> ownerProvisioned{false};

    portus::Reply authorize(const portus::RequestContext& request,
                            std::string_view unauthenticated) const {
        if (!enabled) return error(unauthenticated, 401);
        if (!allowsLocalOwner(request)) return error("local_access_required", 403);
        return portus::Reply::no_content();
    }

    template<class Operation>
    portus::Reply run(Operation operation, std::string_view unavailable = "Database unavailable") {
        if (!pool) return error(unavailable, 503);
        try {
            const bool needsAnchor = !ownerProvisioned.load();
            const auto deadline = Clock::now() + request_timeout;
            auto connection = pool->acquire(deadline);
            if (needsAnchor) {
                provisionLocalOwner(*connection, deadline);
                ownerProvisioned.store(true);
            }
            return operation(*connection, deadline);
        } catch (const portus::DbTimeout&) {
            return error(unavailable, 503);
        } catch (const portus::DbDisconnected&) {
            return error(unavailable, 503);
        }
    }

    template<class Operation>
    portus::Reply write(const portus::RequestContext& request, std::string_view unauthenticated,
                        Operation operation) {
        const auto access = authorize(request, unauthenticated);
        if (access.status != 204) return access;
        try {
            const auto input = parseWriteBody(request.body);
            return run([&](portus::DbConnection& connection, portus::DbDeadline deadline) {
                return operation(connection, deadline, input);
            });
        } catch (const WriteError& invalid) {
            return error(invalid.what(), invalid.status);
        }
    }
};
```

型として写すもの:

- 認可 → 本文の解析 → DB の取得、の順。拒否と不正な本文では DB のリースを取らない (テストで `leases == 0` を確かめる)。
- 認可の結果を `Reply::no_content()` (204) を「通過」の印として返し、呼び出し側が `status != 204` で打ち切る。
- 応答は `{"error": message}` と `Cache-Control: no-store`。
- DB の `DbTimeout`/`DbDisconnected` は 503。`WriteError` は自分の `status`。それ以外の例外 (`std::runtime_error("PostgreSQL statement rejected")`、`std::length_error` など) は捕まえず、Portus が `text("internal error.", 500)` にしてログに `err` として `what()` を出す。Aedilis の Node 版は `meetings/routes.ts` などの `onError` で JSON の 503 (`'処理結果を確認できませんでした。再送前に現在の状態を確認してください'` など) を返しているので、Aedilis の領域ごとのラッパでは残りの例外も捕まえて Node 版と同じ JSON にする。
- Node の検査順を保つため、本文の解析失敗を一度保持し、権限の確認 (403) の後で返す形がある (`group`・`reorder`・`patchSettings`)。

```cpp
// Group routes check membership (403) before the event or the body, as Node does.
template<class Operation>
portus::Reply group(const portus::RequestContext& request, bool readsBody, Operation operation) {
    const auto access = authorize(request, "Authentication required");
    if (access.status != 204) return access;
    std::optional<WriteError> invalidBody;
    portus::Json input;
    if (readsBody) {
        try {
            input = parseWriteBody(request.body);
        } catch (const WriteError& invalid) {
            invalidBody.emplace(invalid);
        }
    }
    const auto& id = request.params.at("id").as_string();
    try {
        return run([&](portus::DbConnection& connection, portus::DbDeadline deadline) {
            requireGroupMember(connection, deadline, id);
            const auto body = [&]() -> const portus::Json& {
                if (invalidBody) throw *invalidBody;
                return input;
            };
            return operation(connection, deadline, id, body);
        });
    } catch (const WriteError& invalid) {
        return error(invalid.what(), invalid.status);
    }
}
```

### 4.3 認可: `local_access` / `local_owner`

Actio の C++ 候補は Cernere のトークンをまだ扱わず、「ループバックからの直接接続 = 持ち主 `actio-local`」だけを認可する。Aedilis の認可 (Cernere PASETO・管理者判定・GLab 委譲) とは別物だが、外部入力の扱い方は参考になる。

`allowsLocalOwner(request)` (契約 C-30) の条件:

1. `request.remote_addr` が `::1`、または (`::ffff:` を外した) `127.x.y.z` の正準な数値表記 (先頭 0 の桁を拒否、各 0〜255)。
2. `request.path` が `/` で始まる。
3. `boundedDirectHeaders`: 全ヘッダーを `lorica::input_budget({header_budget, header_budget, 0, 0})` (`header_budget = 16 * 1024`) に名前+値の長さ (`lorica::checked_add`) で計上し、値を `lorica::byte_view::make(..., header_budget)` で範囲検査する。`cf-*`・`x-forwarded-*`・`forwarded`・`x-real-ip`・`via`・`true-client-ip` があれば拒否。
4. `localHost`: `host` がちょうど 1 個、使える文字だけ、`http://<host>` が `localhost` かループバック。
5. `localBrowserRequest`: `origin`・`sec-fetch-site`・`sec-fetch-mode` が重複しない。`origin` があればローカルの URL。`sec-fetch-site` は `same-origin` か `none` (無ければ `none`)。`sec-fetch-mode` が `no-cors` でない。

`readLocalMode()` は `ACTIO_LOCAL_MODE` を読み、`1` のとき `TUNNEL_TOKEN`・`CLOUDFLARE_TUNNEL_TOKEN` が空であること、`ACTIO_PUBLIC_URL`・`FRONTEND_URL` が空かループバックであることを確かめる。外れたら `std::invalid_argument` で起動を止める (`"ACTIO_LOCAL_MODE must be 0 or 1"`、`"Actio local mode must not run its own Cloudflare tunnel"`、`"<KEY> must be loopback in local mode"`)。

`localOwnerProfile()` (契約 C-31) は 8 項目の固定 JSON (`id`=`actio-local`、`name`=`Local user`、`email`=`""`、`role`=`general`、`localMode`=`true`、`access`=`loopback`、`major`=`null`、`calendarAccessId`=`null`)。`provisionLocalOwner` は `INSERT INTO users (id, created_at, updated_at) VALUES ($1, ...) ON CONFLICT (id) DO NOTHING` を最初の許可要求で 1 回だけ流し、成功後は `ownerProvisioned` で省く。

Aedilis への示唆: 認可は「要求 (`RequestContext`) だけを見る I/O の無い関数 + 契約」と「DB や鍵を使う部分」に分ける。Cernere PASETO の検証部品は Portus に足す予定 (設計の段階 0・3)。

### 4.4 JSON 本文の解析

```cpp
// src/http/write_body.cpp
portus::Json parseWriteBody(std::string_view body) {
    const auto bytes = std::as_bytes(std::span(body.data(), body.size()));
    if (!lorica::byte_view::make(bytes.data(), bytes.size(), portus::db_max_value_bytes))
        throw WriteError("Request body is too large", 413);
    if (!portus::utf8_valid(body)) throw WriteError("Invalid JSON body");
    try {
        auto parsed = portus::Json::parse(body, 32);
        if (!parsed.is_object() || !validDocument(parsed)) throw WriteError("Invalid JSON body");
        return parsed;
    } catch (const portus::JsonError&) {
        throw WriteError("Invalid JSON body");
    }
}
```

- 上限は `byte_view::make` の `maximum` で表す (1 MiB)。UTF-8 を検査してから、入れ子の深さ 32 で `portus::Json::parse`。トップがオブジェクトであること、全文字列 (キーを含む) に NUL が無いこと (`validDocument` が再帰で確認) を求める。
- `write_input.hpp` の補助: `WriteError(message, status = 400)`、`isInteger(value, min, max)` (整数値の JSON 数値だけ)、`validString` (NUL を含まない文字列)、`utf16Length` (JavaScript の `length` と同じ UTF-16 単位で数える。Node と同じ文字数上限を課すため)。
- 項目の読み方 (`task_write_input.cpp`): `field(input, "publicHidden", "public_hidden")` のように camelCase と snake_case の別名を受け、型が違えば `WriteError("public_hidden must be a boolean")` のような固定文で 400。明示 `null` と省略を区別する (`find` が `nullptr` なら省略)。
- 注意: 本文は `input_budget` を使わず、`byte_view` の上限と `Json::parse` の深さ上限だけで抑えている。Aedilis の設計は「リクエストごとに `input_budget` を作り、確保・展開・入れ子処理の前に `consume`」なので、Exif・multipart の解析では Actio より細かく予算を使う。

### 4.5 クエリ文字列

```cpp
// src/db/task_list_query.cpp
constexpr std::size_t queryBudget = 16 * 1024;

void checkQueryBudget(const portus::Json& query) {
    lorica::input_budget budget({queryBudget, queryBudget, 0, 0});
    for (const auto& [key, value] : query.members()) {
        const auto& text = value.as_string();
        const auto size = lorica::checked_add(key.size(), text.size());
        const auto bytes = std::as_bytes(std::span(text.data(), text.size()));
        if (!size || !lorica::byte_view::make(bytes.data(), bytes.size(), queryBudget)
            || !budget.consume(*size, 1, 0) || text.contains('\0'))
            throw std::invalid_argument("Invalid task list query");
    }
}
```

- `request.query` は Portus が作るオブジェクトで、`at(key)` は無ければ null、`as_string()` は文字列でなければ空文字を返す。Actio は検査を通した後、`query.at("sort").as_string()` のように読む。数値は `std::from_chars` で全体一致を確かめる (`"limit must be an integer between 1 and 500"`)。
- 日時は長さを 10〜35 文字に絞ってから `std::regex_match` にかけ、UTC ミリ秒へ正規化して文字列で SQL に渡す。
- 注意: Portus の `RequestContext::query` は「クエリ文字列 + ボディ (JSON オブジェクトか x-www-form-urlencoded) + パス変数」の合成で、同じキーはボディがクエリ文字列を上書きする (パス変数が最優先)。`merge_body` は Content-Type を見ないので、JSON でない本文 (multipart の写真など) もフォームとして分解される。GET は本文を持たないので Actio の一覧では問題にならないが、Aedilis の POST/PATCH でクエリ文字列を読む経路は、本文の影響を受けない読み方にする。

### 4.6 トランザクションと後処理

```cpp
// src/db/write_transaction.hpp
template<class Operation>
auto inWriteTransaction(portus::DbConnection& connection, portus::DbDeadline deadline,
                        Operation operation) {
    connection.begin(deadline);
    try {
        auto result = operation();
        connection.commit(deadline);
        return result;
    } catch (...) {
        // Preserve the original failure. The pool discards a lease left in a transaction.
        try { connection.rollback(deadline); } catch (...) {}
        throw;
    }
}
```

- 排他は `pg_advisory_xact_lock` で取る。Actio のチーム計画は `connection.query({"SELECT pg_advisory_xact_lock(hashtextextended($1, 0))", {key}, 1}, deadline)` (`key` は `"actio-planning:" + team`)。Aedilis の Node 版は書き込みトランザクションごとに `SELECT pg_advisory_xact_lock(17502, 2)` を取るので、C++ では「`inWriteTransaction` + このロック」を 1 つの関数にする。
- 例 (`task_delete.cpp`): トランザクション内で `LOCK TABLE tasks IN ROW EXCLUSIVE MODE` → `SELECT ... FOR UPDATE` → 権限・状態で `WriteError` (404/403/409) → `DELETE`。確定後にトランザクションの外でチームのクリティカルパスを再計算する。
- 通知 (`task_notifications.cpp`): 確定後に送信箱 `task_notifications` へ `INSERT ... ON CONFLICT(dedupe_key) DO NOTHING` で積む。失敗は `std::exception` を捕まえて `stderr` に `"Actio could not queue task notifications\n"` を出すだけで、確定済みの更新を失敗にしない。ID は `portus::uuidv4()`。Aedilis の会議 outbox も同じ「確定 → 重複キー付きで積む」の型に合う。
- Node 版の Aedilis は `transact` の入れ子を SAVEPOINT で実現し、文ごとにも SAVEPOINT を張るので、一意制約違反があってもトランザクションが続く。Actio の接続層は入れ子を扱わず (`begin` は `"PostgreSQL transaction already active"`)、拒否された文はトランザクションを中断状態にする。C++ では一意制約に頼る箇所を `INSERT ... ON CONFLICT DO NOTHING RETURNING ...` にして、0 行を「重複」として扱う。
- Node 版は 1 プロセス内の全 DB 操作を `ConnectionQueue` で直列化している。C++ はプールの容量とワーカー数まで並行して読む。書き込みは advisory lock で直列化されるので整合は保たれるが、読み取りの並行は Node 版と違う。

### 4.7 SQL で JSON を組み立てる

Actio は応答の形を PostgreSQL の `json_build_object(...)` で作り、時刻は `to_char(col, 'YYYY-MM-DD"T"HH24:MI:SS.MS"Z"')` で Node と同じ ISO 表記にして 1 列の JSON 文字列として受け取り、`portus::Json::parse` する (`task_projection.cpp` の `taskDocument`)。真偽値・数値・JSON 列の型が保たれる。Aedilis は時刻を数値 (ミリ秒) で持つ列が多いので、列ごとの変換表を段階 2 で決める。

## 5. テストの書き方 (d)

- 1 ファイル 1 実行ファイル。`main` が 0 か 1 を返し、CTest の `add_test(NAME actio_<領域>_boundary COMMAND ...)` で登録する。フレームワークは使わず、各ファイルに次の補助を置く。

```cpp
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

int main() try {
    checkBoundary();
    checkRoutes();
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
```

- DB の差し替え: `portus::DbPool` を継承した固定データのプールと、その中の `portus::DbConnection` を書く。`execute` で SQL の部分文字列により分岐し、パラメーターと SQL の要点 (`ON CONFLICT(source, source_ref)`、`FOR UPDATE`、ロックキー) を `require` で確かめ、`result.append({...})` で行を返す。`begin`/`commit`/`rollback` は回数と「トランザクション中か」を記録する。期限が未来であること (`deadline > std::chrono::steady_clock::now()`) も毎回確かめる。

```cpp
struct FixturePool final : portus::DbPool {
    int leases = 0;
    bool unavailable = false;

    class Connection final : public portus::DbConnection {
    public:
        explicit Connection(FixturePool& pool) : pool_(pool) {}
        void begin(portus::DbDeadline) override { throw std::logic_error("unexpected transaction"); }
        void commit(portus::DbDeadline) override { throw std::logic_error("unexpected transaction"); }
        void rollback(portus::DbDeadline) override { throw std::logic_error("unexpected transaction"); }
    private:
        FixturePool& pool_;
        void execute(const portus::DbQuery& query, portus::DbDeadline deadline,
                     portus::DbResult& result) override {
            require(deadline > std::chrono::steady_clock::now(), "DB deadline must be in the future");
            if (query.sql.contains("FROM team_refs")) {
                result.append({"team-1", "first", "First team"});
            } else {
                throw std::logic_error("unexpected query");
            }
        }
    };

    std::unique_ptr<portus::DbConnection> acquire(portus::DbDeadline) override {
        ++leases;
        if (unavailable) throw portus::DbTimeout("test timeout");
        return std::make_unique<Connection>(*this);
    }
};
```

- HTTP はソケットを使わず、ルート表から `portus::Router` を作って `match` し、`RequestContext` を手で組んでハンドラを呼ぶ。

```cpp
portus::Reply send(const portus::Router& router, std::string_view method, std::string_view path,
                   std::string_view body, bool direct = true) {
    const auto match = router.match(method, path);
    require(match.has_value(), "write route missing");
    portus::RequestContext request;
    request.method = method;
    request.path = path;
    request.body = body;
    request.remote_addr = "127.0.0.1";
    request.headers.add("host", "localhost:17880");
    if (!direct) request.headers.add("x-forwarded-for", "127.0.0.1");
    request.params = match->params;
    return match->def->handler(request);
}
```

  この方法では Portus の `merge_body` (本文を `query` へ合成) と `run_guarded` (例外を 500 にする) を通らない。`task_write.cpp` では監査の失敗が `std::runtime_error` のままテストへ届くので、テスト側で捕まえて「確定していない・ロールバックした」ことを確かめている。

- 典型の検査項目 (`concordia_http.cpp`、`task_write.cpp`):
  - 転送ヘッダー付きの要求は 403 `local_access_required` で、`pool->leases == 0` (DB に届かない)。
  - 不正な本文 (`{"title":"\u0000"}`) は 400 で、DB を取らない。
  - `pool->unavailable = true` で取得が `DbTimeout` になると 503。復旧後は 200 で、持ち主の作成は 1 回だけ (`anchors == 1`)。
  - 作成 201、同一 `source/source_ref` の再送 200、他人のタスク 403、存在しない 404、版の競合 409。
  - 監査行の失敗で `commits` が増えず `rollbacks` が増え、`active == false` に戻る。
  - 応答本文を `portus::Json::parse(reply.body)` して項目を見る。
- 接続層のテスト (`tests/postgres.cpp`): `PQmakeEmptyPGresult(nullptr, PGRES_SINGLE_TUPLE)` と `PQsetResultAttrs`・`PQsetvalue` で NULL・空文字・`"ab"` の 3 列の行を合成し、`appendRow` が `{std::nullopt, std::string{}, std::string("ab")}` を作ることを確かめる。ほかに上限値、`postgresql://unused.invalid/actio` のプールに今の時刻を期限として `acquire` すると `DbTimeout`、空 URL で `std::invalid_argument`。実 DB には接続しない。
- 覆っていないもの: 実 libpq 接続 (期限・切断・`57014`・`COMMIT` タグの検査)、実ソケットの HTTP (413・421・500・送信完了)、サニタイザ。仕様は「隔離 PostgreSQL 上での Node 版との比較は切り替え前に行う」としている。

Aedilis の段階ごとに作るテストの型:

| 段階 | 実行ファイル (案) | 中身 |
|---|---|---|
| 1 | `aedilis_health_boundary`、`aedilis_startup_env_boundary` | DB 不通 503・正常時の項目、必須 env 欠落で変数名だけ |
| 2 | `aedilis_postgres_verify_boundary` | 接続先・ロール・必須列・移行受領の照合を、固定データのプールで成否ごとに |
| 3〜8 | `aedilis_<領域>_boundary` | Actio と同じ「差し替えプール + Router 直呼び」。認可拒否で DB を取らないこと、Node と同じステータスと JSON |
| 5 | Exif 解析の単体 | 壊れた Exif・巨大 IFD・循環オフセットを `input_budget` で拒否 (DB 不要) |

## 6. `main.cpp` の起動 (e)

```cpp
int main() try {
    const std::string injected = portus::get_env("EXCUBITOR_SERVICE_VERSION");
    const auto trimmed = portus::trim(injected);
    const std::string version(trimmed.empty() ? ACTIO_STRINGIFY(ACTIO_PACKAGE_VERSION) : trimmed);
    portus::HttpServerOptions options;
    options.allowed_hosts = {"localhost", "127.0.0.1", "[::1]"};
    options.routes.emplace_back("GET", "/api/health/live",
        [version](portus::RequestContext&) {
            return portus::json(actio::liveStatus(version, portus::now_ms()));
        });
    const bool localMode = actio::readLocalMode();
    std::shared_ptr<portus::DbPool> pool;
    if (localMode) {
        auto databaseUrl = portus::get_env("DATABASE_URL");
        if (!databaseUrl.empty()) pool = actio::makePostgresPool(std::move(databaseUrl));
    }
    actio::addConcordiaReadRoutes(options, localMode, std::move(pool));
    actio::addTimetableRoute(options);
    const int port = listenPort(portus::get_env("ACTIO_PORT"));
    portus::EventLoop loop;
    portus::HttpServer server(loop, std::move(options));
    server.listen(port, "127.0.0.1");
    loop.run();
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "Actio startup failed: %s\n", error.what());
    return 1;
}
```

- 版: `EXCUBITOR_SERVICE_VERSION` (前後の空白を除く) が空でなければそれ、空なら CMake が埋めた `ACTIO_PACKAGE_VERSION`。
- 死活 `GET /api/health/live` は DB を見ず、`{"status":"ok","service":"actio","version":...,"timestamp":<ISO>}` (契約 C-28)。readiness (`/api/ready`) は C++ 側にまだ無い。
- ポート: `ACTIO_PORT` を `lorica::byte_view::make(..., 5)` で 5 バイト以下に絞り、`std::from_chars` が全体一致して 1〜65535 のときだけ受ける。それ以外 (未設定を含む) は `std::invalid_argument("ACTIO_PORT must be a port between 1 and 65535")` で起動を止める。既定値は無い。
- 待ち受けは `127.0.0.1` だけ (IPv4 ループバック)。`allowed_hosts` が `localhost`・`127.0.0.1`・`[::1]` なので、それ以外の `Host` は Portus が 421 `misdirected request.` で拒否する (DNS リバインディング対策)。
- DB は遅延接続。起動時に DB へ繋がず、`DATABASE_URL` が空ならプール無しで起動し、DB を使う経路だけ 503 を返す。
- 例外は `"Actio startup failed: %s\n"` を `stderr` に出して終了コード 1。例外文は固定文で、URL や秘密を含まない。
- ログ: `HttpServerOptions::log` を設定していない。Portus には `DailyFileSink` があるが、Actio の C++ 候補はファイルログを構成していない。
- シグナル処理・停止処理 (`server.close()`、送信箱の停止) は無い。`loop.run()` が戻るまで動く。
- Portus の既定値のまま: `max_body_bytes = 1024 * 1024` (超過は 413 `payload too large.`)、`max_header_bytes = 16 * 1024` (431)、`max_connections = 1024`、`worker_threads = 4`、`max_pending = 1024` (溢れたら 503 `server busy.`)、`request_timeout_ms = 30000`、`keep_alive_timeout_ms = 5000`、`write_timeout_ms = 30000`。

Aedilis (Node 版 `server/index.ts`・`server/lib/env-bootstrap.ts`・`server/lib/database-bootstrap.ts`) との違い:

| 項目 | Actio C++ | Aedilis Node 版 | C++ 版で決めること |
|---|---|---|---|
| ポート | `ACTIO_PORT` 必須 | `Number(process.env.AEDILIS_PORT ?? 17502)` | 既定 17502 を残すか (ポートの正本は Excubitor catalog) |
| 待ち受け | `127.0.0.1` + `allowed_hosts` | `serve({ fetch: app.fetch, port: PORT })` (ホスト指定なし) | Aedilis は公開 URL (`AEDILIS_PUBLIC_URL`) とキオスク・ゲートウェイからの経路があるので、Actio の `allowed_hosts` をそのまま写すと公開ホスト名の要求が 421 になる |
| 必須 env | なし (`ACTIO_LOCAL_MODE` の整合だけ) | `CERNERE_BASE_URL`・`AEDILIS_PUBLIC_URL`・`CERNERE_PROJECT_CLIENT_ID`・`CERNERE_PROJECT_CLIENT_SECRET` (契約 C-1)。欠落は `[bootstrap] Missing required environment: <名前>` | C++ では `AEDILIS_DB_BACKEND` が `postgres` 以外なら起動前に失敗、`AEDILIS_DATABASE_URL` を必須にする |
| DB | 遅延接続 | 起動時に `verifyPostgres` (`current_database()` = `aedilis`、`current_user` = `aedilis_app`、必須列、`aedilis_transfer_receipt` の SHA-256)。URL もホスト `localhost`/`127.0.0.1`/`[::1]`、パス `/aedilis`、ユーザー `aedilis_app` に限る | 起動時に期限付きで同じ検査をし、失敗は固定文で終了 (URL を出さない) |
| 死活・準備 | `/api/health/live` (DB を見ない) | `/api/health` が `SELECT 1 AS healthy` を流し、失敗は 503 `{ ok: false, service: 'aedilis', version, databaseBackend }`、成功は `port`・`databaseBackend`・`defaultGatewayUrl` を含む 200 | Node と同じ項目。`databaseBackend` は常に `postgres` |
| CORS | なし | `cors({ origin: '*', allowMethods: ['GET', 'POST', 'PATCH', 'DELETE', 'OPTIONS'] })` | §7 |
| 未一致 | Portus の 404 `not found.` (text) | `/api/` 配下は `{ error: 'not_found' }` 404、それ以外は `/` へリダイレクト | §7 |
| 静的配信 | なし | `public/` を配信、`/checkin.html`・`/checkin.js` は `Cache-Control: no-store`、`/` は `public/index.html`、会議ページ (`meetingPages()`) | Portus に追加予定の静的配信 |
| 版 | `EXCUBITOR_SERVICE_VERSION` か package.json | `server/corpus.ts` の `'0.2.0'` | 正本を一本にする |
| 停止 | なし | `stopMeetingOutbox()`・`glabComposite.dispose()`・`meetingRouter.dispose()`・`cernereProjectClient.close()`・`server.close()` | 送信箱とバックグラウンド処理の停止順 |

## 7. Aedilis に足りないもの (Portus・共有部品)

設計で決定済みのもの (Ed25519、PASETO v4.public と公開鍵の定期取得、PostgreSQL 接続層の移設、静的配信) に加え、Actio の実装を読んで分かった不足:

1. 接続層の上限値が固定で、env 名も `DATABASE_URL` 固定。移設時に policy を引数化し、`application_name` を足す。
2. 拒否された文の SQLSTATE が失われる。`23505` (一意制約) などを、メッセージ抜きのコードとして例外で返す。
3. 更新件数を返さない。Aedilis の `changes` 利用 2 箇所は `RETURNING` へ書き換える (足すなら Portus の `DbConnection` の拡張)。
4. プールを閉じる手段が無い。
5. Portus の JSON の数値出力は整数以外を `"%.17g"` で書く (`0.1` が `0.10000000000000001` になる)。`JSON.stringify` の最短表記と違うので、緯度・経度・距離など float8 の応答が Node 版と一致しない。`std::to_chars` の最短表記にする。
6. Portus の本文上限は全体で 1 つ (`max_body_bytes`) で、超過はルートの判定より前に text の 413 `payload too large.` になる。Aedilis は経路ごとに上限と応答が違う (`/api/meet` は `bodyLimit({ maxSize: 8192 })`、`/api/meetings` は `131072` で `{ error: '入力が大きすぎます' }`、`/api/checkin/gps` は `MAX_PHOTO_BYTES + 64 * 1024` で `{ error: 'photo_invalid' }`)。GPS は認証と `rate_limited` の判定が上限より先。経路ごとの上限と、超過時の応答を決められる仕組みが要る。
7. multipart/form-data の解析が Portus に無い (GPS チェックインの写真)。Lorica の `input_budget` で部分数・ヘッダー長・本体長を課す解析器を共有部品として足す。
8. CORS が無い。ミドルウェアは一致したルートでしか動かないので、プリフライト (`OPTIONS`) と 404 に CORS ヘッダーを付けられない。Portus に CORS の設定を足すか、全経路に `OPTIONS` を表で書く。
9. 未一致の応答が text の 404 `not found.` で固定。Node 版は `/api/` 配下で `{ error: 'not_found' }`、他は `/` へのリダイレクト。Portus の方針 (フォールバックを入れない) を崩さずに、未一致時の応答だけを差し替える設定が要る。
10. ハンドラの例外は text の 500 `internal error.` になる。Node 版のルーター別 `onError` (JSON の 503) は Aedilis 側の領域ラッパで再現する。
11. Augur の C++ 実行時が Portus (version=2) と Actio (version=3) で違う。移設 PR で同期する。
12. 起動時検証・readiness の型が Actio に無い。`verifyPostgres` 相当は Aedilis で書く。

## 8. リスク

1. 接続層を Portus へ移すと、Actio の C-29 (固定値の契約) と `actio_postgres_boundary` が変わる。Portus の PR と Actio の追従 PR の順序を決め、移設後も Actio の CTest が通ることを確かめる。
2. Portus 本体に libpq を足すと、Portus を使う全リポのビルドに PostgreSQL の開発ヘッダが要る。別ターゲット・オプションにしないと他リポが壊れる。
3. Portus の公開ヘッダは C++17 の利用者にも読まれる。Actio の接続層は C++23 の機能を使うので、公開ヘッダへ出さない。
4. `max_rows` を実際の行数より小さくすると `std::length_error` になり、接続が破棄され 500 になる (void を返す `SELECT pg_advisory_xact_lock(...)` も 1 行)。
5. 一意制約違反はトランザクションを中断させる (Node 版は SAVEPOINT で続行)。`ON CONFLICT` へ書き換えずに移植すると、重複検知の挙動が変わる。
6. Node 版は 1 プロセス内の DB 操作を直列化している。C++ では読み取りが並行になる。
7. 例外で抜けた呼び出しは Augur に記録されない。4xx の契約はテストで担保する。
8. Actio は TS と C++ で契約 ID が重複している。Aedilis で同じことをすると `augur contracts report` で区別できない。
9. Windows では実行ファイルが `libpq.dll` を見つける必要がある。CTest は `PATH` を足しているが、本番の配置 (HQ) は未解決。
10. `test-cpp.mjs` の作り方は `LORICA_BUILD_PROTECTION=OFF` で Lorica を入れる。`lorica::sealed_value` を使うとビルドできない。
11. Actio は `lorica_harden_target` の個別適用で、`lorica_harden_target_tree`・`verify_binary.py` を使っていない。Actio をそのまま写すと Aedilis の受入条件 3 を満たさない。
12. プールの新規接続は切り離したスレッドで作る。停止時に接続中のスレッドが残り得る。TSan で確かめる。
13. Portus は本文を Content-Type に関係なく `RequestContext::query` に合成し、本文のキーがクエリ文字列を上書きする。multipart の写真本文もフォームとして分解される (処理量と、クエリ値の上書き)。
14. Aedilis の公開経路で Actio の `allowed_hosts` (ループバック名だけ) を写すと、公開ホスト名の要求が 421 になる。
