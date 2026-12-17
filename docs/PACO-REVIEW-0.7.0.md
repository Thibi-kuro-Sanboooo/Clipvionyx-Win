# 0.7.0 Preview / 画像の再発見と呼び出し設定（2026-12-17）

[Pacoの公開機能](https://paco.tools/ja/features)では画像の中の文字も検索でき、[更新履歴](https://paco.tools/ja/changelog)には操作キー変更や画像注釈・ドラッグ関連の修正がある。公開説明の比較であり、実機で同等性を確認したわけではない。外観・素材・実装は移植しない。

| 課題 | 今回の判断 |
|---|---|
| 以前に見た画像を再利用 | 画像タブの既存検索を拡張。リテラル検索は保存した原文全体に行い、描画時は一致近辺の短い抜粋だけにする。バックグラウンド処理の終了で選択を変えない。大文字小文字・表記揺れの吸収、旧画像の遡及処理はしない。 |
| 認識速度と安全性 | コピー時は履歴の確定が先。自動認識は初期オフ、ユーザーが同意した後の対象だけ。Windows OCR に渡す前の除外、出所不明、RAM、圧縮画像の画素数、待ち量を検査。手動認識の操作は残す。 |
| キーボード | [Microsoft の RegisterHotKey](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-registerhotkey)に基づき Windows キーと F12 を除外。先に別 ID を確保し旧登録を維持する。システム予約・他ソフト・IMEの競合は OS 任せにせず利用者にも注意を表示。一般入力の監視は導入しない。 |
| 定型・編集 | 画像の別保存とテキスト履歴の連結は別操作。画像定型の分類・管理とカレンダーは別段階。 |

## OCR のサポート範囲
[Windows.Media.Ocr](https://learn.microsoft.com/en-us/uwp/api/windows.media.ocr?view=winrt-26100) はデスクトップでの公式サポートをパッケージ ID のあるアプリに限定する。本製品は従来どおりポータブル。旧版の利用実績とこのサポート条件を混同しない。[言語確認](https://learn.microsoft.com/en-us/uwp/api/windows.media.ocr.ocrengine?view=winrt-26100)成功だけでは実際の認識成功を保証できない。認識不可を通常の履歴保存と分離し、オン時の「今の集計を更新」で失敗・省略を別表示する。MSIX 登録・OS 設定変更・代替エンジンの自動取得は行わない。

## CLIP-002 英日翻訳の選択
[前回の候補](PACO-REVIEW-0.6.0.md)を継続。今回も[Marian変換](https://opennmt.net/CTranslate2/conversion.html)、[CPU条件](https://opennmt.net/CTranslate2/hardware_support.html)、[英日モデルカード](https://huggingface.co/Helsinki-NLP/opus-mt-en-jap)を参照。[Argos Translate](https://github.com/argosopentech/argos-translate) はローカル推論の別候補だが、Python 本体・推論ライブラリ・モデル・辞書・コンポーネント別の配布条件と書込先の検査が別途必要。エンジンのライセンスだけではモデルを選べない。軽量 EXE への常時組込は避ける。

機器別の速度、自然文の訳質、Windows での再配布と完全ポータブル条件を満たせるかは未確認。任意パックの採用・配布条件の変更は別判断。現段階で重み取得、翻訳プロセス起動、通信、課金は行わない。既存の短い UI 表現の簡易訳は汎用翻訳ではなく、自動索引にも含めない。
