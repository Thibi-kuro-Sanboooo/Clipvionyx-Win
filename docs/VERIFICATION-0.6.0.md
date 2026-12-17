# Clipvionyx 0.6.0 Preview / 第4回 検証・引き継ぎ記録

2026-12-17 JST、Windows x64向け。独立したBuild番号なし。今回はBuildKit。実行ファイルや署名済みRuntimeの配布ではない。開発フェーズ継続、Stable昇格・タグ・正式Release・Actionsなし。

## 追跡情報と成果物
- 指示：management/next-instruction-20261217 @ 7224310586f39b50f1264dba04d4a2c169075ebd の docs/NEXT-DEVELOPMENT-2026-12-17.md、先頭の0.5.0追補。共通規格は開始時 a2678221fadcebed21ae1ef2a77f2f9c8d2c3407、記録前 183b0655b2f9391d42449335cebdcfecc511dc64 への差分は他製品の記録のみ。新旧の手順や管理枝で前回製品を置き換えない。
- 基準：dots/clip-r3-20261217 @ 95177335e563fbdbee802dc8b2bc8cddfeca238f。前回0.5.0 BuildKit 3,259,885 bytes、SHA-256 2c6335a5036c4b19d118c1ff3ad40b892ee8336bb8a0b903fd762f6cb2028889 を再取得し、配布元 e11bbf1fc5213ffb58d46ae8a9c431a73483c71e の70ファイルと照合。前回実機EXEとの一致は未確認。
- 対応ソース：[dots/clip-r4-20261217 @ fbb01e475893f22163e3143001c7c404b0e11e08](https://github.com/Thibi-kuro-Sanboooo/Clipvionyx-Win/tree/fbb01e475893f22163e3143001c7c404b0e11e08)、Git tree 1ddf2963f5bc9827bfd55ea339b1dd8b0364e83b。GitHubから再取得しブランチ・親・ツリー・各blobを確認。この記録とHANDOVER追記は梱包後の文書のみ。
- 納品先：依頼元への非公開のファイル受け渡し。以下のZIPを別々の新規フォルダへ展開し、CRC、内容、SHA-256を確認した。製品の書込先は従来どおりローカルの展開先。

|ファイル|bytes|SHA-256|
|--|--:|--|
|Clipvionyx-v0.6.0-Preview-BuildKit.zip|3,274,239|b524fe82cd60ffa24f6ba8a2ac7481c84e235d123ee5891579cb80d8ad62c1c7|
|Clipvionyx-v0.6.0-Preview-Source.zip|192,317|52c05e4cf7b9d5f5331e953deab648ec535e47fa52e407e6742bd52c64464547|
|Clipvionyx-v0.6.0-Preview-SHA256SUMS.txt|208|52bd1c2362e3cdae4c8f5241b03b289036fbedd3520d45eaf75f67cdc310db97|

SourceはGitツリーの全74件そのまま。ビルドにはBuildKitを使用する。BuildKitは74件中BUILD.batのみCRLF化、vendor/sqlite.zip（3.55.0、c3408626159420e3096ff78825648787eb92e3e1250ecbae1ea096cfeb1fd782）、SOURCE-TREE.txt、SHA256SUMS.txtを追加した77件。76件の内部ハッシュ、元ツリー、同梱依存のCRC、全バイトを照合。旧版不要。必要なMSVCとWindows SDKは[手順](../BUILDING.md)参照。大規模な翻訳モデルは含まない。

## 試験と限界
|分類|結果|
|--|--|
|Linux Release|新規の日本語＋空白パスへ展開したBuildKitからCMake 3.31.10、Ninja、GCC 14.2.0、同梱SQLiteでゼロから構成。CTest **13/13合格**、合計8.58秒。通常回帰、復旧、障害、容量、原本保全、選択、端末内限定訳、テキスト連結・差分を含む。|
|操作の判定|選択順6通り、ID順と異なる並び、正逆、検索で非表示、再起動、一部欠落・入替、36件、UTF-8絵文字、CRLF、空・NUL・非テキスト、一時履歴、16 MiB境界、検索世代・操作番号・選択変更・競合。SQLiteを使用した保存後の取得と照合を含む。OSのコピー・貼付を実行した試験ではない。|
|比較と配置|2件の重複行、挿入削除、行末、空白、改行形式、合計256 KiB・1,024行境界。幅524〜688 DIP、倍率100/125/150/200%の丸めを含む5列の操作判定、レイアウト2,548条件の幾何検査。文字の視認性は未確認。|
|負荷|Linuxの一時ファイルシステム上の単発合成値。10万件のテキスト保存p95 0.083534 ms、希少日本語検索p95は1万件5.25836 ms・10万件61.8276 ms。1080p合成画像保存p95 35.9566 ms。Windows上の速度、SLA、前回比、電源断耐性を示すものではない。|
|静的・動的検査|展開品のMinGW-w64 x64 GCC 14構文検査9翻訳単位（host、panel、PanelLab、store、core/main、contract/{batch,layout,local_translation,text_batch}）。新規連結・差分テストはLinux ASan/UBSanでも合格。LeakSanitizerは実行環境でfatalとなり、リーク検査未確認。|
|レビュー|別担当が表示順・コピー前の世代確認・RAM除外・比較上限・誤貼付防止を確認。比較画面を格納時に閉じ、次回編集の読み取り専用解除テストを追加。コピーは公開直前にクリップボードをロックして世代を再確認。EmptyClipboard成功後にSetClipboardDataが失敗した場合の旧データ復元は保証しない。|

## Windows受入待ち
この環境にはMSVC 14.44、Windows SDK 10.0.26100.0／C++/WinRT、Windowsデスクトップがない。製品CMakeはMSVC x64必須。検証用のMinGWで製品方式を無断置換しない。BUILD.bat、Runtime、PanelLabの実ボタン経路、実クリップボード、実描画、DPI・IME、保存・復旧・長期常駐はUNVERIFIED。PanelLabの追加試験では合成クリックをコマンド受領まで追い、OSクリップボードを変更しない。実運用前に[試験計画](TEST-PLAN.md)を隔離環境で実施する。

## 次の候補
- CLIP-010のWindows受入、CLIP-011の行差分の操作確認を優先。既存の複数選択・画像原本・Undo・即時保存・一時履歴の実機回帰をまとめる。
- CLIP-008／002の[公開調査](PACO-REVIEW-0.6.0.md)に基づき、一般翻訳は承認後にローカル方式の負荷と訳質を比較。短い英語案内の限定訳と区別する。
- CLIP-005の任意OCR負荷・機密情報除外、CLIP-011残件の自由割当や定型文整理を段階化。外部サービス、有料連携、広域監視、同期、暗号化方式は引き続き保留。
