// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 kelbon (github.com/kelbon)

#pragma once

#include <boost/json/value.hpp>

#include "svarg/errors.hpp"
#include "svarg/backend/cxx/support/validate_base.hpp"
#include "svarg/backend/cxx/support/constraints.hpp"

namespace svarg::cxx {

namespace noexport {

template <typename RequiredSchema>
error_code do_validate_schema(const boost::json::value& json) {
  static_assert(!has_recursive_requirements<RequiredSchema>());
  RequiredSchema schema;
  return try_from_json(json, schema);
}

}  // namespace noexport

template <typename T>
[[nodiscard]] error_code validate_required_schemas(const boost::json::value& json) {
  static_assert(!has_recursive_requirements<T>());  // избегаем бесконечной рекурсии
  return []<typename... Schemas>(const boost::json::value& j, metel::typelist<Schemas...>) {
    error_code ec;
    (void)(!(ec = noexport::do_validate_schema<Schemas>(j)).failed() && ...);
    return ec;
  }(json, required_schemas_t<T>{});
}

// minimum, pattern и тд
template <typename T>
[[nodiscard]] error_code validate_constraints(const T& value) {
  if constexpr (has_constraints<T>)
    return check_constraints(value);
  else
    return {};
}

template <typename T>
[[nodiscard]] error_code validate_parsed_schema(const boost::json::value& json, const T& value) {
  if (error_code ec = validate_required_schemas<T>(json))
    return ec;
  return validate_constraints(value);
}

}  // namespace svarg::cxx
