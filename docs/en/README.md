# svarg

A specification compiler. It ships with OpenAPI -> C++, but the tool is not limited to it.

[Русская версия](../../README.md)

## Why svarg

- server and client from a single spec, HTTP/2 on coroutines, no framework around it - just a library
- JSON Schema combinators and constraints: `anyOf`, `oneOf`, `allOf`, `not`, discriminators, `minLength`, `pattern`...
- specs of any size: dozens of files referencing each other, the code is split into as many `.cpp` files as needed
- added with one line via CPM, the code is generated at build time, neither Java nor Python is needed

An example on a real industrial specification - [the 5G network service registry](../../examples/cxx_nrf): 13 linked
spec files, about 500 generated headers, the complete server and client

## OpenAPI -> C++ example

`openapi/items.yaml`:

```yaml
openapi: 3.1.0
info:
  title: items
  version: "1.0"
paths:
  /items/{id}:
    get:
      operationId: getItem
      parameters:
        - name: id
          in: path
          required: true
          schema:
            type: integer
      responses:
        "200":
          description: found
          content:
            application/json:
              schema:
                $ref: "#/components/schemas/Item"
        "404":
          description: no such item
components:
  schemas:
    Item:
      type: object
      required: [id, name]
      properties:
        id:
          type: integer
        name:
          type: string
```

`CMakeLists.txt`:

```cmake
cmake_minimum_required(VERSION 3.21)
project(items CXX)
set(CMAKE_CXX_STANDARD 23)

include(cmake/CPM.cmake)

# dependencies are added via [CPM](https://github.com/cpm-cmake/cpm.cmake)
# the generated client and server use [hidi](https://github.com/kelbon/hidi)
CPMAddPackage("gh:kelbon/svarg@1.0.0") # don't forget to specify the version

# the code is generated at build time, nothing needs to be added to PATH
svarg_generate_cxx(
    TARGET    items_api
    SPECS_DIR ${CMAKE_CURRENT_SOURCE_DIR}/openapi
    OUT_DIR   ${CMAKE_CURRENT_BINARY_DIR}/generated
    SPECS     items.yaml
)

add_executable(server server.cpp)
target_link_libraries(server PRIVATE items_api)
add_executable(client client.cpp)
target_link_libraries(client PRIVATE items_api)
```

`server.cpp`:

```cpp
#include "items/server.hpp"

using svarg::cxx::make_response;

struct items_server : items::server {
  using items::server::server;

  dd::task<hidi::http_response> handle(items::getItem op, hidi::http_request,
                                       hidi::request_context) override {
    if (op.path.id != 1)
      co_return make_response(items::getItem::response_404{});
    items::getItem::response_200 rsp;
    rsp.body.id = 1;
    rsp.body.name = "first";
    co_return make_response(rsp);
  }
};

int main() {
  items_server server(hidi::server_ssl_context_ptr(nullptr));  // to enable TLS, just pass a context
  server.listen(hidi::server_endpoint{.addr = {boost::asio::ip::address_v4::loopback(), 8080}});
  server.run();
}
```

`client.cpp`:

```cpp
#include <print>

#include "items/client.hpp"

int main() {
  hidi::h2client h2{hidi::endpoint(boost::asio::ip::address_v4::loopback(), 8080)};
  items::client cli{svarg::cxx::client_ref(&h2)};

  auto get = [&]() -> dd::task<void> {
    items::getItem op;
    op.path.id = 1;
    items::getItem::result_t r = co_await cli.send(op, hidi::deadline_after(std::chrono::seconds(5)));
    if (auto* ok = r.get_if_200())
      std::println("{}", ok->body.name);
    else
      std::println("not found");
    h2.ioctx().stop();
  };
  get().start_and_detach();
  h2.ioctx().run();
}
```

More substantial examples are in [examples](../../examples)

## Documentation for OpenAPI -> C++

- [If you get build errors](openapi2cxx.md#if-you-get-build-errors)
- [OpenAPI -> C++](openapi2cxx.md) - what is supported, in detail
- [What is generated](cxx_codegen.md) - what is written in the spec and what you get in C++
- [format](cxx_format.md) - adding your own formats when generating C++
- [Media types](cxx_media_types.md) - adding your own media types when generating C++
- [Server](cxx_server.md) - handlers, routing
- [Client](cxx_client.md) - sending requests, middleware
- [The svarg concept](what_is_svarg.md) - the tool itself, writing your own backend and frontend
- [jinja backend](jinja_backend.md) - your own backend on jinja templates (if you like them)
