// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 kelbon (github.com/kelbon)

#include "svarg/frontend/parameter_location.hpp"

namespace svarg {

std::string_view e2str(parameter_location l) noexcept {
  switch (l) {
    case parameter_location::path:
      return "path";
    case parameter_location::query:
      return "query";
    case parameter_location::header:
      return "header";
    case parameter_location::cookie:
      return "cookie";
  }
  metel::unreachable();
}

bool efromstr(std::string_view s, parameter_location& out) {
  using enum parameter_location;
  std::optional loc = ss::string_switch<parameter_location>(s)
                          .case_("query", query)
                          .case_("header", header)
                          .case_("path", path)
                          .case_("cookie", cookie)
                          .or_nullopt();
  if (!loc)
    return false;
  out = *loc;
  return true;
}

}  // namespace svarg
