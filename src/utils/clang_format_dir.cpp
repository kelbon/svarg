// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 kelbon (github.com/kelbon)

#include "svarg/utils/clang_format_dir.hpp"

#include <print>

#include <strswitch/strswitch.hpp>
#include <zal/zal.hpp>

// Process v2: есть и в старых версиях boost, а v1 с 1.88 убран из boost/process.hpp
#include <boost/asio/io_context.hpp>
#include <boost/asio/read.hpp>
#include <boost/asio/readable_pipe.hpp>
#include <boost/process/v2/environment.hpp>
#include <boost/process/v2/process.hpp>
#include <boost/process/v2/stdio.hpp>

namespace svarg {

namespace bp = boost::process::v2;

// clang-format и Process v2 принимают пути в UTF-8
[[nodiscard]] static std::string utf8(const fs::path& p) {
  auto s = p.u8string();
  return std::string(s.begin(), s.end());
}

[[nodiscard]] static bool is_c_file_extension(std::string_view extension) {
  return ss::string_switch<bool>(extension)
      .cases(".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx", true)
      .or_default(false);
}

void clang_format_dir(const fs::path& dir) {
  if (!fs::exists(dir) || !fs::is_directory(dir))
    return;

  auto clang_format = bp::environment::find_executable("clang-format");
  if (clang_format.empty())
    return;

  std::string list;
  for (const auto& entry : fs::recursive_directory_iterator(dir)) {
    if (!entry.is_regular_file())
      continue;
    if (!is_c_file_extension(entry.path().extension().string()))
      continue;
    list += utf8(fs::absolute(entry.path())) + '\n';
  }
  if (list.empty())
    return;
  fs::path listfile = fs::absolute(dir / ".svarg_format_list");
  write_into(listfile, list);
  on_scope_exit {
    std::error_code ec;
    fs::remove(listfile, ec);
  };
  // --files есть с clang-format 16
  boost::asio::io_context ctx;
  boost::asio::readable_pipe err(ctx);
  bp::process proc(ctx, clang_format, {"-i", "--files=" + utf8(listfile)}, bp::process_stdio{{}, {}, err});
  std::string output;
  boost::system::error_code ec;
  boost::asio::read(err, boost::asio::dynamic_buffer(output), ec);
  if (proc.wait() != 0)
    std::println("clang-format failed:\n{}", output);
}

}  // namespace svarg
