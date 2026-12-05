// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 kelbon (github.com/kelbon)

#pragma once

#include "svarg/utils/yamljson.hpp"  // IWYU pragma: keep

namespace svarg {

// запускает clang-format на всех файлах директории рекурсивно
// если их расширение похоже на C или C++ файлы
// если clang-format нет или директория не существует, не делает ничего
// при ошибке печатает вывод clang-format
void clang_format_dir(const fs::path& dir);

}  // namespace svarg
