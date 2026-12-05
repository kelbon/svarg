# Client

A `struct client` is generated for each spec (file `<spec>/client.hpp`; operations with other `servers` go to
separate `client_<host>`). The client has a transport and a base path, and for each operation there is a `send`
overload by operation type:

```cpp
api::client cli{svarg::cxx::client_ref(&h2client)};
api::getItem::result_t r = co_await cli.send(api::getItem{...}, hidi::deadline_t::never());
```

The result is the response described in the spec (several responses - `result_t` with `get_if_<status>()`).
Transport errors (connection, timeout) are exceptions, an undescribed status is `unexpected_response`

## middleware and all that

There are two levels for defining middleware - one receives the typed request/response in a hook, see [below](#hooks)

The second receives the already encoded untyped request - `any_client`

`svarg::cxx::any_client` is anything that can send a request. The interface consists of one method:

```cpp
dd::task<hidi::status_t> send_request(hidi::client_request_context&, on_header_fn_ptr, on_data_part_fn_ptr,
                                      http_request, deadline_t);
```

The result is the response status

The context is filled for the duration of the request and is needed only for streaming responses - through it the callbacks see the response status before the data is received

`client_ref` is a reference to a `hidi::h2client`. Middleware (retries, headers, logging) is also an `any_client` that wraps another one:

```cpp
// adds x-request-id to every request and logs the path and the response status
struct request_log {
  svarg::cxx::any_client next;
  std::string service = "shop";
  size_t counter = 0;

  dd::task<hidi::status_t> send_request(hidi::client_request_context& ctx, hidi::on_header_fn_ptr on_header,
                                        hidi::on_data_part_fn_ptr on_data_part, hidi::http_request req,
                                        hidi::deadline_t deadline) {
    req.headers.push_back("x-request-id", std::to_string(++counter));
    std::string path = req.path;
    hidi::status_t status = co_await next.send_request(ctx, on_header, on_data_part, std::move(req), deadline);
    std::println("{} {} -> {}", service, path, status.message());
    co_return status;
  }
};

hidi::h2client h2{hidi::endpoint(boost::asio::ip::address_v4::loopback(), 8080)};
shop::client cli{request_log{svarg::cxx::client_ref(&h2)}};
```

The generated client collects and parses the response by itself on top of this method

## Hooks

 A hook is a specialization of
`svarg::cxx::operation_hooks` for an operation. For convenience, `spec` is generated in each spec - the name of the spec the operation comes from

Example:

```cpp
template <svarg::cxx::an_operation Op>
  requires(Op::spec == "shop")
struct svarg::cxx::operation_hooks<Op> {
  // client: at the end of make_request, the request is already built
  static void before_send(const Op& op, hidi::http_request& req) {
    if constexpr (requires { op.headers.authorization; })
      if (!op.headers.authorization)
        req.headers.push_back("authorization", "Bearer " + current_token());
  }
  // server: after the request is parsed. The returned response is sent instead of calling the handler
  // NOTE: arguments passed by reference are valid until the first co_await. So move the arguments when creating the coroutine
  static dd::task<hidi::http_response> do_handle_request(Op& op, hidi::http_request& req, auto& /*server*/, hidi::request_context&) {
    if constexpr (requires { op.headers.authorization; })
      if (!op.headers.authorization || !check_token(*op.headers.authorization))
        return ready_response(hidi::http_response{.status = 401});
    return {}; // default handling
  }
};
```

When you define a hook, don't forget to include it via `FILE_PREFIX`

## Authorization

`security` from the spec turns into ordinary operation parameters: `http` (bearer, basic) and `oauth2` - the
`authorization` header, `apiKey` - a parameter with the name from the spec. Authorization parameters are always optional - checking them is the server's job

```cpp
shop::getOrder get;  // security: bearer
get.path.id = 1;
get.headers.authorization = "Bearer " + token;

shop::createOrder create;  // security: apiKey in the X-Api-Key header
create.headers.x_api_key = key;
```

On the server the same fields are already parsed, the check is in the handler:

```cpp
dd::task<hidi::http_response> handle(shop::getOrder op, hidi::http_request, hidi::request_context) override {
  if (!op.headers.authorization || !check_token(*op.headers.authorization))
    co_return hidi::http_response{.status = 401};
  ...
}
```
