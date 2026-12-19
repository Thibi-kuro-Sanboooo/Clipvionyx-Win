# HANDOVER — Clipvionyx-Win

**v0.14.0 Preview（Windows実機確認待ち）**：[修正根拠・世代管理の保護範囲・開発側の検証・一括受入手順](docs/VERIFICATION-0.14.0.md)。以下の旧版記録は履歴。

v0.13.0 Preview: 通常履歴の「取り込み」、原形式保存、時系列画像を黙って静止画化しない再利用、定型文グループ操作。対象形式別の前提・未対応・Windows受入手順は [原本/形式対応表](docs/ROUND13-IMAGE-MATRIX.md)。


0.12.0 Preview。現行ビルド手順はBUILDING.md、受入手順はdocs/ROUND12-ACCEPTANCE.md。実使用データではなく、空の別フォルダーと合成画像で試す。

## v0.11.0 Preview
[配布ソース・検証結果・SHA-256](docs/VERIFICATION-0.11.0.md)。新規BuildKit展開のLinux試験19/19合格。10万件の検索p95は同条件での旧版再測定より増加。前回配布時の数値と区別し、Windowsでの計測は未実施。

前回配布 d6cb87fd6c6e95bc919c672fd3c88e043ad34a90 と文書更新 9b6d448cc6919de47534588461db4d6a79e1712d を継承。受信はトレイまたはデータ管理から開く専用面。通常の外側クリック格納はこの面だけ一時的に抑止。読み取り→件数確認→コミットを分離し、閉じると未確定分は破棄。署名・配布方式は変更していない。新規展開でのWindows MSVC/実Explorer/OLE/WinRT/常駐負荷確認、JPEG EXIF回転表示は未確認。

## v0.10.0 Preview
[対応ソース・配布物SHA-256・検証・未確認事項](docs/VERIFICATION-0.10.0.md)
第9回の製品ベースは配布ソース76e3561b1310448dff7d591149c29e657b77d623、文書更新cec4241。従来のBuildKit構成と単一の版付きルートを維持。変更範囲は画像定型の安全な除外・復帰・並べ替え、通常テキストのページ横断選択。Windows受入・正式版認定はしていない。

[0.9.0 Previewの検証・対応コミット・SHA-256](docs/VERIFICATION-0.9.0.md)

## v0.9.0 Preview / 第8回
- 基準: v0.8.0 配布ソース `9485f4ad7c256197f1df6bc1e3bbebf9db84caca`、文書追記 `d19614b8782b77f557e2f421b24cd02d05573c5b`。管理追補の既存機能・難所・対象外条件を継承。
- 画像定型の名前と分類の管理、絞り込みを追加。元PNGと既存のカレンダー、検索、履歴DB、従来のコピー操作は維持。詳細は [設計意図](docs/DESIGN-INTENT.md)、[受入計画](docs/TEST-PLAN.md)。
- 管理中はクリックしてもコピーしない。編集、検証、描画が完了したという意味ではない。MSVC 14.44 / SDK 26100を前提とする従来のBuildKit。Windows実行、WinRT/OCR、IME・DPIの受入は未確認。削除、並べ替え、ページ横断選択、新規画像変換、受信D&Dに着手していない。

[第6回の製品コミット・完全BuildKit／ソース・SHA-256・独立検証記録](docs/VERIFICATION-0.8.0.md)。製品ソース: 9485f4ad7c256197f1df6bc1e3bbebf9db84caca。Windows実行未確認。
## v0.8.0 Preview / 第6回
管理指示 a86b856371ff671bc61a9fffbc1925409f1598ca、引継起点4b9c2664a0db858743a20cd98f9e97f32150cef0。前回配布6aed7f7bb3d67535348a32d49818795cbd695f93以降は検証・引き継ぎ文書のみ。CLIP-012と履歴のカレンダーからの日付検索。実機の受入判定、正式Stableは行わない。

## v0.7.0 Preview（2026-12-17）
- [検証・配布記録](docs/VERIFICATION-0.7.0.md)：対応ソース 6aed7f7bb3d67535348a32d49818795cbd695f93。BuildKit 3,294,874 bytes、SHA-256 277340a72c7b7e47b4b8799d48b5f89680e75ab3b3751a209231c3cbd0de02c7。新規展開後 Linux 15/15、MinGW 構文検査10単位。Windows 実機受入は未確認。
- 作業枝 dots/clip-r5-20261217。前回配布ソース fbb01e475893f22163e3143001c7c404b0e11e08、その文書追記 b5e9ab7a2801b0c8129746a9dc7457b8b3828fd8 を基準に継承。管理枝の 7224310586f39b50f1264dba04d4a2c169075ebd は0.5.0追補。連結・差分は既存機能で、重複実装しない。
- 新規画像だけの任意 OCR、画像検索の抜粋、登録競合に備えた呼び出しキー変更を実装。[機能別の状態](docs/STATUS.md)、[設計意図](docs/DESIGN-INTENT.md)、[比較](docs/PACO-REVIEW-0.7.0.md)、[実機受入](docs/TEST-PLAN.md)を参照。
- 実機確認用 BuildKit 候補。旧版・利用者の実履歴・追加翻訳モデルは不要。Windows 実ビルド、OCR、負荷・実画面は未確認。次は隔離環境の受入、画像定型の整理と日付検索の設計。一般翻訳エンジンや配布方法は変更しない。

## v0.6.0 Preview（2026-12-17）
- [対応コミット・配布物・検証記録](docs/VERIFICATION-0.6.0.md)：fbb01e475893f22163e3143001c7c404b0e11e08、BuildKit 3,274,239 bytes、SHA-256 b524fe82cd60ffa24f6ba8a2ac7481c84e235d123ee5891579cb80d8ad62c1c7。新規展開後Linux 13/13、MinGW構文9単位。Windowsのビルド・実機受入は未確認。
- 開発枝 dots/clip-r4-20261217、起点 dots/clip-r3-20261217 @ 95177335e563fbdbee802dc8b2bc8cddfeca238f。前回配布ソース e11bbf1fc5213ffb58d46ae8a9c431a73483c71e と前回BuildKitを照合。前回の実機EXEとの一致は未確認。
- 指示書 management/next-instruction-20261217 @ 7224310586f39b50f1264dba04d4a2c169075ebd の0.5.0追補、共通規格 a2678221fadcebed21ae1ef2a77f2f9c8d2c3407 を参照。開始時の予定：表示順の連結コピーを優先、2件比較と翻訳方式・Paco調査、旧版非依存の検証。
- CLIP-010：通常テキストの正逆順コピー。CLIP-011の一部：読み取り専用の行比較。src/windows/text_batch.hpp に非UI処理、panel.cpp に実際の操作、actions.inc に要求・応答時の判定。CLIP-009のチェック操作と通常の即コピーを保護。
- CLIP-008／002：[調査と採否](docs/PACO-REVIEW-0.6.0.md)。一般翻訳は未達。CLIP-001／007の実機受入、CLIP-003の原本・Undo回帰は[試験計画](docs/TEST-PLAN.md)に従う。CLIP-005 任意OCR・011 残件は負荷・秘密保護優先で段階化。006は引き続き保留。
- MSVC／SDKなしのため従来のBUILD.batと固定依存を含むBuildKit。Windows実行・UI品質は未確認。旧版への上書き、外部サービス接続、エンジン追加、正式公開はしない。

## v0.5.0 Preview（2026-12-17）
- dots/clip-r3-20261217。0.4.0 の開発枝 8215ffb から分岐。複数選択 3eecf6b、端末内限定訳・保存上限・変数 7401215。履歴DB・画像ライブラリ・36キー・Win32の基盤・x64のビルド手順は維持。
- 一覧の現在ページのIDを選択。確認後の一括削除は、ピン・欠落・世代変化時に中止。ファイル本体に触れない。削除開始と確定を別の段に分離。通常テキストのみ結合・順送りを提供。
- OCRでは短い英語UIの対応表現のみ端末内で訳し、原文・訳・両方を個別にコピー可能。任意文章や全言語には非対応。保存上限は項目ごとに入力、容量単位と0の意味を確認してから適用。
- 独立したBuildKitを優先的に検査。Windowsのビルド、画像編集、OCR、ドラッグ、操作感、DPI・外観は未検証。次は [試験計画](docs/TEST-PLAN.md) と [比較・保留事項](docs/PACO-REVIEW-0.5.0.md) を参照。署名済みバイナリ、Stable、正式Releaseではない。旧版上書きや外部翻訳APIの追加をしない。

- [検証記録](docs/VERIFICATION-0.5.0.md): 配布ソース e11bbf1fc5213ffb58d46ae8a9c431a73483c71e。BuildKit 3,259,885 bytes / SHA-256 2c6335a5036c4b19d118c1ff3ad40b892ee8336bb8a0b903fd762f6cb2028889。新規展開した内容で Linux CTest 11/11、MinGW 構文検査 8単位。Windows実行は未確認。

## v0.4.0 Preview（2026-12-17）
- 開発枝 dots/clip-next-20261217、基準 61cdf587、OCRチェックポイント d7e14f3。共通開発規格は AI-Development-Bridge 2cc11400f6021d6d24e76849ccf749aa978c6902（AGENTS 3.24、COLLABORATION 1.10、Chat Continuity 1.0、Windows UI 2.3、UI-UX 1.6）。既存のネイティブ基盤・従来のビルド方式・ポータブル保存・デザインを維持。
- 認識中は専用画面、完了は原文と訳文を分離。キャンセルと失敗で認識中表示や以前の結果を残さない。訳文は端末内の手入力・貼付のみ。原文加工を経由しても訳文とUndoを保持。自動翻訳や外部通信を追加していない。
- 画像編集は詳細から起動。切り抜き・モザイク・枠・矢印はドラッグ、文字はクリック位置へ挿入。ピクセル指定も残す。サイズ入力、JPEG品質、Undo、PNG・JPEG・別履歴・画像定型の別保存を用意。容量制限で元の履歴が消える場合は履歴への別保存を拒否する。
- 設定に「Enter・36キーをコピー専用」の選択を追加。既定は従来の貼付。定型文の複製、画像定型の全件ページ送りを追加。設定の詳細な分類・キーの自由割当・画像定型の改名削除UIは次段階。運用と候補は [Paco比較](docs/PACO-REVIEW-0.4.0.md)、[機能別の状態](docs/STATUS.md)、[テスト](docs/TEST-PLAN.md)。
- 独立レビュー: OCR訳文とTab順、空訳文の明示、加工元画像の保護、ロールバック時のファイル残留を重点確認。決定的な容量超過時は別画像をファイルへ書き始めない。実障害でファイルだけ先に書かれた場合は既存の復旧領域の扱いを継承。
- BuildKit SHA-256、固定ソースと展開検証は [検証記録](docs/VERIFICATION-0.4.0.md)。
- Windows x64のMSVC/SDK・隔離デスクトップ・Windows OCRやWIC・クリップボード・実画面の受入は未実施。PreviewのBuildKitのみ。GitHub Actions・Stable化・正式Releaseなし。

## v0.3.0 Preview クイックUI・BuildKit 候補（2026-12-17）
- 続き：安全基盤 a3ccce49b6247c02ef8f437b29b9733e34eaf8e2 を継承。Layout・Paletteを独立化し、可変パネル、ヘッダー状態、役割別履歴行、絞り込み、設定カード、フッター、ページ内キー操作を再構成。表示面に残る設定の既定値・保存先と旧履歴スキーマは維持。原則は DI-014。
- Linux Release CTest 8/8＋core_scale 1/1。2,548件は幾何条件の組合せ。10万件の希少日本語検索p95 49.94 ms、合成テキスト保存p95 0.063 ms は今回のLinuxの一例。Windowsでの実測値、電源断耐性、外部画像の速度ではない。
- 先に Windows x64 の BUILD.bat、隔離デスクトップとPanelLabを実施し、次に実機で docs/STATUS.md の受入表を消化すること。実データの原本は使わず、プライバシー・誤操作を優先。従来版の画像・実測値で代用しない。トレイ常駐、実描画、IMEを含む日本語UI、複数DPI、表示応答、実際の他アプリとの貼付・ドラッグ、作業セットは保留。ビルドとUIの判断を分ける。
- 配布物は固定依存入りソースBuildKit。MSVC/Windows SDK がない環境のため新EXEの生成・起動は未実施。[配布対象・検証結果・SHA-256](docs/VERIFICATION-0.3.0.md)。旧版不要。Stable承認なし。

## v0.3.0 Preview 安全基盤（2026-12-17）
基準 dev/windows 44262da86e8d7429637cedbcd1abf2e8e2ec474b（前回配布ソースから引継ぎ文書のみ更新）。専用枝 dots/clipvionyx-rebuild-20261217。旧配布物・DB形式・署名なしのビルド入口は変更しない。原本は docs/DESIGN-INTENT.md DI-013。

- 第2回技術調査から：クリップボード占有中のRAM解除、非行メニューの行誤選択、画像詳細の異なるID、削除待ちと孤立の混同、キュー早期消費、検索飽和、画像バックアップ中のGCを優先。ソース経路・静的リスクであり実被害の確認ではない。
- 改修：取得権限を通知世代に固定。表示IDと操作意図を分離。送信成立まで先頭を保持。最新検索を単一スロット化。削除台帳、バックアップ保護、起動時の期限切れ順序を修正。別担当の静的レビューを受け、予約中のクリップボード変更再確認、先頭の削除不能画像による閉塞回避、COM初期化の対処を追加。
- 合成検証：Linux Release CTest 7/7（scaleを除く）。Windows変更箇所はMinGW x64構文検査のみ。MSVC、実描画・監視・操作、電源断、貼付先受理は未確認。実機での安全性が保証されたものではない。
- 次工程：クイックUIの設計・描画・回帰、10万件検索、別展開先のオフラインBuildKit検査。ユーザー承認前のStable化は行わない。

## v0.2.0 Preview
Windows 統合枝で dev/cloud-core 11e870931592aefac537340dcb3d0a247a3b2213 の統合済み実装を拡張。現行の仕様・試験範囲と次工程は [機能別状況](docs/STATUS.md) を参照。以下の旧版の情報は当時の記録。

### 2026-12-15 配布候補の検証
ソース 034eb74c9cce2a3c0175ae5a507f0031d01d95b3。Windows x64、VS 2022 MSVC 14.44 / SDK 26100、CMake + Ninja、Release /MT。日本語と空白を含む新規パスに BuildKit を展開し BUILD.bat で 9/9 成功（10.07 秒、負荷試験を除く）。Runtime ZIP の CRC、製品 EXE の版とビルド原本との一致、OS DLL のみの直接依存を確認。別パスに展開した製品で runtime_isolated 成功。144 DPI で設定・定型文画面を描画。

- Runtime ZIP SHA-256 1936b62f3325ac2f2520e28b2e79f4c0747286cf360234c90c12da9ee588229a
- BuildKit ZIP SHA-256 5809982d3d02971c5e5dc1d9e0661190fe4117db43a568f88865969c1f7fb082
- EXE 2118144 bytes SHA-256 ccdf37868bb3d63e76f67d2354e7f228b8fe4dbb56c3bfffb84f03370b9a539f

開発中の core_scale を別途実行して成功。合成テキスト10万件で希少な日本語検索 p95 99.84 ms、保存 p95 2.26 ms。旧互換ストアの1080p保存 p95 232.29 ms は外部画像方式の性能を示さない。開発中の隔離デスクトップで非表示・監視停止300秒、CPU 0.00195%（16論理CPUで正規化）、private bytes 15454208、private WS 7380992。通常監視中の製品性能は未判定。

独立したウィンドウステーションへのアクセス制約のため、通常のクリップボードを触らず監視停止の隔離試験と形式試験に限定。日本語 OCR は合成例で6文字、末尾の数字不一致。英語は利用不可。認識精度は試験の合否に含めない。実アプリ間の監視・貼付、英語環境、長時間負荷と STATUS の残件を優先する。正式版承認なし。

## 初期設計時点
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

## v0.1.0 Windows 操作確認用成果物
ソース 391289ff6224c62afaac6a3b141097821ad2cff0、署名なし。PanelLab は製品配布用の履歴管理 EXE ではなく合成データ専用。BuildKit は現段階の開発用で固定 SQLite 同梱。ZIP SHA-256 は以下。

    10aa9ca6da528ba9357a510ac2238fd870b115661cc8f234c828228d28276c17  Clipvionyx-BuildKit-v0.1.0-win-x64.zip
    69843807b0f593f34bc3edfefc729b10c5260584c9c485bc4a740ca0814228ac  Clipvionyx-PanelLab-v0.1.0-win-x64.zip

両ZIPの整合性を検査。日本語と空白を含む展開先で PanelLab --render 成功。BuildKit は空白を含む半角英数字パスで BUILD.bat によるクリーンビルドと3試験に成功。日本語を含むビルド先では VS 付属 CMake 3.31.6-msvc6 がコンパイラー検出中に異常終了 (0xC0000409)。当面、ビルド先の親フォルダーも半角英数字推奨。再ビルド時の EXE ハッシュは一致せず、バイト単位の再現性は未達。製品の日本語パス移行試験とは別項目。

## v0.1.1 Preview 製品統合
2026-12-15 dev/windows に Cloud 11e870931592aefac537340dcb3d0a247a3b2213 の src/core と tests/core を取り込み。共通起点 7492088d4f18666e3ed1f04acc6929284269beeb。旧 v0.1.0 の操作確認専用状態を更新。実行版は Clipvionyx.exe と README.txt。BUILDING.md と packaging/README.txt を参照。
Windows x64 Release で共通機能・追加処理・故障・大量データの試験成功。合成10万件の Store 呼出しから ACK まで p95 2.33 ms、1080p DIB 233.97 ms、10万件検索 114.73 ms。通知から表示完了までの値ではない。製品EXEは隔離デスクトップの合成 DB で起動し、ピンの COMMIT を別接続で確認後に試験子だけ強制終了。日本語パスに移動して再起動・解除・タブ操作・通常終了成功。形式別試験はテスト用メモリを使用。
次回は実際の通知、ホットキー、トレイ復帰、別アプリとの貼付と除外、長時間常駐負荷、実モニターの DPI/IME、実機での書込監査と障害復帰を優先。電源断は保証しない。長文全体表示・画像原寸スクロール、定型文編集、管理設定、OCR、暗号化等は未完成。Stable と正式配布は未承認。

### v0.1.1 Preview 実機確認用 ZIP 検証
ソース d133401c27543f371db670eb3888e715ddae867b。Windows 11 build 26300、MSVC 19.44、SDK 26100、CMake 3.31.6、Ninja。最終 BuildKit ZIP を日本語・空白を含む新規パスに展開し BUILD.bat で8/8成功、Runtime 自動生成。10万件試験は別実行。日本語パスでの CMake 異常終了はビルド中だけ展開先に subst の別名を付けて回避。Runtime に別名不要。ZIP 内容は製品 EXE (1712128 bytes) と README.txt のみ。展開後 EXE とビルド原本の SHA-256 一致、インポートは OS DLL のみ、展開した製品でも runtime_isolated 成功。独立した Windows クリップボード用ステーション作成はアクセス拒否のため、通常デスクトップの実データを使用せず、形式試験と監視停止中の隔離デスクトップ試験に分離。実環境のクリップボード往復は未検証。

    410336ccf3a8deacd6507d65bf31f3180990e3efd11a2669dbb5024bfa307b5c  Clipvionyx-v0.1.1-Preview-BuildKit-win-x64.zip
    e895d308a3237fcdb6f330b980a907867cf0804c875113fe969ba210749200a2  Clipvionyx-v0.1.1-Preview-Runtime-win-x64.zip
