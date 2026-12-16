# Clipvionyx v0.4.0 Preview 検証記録
2026-12-17 JST。配布物はソース／Windows x64 BuildKit。Windows実行版EXEではありません。

## 配布対象
- ソースコミット: 0c8b461a19c09622095c22578a7ce1a6b505a71a
- Git tree: 423addbad58cf87b45f12d1d12f7941975519010
- Clipvionyx-v0.4.0-Preview-BuildKit.zip、3,239,878 bytes
- SHA-256: 214c4b71748aaf2d00ac4550cfefa19b1d115fa48283b2f7128f4e6e7ce93b2d

全64ソースをGitHub上の不変ツリーから読み戻してローカルのGit blob SHAと照合済み。ZIP はその64ファイル、SHA-256固定のSQLite 3.55.0、出典情報、照合リストの計67ファイル。BUILD.batのみ .gitattributes に従い CRLF で格納しました。既存リリース、設定、署名鍵、履歴、実行ファイルは含みません。

## 確認結果
|項目|結果と限界|
|--|--|
|ZIPを新規展開|CRC全件、内部SHA-256全66本、名簿67ファイルを照合。旧版のない日本語＋空白のパスで展開。|
|Linuxからの再ビルド|新規展開から別ビルドディレクトリへRelease設定。外部依存は同梱のSQLiteのみを利用。BUILD.batそのものはWindows用のため未実行。|
|Linux回帰|CTest 9/9（9.71秒）。2,548件の配置条件、OCR処理世代、原文・訳文のコピー政策、アスペクト比を保つ投影・ドラッグ・Undo・数値範囲。100,000件規模の合成試験、クラッシュからのDB復旧、元画像の履歴を詰め出さない編集保存・SQLite／外部原画像の一致。|
|Windows向けC++|MinGW x64で変更のあるWin32ソースおよび画像移行試験の計6ファイルの構文チェックに成功。MSVCでのコンパイル・リンケージやWindowsの実動作の証拠にはならない。|
|別担当レビュー|OCR完了後も訳文を戻せること、空訳文の明示、Tab逆順、保存時の元画像IDとロールバック検証を修正。|

## 未確認
VisualStructure、VisualStyle、Usability、FeatureParity は対象Windows上で UNVERIFIED。MSVC v143／SDKによる BUILD.bat、起動・アップグレード、Windows OCRとWIC、実際のDPI・フォーカス・IME、クリップボードと外部アプリ間の貼付、負荷・作業セットを別途確認する。[テスト手順](TEST-PLAN.md)に従い、既存データは複製して合成データ中心に確認。ローカルの手入力・貼付以外の翻訳は実装していない。GitHub Actions全面不使用、main・Stable・タグ・既存配布物変更なし。
