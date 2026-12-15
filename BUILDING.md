# Windows x64 開発キット v0.1.0
Visual Studio 2022 Build Tools の C++ x64 v14.44、Windows SDK 10.0.26100.0、VS 付属 CMake / Ninja を使用。ビルド先は書き込み可能な展開先の build。依存詳細は docs/CONTRACT.md を参照。

1. ZIP を新しいフォルダーに展開。開発キットには SQLite 3.55.0 の公式アーカイブ vendor/sqlite.zip を同梱。リポジトリから直接ビルドする場合は初回に CMake が取得。
2. BUILD.bat を実行。契約、Windows 描画と操作、SQLite 単体の異常終了・再開を CTest で検証。強制終了するのは専用の試験子プロセスだけ。試験 DB は build 内に新規作成。
3. build/tests/windows/PanelLab.exe を起動。tests/windows/操作確認.md を参照。build/tests/windows/panel-*.bmp は合成データの描画結果。
4. native_link は未接続時のリンク検査専用。起動・配布しない。製品 Clipvionyx.exe は Cloud の clip_core 統合時のみ生成。現段階では履歴管理製品として使用できません。

SQLite amalgamation は public domain。https://sqlite.org/copyright.html を参照。製品コードのライセンスは未決定。
