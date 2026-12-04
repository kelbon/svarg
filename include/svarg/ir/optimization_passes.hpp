// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 kelbon (github.com/kelbon)

#pragma once

#include "svarg/ir/options.hpp"

namespace svarg::ir {

[[nodiscard]] ir_object optimization_pipeline(ir_object, const ir_options&);

struct pass_result {
  ir_object ir;
  // количество срабатываний
  size_t count = 0;
};

// заменяет все тривиальные схемы (с фундаментальными типами) на
// фундаментальные ссылки, упрощая IR
[[nodiscard]] pass_result pass_rm_trivial_schemas(ir_object, const ir_options&);

// убирает все схемы, которые не используются в операциях/вебхуках и других схемах
// (кроме тех что в exceptions)
// применяется не всегда (так как иногда такие схемы нужно оставить для использования кодом)
[[nodiscard]] pass_result pass_rm_unused_schemas(ir_object, const ir_options&);

// преобразует anyOf<a, anyOf<b, c>, d> в anyOf<a, b, c, d>
// и аналогично для allOf, oneOf и заодно not<not<X>> -> X
// также убирает дубликаты в их списках и преобразует anyOf<X> => X
// и аналогично для allOf, oneOf
[[nodiscard]] pass_result pass_combinators_flatten(ir_object, const ir_options&);

// удаляет требования, которые ничего не добавляют (не удаляет сами схемы требований, если они стали
// неиспользуемымми), и заменяет схему any с единственным требованием на это требование
// (any + required: [not X] -> not X)
[[nodiscard]] pass_result pass_rm_useless_requirements(ir_object, const ir_options&);

// anyOf: [enum строк, string] -> открытый enum строк (enum_schema::open): известные значения, но допустима
// любая строка. Так в спеках описываются расширяемые перечисления (NFType в 3GPP)
[[nodiscard]] pass_result pass_open_enums(ir_object, const ir_options&);

// выносит из allOf в требования схемы члены, которые не влияют на представление: схема без типа (any, в том
// числе с требованиями: not, ограничения) и объект, который только требует наличия полей (все поля и
// additionalProperties - any, как {required: [a]}). allOf[X, not A] -> allOf[X] с требованием not A,
// остальное (allOf<X> -> X, слияние объектов) делают другие проходы. Если в allOf не остаётся других членов,
// он не меняется
[[nodiscard]] pass_result pass_allof_extract_requirements(ir_object, const ir_options&);

// преобразует allOf из только фундаментальных типов в какой-то из них
// allOf'ы с объектами объединяет в один объект, эмулируя "наследование"
// также заодно убирает невозможные allof типа allof<int, string>
[[nodiscard]] pass_result pass_transform_allofs(ir_object, const ir_options&);

// схемы без имени с одинаковым содержимым (тип, требования, meta) заменяются одной (первой в порядке
// ir.schemas), остальные удаляются. Например, одинаковые инлайн массивы строк с minItems: 1 в разных полях
// становятся одним типом. Не применяется, если удалять схемы нельзя (remove_category_e::noone)
[[nodiscard]] pass_result pass_merge_equal_schemas(ir_object, const ir_options&);

}  // namespace svarg::ir
