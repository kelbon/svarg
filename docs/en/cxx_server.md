# Server

A `struct server` is generated for each spec (file `<spec>/server.hpp`). For
each operation there is a virtual handler - a `handle` overload by operation type:

```cpp
struct my_server : api::server {
  using api::server::server;

  dd::task<hidi::http_response> handle(api::getItem op, hidi::http_request req,
                                       hidi::request_context ctx) override {
    api::getItem::response_200 rsp;
    rsp.body = ...;
    co_return make_response(rsp, req.reuse_for_response());
  }
};
```

The handler returns a raw `http_response`: usually `make_response` builds it from a response described in the spec,
but you can return anything. A response with a streaming media type is sent via `ctx.stream_response`

`make_response(rsp, req.reuse_for_response())` is an optimization. It does exactly the same as `make_response(rsp)`, but more efficiently

A JSON body is written by `svarg::to_json_raw` without checking against the schema, what is sent is validated only in debug

Besides operations, the server has virtual handlers:

- `on_unknown_operation(req, ctx)` - no route matched (404 by default)
- `on_bad_request(req, error, ctx)` - a route is found, but the request does not match the operation (parameters,
  body, schema constraints), 400 by default, application/problem+json with the error text in "detail"
- `on_user_route(id, req, ctx)` - a route not from the spec matched (see below), `on_unknown_operation` by default

A check common to operations (e.g. authorization) before the handler is called can be done with the `do_handle_request` hook,
see [hooks](cxx_client.md#hooks)

For `servers: [{url: https://example.com/v1}]` and the path `/items/{id}` the route is `/v1/items/{id}`, and
`server::base_path` is `"/v1"`. Operations with their own `servers` are under their own path

## Router (routing)

All operations from the specs are already registered on the server, but you can add your own. Routes can be added and removed at any time (single-threaded!)

Note: for odd path templates like {name}-{mda}, because of possible ambiguities, the lookup goes BEFORE all other paths and in the order they were added (for those in the spec - the order they appear in the spec)

The server's `routes()` is its router. The spec's operations occupy ids from 0 to `server::user_route_begin` in it, your own
routes are added with ids from `user_route_begin` and arrive in `on_user_route`:

```cpp
struct my_server : api::server {
  using api::server::server;

  dd::task<hidi::http_response> on_user_route(size_t id, hidi::http_request req,
                                              hidi::request_context ctx) override {
    switch (id - user_route_begin) {
      case 0: co_return hidi::http_response{.status = 200};  // /health
      case 1: co_return hidi::http_response{.status = 200};  // /v1/items/custom
      ...
    }
  }
};

// at the root
server.routes().add_route(hidi::http_method_e::GET, "/health", my_server::user_route_begin);
// under the base path, next to the spec's operations
server.routes().add_route(hidi::http_method_e::GET, std::string(my_server::base_path) + "/items/custom",
                          my_server::user_route_begin + 1);
```

The route of a spec operation can be removed too: `server.routes().remove_route(method, std::string(my_server::base_path) + path)` - a request to it goes to
`on_unknown_operation`.

## Routing details

The rules are intuitive, complex cases are easier to check against the implementation [`compare_paths_specialized`](../../src/utils/path_tools.cpp)

A path ending with a template captures everything remaining.
So, for example, the path template `/repos/{owner}/{repo}/contents/{path}` parses the {path} argument in `/repos/me/svarg/contents/src/main.cpp`
as `src/main.cpp`

## Receiving a request as a stream on the server side

To not only send a response as a stream but also receive the request in parts, you need to go one level lower - into the HTTP/2 library (hidi)

To do this, override `answer_before_data(req)` and return `true` for requests that will be handled as a stream (`handle_request_stream` is called for them instead of the usual handling)

NOTE: `answer_before_data` is called only for requests with a body. So requests can still get into the usual (non-streaming) handling if the body did not arrive. So it is wrong to rely on `handle` never being called

```cpp
struct my_server : api::server {
  using api::server::server;

  bool answer_before_data(const hidi::http_request& req) const noexcept override {
    return svarg::cxx::match_request<api::upload>(req, base_path);
  }

  // body as a stream
  dd::task<hidi::http_response> handle_request_stream(hidi::http_request req, hidi::memory_queue_ptr body,
                                                      hidi::request_context ctx) override {
    api::upload op;
    if (svarg::error_code ec = svarg::cxx::from_request<api::upload, /*ParseBody=*/false>(req, op, base_path))
      co_return co_await on_bad_request(std::move(req), std::move(ec), std::move(ctx));
    while (!body->last_chunk_received()) {
      hidi::bytes_t chunk = co_await body->next_chunk();
      ...
    }
    ...
  }

  // a request without a body goes the usual way - here
  dd::task<hidi::http_response> handle(api::upload, hidi::http_request, hidi::request_context) override {
    ...
  }
};
```
