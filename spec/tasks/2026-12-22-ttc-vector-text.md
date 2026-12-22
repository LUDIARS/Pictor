---
task: ttc-vector-text
project: Pictor
kind: 実装
created: 2026-12-22
actio: actio:4e0298ba-3c48-4e46-a925-1c047d18dc42
source_session: lictor-bedeb93f-fce2-4c17-aa5f-c622b21116ca
memory_links:
  - spec/feature/subsystem/text.md
---
# ベクタ文字で TrueType コレクション (.ttc) の書体を描く

## 実装内容

- 原因の確認: `src/text/truetype_outline.cpp` の表引きがファイル先頭を表の一覧として読んでいた。`.ttc` の先頭は `ttcf` ヘッダーなので `glyf`/`loca` が見つからず、「Vector text requires TrueType glyf/loca outlines」で断っていた。`FontLoader` は先頭の書体を辿れていたので、寸法と輪郭で見る場所が食い違っていた。
- 表の一覧を読む共通処理 `src/text/sfnt_directory.{h,cpp}` (`read_sfnt_directory`) を追加した。`.ttc` は先頭の書体のオフセット表を選ぶ。書体 0 件、ファイル外の書体オフセット、`ttcf` の入れ子、ファイルからあふれる表の一覧を 64 bit の範囲計算で検査して断る。
- ベクタ輪郭の復元 (`truetype_outline.cpp`) と `FontLoader::read_table_directory` の両方をこの共通処理へ切り替えた。寸法・cmap・文字幅と輪郭が同じ書体を見る。`FontLoader` の旧実装にあったポインター比較による範囲検査もなくなった。
- CFF 輪郭 (`OTTO`) の書体は `.ttc` の中でも従来どおり断る。`.ttf` の動きと公開ヘッダーの形は変えていない。
- 再利用の判断: `FontLoader` の既存の `.ttc` 対応 (先頭の書体へ移る処理) を土台にした。ただし検査が足りず (書体の入れ子、表の一覧のあふれ)、`FontLoader` の非公開メンバーで輪郭側から呼べないため、内部の共通関数として切り出した。外部ライブラリは足していない。
- 仕様 (SPEC-PC-VECTOR-TEXT) と README に「`.ttc` は先頭の書体を使う」ことを書いた。
- Augur 契約 C-3・C-4 を `augur.contracts.json` に登録し、検証用ビルドで観測できるよう CMake と `praesidium.json` に登録した。

## 受け入れ条件

C-3 read_sfnt_directory(…): .ttc は先頭の書体のオフセット表から表一覧を返し、書体 0 件・範囲外のオフセット・入れ子の書体・あふれる表一覧は表を返さずに断る。
C-4 decode_truetype_outline(…): .ttc の先頭の書体と .ttf の glyf/loca から、閉じた輪郭と書体の em を持つベクタ字形を返す。

## 検証

- `tests/unit_sfnt_collection_test.cpp` はテスト内でバイト列から組んだ書体を使い、実機のフォントに依らない。従来の `.ttf`、正しい `.ttc`、書体 0 件、範囲外のオフセット、`numFonts` のあふれ、入れ子と自己参照の `ttcf`、あふれる表の一覧、CFF の書体を確かめる。
- 契約の観測は `augur contracts runtime sync --project .` の後、`-DPICTOR_OBSERVE_MODEL_IMPORT_CONTRACTS=ON` でビルドして行う。

## 検証結果 (2026-12-22、Windows、vcvars + Ninja + clang-cl、Debug、契約観測ビルド)

- ビルド: `pictor`、`unit_sfnt_collection_test`、`pixel_text_test` が成功。
- テスト: `unit_sfnt_collection_test` と `pixel_text_test` が成功 (この変更が足した・触った文字のテストのみ実行)。
- Augur 集計: C-3 は 26 回・C-4 は 8 回観測され、違反 0。既存の C-1・C-2 (モデル読み込み) は今回の実行範囲外のため未観測。
- 実機フォントの確認 (1 回限り、テストには含めない): `YuGothM.ttc`、`meiryo.ttc`、`msgothic.ttc`、`BIZ-UDGothicR.ttc` で「A」「語」「あ」の輪郭を取り出し、128×128 の画素に描けた (全 12 字で輪郭と被覆画素あり)。
- Praesidium は今回流していない。
