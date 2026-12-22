# What is generated in C++

Everything below is for a spec named `shop.yaml` (the namespace and the directory are taken from the file name)

## Schemas

| In the spec | In C++ |
|---|---|
| `components/schemas/Order` | `shop::components::schemas::Order`, file `shop/schemas/components/schemas/Order.hpp` |
| inline schema of the `delivery` property of `Order` | `shop::components::schemas::Order_::properties::delivery` |
| `type: object` | a `struct` with fields. The field names are the property names turned into C++ identifiers |
| required property | `T name;` |
| optional property | `std::optional<T> name;` |
| `type: string` | `std::string` |
| `type: integer` | `std::int64_t` (with `format: int32` - `std::int32_t`, see [formats](cxx_format.md)) |
| `type: number` | `svarg::number` (integer or double without loss of precision) |
| `type: boolean` | `bool` |
| a schema without `type` that does not constrain | `boost::json::value` |
| `type: array` | `std::vector<T>` |
| `additionalProperties: <schema>` | field `additional_properties` (`string_map<T>`) |
| `type: [string, "null"]`, `nullable: true` | `std::optional<T>` |
| recursion (`Order.parent` - `Order`) | `metel::box<Order>`, empty if the field is absent |
| string `enum` | a `struct` with `get()` and constants: `order.status.get() = Order_::properties::status::paid` |
| `anyOf: [string enum, string]` | a `struct` with a string `value`, constants and `is_known()` |
| `allOf` of objects | one `struct` with all the fields |
| `oneOf` | a `struct` with `get()` -> `svarg::cxx::oneof<Card, Cash>` |
| `anyOf` | a `struct` with `get()` -> `svarg::cxx::anyof<Card, Named>`, `get<Card>()` - `metel::box<Card>`, filled if the value matched `Card` |
| constraints (`maxLength`, `minimum`...) | a `struct` with `get()` and `svarg_constraints`, the value is checked when parsing and sending |

`oneOf`/`anyOf` and recursive fields are not wrapped in `std::optional`: they can be empty by themselves

A named schema of a simple type (`Day: {type: string, format: date}`) is a `struct` with `get()`, an inline one is the type itself:

```cpp
order.items[0].sku = "a-1";
order.items[0].count.emplace().get() = 3;  // count: {type: integer, minimum: 1}
order.status.get() = Order_::properties::status::paid;
order.payment.get().emplace<Card>().number = "4242...";
```

## Operations

```yaml
paths:
  /orders/{id}:
    get:
      operationId: getOrder
      parameters:
        - {name: id, in: path, required: true, schema: {type: integer}}
        - {name: fields, in: query, schema: {type: array, items: {type: string}}}
        - {name: x-request-id, in: header, schema: {type: string}}
        - {name: session, in: cookie, schema: {type: string}}
      responses:
        "200": ...    # application/json: Order, header x-rate-limit
        "404": ...    # no body
        default: ...  # application/problem+json: Problem
```

| In the spec | In C++ |
|---|---|
| operation `getOrder` | `struct shop::getOrder`, file `shop/operations/getOrder.hpp` |
| `path`, `query`, `header`, `cookie` parameters | fields `op.path.id`, `op.query.fields`, `op.headers.x_request_id`, `op.cookies.session` |
| `requestBody` | `op.body`. Several media types - a `std::variant` of bodies, one per media type |
| response `"200"` | `getOrder::response_200` with the `headers` and `body` fields |
| response `default` | `getOrder::default_response`, the status is in the `status` field |
| several responses | `getOrder::result_t` with `get_if_200()`, `get_if_404()`, `get_if_default()` |
| one response | `result_t` is the response itself |
| `security` | optional parameters: `http` and `oauth2` - `op.headers.authorization`, `apiKey` - a parameter with its name |
| `servers: [{url: https://shop.example.com/v1}]` | `client::base_path` and `server::base_path` - `"/v1"`, server routes with `/v1` |

For each spec, `shop::server` (`shop/server.hpp`) with a `handle(getOrder, ...)` handler for each operation and
`shop::client` (`shop/client.hpp`) with `send(getOrder, deadline)` are generated, see [server](cxx_server.md) and [client](cxx_client.md)

```cpp
shop::getOrder op;
op.path.id = 1;
op.headers.authorization = "Bearer " + token;
shop::getOrder::result_t r = co_await cli.send(op, hidi::deadline_after(std::chrono::seconds(5)));
if (auto* ok = r.get_if_200())
  std::println("{} items, rate limit {}", ok->body.items.size(), ok->headers.x_rate_limit.value_or(0));
```

## Files

For the spec `shop.yaml` - the `shop/` directory:

- `server.hpp`, `client.hpp` - if the spec has operations
- `operations/<operationId>.hpp`, `schemas/...` - a header per operation and per schema
- `all_schemas.hpp`, `all_operations.hpp`, `all_webhooks.hpp` - everything together
- `svarg_common.hpp` - the runtime and `FILE_PREFIX`, included by all other headers
- `shop.cpp` (and `shop_1.cpp`... when `SOURCES_PER_SPEC` > 1 is given) - server, client, parsing and serialization of operations
