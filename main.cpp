// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 kelbon (github.com/kelbon)

#include <filesystem>

#include "svarg/frontend/openapi/generate_ir.hpp"
#define CLINOK_NAMESPACE_NAME svarg_cli
#define program_options_file <svarg/cli/cxx_driver_options.def>
#include <clinok/cli_interface.hpp>

#include "svarg/ir/optimization_passes.hpp"
#include "svarg/utils/media_types.hpp"
#include "svarg/cli/cli_options.hpp"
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

int main(int argc, char* argv[]) try {
  svarg_cli::options cliopts = svarg_cli::parse_or_exit(argc, argv);
  // до разбора спек: неверная опция - сразу ошибка
  cxx::render_options renoptions = make_render_options(cliopts);
  openapi_options options = make_openapi_options(cliopts);

  std::set<fs::path> inputs = collect_input_files(cliopts.specs_dir, cliopts.additional_args);
  for (const auto& p : inputs) {
    if (!is_yaml_or_json_extension(p.extension().string()))
      std::println("warning: openapi spec file extension is not yaml or json");
  }

  std::vector<fs::path> specs2generate(inputs.begin(), inputs.end());
  options.ir_opts.enable_optimizations = cliopts.optimize;
  // options.ir_opts.marked_used;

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

  cxx::renderer r(ir, renoptions);
  // .cpp спек из командной строки пишутся всегда (имя спеки - имя файла без расширения, как во фронтенде)
  std::vector<std::string> sources_for;
  for (const fs::path& p : specs2generate)
    sources_for.push_back(p.filename().replace_extension().generic_string());
  std::vector generated = r.render2cxx(cliopts.out, sources_for);
  finish_generation(cliopts.out, generated, cliopts.dry_run);
  if (!cliopts.depfile.empty())
    write_depfile(cliopts.depfile, generated_sources(generated), read_files);
  std::println("output written to {} directory", fs::absolute(cliopts.out).generic_string());
  return 0;
} catch (std::exception& e) {
  std::println("exception: {}", e.what());
  return -1;
}
