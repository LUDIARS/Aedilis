---
task: cpp-migration
project: Aedilis
kind: implementation
created: 2026-12-10
memory_links: []
---

# Aedilis サーバーを C++ に移行する

依頼 (2026-12-10 neco): 「Ae を C++ に移行する」。

設計は [C++ 移行](../feature/cpp-migration.md) (`AE-CPP-BACKEND`)。Node の `server/` を Portus + Lorica の C++23 実装に段階的に置き換え、画面・API・DB のデータは変えない。

## 完了条件

- 設計書の受入条件 1〜5 を満たす。
- 段階 0〜10 を独立した Revisor local PR で進め、各段階の回帰確認の結果を設計書に記録する。
