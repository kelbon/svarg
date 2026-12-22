// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 kelbon (github.com/kelbon)

#pragma once

#include <algorithm>
#include <format>
#include <print>
#include <set>
#include <span>

#include "svarg/errors.hpp"
#include "svarg/frontend/openapi/openapi.hpp"
#include "svarg/backend/cxx/render.hpp"
#include "svarg/utils/clang_format_dir.hpp"
#include "svarg/utils/media_types.hpp"
#include "svarg/utils/yamljson.hpp"

// опции из командной строки (svarg/cli/*.def) -> опции генератора. Общие для svarg, svarg-ir и svarg-ir-cxx,
// чтобы одинаковые опции везде значили одно и то же

namespace svarg {

// опции из openapi_options.def
template <typename CliOpts>
[[nodiscard]] openapi_options make_openapi_options(const CliOpts& cliopts) {
  openapi_options options;
  for (const std::string& inc : cliopts.include_dirs.args) {
    if (!fs::is_directory(inc))
      throw validate_error("include directory `{}` does not exists", inc);
    options.include_dirs.push_back(inc);
  }
  using allow_remove_e = decltype(cliopts.allow_remove);
  switch (cliopts.allow_remove) {
    case allow_remove_e::noone:
      options.ir_opts.allow_rm_unused = ir::remove_category_e::noone;
      break;
    case allow_remove_e::only_inline_schemas:
      options.ir_opts.allow_rm_unused = ir::remove_category_e::only_inline_schemas;
      break;
    case allow_remove_e::simple:
      options.ir_opts.allow_rm_unused = ir::remove_category_e::simple;
      break;
    case allow_remove_e::any:
      options.ir_opts.allow_rm_unused = ir::remove_category_e::any;
      break;
  }
  options.resolve_url_refs = cliopts.allow_network_refs;
  options.ref_max_depth = cliopts.references_max_recursion_depth;
  return options;
}

// опции из cxx_render_options.def и dry-run
template <typename CliOpts>
[[nodiscard]] cxx::render_options make_render_options(const CliOpts& cliopts) {
  cxx::render_options options;
  options.dry_run = cliopts.dry_run;
  options.simple_cxx_identifiers = cliopts.simple_identifiers;
  options.file_prefix = cliopts.file_prefix;
  options.task_context = cliopts.task_context;
  options.unsetted_additional_properties = cliopts.unsetted_additional_properties;
  if (cliopts.sources_per_spec < 1)
    throw validate_error("--sources-per-spec must be at least 1");
  options.sources_per_spec = cliopts.sources_per_spec;
  for (const std::string& ct : cliopts.stream_content_types.args) {
    std::string mt(without_media_type_parameters(monomorph_media_type(ct)));
    if (!std::ranges::contains(options.stream_content_types, mt))
      options.stream_content_types.push_back(std::move(mt));
  }
  for (const std::string& f : cliopts.add_formats.args) {
    auto [key, type] = cxx::parse_format_option(f);
    options.formats.insert_or_assign(std::move(key), std::move(type));
  }
  return options;
}

// dry run - пишет список сгенерированных файлов в `out`/generated_files.txt, иначе форматирует их
inline void finish_generation(const fs::path& out, std::span<const fs::path> generated, bool dry_run) {
  if (dry_run) {
    std::string filelist;
    for (const fs::path& p : generated) {
      filelist += fs::relative(p, out).generic_string();
      filelist += '\n';
    }
    fs::create_directories(out);
    write_into(out / "generated_files.txt", filelist);
    return;
  }
  clang_format_dir(out);
}

// путь в синтаксисе Makefile (депфайл): пробел, # и $ экранируются
[[nodiscard]] inline std::string depfile_escape(const fs::path& p) {
  std::string res;
  for (char c : p.generic_string()) {
    if (c == ' ' || c == '#')
      res += '\\';
    else if (c == '$')
      res += '$';
    res += c;
  }
  return res;
}

// депфайл: каждая из `targets` зависит от всех `deps`
inline void write_depfile(const fs::path& depfile, std::span<const fs::path> targets,
                          const std::set<fs::path>& deps) {
  std::string t;
  for (const fs::path& p : targets) {
    if (!t.empty())
      t += ' ';
    t += depfile_escape(fs::absolute(p).lexically_normal());
  }
  std::string d;
  for (const fs::path& p : deps)
    d += std::format(" \\\n  {}", depfile_escape(p));
  write_into(depfile, std::format("{}:{}\n", t, d));
}

// сгенерированные .cpp - цели депфайла (их знает сборка)
// Порядок должен совпадать с svarg_generate_cxx для ninja
// (она сверяет первую цель депфайла с первым выходом команды)
[[nodiscard]] inline std::vector<fs::path> generated_sources(std::span<const fs::path> generated) {
  std::vector<fs::path> res;
  std::ranges::copy_if(generated, std::back_inserter(res),
                       [](const fs::path& p) { return p.extension() == ".cpp"; });
  return res;
}

}  // namespace svarg
