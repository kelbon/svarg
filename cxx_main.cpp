// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 kelbon (github.com/kelbon)

#include "svarg/ir/optimization_passes.hpp"
#include "svarg/cli/cli_options.hpp"
#include "svarg/utils/json_text.hpp"
#define CLINOK_NAMESPACE_NAME cxxcli
#define program_options_file "svarg/cli/cxx_options.def"
#include <clinok/cli_interface.hpp>

#include <svarg/ir/ir_object.hpp>
#include <svarg/backend/cxx/render.hpp>

#include <print>

using namespace svarg;

int main(int argc, char* argv[]) try {
  cxxcli::options cliopts = cxxcli::parse_or_exit(argc, argv);
  // до чтения IR: неверная опция - сразу ошибка
  cxx::render_options options = make_render_options(cliopts);

  std::set<fs::path> inputs;
  for (fs::path p : cliopts.additional_args) {
    if (!fs::exists(p)) {
      std::println("IR file {} not found", fs::absolute(p).generic_string());
      return -1;
    }
    if (!is_yaml_extension(p.extension().string()))
      std::println("warning: IR file extension is not yaml");
    inputs.insert(fs::absolute(p).lexically_normal());
  }
  ir::ir_object ir;
  for (fs::path p : cliopts.additional_args)
    ir.merge(from_json<ir::ir_object>(boost::json::parse(load_yaml_as_json(p))));
  if (cliopts.ignore_requirements && ir.schemas) {
    for (const ir::schema& s : *ir.schemas) {
      const_cast<ir::schema&>(s).required = {};
    }
  }
  if (cliopts.optimize || cliopts.ignore_requirements)
    ir = ir::optimization_pipeline(std::move(ir), ir::ir_options{});
  cxx::renderer r(ir, options);
  std::vector generated = r.render2cxx(cliopts.out);
  finish_generation(cliopts.out, generated, cliopts.dry_run);
  if (!cliopts.depfile.empty())
    write_depfile(cliopts.depfile, generated_sources(generated), inputs);
  std::println("output written to {} directory", fs::absolute(cliopts.out).generic_string());
  return 0;
} catch (std::exception& e) {
  std::println("exception: {}", e.what());
  return -1;
}
