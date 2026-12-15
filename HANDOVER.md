# HANDOVER — Clipvionyx-Win

## 現在地
- 2026-12-15: 新規製品の初期設計。アプリ本体は未実装。ビルド・実機試験・成果物は未作成。
- 製品名: Clipvionyx、EXE候補: Clipvionyx.exe。初回実装版候補: v0.1.0 Preview。
- 正本: docs/DESIGN-INTENT.md / ARCHITECTURE.md / UI-UX.md / ROADMAP.md / TEST-PLAN.md。
- この公開リポジトリは製品仕様のみ。非公開共通規格・個人データを持ち込まない。プロジェクトライセンスは所有者未決定。GitHub Actions全面禁止。

## 次担当の開始点
1. 開発を依頼された担当者はAGENTSと設計資料、対象ブランチを確認し、利用可能な最新共通規格も照合。
2. Windowsネイティブ環境、SDK/コンパイラ、依存、UI描画とテスト手段を確認する。C++/Win32/Direct2D/SQLite案を小さな検証で評価し、採用理由・測定値を記録。
3. 先に堅牢な即時保存、ファイル履歴メタデータ、画像再利用を実証し、UI主要部品の実描画を早期に検査。第1段階の機能を実装し、性能・保存・ポータブル・UIを回帰検証する。
4. 実行一式を優先し、不可の場合は完全BuildKit。初回ビルド構成・版数・成果物・検証結果を保存。未検証は明記。Stable/タグ/正式Releaseは承認待ち。
5. 追加機能はROADMAPに沿って進め、重要な設計判断・保留・問題を更新する。ファイル操作の範囲と暗号化方式は未確定部分を明示し、勝手に広範囲監視・外部送信を有効にしない。

## 初回ビルド基準
前回配布版: N/A。ツールチェーン・依存・BuildKit・配布物SHA: 未確定/未生成。実機合格項目: なし。

## 分業設計の追加（2026-12-15）
Windowsネイティブ担当が共有契約・UI・OS連携・統合・実行版、Cloud担当がSQLite等の共通層と試験を担当する。詳細・着手順はdocs/DEVELOPMENT-SPLIT.mdと担当別指示（CODEX-WINDOWS.md / CODEX-CLOUD.md）。Windows担当による初期基準SHAの公開後にCloud着手。現時点では実装・担当枝の作成は未着手。

## 2026-12-15 Windows 共有基盤（上記の初期状態を更新）
main 49b9b78 から dev/windows。docs/CONTRACT.md と include/clipvionyx/core/store.hpp が初回基準。Cloud は基準コミットから別枝で src/core と tests/core に着手。Windows 11 build 26300 x64、MSVC 19.44、SDK 26100、CMake 3.31.6、BUILD.bat Release で契約・固定SQLiteの検査 1/1 成功。Linux、保存実装、製品EXE、性能・耐久性は未検証。

## Windows 段階0 追加検証
Cloud 起点は dev/windows の 7492088d4f18666e3ed1f04acc6929284269beeb。Windows 実装は src/windows、検査は tests/windows、手順は BUILDING.md。製品には native_link 用の失敗応答や PanelLab の合成データをリンクしない。Cloud 側の変更なし。
- Release x64 CTest 3/3 成功。契約、UTF-8、画像境界、合成4画面のDirect2D描画 (96/120/144/192 DPI)、非表示HWNDのタブ・検索、36件のスクロール位置とキー選択を検査。試験のDPI座標と合成タイトルの余白を修正後再試験。明暗の描画は目視確認。入力欄の実画面、IME、UI Automation、物理モニターの受入は未完。
- 独立 SQLite 3.55.0 WAL/FULL 合成100件の単発計測 p50 1.208 ms、p95 1.899 ms。試験子プロセスを未確定1件の途中で強制終了し、再開後100件の内容を確認。製品の保存ACK・電源断・性能合格を意味しない。
- Win32 ホストはコンパイルとリンクのみ。クリップボード取得・再出力、除外、貼付、常駐、単一起動の実機検証は未実施。PNG単独出力の互換性、DIB対応範囲、遅延レンダリング、認証画面等の宛先保護、再利用日時、終了時失敗通知も要検査。製品の即時保存・移行・常駐計測は未判定。
- 次は Cloud 成果SHAの差分とテストを確認し、承認範囲内で統合。設定・管理画面、定型文編集、ピン等の操作導線、原寸スクロール、完全な長文表示、ショートカット変更、OCR等は未完。ROADMAP と TEST-PLAN を継続。v0.1.0 は操作確認専用。正式な製品Previewは未発行。
