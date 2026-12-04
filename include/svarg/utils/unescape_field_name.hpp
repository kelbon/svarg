// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 kelbon (github.com/kelbon)

#pragma once

#include "svarg/utils/svarg_assert.hpp"

#include <string_view>
#include <strswitch/strswitch.hpp>

namespace svarg {

[[nodiscard]] constexpr bool is_keyfield(std::string_view name) {
  return name.starts_with("_keyfield");
}
// принимает имя поля из C++ структуры и возвращает то, которое было в спеке и должно быть в json
//
constexpr std::string_view unescape_field_name(std::string_view name) {
  name = ss::string_switch<std::string_view>(name)
             .case_("default_", "default")
             .case_("namespace_", "namespace")
             .case_("enum_", "enum")
             .case_("delete_", "delete")
             .case_("ref_", "$ref")
             .case_("const_", "const")
             .case_("not_", "not")
             .case_("if_", "if")
             .case_("else_", "else")
             .or_default(name);
  // чтобы не забыть _responses в responses_object и подобные вещи.
  // По сути ключевые слова которые нужно специальным образом обработать
  SVARG_ASSERT(!(name.starts_with('_') && !is_keyfield(name) && "special field not handled correctly"));
  SVARG_ASSERT(!name.ends_with('_') && "may be i forget some field");
  return name;
}

}  // namespace svarg
