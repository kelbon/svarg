// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 kelbon (github.com/kelbon)

#include "svarg/backend/cxx/support/any_client.hpp"

#include <exception>

namespace svarg::cxx_support {

dd::task<hidi::http_response> send_buffered(any_client& client, hidi::http_request req,
                                            hidi::deadline_t deadline) {
  hidi::client_request_context ctx;
  hidi::http_response rsp;
  auto on_header = [&](std::string_view name, std::string_view value) {
    // трейлеры и промежуточные ответы могут примешаться - можно обработать в мидлваре
    rsp.headers.push_back(name, value);
  };
  auto on_data_part = [&](std::span<const hidi::byte_t> bytes, bool /*last_part*/) {
    rsp.body.insert(rsp.body.end(), bytes.begin(), bytes.end());
  };
  hidi::status_t status =
      co_await client.send_request(ctx, &on_header, &on_data_part, std::move(req), deadline);
  status.rethrow_if_bad();
  rsp.status = status.code;
  co_return rsp;
}

}  // namespace svarg::cxx_support
