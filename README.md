# Clipvionyx-Win

**Clipvionyx** — Lightweight. Portable. Powerful.

Windows向けの軽量・完全ポータブルなクリップボード管理／作業支援ツール。v0.6.0 Preview は開発中の Windows x64 BuildKit 候補です。MSVCでのビルドと実画面の受入確認は未実施です。

## 目標

- コピーのたびにテキスト・画像・ファイル操作メタデータを永続化し、異常終了に強くする。
- テキスト、画像・スクリーンショット、ファイル履歴を独立した3タブで管理。定型文は専用の切替で利用。
- 履歴の確認、検索、再コピー、直接貼り付けを素早く行う。ファイル履歴は確認中心でファイル本体を保存しない。
- 常駐時は極めて軽量に、必要時にはモダンなUIと編集・OCR等の便利な機能を利用できるようにする。
- インストール不要、アプリ固有データはフォルダ内に保存、ローカル完結を基本とする。

## 0.6.0 Preview
通常のテキスト履歴で複数選択したら「上→下コピー」または「下→上コピー」を1回押します。クリックした順や順送り設定ではなく、一覧の並びを使います。「2件比較」は履歴の違う行と行番号だけを表示します。自動貼付や原文の書き換えはありません。実機未確認の範囲は[機能の状態](docs/STATUS.md)、翻訳の候補と採否は[比較資料](docs/PACO-REVIEW-0.6.0.md)に記録しています。

## 0.5.0 Preview
通常はクリックでコピー、36キーで従来どおり操作。複数選択はボタン・Ctrl・Shift・上下ドラッグから。選択中は意図しないコピー・貼付を抑止します。保存上限の数値を項目別に設定でき、手動OCRで認識した英語の短い案内のうち対応する表現だけを端末内で日本語に簡易翻訳します。一般文向け翻訳ではありません。原画像を残すドラッグ編集・Undoは継承しています。[機能の状態](docs/STATUS.md)・[公開仕様との比較](docs/PACO-REVIEW-0.5.0.md)。

## 開発資料

- [DESIGN-INTENT](docs/DESIGN-INTENT.md) — 要件、設計判断、優先順位
- [ARCHITECTURE](docs/ARCHITECTURE.md) — 技術設計、保存、セキュリティ
- [UI-UX](docs/UI-UX.md) — 画面と操作の設計
- [ROADMAP](docs/ROADMAP.md) — 開発順序と機能範囲
- [TEST-PLAN](docs/TEST-PLAN.md) — 検証・受入基準
- [AGENTS](AGENTS.md) — 開発者向けルール
- [HANDOVER](HANDOVER.md) — 現在地と次工程

## 開発状況

[共有契約とビルド](docs/CONTRACT.md) を参照。[機能別の進捗と残件](docs/STATUS.md) を参照。製品の受入試験は未完了です。[ビルド](BUILDING.md) / [操作方法と制限](packaging/README.txt)

## 参考製品と権利

[Clibor](https://chigusa-web.com/clibor/) の素早い履歴再利用と [Paco](https://paco.tools/ja) の統合的な作業効率化を参考にした独立製品です。各製品の公式サイトに掲載された機能・操作の考え方を参考にし、コード・画像・アイコン・固有の外観は無断流用しません。両製品との提携・公式移植を意味しません。第三者依存のライセンスと再配布条件は実装・配布前に確認します。

公開リポジトリですが、本プロジェクトのライセンスは未決定です。公開されていること自体は、コードの自由利用・再配布を許諾するものではありません。

## 共同開発（Windows / Cloud）

- [担当分担・合流手順](docs/DEVELOPMENT-SPLIT.md)
- [Windows Codex用指示](docs/CODEX-WINDOWS.md)
- [Codex Cloud用指示](docs/CODEX-CLOUD.md)
