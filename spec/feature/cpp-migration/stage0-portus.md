# 段階 0: Portus・Lorica に足す共通部品

親文書 [C++ 移行](../cpp-migration.md) の段階 0。不足の根拠は [Portus API](lib-portus.md) §13 の G1〜G21、[Lorica API](lib-lorica.md) の L-1、各領域仕様の §10。本書は段階 0 で何をどこに足すかの決定を記す。

## 互換性の判定方針

- D-1 応答の互換は、ステータス・ヘッダの意味・JSON を解析した値で判定する。バイト単位の一致は、相手がそのバイト列に署名・ダイジェスト・HMAC を取る箇所 (GLab 委譲の `headersDigest`・`contentDigest`、`bodyHash`、`x-glab-booking-context`) に限って求める。
- D-2 Portus の JSON 出力は `JSON.stringify` と同じ形にそろえる (数値は ECMAScript `Number::toString` の最短表記、`\b`・`\f`、0x7F はそのまま)。Portus は Node サーバー部品の移植であり、他の利用者にも害が無い。
- D-3 Portus の鉄則「表に無いものは 404」を守る。Node 版との意図した差分として次を記録し、段階ごとの照合で除外する。
  - 一致しない `/api/` 以外のパスは `302 Location: /` ではなく 404 にする。応答本文はアプリが差し替えられる (`/api/` は `{"error":"not_found"}`)。
  - CORS の preflight は表にあるパスにだけ 204 を返す。
  - 静的配信は `public/` の配布物 (esbuild の出力と固定のアセット) だけを GET/HEAD で返し、`public/src/` の TypeScript は返さない。
  - `Transfer-Encoding` 付きの要求は従来どおり 411。
- D-4 外向き通信は 3xx に従わない (Portus の既定)。Cernere・Google・Discord・Concordia の呼び先は 3xx を返さない前提とし、返した場合は失敗として記録する。
- D-5 日時の解析は ISO 8601 / RFC 3339 の形だけを受ける。V8 の `Date.parse` 独自形式は受けない。base64url は正規形だけを受ける (Node が作ったトークンは正規形)。

## Portus に足す部品

部品ごとに独立した Portus の local PR にする。各 PR に Portus の `spec/feature/` の仕様、C++ のテスト、呼び出し元 (Aedilis の段階) を書く。公開ヘッダは C++17 で読めるままにする。

| PR | 名前 | 中身 | 対応する不足 |
|---|---|---|---|
| P1 | crypto・トークン・文字列 | Ed25519 検証 (生鍵・SPKI/証明書/秘密鍵 PEM から公開鍵、鍵種判定)、定数時間比較、base64url の厳密復号、hex 復号、PASETO v4.public 検証 (PAE、`exp`/`nbf`/`iat`/`aud`)、公開鍵集合 (取得関数と周期を引数にする)、ISO 8601 解析、WHATWG UTF-8 復号 (U+FFFD 置換・BOM 除去)、UTF-16 長、ECMAScript の空白 trim | G4・G5・G6・G15、auth/meetings の文字列要件 |
| P2 | HTTP サーバー | 末尾スラッシュを区別する厳密一致 (選択式)、HEAD を GET のルートで受ける、表に明示する末尾ワイルドカード `{name:*}`、ルートごとの本文上限と本文受信前の受付判定 (超過応答の差し替え)、生の要求ターゲットと先勝ちのクエリ取得、ルートごとの `merge_body` 抑止、404・500 応答の差し替え口、CORS 設定、同名ヘッダの連結取得、相手切断の印、待ち受けアドレスの全アドレス指定、正常停止 (drain と停止合図の補助、Windows のコンソール制御を含む) | G2・G3・G9・G10・G11・G12・G18・G21、経路の厳密一致 |
| P3 | HTTP の内容部品 | 静的配信 (起動時に配布物を列挙して GET/HEAD のルートを作る。MIME 表、`Content-Length`、`Last-Modified`、`Range`、パス逸脱・シンボリックリンク・上限超過の拒否、ルートごとの追加ヘッダ)、Cookie の解析と `Set-Cookie`/削除の組み立て (hono/cookie と同じ属性順)、multipart/form-data の解析 (境界・部分数・ヘッダ長・値長に上限、本文内の範囲で返す) | G1・G7・G8 |
| P4 | JSON | D-2 の出力、解析時の上限 (バイト数・値の数・深さ) を受ける口 | G14、P-4 |
| P5 | PostgreSQL 接続層 | Actio の `cpp/src/db/postgres_*` を Portus の任意ターゲット (`portus::postgres`、libpq が無ければ作らない) へ移す。接続方針と接続先・`application_name` を引数に、例外に SQLSTATE、影響行数、列名と型 OID、SAVEPOINT と advisory lock 付きトランザクション補助、プールの停止 | G19 |
| P6 | ログと Augur | Vestigium 形式の LogSink (`<logs>/<service>/YYYY-MM-DD.jsonl`)、Augur の C++ 実行時を公開ヘッダにする (Actio の版 3 にそろえる) | G16・G20 |
| P7 | 外向き通信 | `fetch` の取り消し印、WebSocket クライアントの `Sec-WebSocket-Protocol` と任意ヘッダ | G12 (外向き)・G13 |

P5 の後に Actio の PR で `actio_postgres` を Portus の `portus::postgres` に置き換え、Actio の Augur を P6 の公開ヘッダに置き換える (C-29 の値は Actio が渡す方針として残す)。

`wss://` は足さない。HQ・AWS とも `CERNERE_BASE_URL` は loopback の `http://` で届く前提とし、段階 3 で拠点の値を確かめる。

## Lorica に足す部品

| PR | 中身 | 対応する不足 |
|---|---|---|
| L1 | `byte_view` の先頭位置と長さの取得、絶対オフセット指定のエンディアン付き整数読み出し (範囲外は空) | L-1 (Exif の TIFF IFD・HEIC の箱の走査) |

## Aedilis 側に置くもの

Cernere の `.well-known/cernere-public-key` の経路名と鍵の形式、`kind`・`sub`・管理者の判定、GLab の分類表とダイジェスト、レート制限、背景仕事の周期 (公開鍵 6 時間、outbox 15 秒)、`settings.json` の読み込み、Node の動作に合わせた業務規則は Aedilis の `cpp/` に置く。

## 試験

各 PR はテストを書いて含める (暗号は RFC 8032 の Ed25519 と PASETO 公式 v4 のテストベクタ)。ビルドは各 worktree で確かめる。CTest とサニタイザの実行は人間の許可を得てから行う (Portus・Actio の CLAUDE.md はテストの実行を求めるため、許可が出るまで提出を保留する)。
