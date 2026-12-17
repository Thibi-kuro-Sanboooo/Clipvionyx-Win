# v0.5.0 Preview BuildKit 検証記録（2026-12-17）

## 対応関係

- 配布名: Clipvionyx-v0.5.0-Preview-BuildKit.zip（3,259,885 bytes）
  SHA-256: `2c6335a5036c4b19d118c1ff3ad40b892ee8336bb8a0b903fd762f6cb2028889`
- 対象: Windows x64 / 0.5.0 Preview。独立したビルド番号はなし。BuildKit（ソース・固定依存・BUILD.bat）であり、実行版ではない。
- 完全ソース: [e11bbf1fc5213ffb58d46ae8a9c431a73483c71e](https://github.com/Thibi-kuro-Sanboooo/Clipvionyx-Win/tree/e11bbf1fc5213ffb58d46ae8a9c431a73483c71e)。Git tree: `135e1f98f90f35b2c9d68e8228be86dc31a4b366`。この記録を加えた後の枝先ではなく、固定ソースを参照する。
- 既存版 0.4.0 の開発HEAD 8215ffb、梱包元 0c8b461。管理用の文書をソース扱いしない。開発枝は dots/clip-r3-20261217、チェックポイント 3eecf6b・7401215。比較対象の既存実行ファイルとソースのバイト同一性は未確認。
- 梱包構成: GitHubの70ファイル全てのblob IDを検証。BUILD.bat のみWindows用CRLFに変換。vendor/sqlite.zip（SQLite 3.55.0、SHA-256 `c3408626159420e3096ff78825648787eb92e3e1250ecbae1ea096cfeb1fd782`）、SOURCE-TREE.txt、SHA256SUMS.txt を追加。合計73件。既存データ・ユーザー履歴・鍵なし。

## 検証

|項目|結果と範囲|
|--|--|
|ZIP|新規の日本語＋空白パスに展開。外側・SQLite内側のCRC、内部72件のSHA-256、元データと展開先の全パス・全バイトを照合。|
|Linux|展開先をCMake 3.31.10・Ninja・Releaseで新規構成。SQLiteの指定先は同梱ZIP。CTest 11/11合格（113.43秒）。Linux版は試験用で、Windows製品の動作確認ではない。|
|負荷試験|合成テキスト10万件の保存 p95 3.205 ms、稀な日本語検索（40回）の p95 は1万件時 12.286 ms、10万件時 119.846 ms。合成1080p保存 p95 81.445 ms。Linux上の単発測定。Windows版の実測値や旧版との改善率ではない。検索レイテンシは引き続き実機比較対象。|
|複数選択|3種類×36×36の双方向範囲、Ctrl追加相当・全選択後の入替、新規IDの非選択、確認取消、ドラッグしきい値とファイルの外部送信抑止の判定。SQLiteでピン混在・種類違い・重複時の全件ロールバック、空と37件の拒否、画像原本の保持・解放、メタ情報のみの削除を検証。|
|配置・入力|2,548通りの幾何検査。保存上限の5欄とオーバーフロー、削除開始と確定の別段配置。実描画や文字切れ・操作性は未判定。|
|OCR後の限定訳|英語のUI定型句、否定・質問・全角・複数文、未対応文、改行した否定表現、上限超過。合成文字列のみ。一般文の翻訳は未対応。|
|Win32の静的検査|MinGW-w64 x64 GCC 14の構文検査（-fsyntax-only）で panel.cpp、host.cpp（actions.inc含む）、tests/windows/lab.cpp、src/core/store.cpp、tests/core/main.cpp、tests/contract/{local_translation,batch,layout}.cpp の8単位。C++/WinRTの実リンクやMSVC/Windows実行には代えられない。|
|別担当の確認|親担当がID範囲・確認解除・ファイル送信制限・端末内の限定訳を確認。削除では確定時にも表示IDとピン状態を再照合し、別途SQLiteで再検査。|

## 未検証と次回の条件

- 対象Windowsで VisualStructure / VisualStyle / Usability / FeatureParity は **UNVERIFIED**。現環境に必要な Windows x64 の MSVC 14.44・Windows SDK 10.0.26100 がないため、BUILD.bat・製品リンク・Runtime ZIP・署名・マルウェアスキャン・実機起動は未実施。MinGW版への置換はしない。
- [試験計画](TEST-PLAN.md)の実マウス・IME・DPI・複数画面・既存データ複製による移行・設定・OCR・画像編集・貼付・メモリと応答性を対象環境で検査。データは平文。秘密情報や実データでの試験は避ける。電源断やクリップボード先アプリでの反映は保証しない。
- 英語UIの訳は端末内の規則が一致した文のみ。混在文は原文が残る場合あり。OCR誤りや翻訳の意味を実際の画面で確認。外部サービス・有料依存・常駐モデル・画像保存時の自動OCRは追加しない。
- GitHub Actions、main・Stable・正式Release・既存成果物への変更なし。
