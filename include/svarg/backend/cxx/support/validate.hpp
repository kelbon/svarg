// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 kelbon (github.com/kelbon)

#pragma once

#include <boost/json/value.hpp>

#include "svarg/errors.hpp"
#include "svarg/backend/cxx/support/validate_base.hpp"
#include "svarg/backend/cxx/support/constraints.hpp"

namespace svarg::cxx_support {

// значение должно подходить и под схему-требование: она разбирается из того же JSON
template <typename RequiredSchema>
error_code validate_schema(const boost::json::value& json) {
  static_assert(!has_recursive_requirements<RequiredSchema>());
  RequiredSchema schema;
  return try_from_json(json, schema);
}

template <typename T>
error_code validate_required_schemas(const boost::json::value& json, const T& result) {
  static_assert(!has_recursive_requirements<T>());  //  избегаем бесконечной рекурсии

  error_code ec;

  auto validate_one = [&]<typename S>(metel::typelist<S>) {
    ec = validate_schema<S>(json);
    return !ec.failed();
  };
  auto do_validate = [&]<typename... Schemas>(metel::typelist<Schemas...>) {
    (void)(validate_one(metel::typelist<Schemas>{}) && ...);
  };
  do_validate(required_schemas_t<T>{});
  if constexpr (has_constraints<T>) {
    if (!ec)
      ec = check_constraints(result);
  }
  return ec;
}

}  // namespace svarg::cxx_support
