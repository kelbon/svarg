// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 kelbon (github.com/kelbon)

#include <filesystem>

#include "svarg/frontend/openapi/generate_ir.hpp"
#define CLINOK_NAMESPACE_NAME svarg_cli
#define program_options_file <svarg/cli/cxx_driver_options.def>
#include <clinok/cli_interface.hpp>

#include "svarg/ir/optimization_passes.hpp"
#include "svarg/utils/media_types.hpp"
#include "svarg/utils/clang_format_dir.hpp"
#include "svarg/utils/svarg_assert.hpp"

#include <svarg/ir/ir_object.hpp>
#include <svarg/backend/cxx/render.hpp>

#include <print>

using namespace svarg;
[[nodiscard]] static bool is_ws(char c) {
  return c == ' ' || c == '\n';
}

[[nodiscard]] static std::string monomorph_mask(std::string_view s) {
  while (!s.empty() && is_ws(s.front()))
    s.remove_prefix(1);
  while (!s.empty() && is_ws(s.back()))
    s.remove_suffix(1);
  std::string res(s);
  for (char& c : res)
    if (c == '\\')
      c = '/';
  return res;
}

[[nodiscard]] static bool is_mask(std::string_view s) {
  return monomorph_mask(s).ends_with("/*");
}

// `p` - относительно specs_dir
[[nodiscard]] static bool match_mask(const std::filesystem::path& p, std::string_view mask) {
  SVARG_ASSERT(is_mask(mask));
  std::string m = monomorph_mask(mask);
  m.pop_back();  // убираем *, "/" остаётся: admin/* не подходит для administrator/x.yaml
  return p.generic_string().starts_with(m);
}

// возвращает set для одинакового порядка генерации. Все пути относительно specs_dir
static std::set<fs::path> collect_input_files(fs::path specs_dir,
                                              std::span<const std::string_view> spec_paths) {
  if (!fs::exists(specs_dir) || !fs::is_directory(specs_dir))
    throw validate_error("spec directory `{}` does not exists", specs_dir.generic_string());
  std::set<fs::path> not_masks;
  for (std::string_view spec : spec_paths) {
    if (!is_mask(spec))
      not_masks.insert(spec);
  }
  std::set<std::string> masks;
  for (std::string_view spec : spec_paths) {
    if (is_mask(spec))
      masks.insert(monomorph_mask(spec));
  }

  std::set<fs::path> inputs;
  for (fs::path p : not_masks) {
    if (!p.is_absolute())
      p = specs_dir / p;
    if (!fs::exists(p))
      throw validate_error("spec file `{}` not found", p.generic_string());
    inputs.insert(fs::relative(p, specs_dir));
  }

  for (auto&& entry : fs::recursive_directory_iterator(specs_dir)) {
    if (entry.is_regular_file()) {
      bool match_any_mask = [&] {
        for (auto& m : masks)
          if (match_mask(fs::relative(entry.path(), specs_dir), m))
            return true;
        return false;
      }();
      if (match_any_mask)
        inputs.insert(fs::relative(entry.path(), specs_dir));
    }
  }

  return inputs;
}

// путь в синтаксисе Makefile (депфайл): пробел, # и $ экранируются
[[nodiscard]] static std::string depfile_escape(const fs::path& p) {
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

int main(int argc, char* argv[]) try {
  svarg_cli::options cliopts = svarg_cli::parse_or_exit(argc, argv);
  // до разбора спек: неверная опция - сразу ошибка
  std::vector<std::pair<std::string, std::string>> formats;
  for (const std::string& f : cliopts.add_formats.args)
    formats.push_back(cxx::parse_format_option(f));

  std::set<fs::path> inputs = collect_input_files(cliopts.specs_dir, cliopts.additional_args);
  for (const auto& p : inputs) {
    if (!is_yaml_or_json_extension(p.extension().string()))
      std::println("warning: openapi spec file extension is not yaml or json");
  }

  std::vector<fs::path> specs2generate(inputs.begin(), inputs.end());
  openapi_options options;
  for (auto&& inc : cliopts.include_dirs.args) {
    if (!fs::exists(inc) || !fs::is_directory(inc)) {
      std::println("include directory `{}` does not exists", inc);
      return -1;
    }
    options.include_dirs.push_back(inc);
  }

  switch (cliopts.allow_remove) {
    case svarg_cli::allow_remove_e::noone:
      options.ir_opts.allow_rm_unused = svarg::ir::remove_category_e::noone;
      break;
    case svarg_cli::allow_remove_e::only_inline_schemas:
      options.ir_opts.allow_rm_unused = svarg::ir::remove_category_e::only_inline_schemas;
      break;
    case svarg_cli::allow_remove_e::any:
      options.ir_opts.allow_rm_unused = svarg::ir::remove_category_e::any;
      break;
  }
  options.ir_opts.enable_optimizations = cliopts.optimize;
  // options.ir_opts.marked_used;
  options.resolve_url_refs = cliopts.allow_network_refs;
  options.ref_max_depth = cliopts.references_max_recursion_depth;

  std::set<fs::path> read_files;
  if (!cliopts.depfile.empty())
    options.read_files = &read_files;

  ir::ir_object ir = openapi2ir(cliopts.specs_dir, specs2generate, options);
  if (cliopts.ignore_requirements && ir.schemas) {
    for (const ir::schema& s : *ir.schemas) {
      const_cast<ir::schema&>(s).required = {};
    }
    if (cliopts.optimize)
      ir = ir::optimization_pipeline(std::move(ir), options.ir_opts);
  }

  cxx::render_options renoptions;
  renoptions.dry_run = cliopts.dry_run;
  renoptions.simple_cxx_identifiers = cliopts.simple_identifiers;
  renoptions.file_prefix = cliopts.file_prefix;
  renoptions.task_context = cliopts.task_context;
  renoptions.unsetted_additional_properties = cliopts.unsetted_additional_properties;
  if (cliopts.sources_per_spec < 1) {
    std::println("--sources-per-spec must be at least 1");
    return -1;
  }
  renoptions.sources_per_spec = cliopts.sources_per_spec;
  for (const std::string& ct : cliopts.stream_content_types.args) {
    std::string mt(without_media_type_parameters(monomorph_media_type(ct)));
    if (!std::ranges::contains(renoptions.stream_content_types, mt))
      renoptions.stream_content_types.push_back(std::move(mt));
  }
  for (auto& [key, type] : formats)
    renoptions.formats.insert_or_assign(std::move(key), std::move(type));
  cxx::renderer r(ir, renoptions);
  // .cpp спек из командной строки пишутся всегда (имя спеки - имя файла без расширения, как во фронтенде)
  std::vector<std::string> sources_for;
  for (const fs::path& p : specs2generate)
    sources_for.push_back(p.filename().replace_extension().generic_string());
  std::vector generated = r.render2cxx(cliopts.out, sources_for);
  if (cliopts.dry_run) {
    std::string filelist;
    for (const fs::path& p : generated) {
      filelist += fs::relative(p, cliopts.out).generic_string();
      filelist += '\n';
    }
    fs::create_directories(cliopts.out);
    write_into(fs::path(cliopts.out) / "generated_files.txt", filelist);
  } else {
    auto onfile = [](const fs::path& p, bool success) {
      if (success)
        std::println("file `{}` formatted", p.generic_string());
      else
        std::println("cannot format file `{}", p.generic_string());
    };
    clang_format_dir(cliopts.out, onfile);
  }
  if (!cliopts.depfile.empty()) {
    // цели - сгенерированные .cpp (их знает сборка), зависимости - все прочитанные спеки
    std::string targets;
    for (const fs::path& p : generated) {
      if (p.extension() != ".cpp")
        continue;
      if (!targets.empty())
        targets += ' ';
      targets += depfile_escape(fs::absolute(p).lexically_normal());
    }
    std::string deps;
    for (const fs::path& p : read_files)
      deps += std::format(" \\\n  {}", depfile_escape(p));
    write_into(cliopts.depfile, std::format("{}:{}\n", targets, deps));
  }
  std::println("output written to {} directory", fs::absolute(cliopts.out).generic_string());
  return 0;
} catch (std::exception& e) {
  std::println("exception: {}", e.what());
  return -1;
}
