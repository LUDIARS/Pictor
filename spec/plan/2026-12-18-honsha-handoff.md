# 本社での引き継ぎ: Pictor PR #1 を Revisor の local PR で取り込む (2026-12-18)

## 状態

- ブランチ `claude/cpp-lorica-handoff-3yj88x` は GitHub に push 済み。先頭はこの文書を含むコミット (下の「確認」の `git log -1`)。main には遅れなし・衝突なし (2026-12-14 時点)。
- GitHub の PR #1 は開いたまま。取り込みは **Revisor の local PR** で行う (依頼者の判断)。Revisor 本体は本社でしか動かないので、提出は本社で行う。
- 受け入れテスト (クラウド、GCC 13、Release): ctest 67/67 が通過。Lorica の適用 (未適用 0)、「Lorica を使っているか」のテストを含む。
  最後のコミットは `praesidium.json` の登録とこの文書だけで、ビルドには影響しない。
- Praesidium (Revisor の最初の関門) は、**このクラウドではまだ通っていない** (下の「Praesidium の残り」)。

## 本社でやること

1. 取得: `git fetch origin claude/cpp-lorica-handoff-3yj88x:claude/cpp-lorica-handoff-3yj88x`
2. ホストの設定 `praesidium.host.json` (Revisor の設定ファイルと同じ場所) に、`includePackages` で `lorica` の include の場所を足す
   (例: `"lorica": "<Lorica の checkout>/include"`。固定の commit は `5e8281b0e60fa16f814e16eaa620715937e8618d`)。デモ (`demo/`) の解析には Vulkan のヘッダも要る。
3. 提出: `revisor pr submit --repository LUDIARS/Pictor --head-ref claude/cpp-lorica-handoff-3yj88x --title "<GitHub の PR #1 の題>" --body-file <PR 本文を保存したファイル>`
   (題と本文は GitHub の PR #1 のものをそのまま使える。本文には 2026-12-14 の更新の節がある)。
4. 審査で出た指摘に対応する。下の「Praesidium の残り」は、クラウドの環境の都合で出ている分と、実際の直しが要る分を分けて書いてある。
5. Revisor が取り込んだら、GitHub の PR #1 は閉じる (GitHub の CI は `LUDIARS_REPO_TOKEN` が無く赤のまま。Revisor で取り込むなら CI は不要)。

## Praesidium の残り (クラウドで `praesidium` CLI を `--base origin/main` で走らせた結果)

- **PR が足した行が原因 (直す)**:
  - `tests/lorica_applied/lorica_applied_tu_test.cpp:61` — `#error "tests/lorica_applied/CMakeLists.txt must define PICTOR_LORICA_EXPECT_HARDENING"`。
    probe は CMake が渡す定義 (`PICTOR_LORICA_EXPECT_*`) を前提にしているので、単体でコンパイルすると落ちる。`praesidium.json` のこの単位の `defines` に、
    `tests/lorica_applied/CMakeLists.txt` が渡している定義を足す (Figmentum の `tests/test_lorica_applied.cpp` の登録が同じ形)。
- **PR が触っていない・main 由来の可能性が高い (確認してから判断)**:
  - `src/animation/fbx_document.cpp:925` — `unused function 'parse_node_ascii'` (`-Werror,-Wunused-function`)。先頭の宣言 (引数 3 つ) が定義 (引数 4 つ、`depth` 付き) と食い違っている。
    この PR は `fbx_document.cpp` の ASCII の読み込みを直しているので、PR の変更に由来する可能性がある。**先に確かめる**: `git log -p -S'parse_node_ascii' -- src/animation/fbx_document.cpp` で、いつ入ったかを見る。
    PR 由来なら、使われていない宣言を消す (定義と呼び出しは 4 引数の版に揃っている)。
- **このクラウドでは解析できない (本社のホストの設定が要る)**:
  - `demo/fbx_viewer/*`・`demo/sharc/main.cpp`・`demo/text/main.cpp` — `vulkan/vulkan.h` が無い。`praesidium.host.json` の `includePackages` に Vulkan の include の場所を足す
    (main 側のエントリが使っているパッケージ名に合わせる。`praesidium.json` の `"packages"` に `vulkan` を足す必要があるかは、main 側の既存のデモのエントリを見て決める)。
- 登録した単位: 46 (PR が変えた C/C++ のソース 33 本のうち、未登録だった 18 本と、Lorica のヘッダを読む既存の単位に `"packages":["lorica"]` を足した分)。

走らせ方 (クラウド): `REVISOR_CONFIG_PATH=<dir>/revisor.config.json node Revisor/src/praesidium/cli.mjs --repo <repo> --base origin/main`
(`<dir>/praesidium.host.json` に `{"version":1,"compilers":{},"includePackages":{"lorica":"<include>"}}`)。

## 確かめていないこと

Windows / MSVC でのビルドと実行、Revisor の審査そのもの (登録テスト、Anatomia、情報漏洩の検査、モデルのレビュー)、Praesidium の本社のホストでの結果。
GitHub の CI の実行 (secret が無い)。

## 確認

- `git log -1 --format=%H` で先頭を確かめる。クラウドの最終の確認: ctest 67/67、Praesidium の文字列の規則 (`native.analysis-suppression` など) は PR が変えたファイルで 0 件。
