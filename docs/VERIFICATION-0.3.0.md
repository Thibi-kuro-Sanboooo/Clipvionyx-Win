# v0.3.0 Preview BuildKit 受入台帳（2026-12-17）

## 対象

- 開発枝 `dots/clipvionyx-rebuild-20261217`。安全処理 `a3ccce49b6247c02ef8f437b29b9733e34eaf8e2` に表示・入力処理を統合。
- 配布対象のソース: `428c7a8259766c7d1561f82e8e523775666d1ade`。Git tree: `20f5d1a3330fe1404c525815b7d5e0eff1514954`。この台帳は検査後に保存するため、ZIPには含まない。
- `Clipvionyx-v0.3.0-Preview-BuildKit.zip` 3,223,870 bytes、SHA-256 `7e242832824a9fab8b383fa7924d7b5406777c8ab77d38e6bd1488ef970f5ac8`。
- 全追跡ファイル61件（BUILD.batのみ展開時のCRLF）＋公式SQLite 3.55.0 ZIP＋SOURCE-TREE.txt＋SHA256SUMS.txt。既存の履歴、認証情報、製品データ、旧ZIP、生成済みビルドフォルダーを含めない。必要なWindows開発環境は BUILDING.md に記載。

## 合成検査

- ZIPのCRC、SHA-256台帳、全64件の展開後バイト一致。空白・日本語を含む別フォルダーに新規展開。CMake 3.31.6 Release がアーカイブ内の vendor/sqlite.zip を採用、CMake 宣言の固定ハッシュを検査。
- Linux GCC 14: 展開先からの全9試験が成功（9.29秒）。契約、矩形、機能、10万件、周辺機能、障害注入、操作／一時履歴ポリシー、大量画像削除台帳、異常終了復旧。矩形2,548件は作業面・4段階DPI・行高の組合せで、描画の目視判定ではない。
- 別展開時の合成10万件・希少日本語検索 p95 は70.72 ms、合成テキスト保存 p95 は0.104 ms。HANDOVER 初回計測とは負荷条件が異なる。Linuxの測定であり実機や外部画像の指標ではない。
- Windows向け変更翻訳単位はMinGW-w64 x64 C++20の構文検査を実施。host, panel, clipboard, media, tools, Store、lab, runtime, migration, formats, contract/layout, core試験。指定のMSVCによるリンクやWindows Runtime OCR経路の検査ではない。
- 別担当の静的レビュー2回を反映。1回目は予約送信時のシーケンス変更・回収保留の巡回・COM終了、2回目はCtrl+Shift+Enterを通常テキスト一覧だけに限定・画像詳細の削除キー抑止。テスト内の履歴は合成データのみ。

## 未確認・次工程

1. Windows x64環境で BUILD.bat 実行、SDK 26100 WinRT／OCR、製品EXE・Runtime ZIP、PanelLab・隔離デスクトップ確認。旧版データへの書込禁止。
2. 合成の複数履歴で一時履歴解除と占有リトライの競合、ポインター押下中の選択変更、連続貼付中の割込み、複数アプリの貼付先判定を確認。SendInput受理は貼付先でのデータ反映を保証しない。
3. 100/125/150/200%の実画面・暗明・マルチモニター・IME・キーボード・フォーカス、常駐CPUとメモリ、外部画像の復旧・バックアップ競合。VisualStyle / VisualStructure / Usability は未判定。Stable化しない。
