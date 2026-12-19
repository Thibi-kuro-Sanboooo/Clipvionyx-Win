# v0.13.0 Preview — 基準版・検証・引き継ぎ
専用ブランチ `dots/clip-r13-20261218`。配布ソース `5f6b1bcc7b72c033c5129fb705a164c0ce651436`、Git tree `0331e33edf1ba32f6a4f45039c37d04ca2003078`。本書は製品固定後の記録であり、製品自体のソースSHAとは区別する。

## 基準と実装
- v0.12.0 配布ソース `15dbb2aa6122e15ecc8a0162ec6c3cc994d0c027`、配布記録 `0fa822d962eba72b4df3ad16eb2245021001e5c8`。旧キットの実ファイルSHA-256 `cfddecb9e78d879267f79ecb3a5d1113f009373c8147015f915d3618fb6bf41c` と旧キット内全108パスを照合。以前の未保存WIPや過去試験成績を流用しなかった。
- 個別指示書Blob `e1d430b5920c6a875dc6a0b5c36e5ed1e62b340b`、再開時Bridge main `233270761046203b566aa83547de917c1d089d4d`。新モデル運用の適用開始は第14回であり本版はR13。
- 旧版では画像形式が狭く、未対応形式の元画像データを画像履歴として再利用できなかった。原本のSQLite同時保存、表示画像との分離、原本の書き出し・ファイルとしてのコピー、複数面の暗黙静止化防止、明示的静止BMP/PNG/JPEG書き出しを実装した。
- 通常履歴の「取り込み」、件別詳細・成功/一部/失敗・取り消し後の連続受付、定型文のグループ絞り込み・同グループ内並べ替え・変更後の古い削除要求の拒否。Paco調査・オフライン翻訳を含む採否・依存・安全限界は [原本・形式対応表](ROUND13-IMAGE-MATRIX.md)。既存フォルダー、通常のテキスト／画像／メタ情報履歴、選択キー、OCR、検索、カレンダー、制限値を維持。
## 確認できたこと
- Debian 13/GCC 14・Release。固定SQLite `c3408626159420e3096ff78825648787eb92e3e1250ecbae1ea096cfeb1fd782`。ワークツリー23/23、同一最終Git tree（正式GitHubコミットと同じ）からのキットを旧版なしの日本語＋空白パスに展開・Linux用Makeで再ビルドし23/23。NinjaがPATHにない初回configure失敗は合格に数えず、既存Makeでクリーン再試行。これはWindows BATの実行試験ではない。
- `core_original_store`：アニメAPNG/GIF/WebP、多ページTIFFの原本バイトをSQLite格納→再起動→バックアップ→別フォルダー復元と照合、削除連動・破損検出を検証。`core_snippet_order`：別グループ除外、再起動後の順序、古いID/内容の削除拒否。形式検査の独立テストでは上記画像＋JPEG/DIB/BMP/ICO/AVIF、SVG制限、EXIF方向1～8、24bit BMPの色/透明度/行パディングを確認。
- 独立したPillow13で合成APNG、GIF、WebP、TIFF、AVIFの各2枚が実際に異なる画像であること、ICO 16/32px、EXIF6の32×24→24×32転置を確認。動画AVIFの入力は拒否する仕様。**Pillowは製品依存でもWIC検証でもない。**
- Zig 0.15.2のClang/Windows GNUターゲットで、host/panel/clipboard/media/tools/incomingとWindows inboundテストの7翻訳単位からx64 Windows COFFを生成。MSVCリンク・実行ではない。GUI/WinRT/OLE/クリップボード受信/OSコーデックは未検証。
- 合成10万件Release測定・CPU負荷により変動：作業ツリーの日本語・英語検索/テキスト保存/1080p保存のp95(ms) = 43.22/57.95/1.67/56.12。新規展開版では47.22/52.63/1.99/65.81。R12とハードウェア条件を固定したベンチではない。Windowsの実レイテンシや動画像全体の性能を保証しない。
- 最終ZIPをCRC検査し、全Git blob・内部SHA256SUMS・版付き単一ルート・新旧パス包含・キットのWindows BAT（CRLF）と同梱SQLiteを照合。製品ソース130ファイル。Sourceは132ファイル、BuildKitは133ファイル（別に明示ルート各1）。GitHub Actions・Release・Stable昇格は使用せず。
## 成果物
| 配布物 | bytes | SHA-256 |
|---|---:|---|
| Clipvionyx-v0.13.0-Preview-BuildKit.zip | 3,403,239 | `51968a438fdce9dbffd4de2a9a6a28e7516a94a224d4233e124f7d3bad4599f4` |
| Clipvionyx-v0.13.0-Preview-Source.zip | 325,445 | `b86fc0e02954597ec5ce58bb9ad6eadae58e5ea450d9bce0f0d5dfaddc89b87b` |
| Clipvionyx-v0.13.0-Preview-SHA256SUMS.txt | 210 | `e43bad477a719458b5242fe47d4869aef2c283a15250e642d56cb525a455b3df` |
## 未検証・次回
- 正式Windows環境のMSVC 14.44、SDK 10.0.26100、x64 GUIはこの実行環境にない。EXE/Runtime稼働済みとはしない。本キットはこれまで同様 `BUILD.bat` を備える。Windowsで実行して表示・ドロップ・実WIC・OSコーデック有無・OLE/DPI/IME・複数アプリの貼付互換・実電源断と常駐メモリを確認する。
- 最初の面／代表画像のプレビューであり、アニメ再生や多頁の切替は実装していない。任意WebP・HEIF系拡張を自動導入せず、汎用SVG・動画像HEIF/AVIF・高度色管理・多数の追加エンコーダーは対象外。静止ファイルの新規エンコードと全バイト保存の対応を混同しない。
- UI等の受入が揃うまでStable判定しない。Portable運用を維持し、実ユーザーの履歴や設定を試験に使用していない。
