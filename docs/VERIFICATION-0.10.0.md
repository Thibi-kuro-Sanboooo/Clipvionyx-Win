# Clipvionyx v0.10.0 Preview — 第9回 検証・引継
配布ソース: `d6cb87fd6c6e95bc919c672fd3c88e043ad34a90`、Git tree `a7b0bda8520093553fe594cb7d7c2967d4f1cd83`。0.9.0 Previewの出荷ソース `76e3561b1310448dff7d591149c29e657b77d623` と、文書追記 `cec4241edab53940a98c068af5590c56023775c3` を継承した開発Preview。タグ・正式リリースなし。

## 変更点
- 画像定型の整理：通常はワンクリックコピー、整理中はコピーしない。対象名とファイル名を表示して「棚から外す」、外した一覧から復帰。前後移動は絞り込みの可視対象間で行い、ページ境界をまたげる。ラベルと順序を別に保存し、既存PNGや通常履歴は書き換えない。外部で同じファイル名に差し替えた場合の識別限界をDESIGN-INTENTに記載。
- テキスト履歴の複数選択で「前ページ」「次ページ」を利用し最大512 IDを引き継げる。検索後もStoreの表示順で連結する。ページ外選択を含む削除、順送り、まとめ編集は不可。対象欠落・画面世代・クリップボードの変化時は部分コピーしない。通常の再取得では安全側に選択解除。一時履歴・通常36キーは従来どおり。

## 検証
- 隔離した合成データのみ。Linux x64 GCC14.2、固定SQLite、Release CTest 17/17。うちcore_scaleは10万件。検索p95は日本語103.63 ms、英語大小無視73.68 ms。commit p95はテキスト0.90 ms、1080p 95.11 ms。Windows常駐性能を意味しない。
- 4,096件の順序データ往復、破損・重複・パス異常・欠落・別フィルター内の前後移動、戻し、通常DB検索の36件×2ページの表示順と途中ID欠落時の中断を検証。
- LLVM-MinGW x64でhost.cpp / panel.cpp / tools.cpp / media.cpp / tests/windows/migration.cppの構文を検査。Windows隔離試験に、順序ファイルロック時の拒否と以前の状態の保持、バックアップ復元時のPNGと両索引照合を追加。構文のみでありWindows実行済みではない。
- 前回是正済みr2 BuildKit（SHA-256 2aff2f2b029801116a171a6a41494f7f33691562bd9b61f22fb07d2cb6ab71e9）の全96ファイルパスを継承。今回は95ソースblob、BuildKitは98ファイル（BATをCRLF、固定SQLite・内部SHA・ソース対応表を追加）。両ZIPの異常名・CRC・単一版付き親フォルダと、全ファイルの内容を照合。通常の製品配布に古いフォルダは不要。
- **UNVERIFIED:** Windows MSVC 14.44 x64 / SDK 10.0.26100.0 / WinRT ビルド・リンク、EXE起動、D2D描画・IME・DPI、実クリップボード、実Windows電源断、ディスク・実機復元、監視ONの常駐負荷。Linux環境で Windows Runtime は生成していない。本納品は署名済みEXEではなくWindows用完全BuildKit。Windowsでは展開先のBUILD.batを使用、ツールチェーンはBUILDING.mdの通り。
- 技術的完了と利用者のWindows受入は別。Stable昇格禁止。別機能、翻訳等は開始していない。

| 成果物 | bytes | SHA-256 |
|---|---:|---|
| Clipvionyx-v0.10.0-Preview-BuildKit.zip | 3,341,673 | `349ed8e19d9fc2d1814ebf1c6496a8f464cf3de3d28d5a857ede0f8be6353437` |
| Clipvionyx-v0.10.0-Preview-SHA256SUMS.txt | 210 | `550e621403fae1b27af6a3352ce056f916b3a5185397eef8455c49a3aab9a177` |
| Clipvionyx-v0.10.0-Preview-Source.zip | 258,924 | `914f1f96fa5bd2d9e880b909e5dc54e36b696b7e6fff5524948aab61bfe74464` |

最終BuildKitそのものを新規の日本語・空白パスに展開し、同梱の固定SQLiteからLinux Releaseを再構成・再ビルド。通常回帰16/16（scaleは別途上記実施）。Windows受入とは区別する。
