#pragma once

#ifdef PICTOR_OBSERVE_MODEL_IMPORT_CONTRACTS
#include "../../../.build/augur-model-import-runtime.hpp"
#else
#include <string_view>

// The injector leaves the contract markers in the sources so its report can
// match observations to the code. In production, execute only the loader body.
namespace augur {
struct ContractSpec {
    std::string_view contract_id;
    std::string_view marker;
    std::string_view location;
};

template <class Post>
constexpr Post post_only(Post predicate) {
    return predicate;
}

template <class Post, class Body, class... Args>
decltype(auto) invoke_observed(const ContractSpec&, const Post&, Body&& body, Args&...) {
    return body();
}
} // namespace augur
#endif
