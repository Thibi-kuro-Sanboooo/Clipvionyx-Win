# Clipvionyx 0.7.0 Preview / 第5回 検証・引き継ぎ（2026-12-17 JST）

Windows x64 向け **BuildKit**。独立 Build 番号なし。Runtime EXE や Stable の配布ではない。GitHub Actions は使わず、専用枝のみ。Windows 実機未検証。

## 起点と照合

- 管理指示：management/next-instruction-20261217 @ 7224310586f39b50f1264dba04d4a2c169075ebd の docs/NEXT-DEVELOPMENT-2026-12-17.md。冒頭の 0.5.0 追補より後に前回 0.6.0 で実装済みの連結・差分を保護。共通規格確認時点 138afc1d9fa38aad70e5d36f27736dea6103dfb5。別プロジェクトの作業、main、管理枝、旧枝、タグには変更なし。
- 前回：dots/clip-r4-20261217 @ b5e9ab7a2801b0c8129746a9dc7457b8b3828fd8。前回配布ソース fbb01e475893f22163e3143001c7c404b0e11e08 との差は引き継ぎ・検証記録。前回の配布物情報は[0.6.0 の検証記録](VERIFICATION-0.6.0.md)と照合。前回 ZIP 自体の再取得・実機 EXE の照合は未完了。
- 今回：[dots/clip-r5-20261217 @ 6aed7f7bb3d67535348a32d49818795cbd695f93](https://github.com/Thibi-kuro-Sanboooo/Clipvionyx-Win/tree/6aed7f7bb3d67535348a32d49818795cbd695f93)（Git tree d74920754560e9abc0a6afd3e06b05fcea26cd9f）。GitHub から取り直して親、tree、全 blob と作業対象を照合。配布後の検証記録と HANDOVER 追記は文書のみで、製品はこのコミットに固定した。

## 配布物
|ファイル|bytes|SHA-256|
|---|---:|---|
|Clipvionyx-v0.7.0-Preview-BuildKit.zip|3,294,874|277340a72c7b7e47b4b8799d48b5f89680e75ab3b3751a209231c3cbd0de02c7|
|Clipvionyx-v0.7.0-Preview-Source.zip|212,842|349812533da0ebbeddeeb698e70e09fc375079dd9cfa83bf526f207c9445aecf|
|Clipvionyx-v0.7.0-Preview-SHA256SUMS.txt|208|1ac6b2e38384cc3f979520dfa407a2618eac5f2c5cc85370d0502ff20750cc8d|

- 受け渡しは依頼元への非公開ファイル。Source は 79 blob、BuildKit はそのうち BUILD.bat のみ CRLF 化して vendor/sqlite.zip、SOURCE-TREE.txt、SHA256SUMS.txt を加えた82件。両 ZIP を別の空フォルダーに展開、全バイト照合・CRC・内部81件の SHA-256 に合格。SQLite 3.55.0 公式配布 ZIP は c3408626159420e3096ff78825648787eb92e3e1250ecbae1ea096cfeb1fd782、内部 CRC も確認。
- [ビルド方法](../BUILDING.md)：Windows x64、MSVC 14.44、Windows SDK 10.0.26100.0、VS CMake と Ninja、Windows PowerShell 5.1 が別途必要。上書きせず新規展開し BUILD.bat。既存版や利用者の実データをビルドに使わない。

## 確認した範囲

- 合成入力の Linux Release：前回基準 13/13。今回の新規展開 BuildKit は日本語・空白を含む別パスから同梱 SQLite、CMake 3.31.10、Ninja、GCC 14.2.0 で構成し、CTest 15/15、36.01秒。通常回帰、原本保全、保管上限、復旧、障害、連結、差分を含む。認識、キー、配置の対象試験も別途各5回連続合格。
- 索引：認識のみ合成ワーカーで停止させ、実装と同じキュー、SQLite、合成画像ストアで保存503回を継続（253 ms）。3件待ち、500件は OCR だけ省略。RAM、コピー元不明、0番、サイズ超過、同意前の遅延通知、停止と再開、失効した認識結果、未対応・空・長過ぎる認識結果、手動優先、削除後の同一バイト再保存、再起動後の検索と元画像一致を検査。OS の実際のイベント欠落率・認識速度ではない。
- キー：188通りの構文と保存形式、旧プリセットへの復帰、競合、保存失敗、解除失敗時の ID 隔離、古い起動通知を合成検査。配置は狭幅・DPI 相当を含む 2,548 条件の幾何検査。実登録や可読性は含まない。
- 性能：Linux 一時環境での単発 p95（ms）、前回基準 → 今回新規展開：10万件テキスト保存 0.634 → 0.477、希少な日本語の検索（1万件）3.545 → 8.556、（10万件）57.406 → 45.044、合成1080p画像のDB保存 55.983 → 63.211。この試験は UI や実 OCR を通さない。並行負荷や I/O により変動し、Windows の性能保証・改善根拠にはしない。
- 追加検査：MinGW-w64 x64 GCC 14 の構文検査10単位（host、panel、PanelLab、store、core/main、contract 配下の batch・layout・local_translation・shortcut・text_batch）。Linux C++ ASan/UBSan の対象8件合格。リーク検出は無効、Windows 実行と長時間リークは未確認。
- 独立レビュー：キー解除失敗時の ID 再利用、登録前にキューに入った通知、削除された適格画像の遅延応答について指摘と修正後の再確認。登録中の1件が完了する場合を画面・説明書に明記。登録待ちは取り消し、既に保存した文字は保持する。

## 残課題
開発環境は Linux。MSVC 14.44、Windows SDK／C++/WinRT、Windows デスクトップがなく、本来の Windows ビルド・Runtime 生成、PanelLab 実描画、キー競合、IME・DPI・トレイ・実クリップボード・実 OCR、CPU・メモリ・電源断は UNVERIFIED。別のビルド方式や監視方法で代替しない。[Microsoft の OCR 対応条件・汎用翻訳の保留](PACO-REVIEW-0.7.0.md)と[受入項目](TEST-PLAN.md)を確認。終了時の処理中 OCR は結果を無効化して OS 処理の完了を待つため、停止時間は実機測定が必要。
