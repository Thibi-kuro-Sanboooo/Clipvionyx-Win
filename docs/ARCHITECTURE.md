# 技術設計

## v0.2.0 Windows の保存設計（旧案より優先）
data/clipboard.db の history と assets はイベント単位。data/pictures/YYYY-MM-DD で同一日・同一ファイル内容を SHA-256 により共有。PNG または DIB に BMP ヘッダーを付加して一時ファイルへ書き、flush と改名後に DB を確定する。data/thumbnails の BMP は長辺176px以内。欠損時は再生成。履歴の容量判定は論理量で、DB 空きページ、キャッシュ、退避物やバックアップを含むディスク上限ではない。
削除は同一トランザクションで garbage に登録。確定後に参照とハッシュを確認して削除し、失敗は後で再試行。起動時に孤立ファイルを recovery に退避し、対応する参照復旧時に照合する。外部改変は自動修正できない。旧画像は SQLite backup と integrity_check の後に全画像を再読込しバイト列と件数を照合、同一トランザクションで旧参照を置換。before-v2*.db は残す。

## 1. 技術候補と構造
Windows 10/11 x64を第一対象。対象ビルドとSDKは初期調査で確定。C++20、Win32のイベントループ、Direct2D/DirectWrite、WIC、SQLite（FTS5利用候補）、CMake/MSVCを第一候補とする。ネイティブ描画と必要に応じ標準の入力・アクセシビリティAPIを組み合わせ、独自見た目を維持する。Electron/WebView常駐、巨大ランタイムの必須導入、常駐OCRプロセスは避ける。静的CRTまたは再配布可能依存同梱を比較。機能の完成、実測、保守性、ビルド可否で確定し、変更理由を記録する。

推奨モジュール: app（起動/単一起動/トレイ）、capture（監視・型別取得）、storage（永続化/履歴/検索）、reuse（クリップボード出力・貼付）、ui（quick/main/settings）、media（WIC/サムネイル）、snippets、privacy、diagnostics、optional（OCR/画像編集/追加ファイル監視）。テスト用依存注入とシステムAPI境界を設け、UIをDBやクリップボードの直接操作から分離する。不要な常駐スレッドを増やさない。

## 2. 取得パイプライン
1. AddClipboardFormatListener / WM_CLIPBOARDUPDATE、GetClipboardSequenceNumber等を用いる。定期ポーリングしない。
2. 監視停止・除外フラグ・除外アプリを先に確認。通知元/所有者アプリは取得可能な範囲で記録し、断定できなければ不明。管理者権限・DLL注入・全キー記録は不要。
3. クリップボードロックは最短、OpenClipboard競合に上限付きリトライ。別のシーケンスの内容を古いイベントに誤結合しない。遅延レンダリングや急速連続コピーにより取得できない場合は診断カウンタに記録。再試行とキューは有界。
4. CF_HDROP/Preferred DropEffectを優先しパス・操作種別のみ取得。切り取り/コピーの区別不能は不明。CFSTR_FILECONTENTSを読まない。画像はPNG等の実データ、CF_DIBV5/CF_DIB/CF_BITMAPを安全に複製し、必要な表現を保持する。テキストはCF_UNICODETEXT（改行、Unicode含め原文維持）。複合形式の扱いは明示的な優先順位でテストする。HTML/RTFは将来対応の明示オプション。
5. メモリ上の不変スナップショットを保存担当へ直ちに渡す。I/OやOCRで通知/UIスレッドを塞がない。ファイル容量取得やハッシュは保存を待たせず、必要なら後から更新。ネットワーク/リムーバブル/仮想パスには自動の重いアクセスをしない。
6. 原データとメタデータをトランザクションで確定。保存結果をUIへ通知。サムネイル・OCR等の失敗は原データを削除せず再実行可能とする。

再コピー時は自アプリの生成イベントを識別し、再記録ループや他アプリのイベント誤除外を防ぐ。連続重複は既定で表示集約可能だが日時・回数とファイル操作の順序を失わない。既存の画像やテキストと同一かは型と内容で判定。再利用の日時と外部コピーの日時は区別。

## 3. 保存・DB設計
初期はSQLiteに本文/画像原データをBLOB等で一元保存する案を優先。外部画像ファイルとの二重コミットを避ける。大容量の実測で問題があれば、原ファイルの書込・フラッシュ・DB参照確定・孤立ファイル復旧の順序を保証した方式へ設計変更する。画像は元形式のバイト列または画素を保つ形式（例PNG）で保存し、自動縮小・非可逆変換はしない。元データの保存後に別途キャッシュを生成。

単一writer接続、必要に応じ読取専用接続。ローカル対応ファイルシステム上のWAL + synchronous=FULLを基本とし、各保存イベントでCOMMITする。設定が実際に適用されたか確認。WAL非対応環境は安全なロールバックジャーナルと同期設定の検証を行うか、利用不可と通知する。ネットワーク共有上のWALを当然にサポートしない。保存済みは成功したCOMMIT後のみ。WAL/SHMを勝手に削除しない。異常終了後に正常なSQLite復旧を行い、DB破損時に既存DBを初期化・上書きしない。

論理テーブル案:
- history_event: id、kind、created_at UTC、sequence、source_app、payload_id、status、origin
- payload: id、kind、hash、text/blob、format、width、height、byte_size（型別制約、共有参照）
- file_event_item: event_id、position、original_path、name、operation（copy/cut/unknown）、kind、size_nullable
- pinned_item / snippet / snippet_group / snippet_template
- image_derived: payload_id、thumbnail、ocr_text、engine_version、status
- schema_version / settings / search index（本文・名称・OCR）

履歴一覧は日時+IDのキーセットページング等、検索はFTS5を検討し日本語部分一致の正しさを検証。全文検索の高速性を理由に日本語検索を省略しない。OCRインデックスは後追いでよい。画像の全件復号/デコード禁止。サムネイルは可逆的キャッシュとして扱い削除して再構築可能にする。

容量は件数・期間・画像バイト数の独立制限、無制限選択、使用量可視化。既定値候補: テキスト/ファイル各10,000イベント、画像5,000件かつ画像領域2.5GB、ピン/定型文は自動削除除外。あくまで設計候補で明示設定により変更可能。上限超過でピン等を勝手に消さない。大きな画像・破損形式・低ディスク容量は上限と理由を明示し、無言の切り捨てをしない。DBの空きページ/WAL/バックアップを含む物理容量と論理容量を区別し、必要時のみ安全にコンパクト化。保守処理は保存を優先しUIを塞がない。

## 4. 再利用
選択項目の原文/画像を新しいWindowsクリップボードデータとして再設定。テキストはUnicode、画像は互換性の高いDIBV5等と必要な形式を提供する。SetClipboardData等の所有権移譲と失敗処理を正しく実装。コピー専用はクリップボードにセットするだけ。直接貼付はパネル表示前の対象ウィンドウを記録し、フォーカス復帰が確認できた場合にだけCtrl+V等を送る。UIPI/昇格アプリ、フォーカス競合、対象消滅はコピーだけへ安全にフォールバックし明示する。認証画面・別ウィンドウへ無断入力しない。既存のクリップボードを不用意に消さない。連続貼付は後工程で検証する。

## 5. ポータブル配置とデータ保護
想定実行フォルダ（実装時の資産・依存により整理可）:
```text
Clipvionyx/
  Clipvionyx.exe
  config/
  data/clipboard.db
  data/cache/
  modules/       # 任意の再配布可能機能
  backup/
  logs/
  tmp/
  licenses/
```
EXEパスに基づく相対パス。SQLite補助ファイル・一時ファイル・OCR言語データ・更新一時領域も内部へ。独自設定にAppDataやレジストリを使わない。単一起動を同じデータフォルダ単位で保証し、並行使用の競合を防ぐ。終了時にハンドルを解放。移行は正常終了後にフォルダごと、実行中のバックアップはSQLite Online Backup API等で整合スナップショットを作成する。移行/復元は事前検証と復帰手段を用意し、旧DBを無断上書きしない。外部バックアップやファイルエクスポートはユーザーが明示的に指定した場合だけ。

## 6. 安全性
ネット送信・外部OCR・URLの自動フェッチなし。WindowsのExcludeClipboardContentFromMonitorProcessing、CanIncludeInClipboardHistory=0等を尊重する。除外アプリ・一時停止・一時履歴は取得段階で判定し、永続DB/FTS/サムネイル/バックアップに漏らさない。一時履歴はメモリ限定、容量と消去操作を用意。OS標準履歴は別機能であるため独自アプリの削除がOS履歴の削除を意味しない。ログに内容・ファイルパス・秘密を書かない。暗号化未実装の版は平文である旨を明示する。後続で実績ある暗号化DB等を検討し、検索・WAL・サムネイル・バックアップを同等に保護。PC固有DPAPIだけに依存し移行不能にしない。任意のパスフレーズ方式を評価する。暗号化の独自実装を避ける。削除がSSD/WAL/過去バックアップからの物理的完全消去を保証しないことを明記する。

画像・ファイル名・パス・クリップボード入力は信頼しない。サイズ/整数境界/破損データ、パス逸脱、リンク・UNC・仮想ファイル、SQLパラメータ、安全なファイル名を扱う。未知のファイルを実行しない。初期版で扱えない形式は明示する。

## 7. 追加ファイル監視
クリップボード由来イベントと別のイベント種別・精度表示を持つ。後続でReadDirectoryChangesW等のイベント駆動を、明示選択されたローカルフォルダ限定で試す。作成/削除/リネーム等の観測結果のみ。通知欠落/バッファ溢れは警告し、必要なら範囲限定で再同期。コピー/移動/展開を断定せず、ZIP本体や展開データの複製をしない。初期版は無効。

## 8. 技術資料
- [Clipboard formats](https://learn.microsoft.com/en-us/windows/win32/dataxchg/clipboard-formats)
- [Shell clipboard formats](https://learn.microsoft.com/en-us/windows/win32/shell/clipboard)
- [AddClipboardFormatListener](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-addclipboardformatlistener)
- [SQLite WAL](https://sqlite.org/wal.html) / [synchronous](https://sqlite.org/pragma.html#pragma_synchronous) / [Backup API](https://sqlite.org/backup.html)
- [ReadDirectoryChangesW](https://learn.microsoft.com/en-us/windows/win32/api/winbase/nf-winbase-readdirectorychangesw)

使用API・ライブラリ・依存の実装可否、ライセンスと対象OSの条件は実装着手時に一次資料と実機で検証する。
