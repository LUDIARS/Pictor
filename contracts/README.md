# Pictor の契約の書き方

書式の正本は AIFormat の `FORMAT_CONTRACT.md`、何を契約にするかの規約は `cpp/RULE_CODE_CPP.md` §C5.9 である。
ここには Pictor だけの決まりを書く。メモリの運用は [`memory.architecture.json`](../memory.architecture.json) が正本で、
契約はその宣言に合わせる。

## ファイル

- `contracts/<対象>_cnt.hpp` に置き、名前空間は `pictor::contract` とする。先頭に `// Domain: <spec/domains の名前>` を書く。
- 製品のソース、公開ヘッダ (`include/pictor/`) から include しない。使うのは試験と Augur だけ。
- 契約のために、Lorica を Pictor の公開の依存にしない。**試験のビルドで Lorica を参照する設定は、まだ無い。**
  最初の契約を足す PR で、試験だけに閉じて入れる。
- `memory-management` ではない領域の契約は、その領域のドメインの `membership` に足す。

## 最初に書く契約

宣言した領域のうち、間違えたときの被害が大きい入口から書く。まだ 1 件もない。

| 領域 | 関数 | 約束すること |
|---|---|---|
| `frame-scratch` | `FrameAllocator::allocate` | 並びは 2 の累乗。結果は null か、並びを守った場所。入りきらなければ null |
| `gpu-meshes-and-ssbos` | `GpuMemoryAllocator::free` | 返す区画は、確保中のもの。2 度返さない |
| `decals` | `DecalSystem::remove` | 消した番号は、以後ずっと「居ない」。番号に世代を足してから書く |
| `gfx-resources` | `HandleAllocator::release` | 返した後、その番号は生きていない |
| `scene-objects` | `SceneRegistry::unregister_object` | 消した `ObjectId` は見つからない |

## 例

2026-12-31 に、本物の関数へ重ねて動かした例 (clang 18 と GCC、C++20)。

```cpp
// Domain: memory-management
#pragma once
#include "pictor/memory/frame_allocator.h"
#include "rhi/common/handle_allocator.h"
#include <lorica/contract_overlay.hpp>

#include <bit>
#include <cstdint>
#include <utility>

namespace pictor::contract {

// values: size=derived, alignment=derived
inline constexpr auto frame_allocator_allocate = [](auto on) {
    return std::move(on)
        .pre([](const FrameAllocator&, size_t, size_t alignment) { return std::has_single_bit(alignment); }, "alignment は 2 の累乗")
        .post([](void* r, const FrameAllocator& self, size_t size, size_t) { return r == nullptr || size <= self.capacity(); }, "入りきらない大きさには null を返す")
        .post([](void* r, const FrameAllocator&, size_t, size_t alignment) { return std::uintptr_t(r) % alignment == 0; }, "場所は alignment にそろう");
};

// values: bits=derived (消えた番号も来る)
inline constexpr auto handle_allocator_release = [](auto on) {
    return std::move(on)
        .post([](bool, const rhi::HandleAllocator& self, uint32_t bits) { return !self.is_alive(bits); }, "返した後、その番号は生きていない");
};

} // namespace pictor::contract
```

この契約を `allocate(SIZE_MAX - 8, 16)` に重ねると、64 バイト確保した後では違反になる。計算があふれ、null ではなく
場所が返るため (`memory.architecture.json` の `frame-scratch` の `gaps`)。

試験では、本物の関数に重ねる。同じ名前の関数とぶつかるので、`using namespace pictor::contract` は書かない。

```cpp
const auto allocate = pictor::contract::frame_allocator_allocate(LORICA_CONTRACT(&pictor::FrameAllocator::allocate));
pictor::FrameAllocator frame(4096);
EXPECT_TRUE(allocate.test(frame, size_t{64}, size_t{16}));
EXPECT_EQ(allocate.test(frame, size_t{8}, size_t{3}).status, lorica::contracts::test_status::precondition_failed);
```

## 今ある契約

`augur.contracts.json` に登録した C-1 から C-4 (`*.contract.hpp`) は、前の形のまま動いている。
Augur が新しい形を読めるようになってから移す。それまで、同じ条件を両方に書かない。
