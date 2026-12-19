# v0.14.0 Preview / Windows実機確認用BuildKit
実施日：2026-12-19 JST。正式なWindows Runtimeのビルドや動作認定は未実施。Stableではありません。

## 基準・範囲
- 指示書（管理枝）：[12/19の先頭節](https://github.com/Thibi-kuro-Sanboooo/Clipvionyx-Win/blob/cf40fdc25ee52862d95dd435d9528cae7b7f8129/docs/NEXT-DEVELOPMENT-2026-12-17.md)。基準 99b116156dbd0b0cc93aa4095e50810c737304f8。配布対象ソース 5f6b1bcc7b72c033c5129fb705a164c0ce651436 との差は既存の検証文書1件。
- 実履歴・実クリップボード・個人設定を使わず、全て専用の合成データ。GitHub Actions使用なし。署名・正式Windows実機合格・Stable昇格なし。

## 前回の2件と今回の対策
1. `core_original_store`：UTF-8の一時フォルダー名をWindowsの既定コードページとして解釈する `fs::path(dir)` を2箇所確認。アプリが元から使うUTF-8→native変換を名前付き関数にし、試験でも使用。フィクスチャのソースパスもUTF-8として扱う。日本語・空白・補助平面・絵文字を含むディレクトリで原形式のバイト一致を検証する条件は強化。SQLiteへは引き続きUTF-8、WindowsファイルAPIへはnative wide。履歴DB形式や既存ファイル名は変更しない。前版のLinux基準試験は合格しWindowsの例外を再現していない。修正後Windowsで例外が消えたかは未確認。
2. `runtime_isolated`：実装は定型文を「削除」→確認画面→明示確定で削除するが、旧試験は確認を押さず即削除を期待していた。試験が指す画像タブ下段のボタン数も4から現行の5へ。実装を旧試験に合わせず、削除前・キャンセル後に1件が残り、再度選択して確定後に0件になることを検査。OCR検索のF2は1回だけ。操作名・失敗コード・期待内容・実DB値（待機失敗時）・経過ms・子プロセス状態・DPI・画面番号を記録。試験削除・タイムアウト延長なし。これらはソースで確認した試験上の不整合で、旧Windowsログだけでは失敗ステップを特定できない。DPI 150%自体が原因とは断定しない。

## 新機能：バックアップ世代を選んで復元
- 「設定」→「データ管理」→「バックアップ世代一覧」。ローカル日時・サイズ・復元候補/利用不可を表示。8件ずつ送り、選んだ世代を新規 Restored- フォルダーへ展開する。元の「バックアップ作成」「最新バックアップの復元」も保持。候補表示は完全検証済みを意味せず、SQLite整合・原本・画像索引は複製時に検査する。
- 件数・容量は明示変更のみで既定無制限。設定は実行フォルダーの backup-limits.txt。上限超過・容量不足・整合性エラー時は新規作成を中止し、**既存世代を自動削除・置換しない**。新規ステージでのみ作業し、最後に上書き不可で公開。中断時は pending- が残り得るが、復元候補にしない。実行時に自動で全世代を走査しない。旧バックアップはマーカー不要。フォルダー名に自由入力されたパスを利用しない。
- 製品の外部画像対応バックアップ経路を継承。DB（原本BLOB/履歴/定型文）、検証付きの該当画像、画像定型PNGと索引・並び、設定・除外を含む。DBのみの旧コア用スナップショットへ切替なし。実履歴保存のワーカーと重い複製処理を分離し、画像の物理回収と競合させない。復元元の画像ライブラリの初期化でサムネイル等を新設しない。

## 開発側の検証
- GCC 14.2 / CMake 3.31.6 / SQLite 3.55.0 Release。基準版の quick_layout・core_original_store：2/2。候補版の Linux CTest **24/24**（うち合成10万件試験、異常終了復旧、暦、画像原本の復元、検索・OCR索引、順序・連結、画像棚、データ保護、世代数/容量/設定形式・整数境界）。Linuxは実Windowsのシェル、WIC、稼働中の製品UIを検証していない。
- 合成10万件の単発Linux測定 p95：日本語検索48.75 ms、英語検索50.42 ms、テキスト確定0.41 ms、1080p画像確定45.08 ms。Windowsアイドル負荷やWindows実機の改善率には換算しない。
- Windows x64 GNUターゲット/Zig 0.15.2でhost/tools/media/runtime/inbound/migrationをCOFFオブジェクト検査。正式MSVCリンク・実行ではない。既存のMSVC限定ビルドガード・WinRT OCR・WICを残しており、省略版EXEをRuntimeとして配布していない。
- 世代管理のWindows統合試験（external_media）に、合成の日本語フォルダー、2世代の旧側選択、最新復元、破損した棚索引・ロック・世代上限時の旧DB原本維持、未完世代除外を追加。**Windowsで未実行**。容量上限の算術境界はLinuxで試験、物理ディスク枯渇と電源断は未再現。
- 画像16 fixtureの既存Git bytesを照合。WebP/AVIFは「codec missing」と「decoded」を区別し BUILD.log に記録。Pillowでの入力側の確認とWindows製品によるデコード成功は別。HEIC実ファイル受入、アニメ再生・多頁切替、新規の一般翻訳エンジンは本版で追加していない。前版の[形式別仕様](ROUND13-IMAGE-MATRIX.md)を継承。外部送信・有料/重いコーデック導入なし。既存形式の静止プレビュー・原本コピーと別機能。
- CMake再実行：BuildKitのルートで `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release` → `cmake --build build -j 2` → `ctest --test-dir build --output-on-failure`（Linux）。固定SQLite zip SHA-256 は c3408626159420e3096ff78825648787eb92e3e1250ecbae1ea096cfeb1fd782。

## Windowsでの一括確認
1. 旧版・履歴はそのままに、単一の新規フォルダーへBuildKitを展開。MSVC 14.44 x64 + SDK 10.0.26100.0 + VS CMake/Ninjaを用意し、従来どおり BUILD.bat を **1回** 実行。全Windows試験（従来の独立10万件試験のみ除外）と最終ZIP検査が終わるまで、ビルド途中のEXEは運用しない。
2. BUILD.log の `core_original_store`、`runtime_isolated` の FAIL / step、`inbound_local_files` の各fixtureの decoded または codec missing、`external_media` の成否を区別。成功しても形式の全機種対応や実貼付成功までは断定しない。失敗時は既存配布物を使用し、LOGの該当箇所だけで原因を追える。何形式も個別に試し直す必要はない。
3. 全件成功時だけ、Kit直下に新規の Clipvionyx-v0.14.0-Preview フォルダー・同ZIPとそのSHAが生成される。実Explorer/OLE/IME、100/125/150/200%の実表示、実常駐CPU/WS、長期運用は別途確認。実履歴への上書きやStableへの昇格を意味しない。

配布ソースのコミット/ツリーは各ZIPの SOURCE-TREE.txt、内部ハッシュは SHA256SUMS.txt、ZIP自体のSHAは隣のバージョン付きSHA256SUMSを参照。Source/BuildKitは旧版への継ぎ足し不要。
