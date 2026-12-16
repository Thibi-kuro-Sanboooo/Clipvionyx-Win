# Clipvionyx v0.3.0 Preview / Windows x64

本Previewはソースと固定依存を揃えた BuildKit として検査中。Windows のバイナリを同梱するものではありません。

## 利用（Windowsでのビルド後）
Runtime ZIP の親フォルダーごと展開し Clipvionyx.exe を起動。説明は packaging/README.txt（Runtime の README.txt）を参照。Runtime は未署名。履歴は平文。製品EXEだけで動作し、開発ツールやSQLiteの追加インストールは不要。

## 再ビルド
1. Windows x64、Visual Studio 2022 Build Tools、MSVC v143 14.44 x64、Windows SDK 10.0.26100.0、VS の C++ CMake tools（CMake 3.31.6 / Ninja）、Windows PowerShell 5.1 を使用。自動インストールなし。
2. BuildKit ZIP を書き込み可能なローカルフォルダーに展開し BUILD.bat をダブルクリック。Git 単独の取得では docs/CONTRACT.md の公式 SQLite 3.55.0 を vendor/sqlite.zip に置く。配布用 BuildKit は同梱済みでネットワーク不要。
3. Release /MT のビルド、CTest（10万件の負荷試験を除く）、Runtime のフォルダーと ZIP 作成まで自動。既存出力がある場合は別名。失敗詳細は同階層の BUILD.log。追加の負荷試験は VS 開発環境から ctest --test-dir build -R core_scale -V。
4. 日本語パスで VS 付属 CMake がコンパイラー検出中に異常終了する環境向けに、非ASCIIパスでは subst による空きドライブ文字を一時利用。同じ展開先に書き込み、正常終了・エラー処理時に割当を解除する。コンソールを強制終了しないこと。割当不可の場合は短い半角英数字パスを使用。ハッシュの完全再現は未保証。

## 試験境界
runtime_isolated は隔離デスクトップで監視を止め、使い捨て DB と製品EXEでピン確定、試験子プロセス強制終了、移動、再起動を検証。clipboard_formats は試験用クリップボードのメモリを供給。PanelLab と native_link は開発試験用で Runtime に入れない。未検証項目は HANDOVER.md を参照。
