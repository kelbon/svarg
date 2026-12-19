// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 kelbon (github.com/kelbon)

#pragma once

#include <algorithm>
#include <ranges>

namespace svarg {

inline void remove_duplicates(auto& x) {
  std::ranges::stable_sort(x);
  auto [b, e] = std::ranges::unique(x);
  x.erase(b, e);
}

inline void remove_duplicates_keep_order(auto& x) {
  auto end = x.begin();
  for (auto it = x.begin(); it != x.end(); ++it) {
    if (std::find(x.begin(), end, *it) != end)
      continue;
    if (end != it)
      *end = std::move(*it);
    ++end;
  }
  x.erase(end, x.end());
}

template <typename R>
void append_range(auto& to, R&& rng) {
#if __cpp_lib_containers_ranges >= 202202L
  to.append_range(std::forward<R>(rng));
#else
  // no move iterators etc
  to.insert(to.end(), rng.begin(), rng.end());
#endif
}

}  // namespace svarg
