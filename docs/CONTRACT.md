# 共通基準 v1

## Windows 拡張 v2（v0.2.0、下記 v1 より優先）
open_store に Pictures を注入する。提供側は Store の解放まで生存させ、put/get/drop と保存先の検証を担当。v2 の DB 単独スナップショットは禁止。Windows のバックアップは原画像も対象。従来のプロバイダーなし経路は v1 テスト互換用。Store::clear_history はピンを含む history のみ削除。Query の拡張項目と型は include/clipvionyx/core/store.hpp を正とし双方を同一ソースで再ビルドする。

dev/windows の初回契約コミットから別枝を作成。Cloud は src/core と tests/core のみで CMakeLists.txt を追加。clip_core (STATIC) は PUBLIC clip_contract、PRIVATE clip_sqlite をリンクし、clipvionyx::open_store を実装。tests/core で add_test。Windows はその他を管理。ABI は同一ビルド内、DLL 越しに STL を渡さない。

## ビルド
Windows 10 2004 (19041) 以降と 11 の x64 を対象候補にする。VS 2022 Build Tools v143 14.44、SDK 10.0.26100.0、CMake 3.31.6 と Ninja (VS の C++ CMake tools) で BUILD.bat。Release /MT。Linux は CMake 3.24+ と C++20 で次を実行。

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build -j2
    ctest --test-dir build --output-on-failure

SQLite 3.55.0 は https://www.sqlite.org/2026/sqlite-amalgamation-3550000.zip を SHA256 固定。オフラインでは vendor/sqlite.zip に同じアーカイブを置く。権利情報 https://sqlite.org/copyright.html (public domain)。FTS5 有効、拡張ロード禁止、一時ストアはメモリ。-DCLIP_SQLITE=OFF は契約と独立部品の検査専用、共通実装試験には使えない。

## include/clipvionyx/core/store.hpp
- 同期サービス。Windows 側の専用ワーカーが所有し直列呼出し。取得イベントを直ちに1件ずつ渡し、保存を検索・派生処理より優先。参照は呼出し中のみ有効。データディレクトリは既存の絶対パス。直下 clipboard.db 以外に任意の保存先を探索しない。WAL + FULL を検証、不対応・破損時は失敗、無断初期化禁止。
- 文字列は UTF-8。時刻は Unix UTC ミリ秒。sequence は OS 通知番号で周回可、ID と別。source 不明は空。除外済みデータは呼ばない。PNG はファイル全体、DIB は BMP ファイルヘッダなしの packed DIB。Files は順序維持、対象を開かない。未知とゼロを区別。原文・原バイトを read で復元。
- 成功は COMMIT 後にのみ Committed を返す。ID は履歴と定型文の各領域内で単調増加、正、再利用禁止。更新・削除は対象 ID、設定は0。重複してもイベントIDを発行。reused は履歴の再利用時刻のみ更新。Failure は内容を含めず、例外を境界外へ出さない。確定不明時も失敗表示、自動二重登録禁止。
- list と snippets は ID 降順、before は排他上限 (0 は最新から)、limit 1..200。contains は日本語を含むリテラル部分一致、空で全件。本文、画像形式・取得元、ファイル名・パス、定型文の名前・グループ・本文を該当型で対象にする。行 preview は短い表示用 UTF-8、画像本体は含めない。非該当数値は0。定型文は pinned_only を無視、save は ID=0 で新規。上限0は無制限、ピンと定型文を自動削除しない。disk_bytes はDB補助ファイル込み、image_bytes は画像実体の論理バイト。
- Cloud は合成データで CRUD、即時確定と強制終了復旧、故障、検索速度を検証。変更提案は実装枝と分けて報告。

## 0.7.0 拡張
- DB形式・既存ID・既存保存場所は維持。Store::annotateCaptured は、通常取得した出所・通知番号のある未注釈画像 ID だけを条件付き UPDATE。UTF-8 1～65,536 バイト、NUL 不可。不適格・削除済みなら missing。既存の手動 annotate とは分離して呼び出す。原画像・メタデータ・定型文を作成／複製しない。
- preferences.txt の従来9項目または10項目は初期オフとして読む。保存は旧10項目に index-on/index-off と呼出しキーの正規表記を追記。旧番号と矛盾・余剰・不正な追記は旧番号に戻し自動 OCR オフ。旧版が未知の項目を消すおそれがあるため、同じ設定を新旧両方から書かない。
