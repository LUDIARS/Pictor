#pragma once

#include <cstddef>
#include <cstdint>

// ============================================================
// パーサ DoS ハードニング上限
//
// 信頼できない入力 (FBX / BVH / 手書き JSON / フォント等) を処理する
// 全パーサが共有する「絶対上限」。 ファイル由来のカウント / 深さ /
// 出力量を無条件に信用しないための一括の防御パラメータ。
//
// 参照: review/2026-06-11/REVIEW_VULNERABILITY.md (V-4〜V-9)
// ============================================================

namespace pictor::parse_limits {

// 再帰下降パーサのネスト深度上限。 これを超えたらスタックオーバーフロー前に
// 失敗させる (FBX ノード木 / 手書き JSON の skip_value 相互再帰など)。
inline constexpr int kMaxNestingDepth = 256;

// 自前 inflate / 圧縮配列の展開が生成してよい出力バイト数の絶対上限 (256 MiB)。
// zip bomb (小さな入力 → 巨大出力) によるメモリ枯渇を抑止する。
inline constexpr std::size_t kMaxInflateBytes = std::size_t{256} << 20;

// cmap など「コードポイント範囲 → グリフ」展開の総挿入数上限 (全 Unicode 範囲)。
// 巨大レンジ (最大 ~40 億) の全展開による CPU / メモリ枯渇を抑止する。
inline constexpr std::uint32_t kMaxCodepointExpansion = 0x110000u;

// ---- ファイル丸ごと読みの上限 (pictor/core/bounded_file.h) ----
// 上限を超えるファイルは確保の前に断る。 値の根拠は
// spec/plan/2026-11-11-lorica-adoption.md §6。

// モデル・モーション (FBX / BVH)。 ゲームの 1 アセットとして十分大きい値。
inline constexpr std::size_t kMaxModelFileBytes = std::size_t{512} << 20;
// フォント (TTF / OTF / TTC)。 CJK の Super OTC (~120 MiB) も入る値。
inline constexpr std::size_t kMaxFontFileBytes = std::size_t{256} << 20;
// ベクタアニメーション (Rive / Lottie)。
inline constexpr std::size_t kMaxVectorAnimationFileBytes = std::size_t{64} << 20;
// 設定・プロファイル JSON。 Visus JSON の上限 (visus_json::kMaxInputBytes) と同じ 16 MiB。
inline constexpr std::size_t kMaxConfigFileBytes = std::size_t{16} << 20;
// GI ベイク結果 (GIBakeSystem::save の出力)。
inline constexpr std::size_t kMaxBakeFileBytes = std::size_t{512} << 20;

// ---- FBX 1 文書の累計予算 (FBXParseLimits の既定値) ----
// 確保してよい累計バイト: ノード・プロパティの構造体 + 文字列 + 展開後の配列。
// 1 バイトのプロパティ型コードが ~170 バイトの FBXProperty になる増幅と、
// 256 MiB 以下の配列を多数並べた zip bomb を、 合計で止める。
inline constexpr std::size_t kMaxFbxDocumentBytes = std::size_t{2} << 30;
// ノード + プロパティの数。
inline constexpr std::size_t kMaxFbxElements = std::size_t{8} << 20;

// ---- 静的モデルの import (OBJ / MTL / glTF / GLB、 src/data/model_import) ----
// 1 回の import (ModelImporter::import_file / import_cell) の上限。 値の根拠は
// spec/plan/2026-11-11-lorica-adoption.md §7。

// 読む全ファイル (本体 + .bin + MTL + セルの画像) と data URI の展開の合計バイト。
// main (1f73de5) の model_import が決めていた値 (128 MiB) をそのまま移した。
inline constexpr std::size_t kMaxModelImportBytes = std::size_t{128} << 20;
// 開くファイルの数 (本体を含む)。 glTF の exporter は .bin を 1 つ書くのが普通で、
// セルのテクスチャも数十〜数百枚。 小さなファイルを何万回も開かせる入力を止める。
inline constexpr std::size_t kMaxModelImportFiles = 4096;
// 結果の部品名 (ImportedModelPart::name) の合計バイト。 部品名はメッシュ名・
// オブジェクト名 (各 4096 バイトまで) の写しなので、 同じ長い名前を 16384 部品へ
// 写させると小さな入力から 64〜128 MiB になる。 JSON の入力上限と同じ 16 MiB。
inline constexpr std::size_t kMaxModelImportNameBytes = std::size_t{16} << 20;
// glTF の buffers の数。 buffer は参照されなくても全部読む (外部ファイルまたは
// data URI) ので、 開くファイルの数と同じ値で数を切る。
inline constexpr std::size_t kMaxGltfBuffers = kMaxModelImportFiles;

} // namespace pictor::parse_limits
