// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 kelbon (github.com/kelbon)

#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "svarg/backend/cxx/support/http_base.hpp"
#include "svarg/backend/cxx/support/route_trie.hpp"

namespace svarg::cxx {

struct router {
  using id_t = route_trie::id_t;

 private:
  static constexpr size_t methods_count = size_t(hidi::http_method_e::UNKNOWN) + 1;

  struct before_entry {
    std::string pattern;
    id_t id;
  };

  std::array<std::unordered_map<std::string, id_t, str_hash, str_equal_to>, methods_count> literal_paths;
  std::array<std::vector<before_entry>, methods_count> before;
  std::array<route_trie, methods_count> templates;

 public:
  // путь без шаблонов или с параметрами на весь сегмент ("/items/{id}/data"). Тот же метод и та же форма
  // пути уже есть или смешанный сегмент (такие - через add_before) - исключение
  void add_route(hidi::http_method_e, std::string_view pattern, id_t);
  // ничего не делает, если такого маршрута нет
  void remove_route(hidi::http_method_e, std::string_view pattern);

  // в конец списка "ДО" метода. Любой шаблон, в том числе со смешанными сегментами. Тот же шаблон уже есть
  // или он невалиден - исключение
  void add_before(hidi::http_method_e, std::string_view pattern, id_t);
  // ничего не делает, если такого шаблона нет
  void remove_before(hidi::http_method_e, std::string_view pattern);

  // `path` - путь запроса без query, не декодированный
  [[nodiscard]] std::optional<id_t> find(hidi::http_method_e, std::string_view path) const;
};

}  // namespace svarg::cxx
