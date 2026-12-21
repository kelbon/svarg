// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 kelbon (github.com/kelbon)

#pragma once

#include <algorithm>
#include <cassert>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include <boost/json/parse.hpp>
#include <boost/json/serialize.hpp>

#include "svarg/errors.hpp"
#include "svarg/utils/from_chars.hpp"
#include "svarg/backend/cxx/support/concepts.hpp"
#include "svarg/backend/cxx/support/validate.hpp"
#include "svarg/backend/cxx/support/to_json_value.hpp"

namespace svarg::cxx {

// используется для параметров path/query/header/cookie, полей form, text/plain, частей multipart
// если специализации нет, используется to/from json
template <typename T>
struct to_text_value {
  using svarg_not_specialized = int;

  // std::string operator()(const T& v) const;
};

template <typename T>
struct from_text_value {
  using svarg_not_specialized = int;

  // error_code operator()(std::string_view str, T& out) const;
};

template <typename T>
constexpr bool has_to_text_value =
    !requires { typename to_text_value<std::remove_cvref_t<T>>::svarg_not_specialized; };

template <typename T>
constexpr bool has_from_text_value =
    !requires { typename from_text_value<std::remove_cvref_t<T>>::svarg_not_specialized; };

template <typename V>
const V& deoptional(const V& v) {
  return v;
}
template <typename T>
const T& deoptional(const std::optional<T>& v) {
  assert(v.has_value());
  return *v;
}
template <typename T>
const T& deoptional(const metel::box<T>& v) {
  assert(v.has_value());
  return *v;
}

namespace noexport {

template <typename T>
[[nodiscard]] error_code validate_nonbody(const T& v) {
  if constexpr (required_schemas_t<T>::size != 0) {
    if (error_code ec = validate_required_schemas<T>(to_json(get_special_field(v))))
      return ec;
  }
  return validate_constraints(v);
}

}  // namespace noexport

template <typename T>
[[nodiscard]] error_code from_text(std::string_view str, T& out) {
  if constexpr (has_from_text_value<T>) {
    return from_text_value<std::remove_cvref_t<T>>{}(str, out);
  } else {
    std::error_code jec;
    boost::json::value v = boost::json::parse(str, jec);
    if (jec)
      return parse_error("cannot parse `{}` as JSON: {}", str, jec.message());
    return try_from_json(v, out);
  }
}

template <typename T>
[[nodiscard]] std::string to_text(const T& value) {
  if constexpr (has_to_text_value<T>)
    return to_text_value<std::remove_cvref_t<T>>{}(value);
  else
    return boost::json::serialize(to_json(value));
}

template <>
struct to_text_value<std::string> {
  std::string operator()(const std::string& value) const {
    return value;
  }
};
template <>
struct from_text_value<std::string> {
  error_code operator()(std::string_view str, std::string& out) const {
    out = str;
    return {};
  }
};

template <>
struct to_text_value<bool> {
  std::string operator()(bool value) const {
    return value ? "true" : "false";
  }
};
template <>
struct from_text_value<bool> {
  error_code operator()(std::string_view str, bool& out) const {
    if (str == "true")
      out = true;
    else if (str == "false")
      out = false;
    else
      return parse_error("cannot parse boolean from `{}`", str);
    return {};
  }
};

template <typename T>
  requires(std::is_integral_v<T> || std::is_floating_point_v<T>)
struct to_text_value<T> {
  std::string operator()(const T& value) const {
    return std::format("{}", value);
  }
};
template <typename T>
  requires(std::is_integral_v<T> || std::is_floating_point_v<T>)
struct from_text_value<T> {
  error_code operator()(std::string_view str, T& out) const {
    if (!try_from_chars(str, out))
      return parse_error("cannot parse `{}` from `{}`", type_name<T>(), str);
    return {};
  }
};

template <>
struct to_text_value<number> {
  std::string operator()(const number& value) const {
    return std::visit([](auto x) { return std::format("{}", x); }, value.data);
  }
};
template <>
struct from_text_value<number> {
  error_code operator()(std::string_view str, number& out) const {
    int64_t i;
    uint64_t u;
    double d;
    if (try_from_chars(str, i))
      out = i;
    else if (try_from_chars(str, u))
      out = u;
    else if (try_from_chars(str, d))
      out = d;
    else
      return parse_error("cannot parse number from `{}`", str);
    return {};
  }
};

template <>
struct to_text_value<null> {
  std::string operator()(const null&) const {
    return "null";
  }
};
template <>
struct from_text_value<null> {
  error_code operator()(std::string_view str, null&) const {
    if (str != "null")
      return parse_error("expected null, got `{}`", str);
    return {};
  }
};

// to_text_value для optional/box не существует, т.к. в тексте непонятно что делать с пустым
template <typename T>
struct from_text_value<std::optional<T>> {
  error_code operator()(std::string_view str, std::optional<T>& out) const {
    return from_text(str, out.emplace());
  }
};
template <typename T>
struct from_text_value<metel::box<T>> {
  error_code operator()(std::string_view str, metel::box<T>& out) const {
    return from_text(str, out.emplace());
  }
};

template <a_string_enum T>
struct to_text_value<T> {
  std::string operator()(const T& value) const {
    return std::string(T::values[std::to_underlying(get_special_field(value))]);
  }
};
template <a_string_enum T>
struct from_text_value<T> {
  error_code operator()(std::string_view str, T& out) const {
    auto it = std::ranges::find(T::values, str);
    if (it == T::values.end())
      return validate_error("string `{}` cannot be value of enum {}", str, type_name<T>());
    // порядок значений енама совпадает с порядком в массиве
    get_special_field(out) = typename T::svarg_values_e(std::distance(T::values.begin(), it));
    return {};
  }
};

template <an_open_string_enum T>
struct to_text_value<T> {
  std::string operator()(const T& value) const {
    return value.value;
  }
};
template <an_open_string_enum T>
struct from_text_value<T> {
  error_code operator()(std::string_view str, T& out) const {
    out.value = str;
    return {};
  }
};

template <an_enum T>
struct to_text_value<T> {
  std::string operator()(const T& value) const {
    return to_text(get_special_field(value));
  }
};
template <an_enum T>
struct from_text_value<T> {
  error_code operator()(std::string_view str, T& out) const {
    std::decay_t<decltype(get_special_field(out))> v;
    error_code ec = from_text(str, v);
    if (ec)
      return ec;
    if (!std::ranges::contains(T::values, v))
      return validate_error("`{}` cannot represent enum {}", str, type_name<T>());
    get_special_field(out) = std::move(v);
    return {};
  }
};

template <an_fundamental T>
struct to_text_value<T> {
  std::string operator()(const T& value) const {
    assert(!noexport::validate_nonbody(value).failed());
    return to_text(get_special_field(value));
  }
};
template <an_fundamental T>
struct from_text_value<T> {
  error_code operator()(std::string_view str, T& out) const {
    error_code ec = from_text(str, get_special_field(out));
    if (ec)
      return ec;
    return noexport::validate_nonbody(out);
  }
};

}  // namespace svarg::cxx
