# Cloud 検証記録

2026-12-15 Linux x86_64、利用可能 CPU 5、GCC 14.2、CMake 3.31.6、Release、固定 SQLite 3.55.0。
リポジトリ直下で実行。オフラインでは固定 SHA-256 の ZIP を vendor/sqlite.zip に配置するか、構成時に -DCLIP_ARCHIVE=/absolute/path/sqlite.zip を追加する。

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j2
ctest --test-dir build -V
```

契約を含む 6/6 成功。合成データのみ。build 配下の試験専用ディレクトリを使用。

| 測定 | p50 | p95 |
| --- | ---: | ---: |
| テキスト10万件の単発 append | 0.23 ms | 0.39 ms |
| 1万件の日本語検索 | 3.16 ms | 3.50 ms |
| 10万件の日本語検索 | 39.86 ms | 43.44 ms |
| 1920×1080 32bpp DIB 20件の単発 append | 37.43 ms | 49.01 ms |

検索は最古の1件にだけ一致する語を同じ接続で40回。投入直後の初回を含む。各測定は最近順位法。OS キャッシュの破棄なし。保存時間は合成済み入力の API 呼出しから ACK まで。
10万件の全ページ順、64×64 DIB 1,000件、大量削減、再読込、ピン、期間、画像バイト、定型文、UTF-8、メタデータ、重複共有時の削除、別 DB への復元を確認。
故障試験は max_page_count による SQLITE_FULL、ロック、読み取り専用、破損・未知版、孤立 WAL、不正入力、トリガー中断を含む。
Linux 専用 recovery は ACK 直後と大きな画像の COMMIT フック内で子を SIGKILL し、確定済みデータと未確定画像の不在を確認。

Windows の通知からの遅延、実メディア満杯、実機電源断、チェックポイント中断、長時間常駐・メモリ、実画像の復号、UI、除外信号の伝達は未検証。Windows 側で docs/TEST-PLAN.md に沿って再測定する。
