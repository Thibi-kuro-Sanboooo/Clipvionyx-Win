# v0.12.0 Preview 配布・引き継ぎ（2026-12-18 JST）
ソース 15dbb2aa6122e15ecc8a0162ec6c3cc994d0c027、Git tree 259075175e313bf10486360bc42a0d070252f37f。開発枝 dots/clip-r12-20261218。v0.11.0の配布ソース 21a1893f4175fb3babfd11b205b61f574aa7d53b → 記録 1ff7b1c5e9c2966b8e80150e8129f44bd87b10eb を継承し、管理枝は製品ソースの基準にしていない。個別指示書 f8dc980b129430981de193ee3bd2eca3de34401b、Bridge main 609978f3482297f3d8a31840cc767fbacf8ce4eb。
## 原因と修正
0.11.0のdrop_policy::typeがPNG/JPEG以外をすべてファイル情報へ分類していた。BMPの「画像0 / パス1」は実機報告とソースが一致する。過去に同名が2件並んだ原因は不明、既存履歴を削除・変換しない。0.12.0ではBMP実体を標準WICの固定BMP decoderとPNG encoderで別履歴に保存する。PNG原本、JPEGの従来の復号画素、通常ファイルの属性だけという挙動を維持。未対応のGIF/TIFF/WebP/AVIF等は除外を明示。無断の先頭フレーム化や外部コーデック追加はしていない。
受信1回内の同一パス／同一ローカルファイルIDは重複として報告。別投入口からの過去履歴は比較せず、別の意図的な投入は再度保存可。確認・取消・確定を分け、確定後は画像本体／パス情報の保存件数と保存先へ移動するボタンを表示。一部保存は失敗と区別。1画面に収まるときは前後ページ操作を出さない。ネットワーク、再解析/オフライン、件数・サイズ・画素上限の保護を維持。
カレンダーはCtrl+D（または絞り込み）で開き、表示月を既存索引で集計。文字列・画像本体を読み込まず、常駐中の定期調査や新規索引は不要。種類単位で日を着色、件数は他フィルター適用前の閲覧時点。今日・昨日・直近7日、月跨ぎと既存の検索ANDを保持。21/22日のコマンドIDが通常テキストのページ移動と衝突していた経路を画面ごとに分離した。
## 証拠と制約
Linux x64/GCC14.2（固定SQLiteソース）で変更後の20/20とクリーン展開からの再試験 20/20。Storeの月初/末、同日ピン有無・種類・絞り込み・再起動を追加。既存の画像データ保存・復旧・OCR・一時履歴・検索・多選択回帰を含む。
同梱SQLite 3.55.0で合成10万行を用いた月別SQLの照会計画を別途確認。非ピンはexpiryの日付範囲、ピンはoldestの種類＋ピン範囲を利用。条件に合う4,480行、30回のSQL部分p95=1.764ms。これはWIC/UI/Store全体の測定ではない。
10万件、p95(ms)：同じホスト・Release・fixture、前版再測定 日本語68.12/英語93.87/テキスト保存1.03/1080p保存68.96。今回の確定ツリー53.72/61.26/1.12/56.38。クリーンKit 57.5549/63.0053/0.81239/53.5398。ホスト負荷による変動を含む。Windowsでの常駐・GUI・実保存性能の証明ではない。
LLVM-MinGW x64: host/panel/incoming/media/toolsとWindows formats/inbound/migration/runtime、計9翻訳単位の構文検査。runtime.cppの既存printf書式警告（LONGに%d）は未改変。透過V5と24bit BMP合成パターンは独立したPillow 13デコード→PNG→再読込でRGBAを照合した。これはWindowsのWIC検証とは別。
Windows向け試験には壊れた／偽装／過大・キャンセル・別名の重複・透過V5・赤緑BMP・移動後の再読込・Store再起動・別フォルダー復元・プライベートな模擬クリップボードを通るpublish/capture比較を含む。この環境ではWindows実行やMSVCリンクはしていない。BAT、WindowsのExplorer/OLE、物理クリップボード、DPI/IME、表示、常駐CPU/WS、実電源断、対象PCのWIC/色/アルファはUNVERIFIED。手順: docs/ROUND12-ACCEPTANCE.md。
Windows向け正規構成はCMakeのUse MSVC x64要件であり、Linux＋LLVM-MinGWによるWindows向けconfigureは src/windows/CMakeLists.txt:2「Use MSVC x64」で停止。MSVC14.44・SDK26100のWinRT/MSVC環境はない。EXE/Runtimeを生成・納品したとはしない。旧版不要のBuildKitのみで、既存BUILD.batを実行可能。GitHub Actions、Stable、タグ、Releaseは使用していない。
## ZIP検査
前回BuildKit b7aa07f10df26e1afd319e7103bbd2af9a396ccfeca3b7aa3915b6c2eddff953 の構成を比較し、すべての相対パスを保持。BuildKit/Sourceの単一製品名＋版付きルート、CRC、不正/重複名、全105 Git blob、BAT（KitはCRLF）、同梱SQLite c3408626159420e3096ff78825648787eb92e3e1250ecbae1ea096cfeb1fd782、内部チェックサム照合。旧フォルダーを持ち込まず日本語/空白の新規ディレクトリで検証。
| 成果物 | bytes | SHA-256 |
|---|---:|---|
| Clipvionyx-v0.12.0-Preview-BuildKit.zip | 3,370,313 | `cfddecb9e78d879267f79ecb3a5d1113f009373c8147015f915d3618fb6bf41c` |
| Clipvionyx-v0.12.0-Preview-SHA256SUMS.txt | 210 | `f6dee7deae23429ffec07b9fe203efe77cbeb6cf9785587482d4f6803209b0c9` |
| Clipvionyx-v0.12.0-Preview-Source.zip | 287,045 | `7fcbc4b571c534d342c3f3253e639671aeba46b228782bd13a5ffdd3372a8933` |
## 引き継ぎ
Windows実機で上の未検証項目を確認してから次を判断。任意形式の追加は復号（読み取り）と符号化（出力）、透過・GIFアニメーション・多頁TIFF、コーデック導入条件を分離して判定する。画像を扱うための外部送信、一般翻訳用の有料/大型依存は導入していない。過去の原本・Stable・履歴を保持し、前版の二重表示については発生順を確認できるまでは推定しない。
