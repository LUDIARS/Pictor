#pragma once

// Visus 用の最小 JSON パーサ / エミッタ (内部ヘッダ、 公開 API ではない)。
// 外部依存なし。 material_serializer / pipeline_profile_serializer と同じ
// 手書きパーサ方針。 ネスト深度は parse_limits::kMaxNestingDepth で打ち切る
// (DoS ガード、 review/2026-06-11 V-8)。

#include "pictor/visus/visus_metadata.h"

#include <string>
#include <string_view>

namespace pictor::visus_json {

inline constexpr size_t kMaxInputBytes = size_t{16} << 20;

/// JSON テキスト → VisusValue。 構文エラー / 深すぎるネスト / 過大入力は
/// false で `error` (non-null) に短い理由。 末尾の余分なトークンもエラー。
enum class ValueBudget { Metadata, CellPackage };
bool parse(std::string_view text, VisusValue& out, std::string* error = nullptr,
           ValueBudget budget = ValueBudget::Metadata);

/// VisusValue → pretty-printed JSON (2 スペースインデント、 末尾改行あり)。
std::string emit(const VisusValue& value);

/// `path` の通常ファイルを kMaxInputBytes 上限で `text` へ読む。
/// symlink / 非通常ファイル / NUL 入りパスは拒否する。 失敗時は false で
/// `error` (non-null) に短い理由。 catalog / migrate の読込プロローグを
/// 一本化したもの — セキュリティ関連の修正はここ 1 箇所に入れる。
bool read_bounded_file(const std::string& path, std::string& text,
                       std::string* error = nullptr);

} // namespace pictor::visus_json
