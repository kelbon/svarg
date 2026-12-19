// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 kelbon (github.com/kelbon)

#pragma once

#include <algorithm>
#include <string_view>

#include "svarg/common_types.hpp"

namespace svarg {

// string_map<ir::http_auth>, ключ - имя security схемы. Выставляется для операции с типом авторизации http
constexpr inline std::string_view x_svarg_http_auth = "x-svarg-http-auth";
// oauth_flows_object. Выставляется для операции с типом авторизации oauth2
constexpr inline std::string_view x_auth_flows = "x-authFlows";

// oauth и openid разделены, чтобы не мета ключи не конфликтовали, если установлены оба. Если один тип
// установлен дважды, то... Сами виноваты

// vector<string>. Выставляется для операции с типом авторизации "oauth2"
constexpr inline std::string_view x_auth_scopes_oauth2 = "x-authScopesOauth2";
// vector<string>. Выставляется для операции с типом авторизации "openIdConnect"
constexpr inline std::string_view x_auth_scopes_openIdConnect = "x-authScopesOpenIdConnect";
// string. Выставляется для операции с типом авторизации "openIdConnect"
constexpr inline std::string_view x_openid_connect_url = "x-openIdConnectUrl";

// добавляет нормальное имя инлайн структуре вместо сгенерированного. Значение строка
// игнорируется у именованных структур
constexpr inline std::string_view x_name_hint = "x-name-hint";

// передаётся из поля format схемы в meta IR схемы. Значение строка
constexpr inline std::string_view x_format_hint = "x-format-hint";

// документация из спеки, не влияет на типы. Значение строка
constexpr inline std::string_view x_title = "x-title";
constexpr inline std::string_view x_description = "x-description";
constexpr inline std::string_view x_summary = "x-summary";

// meta объекта: имена свойств, которые в спеке required, но nullable. svarg считает null отсутствием поля,
// поэтому такое поле необязательное, но отсутствующее сериализуется как null - так этого требует спека.
// Значение массив строк
constexpr inline std::string_view x_null_when_absent = "x-null-when-absent";

// meta параметра операции, только если указаны явно: как массив/объект записывается в строку (OpenAPI
// style, explode, allowReserved)
constexpr inline std::string_view x_param_style = "x-style";                   // string
constexpr inline std::string_view x_param_explode = "x-explode";               // bool
constexpr inline std::string_view x_param_allow_reserved = "x-allowReserved";  // bool

[[nodiscard]] inline bool has_user_meta(const meta_t& meta) noexcept {
  return std::ranges::any_of(meta, [](const auto& kv) {
    return kv.first != x_title && kv.first != x_description && kv.first != x_summary;
  });
}

}  // namespace svarg
