# Clipvionyx v0.9.0 Preview — 配布・検証

- 配布ソース: `76e3561b1310448dff7d591149c29e657b77d623`（Git tree `5134c4616dc6a268dad16eb93a3ce6f2a06e2fe9`）、専用枝 `dots/clip-r8-20261218`。後続の検証追記は文書のみ。独立Build番号なし。
- 基準: v0.8.0 の正常配布ソース `9485f4ad7c256197f1df6bc1e3bbebf9db84caca` と配布追記 `d19614b8782b77f557e2f421b24cd02d05573c5b`。旧BuildKitの完全SHAと固定SQLiteアーカイブのSHAを照合。
- 追加: 画像定型棚の表示名・分類・絞り込み。整理モードではクリックでコピー／貼付しない。通常のワンクリックコピーは維持。表示名だけを整理し、元PNG、実ファイル名、履歴DB、画面のカレンダー・履歴検索は変更しない。バックアップと別フォルダー復元では、メタデータとPNGを一緒に保全する。管理データ破損時に索引を上書きせず既存PNGをファイル名で表示・コピーできる。
- クリップボードの変更、画面変更、終了により遅延コピーを中止する。保存ボタンで確定した対象は別画面・別ファイルへ移転しない。整理モード以外で設定ファイルを書かず、管理機能に外部送信や常駐負荷を追加しない。

| 成果物 | bytes | SHA-256 |
|---|---:|---|
| Clipvionyx-v0.9.0-Preview-BuildKit.zip | 3324723 | `7f877330bde4e9c6226c2c2ba0187858804373f2f101ffccfbd9e8984a6b3ad3` |
| Clipvionyx-v0.9.0-Preview-Source.zip | 242661 | `52bf9e1cecb83747308076fbd11d0ce11953f361859bbd09f1bd94f8a7e396fd` |
| Clipvionyx-v0.9.0-Preview-SHA256SUMS.txt | 208 | `4869958c8ac45495ee37fc755103986d3d14b77a017283a1e9cff90024e5495c` |

完全ソースは93 blobをそのまま格納。前回と同じBuildKit（96ファイル、`BUILD.bat`をCRLF、同一SHAのSQLite同梱、`SOURCE-TREE.txt`、内部チェックサム）。新規の日本語・空白パスへの展開、ZIP CRC、ブランチのGitツリーとの全バイト比較、内部SHAを確認した。旧版のインストールや履歴データは不要。Windows側には従来どおりMSVC 14.44 x64、Windows SDK 10.0.26100.0、Visual Studio CMake/Ninjaが必要。

## 検証
- Linux GCC 14.2 Release・CMake 3.31.6・Ninja・固定SQLite。同梱テスト16/16、10万件試験1/1を確認。異常終了・OCR索引・絞り込み・即時保存の既存回帰に、索引破損・UTF-8・正規名境界・別対象の更新防止・ページ配置・A→B→Aの遅延結果破棄を追加。
- 10万件合成DBのp95は次のとおり（同環境、別々の連続実行、既存の測定手順）。目標200 ms未満はこの環境で達成。測定差を最適化の成果とみなさない。履歴検索の実装・SQLite条件は従来どおり。
  
| p95 | 正常配布版0.8.0 | 0.9.0 |
|---|---:|---:|
| 希少な日本語検索 | 77.04 ms | 58.46 ms |
| 希少な英語大小無視検索 | 70.02 ms | 80.99 ms |
| テキスト保存 | 1.31 ms | 0.98 ms |
| 合成1080p保存 | 64.18 ms | 67.30 ms |

- LLVM-MinGW x64で変更したWindowsのhost、panel、tools、mediaおよび復元試験の構文を検査。新しいWindows復元試験と実機手順は合成データ前提。実行結果や表示評価ではない。
- **UNVERIFIED:** Windows MSVC/SDK/WinRT環境がなくネイティブEXE/Runtime未生成。Windows D2D描画、DPI、IME、WIC、クリップボード、常駐負荷、実Windowsバックアップ復元、ビューの実際の操作は未確認。Windows実機で[受入計画](TEST-PLAN.md)を実施する。
- **今後:** 実機評価後に削除・並び替え・ページ横断選択を個別に検証。受信D&D、新規画像形式変換、一般翻訳、カレンダー提案は本版の対象外。Clibor移行、同期、パスワード/TOTP、ブラウザー連携は実装していない。Stable、正式Release、GitHub Actionsを使用しない。
