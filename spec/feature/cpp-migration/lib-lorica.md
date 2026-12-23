# Lorica API リファレンス (Aedilis C++ 移行用)

要件 `AE-CPP-BACKEND` ([C++ 移行](../cpp-migration.md)) の参照資料。Aedilis の C++ サーバーが使う Lorica の API と CMake 関数を、正本のソースから写して並べる。契約の正本は Lorica 側の文書で、この文書は要約と Aedilis への当てはめである。

- 読んだ版: Lorica `main` 8ca65b8 (2026-11-28、パッケージ版 0.1.0)、Portus `main` a3cf046、Actio `main` 41bc865、Aedilis 5289e15 相当。
- 読んだもの: Lorica の `README.md`、`include/lorica/*.hpp`、`cmake/*.cmake`、`CMakeLists.txt`、`spec/feature/{security-contracts,checked-apis,sealed-values,sealed-packs,memguard,sanitizers,contracts}.md`、`examples/consumer`、`tools/verify_binary.py`。Lorica を使う既存コードとして Actio `cpp/` と Portus `cpp/`。
- ビルド・テスト・ツールは実行していない。下のコード例はコンパイルしていない (schematic)。コンパイルと CTest は段階 1 以降、人間の許可を得てから行う。
- Lorica 自身の状態表記: 「Initial implementation; not a production-security certification. No existing service has been migrated.」(README `Status`)。

## 1. 部品と取り込み先

| 部品 | ヘッダ / モジュール | 最低標準 | リンク先 | 実体 |
|---|---|---|---|---|
| 長さ計算・範囲 | `<lorica/checked_size.hpp>` | C++17 | `Lorica::boundary` | ヘッダのみ |
| 範囲付きビュー | `<lorica/byte_view.hpp>` | C++17 | `Lorica::boundary` | ヘッダのみ |
| 要求ごとの予算 | `<lorica/input_budget.hpp>` | C++17 | `Lorica::boundary` | ヘッダのみ |
| 任意整数型の検査付き演算 | `<lorica/checked_integer.hpp>` | C++20 | `Lorica::boundary` | ヘッダのみ |
| バイト列カーソル | `<lorica/byte_reader.hpp>` | C++20 | `Lorica::boundary` | ヘッダのみ |
| 上限付き文字列操作 | `<lorica/bounded_text.hpp>` | C++20 | `Lorica::boundary` | ヘッダのみ |
| 読み取り専用の値 | `<lorica/sealed_value.hpp>` | C++17 | `Lorica::protection` | 静的ライブラリ (OS マッピング) |
| 読み取り専用の値の束 | `<lorica/sealed_pack.hpp>` | C++17 | `Lorica::protection` | 同上 |
| 契約 (C++26 の模倣) | `<lorica/contracts.hpp>`、`<lorica/contract_overlay.hpp>` | C++17 | `Lorica::contracts` | 共有ライブラリ (DLL / .so の配布が要る) |
| ビルド保護 | `LoricaHardening.cmake` | - | - | CMake 関数 |
| 外部注入 | `LoricaInject.cmake` | - | - | `CMAKE_PROJECT_TOP_LEVEL_INCLUDES` |
| 検証ビルド | `LoricaSanitizers.cmake`、`LoricaMemguard.cmake` | - | `Lorica::memguard` (Linux) | CMake 関数 |
| 成果物検査 | `tools/verify_binary.py` | Python 3 標準ライブラリ | - | パッケージには入らない (8 章) |

ヘッダを最低標準より下で使うと `#error` で止まる (例: `"lorica/byte_reader.hpp requires C++20 or newer"`)。Aedilis は C++23 なので全ヘッダを使える。名前空間は `lorica` (契約は `lorica::contracts`)。

## 2. C++ API

### 2.1 `checked_size.hpp` (C++17)

```cpp
namespace lorica {
[[nodiscard]] constexpr std::optional<std::size_t> checked_add(std::size_t left, std::size_t right) noexcept;
[[nodiscard]] constexpr std::optional<std::size_t> checked_multiply(std::size_t left, std::size_t right) noexcept;
[[nodiscard]] constexpr bool contains_range(std::size_t capacity, std::size_t offset, std::size_t length) noexcept;
}
```

- `checked_add`: `right > SIZE_MAX - left` なら空、それ以外は和。
- `checked_multiply`: `left != 0 && right > SIZE_MAX / left` なら空、それ以外は積 (0 を含む積は 0)。
- `contains_range`: `offset <= capacity && length <= capacity - offset`。和を作らないので溢れない。末尾の長さ 0 (`offset == capacity, length == 0`) は真。
- 引数は言語の規則で先に `size_t` へ変換される。負の `int` や `size_t` より広い値はここでは検出されない (`-1` は巨大な値になる)。`narrow` (2.2) か `-Wconversion -Wsign-conversion` で防ぐ。
- 全て `constexpr` なので、定数の上限計算をコンパイル時に検査できる (`static_assert(lorica::checked_multiply(a, b))`)。

### 2.2 `checked_integer.hpp` (C++20)

```cpp
namespace lorica {
template<class T> concept checked_integral;   // 整数型から bool・char・wchar_t・char8_t・char16_t・char32_t を除いたもの
template<checked_integral To, int&..., checked_integral From>
[[nodiscard]] constexpr std::optional<To> narrow(From value) noexcept;              // 表せなければ空
template<int&..., class T, same_checked_integral<T> U>
[[nodiscard]] constexpr std::optional<T> checked_add(T left, U right) noexcept;    // subtract / multiply / divide も同形
template<int&..., class T, same_checked_integral<T> U>
[[nodiscard]] constexpr T saturating_add(T left, U right) noexcept;                // subtract / multiply も同形
template<checked_integral To, int&..., checked_integral From>
[[nodiscard]] constexpr To saturate_cast(From value) noexcept;
}
```

- 二項演算は 2 つの被演算子が同じ型のときだけ呼べる。型が違う呼び出し・明示的テンプレート引数・`bool`/文字型は削除済みの多重定義に当たってコンパイルできない。
- `checked_divide` は 0 除算と `MIN / -1` を空にする。検査は演算の前なので、`int` に昇格する小さい符号なし型の途中結果も溢れない。
- **重要**: このヘッダ (または これを含む `byte_reader.hpp`) を含む翻訳単位では、`checked_add(n, 1)` は `int` と `size_t` の混在でコンパイルエラーになる。`checked_add(n, std::size_t{1})` と書く。含まない単位では 2.1 の変換付き `size_t` 版がそのまま使われる。

### 2.3 `byte_view.hpp` (C++17)

```cpp
namespace lorica {
class byte_view final {
public:
    [[nodiscard]] static constexpr std::optional<byte_view> make(
        const std::byte* data, std::size_t size, std::size_t maximum) noexcept;
    [[nodiscard]] constexpr std::size_t size() const noexcept;
    [[nodiscard]] constexpr std::optional<std::byte> at(std::size_t index) const noexcept;
    [[nodiscard]] constexpr std::optional<byte_view> subview(std::size_t offset, std::size_t length) const noexcept;
private:
    constexpr byte_view(const std::byte* data, std::size_t size) noexcept;  // make と subview だけが作る
};
}
```

- `make`: `size > maximum` または `data == nullptr && size != 0` なら空 (LR-VIEW-01)。`maximum` は呼び出し側が渡す 1 つのビューの上限で、予算とは無関係。
- `at`: `index >= size()` なら空。範囲外ではメモリを読まない (LR-VIEW-02)。
- `subview`: `contains_range(size(), offset, length)` が偽なら空。`offset == 0` では null ポインタに 0 も足さない。
- 公開コンストラクタと既定コンストラクタは無い。コピーはできる (暗黙のコピー)。所有しない読み取り専用ビュー。
- **できないこと**: 先頭ポインタや `std::span` を返すアクセサが無い。反復子も無い。整数の読み出し (エンディアン指定) も無い。SHA-256 などポインタが要る API には、ビューを作った元の `std::span<const std::byte>` を別に持って渡す (10 章の不足 L-1)。
- 前提: 呼び出し側が生きている連続領域の本当の大きさを渡し、ビューの寿命中その領域を変えない。ポインタの妥当性・解放済み・型の取り違えは検査しない。

Portus の要求本文 (`RequestContext::body` は `std::string`) からは次のように作る (Actio `cpp/src/http/write_body.cpp` と同じ形)。

```cpp
const auto raw = std::as_bytes(std::span(ctx.body.data(), ctx.body.size()));
const auto body = lorica::byte_view::make(raw.data(), raw.size(), route_body_limit);
if (!body) return too_large();   // 4xx で返す。abort しない
```

### 2.4 `byte_reader.hpp` (C++20)

```cpp
namespace lorica {
class byte_reader final {
public:
    constexpr byte_reader() noexcept = default;
    constexpr explicit byte_reader(std::span<const std::byte> bytes) noexcept;
    template<class R> requires(!std::ranges::borrowed_range<R> && std::convertible_to<R, std::span<const std::byte>>)
    explicit byte_reader(R&&) = delete;                     // 一時コンテナからは作れない
    [[nodiscard]] constexpr std::size_t size() const noexcept;
    [[nodiscard]] constexpr std::size_t offset() const noexcept;
    [[nodiscard]] constexpr std::size_t remaining() const noexcept;
    [[nodiscard]] constexpr std::optional<std::span<const std::byte>> take(std::size_t count) noexcept;
    [[nodiscard]] constexpr bool skip(std::size_t count) noexcept;
    template<checked_integral T, std::endian Order> [[nodiscard]] constexpr std::optional<T> read() noexcept;
    template<checked_integral T> [[nodiscard]] constexpr std::optional<T> read_big_endian() noexcept;
    template<checked_integral T> [[nodiscard]] constexpr std::optional<T> read_little_endian() noexcept;
    template<checked_integral Length, std::endian Order>
    [[nodiscard]] constexpr std::optional<std::span<const std::byte>> read_prefixed() noexcept;
};
}
```

- 前から順に読むカーソル。読む前に残りを確かめ、失敗した読み出しは何も進めない (LR-READ-01)。`read_prefixed` は長さが負・`size_t` に収まらない・残りを超えるときに失敗し、長さ部分も戻す。
- 任意位置へ戻る・飛ぶ API は無い。TIFF のようにオフセットで飛び回る形式では、毎回 `byte_reader r(span); r.skip(offset)` で作り直すか、`byte_view::subview` で範囲を検査して自前で組み立てる (6 章は後者)。JPEG のセグメント列や HEIC のボックス列のような前進だけの走査には向く。
- 1 つの読み手は 1 スレッドで使う。

### 2.5 `input_budget.hpp` (C++17)

```cpp
namespace lorica {
struct budget_limits {
    std::size_t bytes;
    std::size_t elements;
    std::size_t allocations;
    std::size_t depth;
};
class input_budget final {
public:
    explicit constexpr input_budget(budget_limits limits) noexcept;
    input_budget(const input_budget&) = delete;
    input_budget& operator=(const input_budget&) = delete;
    [[nodiscard]] constexpr bool consume(std::size_t bytes, std::size_t elements, std::size_t allocations) noexcept;
    [[nodiscard]] constexpr bool permits_depth(std::size_t depth) const noexcept;
    [[nodiscard]] constexpr budget_limits remaining() const noexcept;
};
}
```

- `consume`: 3 つの次元のどれかが残りを超えると `false` を返し、何も引かない。全部収まれば 3 つとも引いて `true` (LR-BUDGET-01)。`consume(0, 0, 0)` は使い切った後でも `true`。上限 0 の次元に 1 以上を計上すると必ず失敗する (Actio は `{budget, budget, 0, 0}` と `consume(n, n, 0)` の形で使っている)。
- 計上は返金されない。メモリを解放しても残りは戻らない。確保・展開・入れ子の処理の**前に**計上し、展開後の大きさと入れ子の確保も同じ予算に計上する。
- **深さは `consume` しない**。`permits_depth(depth)` は渡した絶対深さを `remaining().depth` (設定した最大値。変わらない) と比べるだけで、状態を持たない (LR-BUDGET-02)。毎回 `permits_depth(1)` を渡すと深い再帰でも止まらない。再帰の各段で本当の深さ (根を 0) を渡す。
- 実際の確保を観測しない会計の道具。何バイト計上するかは呼び出し側の見積もりで決まる。
- コピーできない (コピーは別の予算になり、計上が元に届かないため)。コピーコンストラクタを宣言しているので移動もできない。参照で渡す。
- 1 要求 1 予算。スレッド安全ではない。Portus のハンドラはワーカースレッドで動くので、ハンドラの先頭で作り、その要求の中だけで使う。
- `budget_limits` は集成体で、並びは `bytes, elements, allocations, depth`。並び違いを防ぐため指示付き初期化子で書く: `lorica::input_budget budget({.bytes = ..., .elements = ..., .allocations = ..., .depth = ...});`

### 2.6 `bounded_text.hpp` (C++20)

`copy_string(destination, source)`、`append_string(destination, source)`、`format_into(destination, format, args...)` (`__cpp_lib_format` がある環境だけ) が `std::optional<std::size_t>` を返す。入り切らないときは空文字列を残して空を返し、切り詰めた値を完全な値として渡さない。`std::string` を宛先にすると大きさは変わらない (容量として扱う) ので、文字配列・`std::array`・`std::span` を使う。Aedilis では `std::string` と `std::format` で足りる場面が多く、固定長バッファへ書くとき (ログの固定欄など) だけ使う。

### 2.7 `sealed_value.hpp` (C++17、`Lorica::protection`)

```cpp
namespace lorica {
template<class T>
class sealed_value final {   // static_assert: "sealed_value requires an unqualified arithmetic or enum type"
public:
    explicit sealed_value(T value);              // OS マッピングを確保し、読み取り専用にしてから戻る
    sealed_value(const sealed_value&) = delete;
    sealed_value& operator=(const sealed_value&) = delete;
    sealed_value(sealed_value&&) = delete;
    sealed_value& operator=(sealed_value&&) = delete;
    T load() const noexcept;                     // memcpy で写した値を返す
};
}
```

- `T` は cv 修飾の無い算術型か列挙型だけ。ポインタ・構造体・`const int` はコンパイルできない。
- OS の確保・保護の失敗は `std::system_error` を投げる。書き込める代替は無い。名前空間スコープで作ると例外が `main` の前に終了させるので、`main` (かそこから呼ぶ関数) の中で try/catch の内側に作る。
- 値ごとに専用のマッピングと 1 ページ以上を使う (Windows は 64 KiB のアドレス空間)。少数のプロセス寿命の設定値向け。要求ごと・変数ごとには使わない。多いときは `sealed_pack`。
- 普通の書き込みはプロセスを落とす (回復できる入力検証ではない)。プロセス自身の `mprotect`/`munmap`/`madvise`、`/proc/self/mem`、`ptrace` は止めない。持ち主オブジェクト・読み出したコピー・元の値は守らない。秘密を隠さない、消去もしない。
- 持ち主は全ての読み手より長く生き、他スレッドへは通常の同期で公開する (例: サーバのスレッドを起動する前に作る)。

### 2.8 `sealed_pack.hpp` (C++17、`Lorica::protection`)

```cpp
namespace lorica {
template<class T> inline constexpr bool is_packable_v;  // オブジェクト型・非配列・非ポインタ・trivially copyable・既定構築可能
class pack_builder final {
public:
    explicit pack_builder(std::size_t capacity);         // 0 は std::invalid_argument、確保失敗は std::bad_alloc
    template<class T> [[nodiscard]] std::optional<pack_slot<T>> add(const T& value) noexcept;
    template<class T> [[nodiscard]] std::optional<pack_array_slot<T>> add_array(const T* data, std::size_t count) noexcept;
    [[nodiscard]] std::size_t used() const noexcept;
    [[nodiscard]] std::size_t capacity() const noexcept;
};
class sealed_pack final {
public:
    explicit sealed_pack(pack_builder&& builder);        // 何も無いと std::invalid_argument、OS 拒否は std::system_error
    template<class T> [[nodiscard]] T load(pack_slot<T> slot) const noexcept;
    template<class T> [[nodiscard]] std::optional<T> at(pack_array_slot<T> slot, std::size_t index) const noexcept;
};
}
```

- `add`/`add_array` は入り切らない・`count * sizeof(T)` の桁あふれ・`data == nullptr && count != 0` のとき空を返し、何も変えない。
- `load`/`at` はコピーを返す。`at` は範囲外の添字で空を返す (入力由来の添字でよい)。束の外を指すスロットは `std::terminate`。他の束のスロットが範囲内に収まる取り違えは検出しない。
- 封をするのは `T` 自身のバイトだけ (浅い)。`std::string_view` や `const char*` の指す先は守らない。
- `pack_builder` と `sealed_pack` はコピーも移動もできない。遅延構築は `std::optional<sealed_pack>::emplace` か `std::make_unique<sealed_pack>`。

### 2.9 契約 (`Lorica::contracts`)

`LORICA_PRE(cond)`、`LORICA_POST_RETURN(expr, r, cond)`、`LORICA_CONTRACT_ASSERT(cond)` と、既存関数に外から掛ける `LORICA_CONTRACT(fn).pre(...).post(...)`。評価の意味は `lorica_set_contract_semantic(<target> <ignore|observe|enforce|quick_enforce>)` で選ぶ (既定 `enforce`)。`ignore` で消えるので入力検証には使わない。共有ライブラリなので実行ファイルの横へ DLL / .so を配る必要がある。

推奨: Aedilis は当面 `Lorica::contracts` を使わない。不変条件の観測は設計どおり Augur の C++ 実行時 (Actio `cpp/include/augur` と同じ形) で行い、配布物を増やさない。

## 3. CMake

### 3.1 `find_package(Lorica)`

```cmake
find_package(Lorica 0.1 CONFIG REQUIRED)                                   # boundary だけ
find_package(Lorica 0.1 CONFIG REQUIRED COMPONENTS boundary protection)    # sealed_value / sealed_pack も使う
```

- 版の互換は `SameMajorVersion`。
- 部品は `boundary`、`protection`、`contracts`、`memguard`。`Lorica::<部品>` ターゲットが在れば `Lorica_<部品>_FOUND`。`protection` と `contracts` は既定で作られる (`LORICA_BUILD_PROTECTION`、`LORICA_BUILD_CONTRACTS` が既定 `ON`)。`memguard` は `-DLORICA_BUILD_MEMGUARD=ON` で作ったときだけ。
- 読み込むと `LoricaTargetGraph`・`LoricaHardening`・`LoricaContracts`・`LoricaMemguard`・`LoricaSanitizers`・`LoricaCxxStandard` が入り、呼んだディレクトリのスコープで `lorica_use_iso_cxx23()` が走る。関数の中で `find_package` するとその関数のスコープにしか効かないので、ディレクトリのスコープで呼ぶ。
- `LORICA_INCLUDE_DIR` 変数と、グローバルプロパティ `LORICA_UNSAFE_API_HEADER` を設定する。
- パッケージは Release で作ってインストールしておく。ビルド型を渡さないと同梱ライブラリが最適化無し・FORTIFY 無しで作られる (README `Use`)。

### 3.2 `lorica_harden_target(<target> [EXTENDED])`

- 対象は存在し、IMPORTED でも ALIAS でもない `EXECUTABLE`・`STATIC_LIBRARY`・`SHARED_LIBRARY`・`MODULE_LIBRARY`・`OBJECT_LIBRARY`。それ以外は `Lorica: <target> must be a concrete locally compiled target`、無ければ `Lorica: missing target <target>`。CXX 言語が無いと `Lorica: the CXX language is not enabled; Lorica's build functions require it`。
- 何度呼んでもよい。強い方の段階が残る (`LORICA_HARDENING_PROFILE` が `baseline` か `extended`)。
- baseline (Windows、`MSVC AND WIN32`): コンパイル `/GS /sdl /guard:cf`、実行ファイル・共有ライブラリのリンク `/guard:cf /DYNAMICBASE /NXCOMPAT` と 64 ビットで `/HIGHENTROPYVA`。
- baseline (Linux GCC/Clang): `-fstack-protector-strong`、使えれば `-fstack-clash-protection` と `-fcf-protection=full` (AArch64 は `-mbranch-protection=standard`)、Release・RelWithDebInfo・MinSizeRel で実効の `_FORTIFY_SOURCE` を probe して 3 (GCC/Clang 12 以上) か 2 を付ける (望む段階に届かなければ警告、どちらも効かなければ付けずに警告。ASan 系のモードでは付けない)、`-D_GLIBCXX_ASSERTIONS`、libc++ は `_LIBCPP_HARDENING_MODE_FAST`、PIC、リンク `-Wl,-z,relro,-z,now,-z,noexecstack`、実行ファイルは `-pie`。
- その他の環境は `Lorica: unsupported hardening toolchain/platform; no silent fallback` で構成を止める。
- `EXTENDED`: 足りない要件があれば `Lorica: <理由>; no silent fallback` で構成を止める (弱い段階へは落とさない)。
  - Windows: ネイティブ MSVC 19.44 (Visual Studio 2022 17.14) 以上、x64、STL が `_MSVC_STL_HARDENING` と `_MSVC_STL_DESTRUCTOR_TOMBSTONES` を認識し、リンカが `/CETCOMPAT` を受けること。両マクロを 1 で定義し、リンクに `/CETCOMPAT`。clang-cl は baseline だけ。
  - Linux: GCC 12 か Clang 18 以上、x86-64 か AArch64、64 ビット、上のフラグが全て使え、最適化構成の全てで実効 `_FORTIFY_SOURCE=3`、libstdc++ のアサーションか libc++ の EXTENSIVE。`-ftrivial-auto-var-init=zero` を足す。
- `lorica_extended_hardening_supported(<var>)`: 同じ判定を構成を止めずに行い、`<var>` に TRUE/FALSE、`<var>_REASON` に理由を入れる。

### 3.3 `lorica_harden_target_tree(<target> [EXTENDED] [DEPRECATE_UNSAFE_APIS])`

- 根は呼んだ時点で 3.2 と同じ条件で検査する。走査は `cmake_language(DEFER DIRECTORY ${CMAKE_SOURCE_DIR})` で最上位の構成の最後に行うので、呼んだ後に書いたリンクも含まれる。
- 辿る辺: `LINK_LIBRARIES`、`INTERFACE_LINK_LIBRARIES`、`INTERFACE_LINK_LIBRARIES_DIRECT`、`SOURCES`/`INTERFACE_SOURCES` 内の `$<TARGET_OBJECTS:...>`。ALIAS は実体へ、INTERFACE ライブラリは依存へ転送する。IMPORTED の interface も辿る。
- ローカルでコンパイルする対象には `lorica_harden_target(<t> [EXTENDED])`、`DEPRECATE_UNSAFE_APIS` 指定時は不安全 API 拒否 (3.4) も掛ける。
- IMPORTED は保護せず、名前を並べて根のプロパティ `LORICA_UNHARDENED_IMPORTED_DEPS` に入れ、`Lorica hardening tree: '<root>' has unhardened imported dependencies: <names>` を出す。Aedilis では `Lorica::boundary`、`Lorica::protection`、`OpenSSL::SSL`、`OpenSSL::Crypto`、`PostgreSQL::PostgreSQL`、`Threads::Threads` がここに並ぶ見込み (未確認)。
- 構成を止める場合:
  - 静的に解けないリンク式 (`$<TARGET_PROPERTY:`、`$<GENEX_EVAL:`、`$<TARGET_GENEX_EVAL:` など): `Lorica hardening tree: cannot determine link dependencies for '<target>' from '<entry>'`。
  - 下位ディレクトリだけに見える IMPORTED: `Lorica hardening tree: '<root>' links to directory-scoped import '<t>'; expose it to the top-level link check`。
- 走査は根から到達できる対象だけ。サーバとテストの実行ファイルはそれぞれ根として呼ぶ。どの根からもリンクされないライブラリは保護されない。

### 3.4 `lorica_deprecate_unsafe_apis(<target>)`

- 対象の C++ ソースで `strcpy`・`strcat`・`sprintf`・`vsprintf`・`wcscpy`・`wcscat` を使うとコンパイルエラーにする。GCC/Clang は `<lorica/unsafe_api.hpp>` を強制インクルードして `-Werror=deprecated-declarations`、MSVC は `/we4996`。
- **対象内の全ての非推奨がエラーになる** (自前の `[[deprecated]]`、非推奨の標準機能、MSVC で C4996 が付く CRT 関数を含む)。
- 拒否 (構成エラー): clang-cl、MinGW、Linux 以外の GCC/Clang、glibc 2.40 以上の Clang、C ソースを持つ対象、プリコンパイル済みヘッダを持つ対象。継承したプリコンパイル済みヘッダは無効にする。`_CRT_SECURE_NO_WARNINGS` を定義すると MSVC では効かなくなる。
- `lorica_unsafe_api_rejection_supported(<var>)` で事前に判定できる (`<var>_REASON`)。

### 3.5 `LoricaInject.cmake`

ソースを変えずに既存の CMake プロジェクトへ保護を掛ける入口。Aedilis は自前の `CMakeLists.txt` で関数を呼ぶので通常は使わない。検証ビルドを外から切り替えるときに使う。

```sh
cmake -S cpp -B cpp/build-asan -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PROJECT_TOP_LEVEL_INCLUDES=<Lorica の prefix>/lib/cmake/Lorica/LoricaInject.cmake \
  '-DLORICA_TARGETS=aedilis_server;aedilis_core' -DLORICA_HARDEN_LOCAL_DEPS=ON -DLORICA_SANITIZER=asan-ubsan
```

| 変数 | 値 | 意味 |
|---|---|---|
| `LORICA_TARGETS` | `a;b` | 必須 (memguard だけの注入を除く)。空だと `Lorica injection requires -DLORICA_TARGETS=target1;target2` |
| `LORICA_PROFILE` | `baseline` (既定) / `extended` | 他の値は `Lorica: LORICA_PROFILE must be baseline or extended, not '<v>'` |
| `LORICA_HARDEN_LOCAL_DEPS` | `ON`/`OFF` (既定) | `ON` で各対象に `lorica_harden_target_tree` |
| `LORICA_DEPRECATE_UNSAFE_APIS` | `ON`/`OFF` | 3.4 を掛ける |
| `LORICA_CONTRACT_SEMANTIC` | `ignore`/`observe`/`enforce`/`quick_enforce` | プロジェクトが選んだ意味を置き換える |
| `LORICA_SANITIZER` | `off` (既定)/`asan`/`asan-ubsan`/`tsan` | 3.6 |
| `LORICA_MEMGUARD_EXECUTABLES`、`LORICA_MEMGUARD_MODE` | 実行ファイル名、`off`/`canary`/`guard-page`/`sampled` | 両方そろえる |

注入は最上位の構成の最後に適用される。注入も C++23 の切り替え (3.7) をビルド全体に掛ける。`find_package(Lorica)` と注入には同じインストールを使う (別の場所のモジュールが両方読まれると関数が後勝ちで上書きされる)。

### 3.6 検証ビルド (任意)

- `lorica_enable_sanitizers(<target> MODE <off|asan|asan-ubsan|tsan>)` (別名 `lorica_sanitize_target`)。Windows はネイティブ MSVC x64 の Release 共有 CRT (`/MD`) で `asan` だけ。Linux は 64 ビット GCC/Clang で 3 つとも。つながるローカル対象 (Portus を含む) に同じモードを掛ける。有効な間はインストールを拒否し、`verify_binary.py` もサニタイザのランタイムを含む成果物を拒否する。
- `lorica_enable_memguard(<exe> MODE <off|canary|guard-page|sampled>)`: Linux glibc の動的リンク実行ファイルだけ。サニタイザと同じリンク閉包には置けない。
- 推奨: Aedilis は検証時に Linux で `asan-ubsan` と `tsan` を別のビルドディレクトリで回す (Portus の方針と同じ)。memguard は当面使わない。

### 3.7 `lorica_use_iso_cxx23()`

CMake は MSVC 19.29 以降の `cxx_std_23` を `/std:c++latest` (C++26 草案を含む) にする。`lorica_use_iso_cxx23()` は MSVC 19.52 (Visual Studio 2026 18.12) 以上でだけ `/std:c++23` に置き換える。それより古い MSVC では草案モードのまま。`lorica_iso_cxx23_supported(<var>)` で確かめられる。

### 3.8 Aedilis `cpp/CMakeLists.txt` の推奨形

```cmake
cmake_minimum_required(VERSION 4.2)
project(aedilis_backend LANGUAGES CXX)

# 依存は Portus を add_subdirectory する前に、最上位で find する。
# Portus の CMakeLists も同じ find_package を呼ぶが、既に在るターゲットは作り直されないので、
# Lorica の木の走査で "directory-scoped import" として拒否されない。
find_package(Lorica 0.1 CONFIG REQUIRED COMPONENTS boundary protection)
find_package(OpenSSL 3.0 REQUIRED)
find_package(PostgreSQL REQUIRED)
find_package(Threads REQUIRED)

set(PORTUS_SOURCE_DIR "" CACHE PATH "Path to the Portus cpp source distribution")
set(PORTUS_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(PORTUS_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
add_subdirectory("${PORTUS_SOURCE_DIR}" portus-build EXCLUDE_FROM_ALL)

add_library(aedilis_checkin STATIC src/checkin/exif/jpeg.cpp src/checkin/exif/tiff.cpp src/checkin/exif/heic.cpp)
target_compile_features(aedilis_checkin PUBLIC cxx_std_23)
target_include_directories(aedilis_checkin PUBLIC include)
target_link_libraries(aedilis_checkin PUBLIC portus::portus PRIVATE Lorica::boundary)

add_executable(aedilis_server src/main.cpp)
target_link_libraries(aedilis_server PRIVATE aedilis_checkin Lorica::protection PostgreSQL::PostgreSQL)
lorica_harden_target_tree(aedilis_server EXTENDED DEPRECATE_UNSAFE_APIS)

include(CTest)
if(BUILD_TESTING)
    add_executable(aedilis_exif_test tests/checkin/exif.cpp)
    target_link_libraries(aedilis_exif_test PRIVATE aedilis_checkin)
    lorica_harden_target_tree(aedilis_exif_test EXTENDED DEPRECATE_UNSAFE_APIS)
    add_test(NAME aedilis.exif COMMAND aedilis_exif_test)

    # verify_binary.py はパッケージに入らないので、Lorica のソースを指す (10 章 L-2)
    set(LORICA_TOOLS_DIR "" CACHE PATH "Lorica source checkout tools directory")
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_test(NAME aedilis.verify_binary
        COMMAND Python3::Interpreter "${LORICA_TOOLS_DIR}/verify_binary.py" $<TARGET_FILE:aedilis_server>)
endif()
```

推奨判断 (このファイルで採るもの):

1. Lorica は Release でインストール済みのパッケージを `find_package` で使う。`add_subdirectory`・`FetchContent`・サブモジュールにしない (Portus・Actio と同じ)。
2. 全ての実行ファイル (サーバと各テスト) を根に `lorica_harden_target_tree(... EXTENDED DEPRECATE_UNSAFE_APIS)`。Portus 側の `lorica_harden_target(portus)` は baseline だが、木の走査で extended に上がる。両拠点のツールチェーン (Windows は MSVC 19.44 以上、Linux は GCC 12 以上) で構成が通るかを段階 1 で最初に確かめる。Linux で Clang と glibc 2.40 以上の組なら `DEPRECATE_UNSAFE_APIS` が拒否されるので GCC を使う。
3. 単一構成の生成器では必ず `-DCMAKE_BUILD_TYPE=Release` を渡す。空だと FORTIFY が付かず、EXTENDED もそれを拒否しない (README)。
4. MSVC では Lorica パッケージと同じ CRT (`/MD`、既定) で作る。`Lorica::protection` は静的ライブラリなので、CRT が違うとリンクで食い違う。

## 4. `tools/verify_binary.py`

```sh
python3 <Lorica>/tools/verify_binary.py <実行ファイル> [--readelf <信頼できる readelf>]
```

- 実行ファイルを実行せず、メタデータだけを見る。Python 3 の標準ライブラリだけ。
- PE: x64 の PE32+ 実行ファイルだけ (DLL は拒否)。256 MiB を超えると拒否。標準・遅延インポート表にサニタイザの DLL 名があれば拒否。`DllCharacteristics` の ASLR (0x40)、high-entropy ASLR (0x20)、NX (0x100)、CFG (0x4000) が全部必要。通れば `PE mitigation flags present (CFG tables/instruction coverage not verified)`。
- ELF: `readelf --wide --file-header --program-headers --dynamic --dyn-syms` の出力を読む (Linux に binutils が要る)。`NEEDED` にサニタイザのライブラリ、動的シンボルに `__asan_init` などがあれば拒否。`Type: DYN` と `FLAGS_1` の `PIE`、実行不可の `GNU_STACK`、`GNU_RELRO` と即時束縛 (`BIND_NOW`/`NOW`) が必要。通れば `ELF PIE/NX-stack/full-RELRO metadata present (instruction coverage not verified)`。
- 失敗は標準エラーへ `Lorica verification failed: <理由>`、終了コード 1。
- 見ないもの: スタック保護・FORTIFY・CET・STL の堅牢化が実際に入ったか、共有ライブラリ (libpq・OpenSSL の DLL を含む)、全オブジェクトの計装。受入条件「`verify_binary.py` を通る」は実行ファイルのメタデータの確認に留まる。

`tools/lorica_analyze.py` (複雑度・共有状態・constexpr の検査) も同じくパッケージに入らない。使う場合は README の CTest 例 (`complexity --strict --max-cognitive 15 --baseline ...`) を Lorica のソースを指して登録する。閾値は LUDIARS の C++ 規約と合わせて決める。

## 5. 例 1: 上限付き JSON 本文

実装は `cpp/src/http/external_json.*` にあり、値の数と深さの超過は 413 ではなく JSON の構文誤りと同じ 400 にした (下の例と違う)。本文の大きさの超過は、経路ごとの上限が本文を受け取る前に断る。

会議 API (`/api/meetings`、Node は `server/meetings/routes.ts`) を例にする。Node は `bodyLimit({ maxSize: 131072, ... })` で超過を `{ error: '入力が大きすぎます' }` と 413、JSON の構文誤りを `{ error: '入力形式が不正です' }` と 400 で返す。

```cpp
#include <lorica/byte_view.hpp>
#include <lorica/checked_size.hpp>
#include <lorica/input_budget.hpp>
#include <portus/http.hpp>
#include <portus/json.hpp>
#include <portus/util.hpp>
#include <expected>
#include <span>

namespace aedilis::meetings {

inline constexpr std::size_t body_limit_bytes = 131072;          // routes.ts bodyLimit maxSize
inline constexpr std::size_t json_max_depth = 32;                // Node (JSON.parse) に無い上限。新しい 400 になる
inline constexpr std::size_t json_value_cost = 96;               // portus::Json 1 値の確保見込み。実測で決める
// N バイトの JSON が作る値は高々 N / 2 + 1 個 ("[0,0,...]" や "[[[...]]]" が最多)
inline constexpr std::size_t max_json_values = body_limit_bytes / 2 + 1;
inline constexpr auto json_parse_bytes = lorica::checked_add(
    body_limit_bytes, lorica::checked_multiply(max_json_values, json_value_cost).value());  // 溢れればコンパイルエラー
static_assert(json_parse_bytes.has_value());

struct BodyError {
    int status;
    const char* error;
};

// 1 要求 1 予算。解析の最悪値と、DTO へ写す分をまとめて持つ
[[nodiscard]] constexpr lorica::budget_limits request_limits() noexcept {
    return {.bytes = *json_parse_bytes + body_limit_bytes,
            .elements = 2 * max_json_values,
            .allocations = 2 * max_json_values,
            .depth = json_max_depth};
}

std::expected<portus::Json, BodyError> parse_body(const portus::RequestContext& ctx,
                                                  lorica::input_budget& budget) {
    const auto raw = std::as_bytes(std::span(ctx.body.data(), ctx.body.size()));
    const auto body = lorica::byte_view::make(raw.data(), raw.size(), body_limit_bytes);
    if (!body) return std::unexpected(BodyError{413, "入力が大きすぎます"});
    // Json::parse は途中で予算を見られないので、この本文で作り得る最大量を解析の前に計上する
    const auto values = lorica::checked_add(body->size() / 2, std::size_t{1});
    const auto value_bytes = values ? lorica::checked_multiply(*values, json_value_cost) : std::nullopt;
    const auto bytes = value_bytes ? lorica::checked_add(*value_bytes, body->size()) : std::nullopt;
    if (!bytes || !budget.consume(*bytes, *values, *values))
        return std::unexpected(BodyError{413, "入力が大きすぎます"});
    // Node は不正な UTF-8 を U+FFFD に置き換えて受ける。C++ では拒否する (移行差分として記録)
    if (!portus::utf8_valid(ctx.body)) return std::unexpected(BodyError{400, "入力形式が不正です"});
    try {
        return portus::Json::parse(ctx.body, json_max_depth);   // 形の検査は各ハンドラの validation で Node と同じ文言にする
    } catch (const portus::JsonError&) {
        return std::unexpected(BodyError{400, "入力形式が不正です"});
    }
}

// 解析済みの値を辿る自前の再帰。深さは根を 0 とする絶対値で渡す
bool walk(const portus::Json& value, std::size_t depth, lorica::input_budget& budget) {
    if (!budget.permits_depth(depth)) return false;
    for (const auto& item : value.items())
        if (!walk(item, depth + 1, budget)) return false;
    for (const auto& [key, member] : value.members())
        if (!walk(member, depth + 1, budget)) return false;
    return true;
}

portus::Reply create_response(portus::RequestContext& ctx) {
    lorica::input_budget budget(request_limits());
    const auto body = parse_body(ctx, budget);
    if (!body)
        return portus::json(portus::Json::object({{"error", body.error().error}}), body.error().status);
    // 以降、文字列を DTO へ写すたびに先に budget.consume(text.size(), 1, 1) を呼ぶ
    // ...
    return portus::json(portus::Json::object({{"ok", true}}));
}
}
```

要点:

- 本文は `ctx.body` から読む。`ctx.query` は Portus がクエリ文字列・本文・パス変数を混ぜたもの (同名はパス変数が勝つ) で、Node の `c.req.json()` と意味が違う。
- 失敗は `Reply` で返す。ハンドラから例外を投げると Portus は `internal error.` と 500 にする (`HttpServer` の `run_guarded`)。Node の 4xx と変わってしまう。
- Portus の `HttpServerOptions::max_body_bytes` (既定 1 MiB) を超える本文は、ハンドラより前に `payload too large.` (text/plain、413) で返る。Node の JSON の 413 と形が違う (10 章 P-1)。
- Portus はハンドラの前に全ての本文を `merge_body` で一度 `Json::parse` (深さ 64、予算無し) する。上の計上はその後の 2 回目の解析にしか効かない (10 章 P-2)。
- MSVC では日本語の文字列リテラルに `/utf-8` が要る (Portus が `PUBLIC` で付ける)。
- 予約 API の `{ error: 'bad_json' }` など、ルーターごとの文言は各ルーターの Node 実装から写す。

## 6. 例 2: 写真の Exif (JPEG APP1 → TIFF IFD)

`POST /api/checkin/gps` の写真検証 (Node: `server/checkin/gps-input.ts`、`server/checkin/exif/{index,jpeg,tiff}.ts`) を、I/O を持たない関数として移す例。

Node の振る舞いで保つもの:

- `parseTiffExif` は途中のどの失敗 (範囲外、`MAX_IFD_ENTRIES = 1024` 超え) でも全体を `null` にし、`readPhotoExif` は `{}` を返す。結果は `exifTakenAtMs` が `null` になり `exif_missing` (400)。C++ でも Exif の解析失敗や予算切れを 413 や 500 にせず、空の `ExifFields` にする。
- IFD 内の同じタグは後勝ち (`Map.set`)。4 バイト以下の値はエントリ内、超えればオフセット先。未知の型の大きさは 0。
- ASCII は latin1 として最初の NUL までを取り、`String.prototype.trim` をかける (latin1 の範囲では 0x09〜0x0D、0x20、0xA0 を除く)。日時・オフセットは空なら値なし (`|| undefined`)。
- RATIONAL は 1 組ずつ読み、分母 0 でその場で値なしにする (先に全体の範囲を検査すると、切れたファイルで Node と結果が変わる)。
- 意図して変えるもの: 同じ IFD オフセットへ二度入ることを拒否する (設計の「循環オフセットの拒否」)。Node の走査は IFD0 → Exif IFD / GPS IFD の固定 2 段で無限には回らないが、再訪は拒否しない。作為的なファイルでだけ結果が変わるので、移行差分として記録する。

```cpp
#include <lorica/byte_view.hpp>
#include <lorica/checked_size.hpp>
#include <lorica/input_budget.hpp>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>

namespace aedilis::checkin::exif {

inline constexpr std::size_t max_photo_bytes = 10 * 1024 * 1024;               // gps-input.ts MAX_PHOTO_BYTES
inline constexpr std::size_t gps_body_limit_bytes = max_photo_bytes + 64 * 1024;  // routes/checkin.ts GPS_BODY_LIMIT_BYTES
inline constexpr std::size_t max_ifd_entries = 1024;                             // tiff.ts MAX_IFD_ENTRIES
inline constexpr std::size_t max_ifds = 3;          // IFD0 + Exif IFD + GPS IFD。次 IFD の連鎖は辿らない
inline constexpr std::size_t ifd_entry_bytes = 12;

struct ExifFields {
    std::optional<std::string> date_time_original;    // "YYYY:MM:DD HH:MM:SS"
    std::optional<std::string> offset_time_original;  // "+09:00"
    std::optional<double> gps_lat;
    std::optional<double> gps_lon;
};

// v の [at, at + width) を符号なし整数として読む (width <= 4)。範囲外は読まずに空
constexpr std::optional<std::uint32_t> read_uint(lorica::byte_view v, std::size_t at,
                                                 std::size_t width, bool little) noexcept {
    const auto part = v.subview(at, width);
    if (!part || width > 4) return std::nullopt;
    std::uint32_t value = 0;
    for (std::size_t i = 0; i < width; ++i) {
        const auto b = part->at(little ? width - 1 - i : i);
        if (!b) return std::nullopt;
        value = (value << 8) | std::to_integer<std::uint32_t>(*b);
    }
    return value;
}

namespace detail {
struct malformed {};                                   // Node で throw され全体が null になる場合
template <class T> using parsed = std::expected<T, malformed>;
inline constexpr std::unexpected<malformed> bad{malformed{}};

struct Entry {
    std::uint32_t type;
    std::uint32_t count;
    std::size_t value_offset;
};

// tiff.ts が引くタグだけを持つ。同じタグは後勝ち
struct Ifd {
    std::optional<Entry> exif_ifd, gps_ifd, date_time_original, offset_time_original;
    std::optional<Entry> lat_ref, lat, lon_ref, lon;
    void set(std::uint32_t tag, const Entry& e) {
        switch (tag) {
        case 0x8769: exif_ifd = e; break;
        case 0x8825: gps_ifd = e; break;
        case 0x9003: date_time_original = e; break;
        case 0x9011: offset_time_original = e; break;
        case 0x0001: lat_ref = e; break;
        case 0x0002: lat = e; break;
        case 0x0003: lon_ref = e; break;
        case 0x0004: lon = e; break;
        default: break;
        }
    }
};

constexpr std::size_t type_size(std::uint32_t type) noexcept {
    switch (type) {
    case 1: case 2: case 7: return 1;
    case 3: return 2;
    case 4: case 9: return 4;
    case 5: case 10: return 8;
    default: return 0;                                 // `TYPE_SIZES[type] ?? 0`
    }
}

struct Tiff {
    lorica::byte_view bytes;
    bool little;
    std::optional<std::uint32_t> u16(std::size_t at) const noexcept { return read_uint(bytes, at, 2, little); }
    std::optional<std::uint32_t> u32(std::size_t at) const noexcept { return read_uint(bytes, at, 4, little); }
};

parsed<Ifd> read_ifd(const Tiff& tiff, std::size_t offset, std::size_t depth, lorica::input_budget& budget) {
    if (!budget.permits_depth(depth)) return bad;                       // 絶対深さ
    const auto count = tiff.u16(offset);
    if (!count || *count > max_ifd_entries) return bad;
    const auto first = lorica::checked_add(offset, std::size_t{2});
    const auto table = lorica::checked_multiply(std::size_t{*count}, ifd_entry_bytes);
    // 表全体が入力の内側にあることと件数の計上を、1 件目を読む前に済ませる
    if (!first || !table || !tiff.bytes.subview(*first, *table) || !budget.consume(0, *count, 0)) return bad;
    Ifd ifd;
    for (std::size_t i = 0; i < *count; ++i) {
        const std::size_t at = *first + i * ifd_entry_bytes;           // 表の範囲は検査済みなので溢れない
        const auto tag = tiff.u16(at);
        const auto type = tiff.u16(at + 2);
        const auto n = tiff.u32(at + 4);
        if (!tag || !type || !n) return bad;
        const auto size = lorica::checked_multiply(type_size(*type), std::size_t{*n});
        if (!size) return bad;
        std::size_t value_offset = at + 8;                              // 4 バイト以下はエントリ内
        if (*size > 4) {
            const auto pointed = tiff.u32(at + 8);
            if (!pointed) return bad;
            value_offset = *pointed;                                    // 指す先は値を読むときに検査する
        }
        ifd.set(*tag, Entry{*type, *n, value_offset});
    }
    return ifd;
}

constexpr bool js_space(unsigned char c) noexcept { return (c >= 0x09 && c <= 0x0D) || c == 0x20 || c == 0xA0; }

// tiff.ts ascii(): 型 2 以外・件数 0 は値なし。範囲外は malformed
parsed<std::optional<std::string>> ascii(const Tiff& tiff, const std::optional<Entry>& e,
                                         lorica::input_budget& budget) {
    if (!e || e->type != 2 || e->count == 0) return std::optional<std::string>{};
    const auto view = tiff.bytes.subview(e->value_offset, e->count);
    if (!view || !budget.consume(view->size(), 1, 1)) return bad;      // 確保の前に計上
    std::string text;
    text.reserve(view->size());
    for (std::size_t i = 0; i < view->size(); ++i) {
        const auto c = view->at(i);
        if (!c || *c == std::byte{0}) break;                            // 最初の NUL まで
        text.push_back(static_cast<char>(std::to_integer<unsigned char>(*c)));
    }
    std::size_t begin = 0, end = text.size();
    while (begin < end && js_space(static_cast<unsigned char>(text[begin]))) ++begin;
    while (end > begin && js_space(static_cast<unsigned char>(text[end - 1]))) --end;
    return std::optional<std::string>{text.substr(begin, end - begin)};
}

// tiff.ts degrees(): RATIONAL x 3 を 10 進度に。Node と同じ順で 1 組ずつ読む
parsed<std::optional<double>> degrees(const Tiff& tiff, const std::optional<Entry>& e) {
    if (!e || e->type != 5 || e->count < 3) return std::optional<double>{};
    double total = 0;
    double scale = 1;                                                   // 60 ** i
    for (std::size_t i = 0; i < 3; ++i, scale *= 60) {
        const auto at = lorica::checked_add(e->value_offset, i * 8);
        const auto at_den = at ? lorica::checked_add(*at, std::size_t{4}) : std::nullopt;
        const auto num = at ? tiff.u32(*at) : std::nullopt;
        if (!num) return bad;
        const auto den = at_den ? tiff.u32(*at_den) : std::nullopt;
        if (!den) return bad;
        if (*den == 0) return std::optional<double>{};
        total += static_cast<double>(*num) / *den / scale;
    }
    return std::optional<double>{total};
}

bool is_exif_header(lorica::byte_view h) noexcept {
    constexpr std::array<std::uint32_t, 6> exif{'E', 'x', 'i', 'f', 0, 0};
    for (std::size_t i = 0; i < exif.size(); ++i)
        if (read_uint(h, i, 1, false) != exif[i]) return false;
    return true;
}
} // namespace detail

// tiff.ts parseTiffExif。nullopt は Node の null
std::optional<ExifFields> parse_tiff_exif(lorica::byte_view bytes, lorica::input_budget& budget) {
    using namespace detail;
    if (bytes.size() < 8) return std::nullopt;
    const auto b0 = read_uint(bytes, 0, 1, false), b1 = read_uint(bytes, 1, 1, false);
    const bool ii = b0 == 0x49u && b1 == 0x49u;                         // "II"
    const bool mm = b0 == 0x4Du && b1 == 0x4Du;                         // "MM"
    if (!ii && !mm) return std::nullopt;
    const Tiff tiff{bytes, ii};
    const auto ifd0_offset = tiff.u32(4);
    if (tiff.u16(2) != 42u || !ifd0_offset) return std::nullopt;

    std::array<std::size_t, max_ifds> visited{};
    std::size_t visits = 0;
    const auto enter = [&](std::optional<std::uint32_t> offset, std::size_t depth) -> parsed<Ifd> {
        if (!offset || visits == visited.size()) return bad;
        for (std::size_t i = 0; i < visits; ++i)
            if (visited[i] == *offset) return bad;                      // 循環・再訪の拒否 (Node との差分)
        visited[visits++] = *offset;
        return read_ifd(tiff, *offset, depth, budget);
    };
    const auto non_empty = [](const std::optional<std::string>& s) -> std::optional<std::string> {
        return s && !s->empty() ? s : std::nullopt;                     // `|| undefined`
    };

    const auto ifd0 = enter(ifd0_offset, 0);
    if (!ifd0) return std::nullopt;
    ExifFields fields;
    if (ifd0->exif_ifd) {
        const auto exif = enter(tiff.u32(ifd0->exif_ifd->value_offset), 1);
        if (!exif) return std::nullopt;
        const auto dto = ascii(tiff, exif->date_time_original, budget);
        if (!dto) return std::nullopt;
        const auto oto = ascii(tiff, exif->offset_time_original, budget);
        if (!oto) return std::nullopt;
        fields.date_time_original = non_empty(*dto);
        fields.offset_time_original = non_empty(*oto);
    }
    if (ifd0->gps_ifd) {
        const auto gps = enter(tiff.u32(ifd0->gps_ifd->value_offset), 1);
        if (!gps) return std::nullopt;
        const auto lat = degrees(tiff, gps->lat);
        if (!lat) return std::nullopt;
        const auto lon = degrees(tiff, gps->lon);
        if (!lon) return std::nullopt;
        if (*lat && *lon) {                                             // どちらか欠ければ GPS 項目なし
            const auto lat_ref = ascii(tiff, gps->lat_ref, budget);
            if (!lat_ref) return std::nullopt;
            const auto lon_ref = ascii(tiff, gps->lon_ref, budget);
            if (!lon_ref) return std::nullopt;
            fields.gps_lat = *lat_ref == "S" ? -**lat : **lat;
            fields.gps_lon = *lon_ref == "W" ? -**lon : **lon;
        }
    }
    return fields;
}

// jpeg.ts extractJpegTiff。APP1 "Exif\0\0" の後ろ (TIFF ヘッダ以降) を返す
std::optional<lorica::byte_view> extract_jpeg_tiff(lorica::byte_view jpeg) {
    const auto u8 = [&](std::size_t at) { return read_uint(jpeg, at, 1, false); };
    if (u8(0) != 0xFFu || u8(1) != 0xD8u || u8(2) != 0xFFu) return std::nullopt;   // isJpeg
    std::size_t at = 2;
    while (jpeg.subview(at, 4)) {                                       // at + 4 <= size を溢れずに比べる
        if (u8(at) != 0xFFu) return std::nullopt;
        const auto marker = u8(at + 1);
        if (marker == 0xFFu) { at += 1; continue; }                     // fill byte
        if (marker == 0xDAu || marker == 0xD9u) return std::nullopt;   // SOS / EOI
        const auto len = read_uint(jpeg, at + 2, 2, false);
        if (!len || *len < 2 || !jpeg.subview(at + 2, *len)) return std::nullopt;
        if (marker == 0xE1u) {
            const auto header = jpeg.subview(at + 4, 6);
            if (header && detail::is_exif_header(*header))
                // len < 8 では Node は空の TIFF を返して走査を止める。どちらも結果は 'exif_missing'
                return *len >= 8 ? jpeg.subview(at + 10, *len - 8) : std::nullopt;
        }
        at += 2 + *len;                                                 // 区間は検査済み
    }
    return std::nullopt;
}

// readPhotoExif の JPEG 側。失敗は Node と同じく空の項目 (→ 'exif_missing')
ExifFields read_jpeg_exif(lorica::byte_view photo, lorica::input_budget& budget) {
    const auto tiff = extract_jpeg_tiff(photo);
    return tiff ? parse_tiff_exif(*tiff, budget).value_or(ExifFields{}) : ExifFields{};
}
}
```

ハンドラ側の予算と写真ビュー:

```cpp
// POST /api/checkin/gps。multipart の解析は Portus に無い (10 章 P-3)。photo 部品の [offset, length) を得た後
lorica::input_budget budget({
    .bytes = exif::gps_body_limit_bytes,                           // 要求内で作るコピーの合計。写真は ctx.body を指すだけで複製しない
    .elements = exif::max_ifds * exif::max_ifd_entries + 64,       // IFD エントリ + multipart の部品
    .allocations = 64,                                             // Exif 文字列・部品ごとの確保
    .depth = 2,                                                    // IFD0 -> Exif/GPS IFD は 1、HEIC の meta -> iinf -> infe は 2
});
const auto raw = std::as_bytes(std::span(ctx.body.data(), ctx.body.size()));
const auto photo = lorica::byte_view::make(raw.data(), raw.size(), exif::gps_body_limit_bytes)
                       .and_then([&](lorica::byte_view body) { return body.subview(photo_offset, photo_length); });
if (!photo || photo->size() == 0 || photo->size() > exif::max_photo_bytes)
    return portus::json(portus::Json::object({{"error", "photo_invalid"}}), 400);   // GPS_ERROR_STATUS.photo_invalid
const auto fields = exif::read_jpeg_exif(*photo, budget);
// SHA-256 (使い回し検知) は byte_view からポインタを取れないので、元の raw.subspan(photo_offset, photo_length) を渡す
```

- 本文全体が `GPS_BODY_LIMIT_BYTES` を超えるとき、Node は `{ error: 'photo_invalid' }` を 413 で返す。Portus では本文長の検査がサーバ全体の `max_body_bytes` だけなので、この 413 を Node と同じ形で返すには P-1 が要る。
- HEIC (`heic.ts`) も同じ方針で移す。ボックスの 64 ビット長は `narrow<std::size_t>` と `checked_add` で扱い、`iloc` の item 数・extent 数は 1 件ごとに `consume(0, 1, 0)` してから読む。`size == 0` は「残り全部」、壊れたボックスは例外でなく走査の打ち切り (Node の `readBoxes` は `break`)。`construction_method` 0 だけを扱う。
- `byte_reader` を使う場合 (前進だけの JPEG / HEIC の走査) は `byte_reader r(raw.subspan(...))` で作る。`checked_integer.hpp` が入るので、その翻訳単位の `checked_add` は同じ型どうしでしか呼べない。
- 予算の `bytes` を写真の大きさより小さくすると、作為的な巨大 ASCII 値を持つ写真で Node より早く `exif_missing` になる。写真の大きさ以上にしておけば Node と同じ結果になる。

## 7. Aedilis の外部入力と Lorica の当て方

| 入力 | Node の上限・扱い (写し) | C++ での当て方 |
|---|---|---|
| 会議 API の JSON 本文 | `bodyLimit({ maxSize: 131072 })`、`入力が大きすぎます` 413、`入力形式が不正です` 400 | 5 章。`byte_view::make` で上限、解析前に `consume`、`Json::parse` の深さ |
| Managed Meet の本文 | `bodyLimit({ maxSize: 8192 })` | 同上 (上限 8192) |
| GLab 委譲の本文 | `maximumBodyBytes` 64 KiB / 8192、超過・不正・期限切れは `{ error: 'delegated_request_ended_or_invalid' }` (400/408/413) | 同上。上限は経路ごと (P-1) |
| 予約・施設・チェックイン・ゲートウェイ登録の JSON | 上限なし (Hono 既定)、`bad_json` など | Portus の `max_body_bytes` が実質の上限。解析は 5 章と同じ |
| GPS チェックインの multipart | `GPS_BODY_LIMIT_BYTES`、`MAX_PHOTO_BYTES`、`photo_invalid` | multipart 解析 (P-3) の結果を `byte_view` で受ける。6 章 |
| 写真の Exif (JPEG・HEIC・TIFF) | `MAX_IFD_ENTRIES = 1024`、失敗は `{}` → `exif_missing` | 6 章。`subview`、`consume(0, count, 0)`、`permits_depth` |
| PASETO・attestation・位置の宣言 (base64url + JSON + Ed25519) | ライブラリ任せ | 復号前に長さを `byte_view::make` で上限、復号後の大きさを `checked_multiply`。検証は Portus (Lorica は暗号を持たない) |
| ヘッダ (`authorization`、`x-glab-booking-context`、要求 ID) | 例: 要求 ID は 128 文字まで | Actio `cpp/src/http/local_access.cpp` と同じく、名前と値の長さを `checked_add` して予算に計上 |
| クエリの数値 (`from`、`to`) | `Number(...)` と `Number.isFinite` | 範囲を決めて変換し、整数へは `narrow` / `saturate_cast` |
| PostgreSQL の結果 | - | Portus へ移す接続層 (Actio `postgres_wire.cpp`) が `byte_view` と `input_budget` で列数・値の大きさを制限済み |
| 起動時の方針値 | `CHECKIN_MIN_ASSURANCE` (既定 `medium`)、`CHECKIN_PASSKEY_STREAK_WARN` (既定 5) を呼び出しごとに env から読む | 起動時に 1 回読み、`sealed_value<Assurance>` と `sealed_value<std::uint32_t>` (または 1 つの `sealed_pack`) にする。env は起動後に変わらないので結果は同じ |
| Node の定数 (`MAX_PHOTO_BYTES`、`STATEMENT_FRESHNESS_MS`、`GPS_RATE_LIMIT` など) | `const` | `inline constexpr`。`sealed_value` にしない |
| 秘密 (`GLAB_AEDILIS_CONTEXT_SECRET`、`CERNERE_PROJECT_CLIENT_SECRET`、OAuth トークン) | Excubitor が注入 | Lorica の対象外。`sealed_value` は文字列を持てず、秘密を隠さない |

起動時の方針値の例:

```cpp
#include <lorica/sealed_value.hpp>

enum class Assurance : std::uint8_t { low, medium, high, manual };

int main() {
    try {
        // checkin/service.ts と同じ既定値・検査で env を読む関数 (省略)
        const lorica::sealed_value<Assurance> min_assurance(read_min_assurance());
        const lorica::sealed_value<std::uint32_t> passkey_streak_warning(read_passkey_streak_warning());
        return run_server(min_assurance, passkey_streak_warning);   // サーバの寿命より長く main に置く
    } catch (const std::system_error&) {
        return 1;                                                   // OS が拒否。書ける代替は無いので起動しない
    }
}
```

## 8. 落とし穴

1. **混在型の `checked_add`**: `checked_integer.hpp` か `byte_reader.hpp` を含む単位では `checked_add(n, 1)` がコンパイルできない。`std::size_t{1}` と書く。含まない単位では負の値が黙って巨大な `size_t` になる。
2. **深さは計上しない**: `input_budget` に深さの `consume` は無い。`permits_depth` に絶対深さを渡す。`remaining().depth` は減らない。
3. **予算の並び**: `budget_limits` は `bytes, elements, allocations, depth` の順。README の例 `{1024 * 1024, 4096, 128, 32}` のような位置指定は取り違えやすいので指示付き初期化子にする。
4. **予算は返らない・移せない**: 解放しても戻らない。コピーも移動もできないので参照で渡す。1 要求 1 個。要求をまたいで共有しない。
5. **後から計上しない**: 確保・展開・再帰の前に計上する。Portus の `Json::parse` のように途中で予算を見られない処理は、入力の大きさから最悪値を先に計上する。
6. **ビューの寿命**: `byte_view` は `ctx.body` を指すだけ。ビューを使い終わるまで `ctx.body` を変えたり移動したりしない。ワーカースレッドへ渡すときは本文ごと渡す。
7. **空の `optional` を外さない**: EXTENDED では libstdc++ のアサーションや `_MSVC_STL_HARDENING` が有効で、空の `std::optional` への `*`・`vector` の範囲外は `abort` する。入力でプロセスが落ちる (サービス停止) ので、Lorica が返す `optional` は必ず確かめてから使う。`.value()` は例外になり、Portus では 500 になる。
8. **失敗の写し方**: Lorica の失敗は値 (`optional` の空、`false`)。Node と同じステータスと JSON の `Reply` に写す。例外で投げると `internal error.` 500。Exif の失敗は 4xx ではなく空の項目 (`exif_missing`)。
9. **`byte_view::make` の `maximum`**: ビュー 1 つの上限で、予算とは別。`maximum` を通っても予算を超え得るので両方見る。
10. **`sealed_value` は main の中で**: 名前空間スコープで作ると OS の拒否が `main` の前の終了になる。秘密・文字列・要求ごとの値には使わない。
11. **依存は最上位で find**: `find_package(OpenSSL)` などを Portus の `add_subdirectory` より後や下位ディレクトリだけで呼ぶと、木の走査が `directory-scoped import` で構成を止める。
12. **リンク式**: `$<TARGET_PROPERTY:...>` を含むリンクは木の走査で拒否される。`$<$<PLATFORM_ID:Windows>:ws2_32>` のような条件式は通る。
13. **ビルド型**: 単一構成で `CMAKE_BUILD_TYPE` が空だと FORTIFY が付かない。Lorica パッケージ自体も Release で作る。
14. **全非推奨がエラー**: `DEPRECATE_UNSAFE_APIS` は対象の全ての非推奨をエラーにする。MSVC では `getenv`・`fopen` などの C4996 も含む (Portus は `_dupenv_s` と `_wfsopen` で避けている)。`_CRT_SECURE_NO_WARNINGS` を定義すると拒否自体が効かなくなるので定義しない。
15. **木の外の対象**: どの根からもリンクされないライブラリは保護されない。テストの実行ファイルも根として呼ぶ。
16. **MSVC の C++23**: MSVC 19.52 未満では `cxx_std_23` が草案モード (`/std:c++latest`)。ISO C++23 を要件にするなら `lorica_iso_cxx23_supported` で確かめる。
17. **事前ビルド済みの依存**: libpq、OpenSSL、CRT は保護されない。`LORICA_UNHARDENED_IMPORTED_DEPS` に出る名前を記録し、実際のコンパイルコマンドと成果物で確かめる。後から付いた矛盾するフラグで保護は弱まる。
18. **サニタイザと memguard**: 同じリンク閉包に置けない。サニタイザ有効の構成はインストールを拒否し、`verify_binary.py` はサニタイザ入りの成果物を拒否する。出荷用と検証用はビルドディレクトリを分ける。

## 9. Lorica がしないこと

- 任意の C++ をメモリ安全にしない。`byte_view`・`byte_reader` は宣言された大きさに対して添字を検査するだけで、ポインタの妥当性・解放後使用・二重解放・型の取り違えは検出しない。
- 確保を観測しない。`input_budget` は呼び出し側の申告を数えるだけ。
- タイムアウト・同時実行数・レート制限・認証を持たない (README `Protection limits`)。Node の `SlidingWindowLimiter` (`GPS_RATE_LIMIT = { limit: 5, windowMs: 60000 }`) や会議 API の 1 分 120 回は Aedilis か Portus で作る。
- 暗号・署名検証・定数時間比較・乱数・秘密の保管や消去・専用アロケータを持たない。
- JSON・multipart・UTF-8・base64 の解析器を持たない (Portus の担当)。
- 事前ビルド済みの依存を保護しない。全オブジェクトに保護が入ったことを証明しない。`verify_binary.py` は実行ファイルのメタデータだけを見る。
- `sealed_value`/`sealed_pack` は秘密を隠さない。プロセス自身による書き換え (`mprotect`、`madvise`、`/proc/self/mem`、`ptrace`) を止めない。
- 契約は入力検証ではない (`ignore` で消える)。
- 本番のセキュリティ認証ではない。Lorica 0.1 で移行済みのサービスはまだ無い。

## 10. Aedilis に足りないもの

Lorica の方針 (AGENTS.md と `lorica-cpp-hardening` スキル) では、不足は各リポに複製せず Lorica / Portus へ独立 PR で足す。

| ID | 先 | 不足 | Aedilis で要る理由 |
|---|---|---|---|
| P-1 | Portus `http` | 本文の上限がサーバ全体の `max_body_bytes` だけで、経路の一致より前に `payload too large.` (text/plain) の 413 を返す。経路ごとの上限と、経路ごとの 413 本文が無い | GPS チェックインは 10 MiB + 64 KiB、会議は 131072、Managed Meet は 8192、GLab 委譲は 64 KiB / 8192。Node は経路ごとの JSON (`{ error: 'photo_invalid' }`、`{ error: '入力が大きすぎます' }`) で 413 を返す。全体の上限を写真に合わせて上げると全経路が 10 MiB を受ける |
| P-2 | Portus `http` | ハンドラの前に全ての本文を `merge_body` で `Json::parse` (深さ 64、予算なし) し、失敗するとフォームとして解析して `ctx.query` へ混ぜる。経路ごとに止める手段が無い | multipart の写真本文 (最大 10 MiB) も JSON → フォームとして解析され、`&` の多い本文では `ctx.query` に大量のキーができる。Lorica の予算より前に起きるので、ハンドラ側の計上では防げない |
| P-3 | Portus `http` | `multipart/form-data` の解析器が無い | `POST /api/checkin/gps` は `photo`・`locationStatement`・`lat`・`lon`・`accuracyM`・`positionAt` を multipart で受ける。部品数・部品ヘッダの大きさに上限を持ち、`ctx.body` 内の `[offset, length)` を返す形 (複製しない) が要る |
| P-4 | Portus `json` | `Json::parse` に深さ以外の上限 (値の数・バイト数) や `input_budget` を渡す口が無い | 5 章の最悪値の事前計上で代用できるが、見積もり (`json_value_cost`) が粗い |
| P-5 | Portus `crypto` | 定数時間の比較が無い。Ed25519 の SPKI PEM 読み込みと検証が無い (設計済み) | Node は `timingSafeEqual` を `gateway-token.ts`・`booking-access/context.ts`・`meet/oauth.ts`・`meetings/device-identity.ts` で使う。ゲートウェイの公開鍵は PEM で登録され `asymmetricKeyType === 'ed25519'` を確かめる |
| P-6 | Portus / Aedilis | レート制限の部品が無い (Lorica は対象外と明記) | GPS チェックインの 1 分 5 回、会議 API の 1 分 120 回 (IP の表は 10000 件まで) |
| L-1 | Lorica `byte_view` / `byte_reader` | `byte_view` に先頭ポインタ・`std::span` を返す口と、オフセット指定のエンディアン付き整数読み出しが無い。`byte_reader` は前進だけで任意位置へ移れない | TIFF IFD はオフセットで飛ぶので、6 章のように 1 バイトずつ `at()` で組み立てるか読み手を作り直す。SHA-256 には元の span を別に持つ必要がある |
| L-2 | Lorica パッケージ | `tools/verify_binary.py` と `tools/lorica_analyze.py` がインストールされず、`LoricaConfig.cmake` もその場所を示さない (README の CTest 例の `LORICA_SOURCE_DIR` はパッケージが定義しない) | 受入条件の `verify_binary.py` を CTest に載せるのに Lorica のソースの場所を別に渡す必要がある |
| L-3 | Lorica `verify_binary.py` | 実行ファイルだけを扱い、DLL / 共有ライブラリは拒否する | Windows で配る libpq・OpenSSL の DLL は検査できない |

## 出典

- Lorica: [`README.md`](../../../../Lorica/README.md)、[`include/lorica/`](../../../../Lorica/include/lorica/)、[`cmake/LoricaHardening.cmake`](../../../../Lorica/cmake/LoricaHardening.cmake)、[`cmake/LoricaInject.cmake`](../../../../Lorica/cmake/LoricaInject.cmake)、[`cmake/LoricaConfig.cmake.in`](../../../../Lorica/cmake/LoricaConfig.cmake.in)、[`cmake/LoricaTargetGraph.cmake`](../../../../Lorica/cmake/LoricaTargetGraph.cmake)、[`cmake/LoricaCxxStandard.cmake`](../../../../Lorica/cmake/LoricaCxxStandard.cmake)、[`CMakeLists.txt`](../../../../Lorica/CMakeLists.txt)、[`spec/feature/security-contracts.md`](../../../../Lorica/spec/feature/security-contracts.md)、[`spec/feature/checked-apis.md`](../../../../Lorica/spec/feature/checked-apis.md)、[`spec/feature/sealed-values.md`](../../../../Lorica/spec/feature/sealed-values.md)、[`spec/feature/sealed-packs.md`](../../../../Lorica/spec/feature/sealed-packs.md)、[`spec/feature/memguard.md`](../../../../Lorica/spec/feature/memguard.md)、[`spec/feature/sanitizers.md`](../../../../Lorica/spec/feature/sanitizers.md)、[`examples/consumer/main.cpp`](../../../../Lorica/examples/consumer/main.cpp)、[`tools/verify_binary.py`](../../../../Lorica/tools/verify_binary.py)
- Portus: `cpp/CMakeLists.txt`、`cpp/include/portus/{http,json,util,crypto}.hpp`、`cpp/src/http/{server,body}.cpp`、`cpp/src/core/{json,env}.cpp`
- Actio: `cpp/CMakeLists.txt`、`cpp/src/http/write_body.cpp`、`cpp/src/db/postgres_wire.cpp`
- Aedilis (Node): `server/routes/checkin.ts`、`server/checkin/gps-input.ts`、`server/checkin/gps-service.ts`、`server/checkin/exif/{index,jpeg,tiff,heic}.ts`、`server/checkin/service.ts`、`server/meetings/routes.ts`、`server/routes/reservations.ts`、`server/glab/{operation-body,meeting-target,managed-meet-target}.ts`
