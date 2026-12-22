#pragma once

#include "api/svarg_common.hpp"

#include "api/operations/ping.hpp"
namespace api {

// servers:
//   /
struct client {
  svarg::cxx::any_client transport;
  // путь из url сервера, добавляется перед путём каждой операции
  std::string base_path = "";

  dd::task<ping::result_t> send(const ping& op, hidi::deadline_t deadline,
                                const svarg::content_type_params& ctp = {});
};

}  // namespace api
