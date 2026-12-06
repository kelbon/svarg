# Сервер

На каждую спеку генерируется `struct server` (файл `<spec>/server.hpp`). На
каждую операцию есть виртуальный обработчик - перегрузка `handle` по типу операции:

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

Обработчик возвращает сырой `http_response`: обычно его строит `make_response` из описанного в спеке
ответа, но можно вернуть что угодно. Ответ потоковым медиа типом отправляется через `ctx.stream_response`

`make_response(rsp, req.reuse_for_response())` - оптимизация. Делает ровно то же, что и `make_response(rsp)`, но оптимальнее

JSON тела пишется `svarg::to_json_raw` без проверки по схеме, валидация отправляемого только в дебаге

Кроме операций у сервера виртуальные обработчики:

- `on_unknown_operation(req, ctx)` - ни один маршрут не подошёл (по умолчанию 404)
- `on_bad_request(req, error, ctx)` - маршрут найден, но запрос не соответствует операции (параметры,
  тело, ограничения схемы), по умолчанию 400, application/problem+json с текстом ошибки в "detail"
- `on_user_route(id, req, ctx)` - подошёл маршрут не из спеки (см. ниже), по умолчанию `on_unknown_operation`

Общую для операций проверку (например авторизацию) до вызова обработчика можно сделать хуком `do_handle_request`,
см. [хуки](cxx_client.md#хуки)

Для `servers: [{url: https://example.com/v1}]` и пути `/items/{id}` маршрут - `/v1/items/{id}`, а `server::base_path` -
`"/v1"`. Операции со своими `servers` - под своим путём

## Роутер (маршрутизация)

Все операции из спек уже зарегистрированы на сервере, но можно добавить свои. Добавлять и удалять маршруты можно в любой момент (однопоточно!)

Note: для кривых шаблонов путей вроде {name}-{mda} из-за возможных неоднозначностей поиск идёт ДО всех остальных путей и в порядке их добавления (для тех что в спеке порядок в котором они идут в спеке)

`routes()` сервера - его роутер. Операции спеки в нём занимают id от 0 до `server::user_route_begin`, свои
маршруты добавляются с id от `user_route_begin` и приходят в `on_user_route`:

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

// в корне
server.routes().add_route(hidi::http_method_e::GET, "/health", my_server::user_route_begin);
// под base path, рядом с операциями спеки
server.routes().add_route(hidi::http_method_e::GET, std::string(my_server::base_path) + "/items/custom",
                          my_server::user_route_begin + 1);
```

Маршрут операции спеки можно и убрать: `server.routes().remove_route(method, std::string(my_server::base_path) + path)` - запрос по нему уйдёт в
`on_unknown_operation`.

## Тонкости роутинга

Правила интуитивные, сложные случаи легче проверить реализацией [`compare_paths_specialized`](../src/utils/path_tools.cpp)

Путь оканчивающийся на шаблон захватывает всё оставшееся.
Так, например, шаблон пути `/repos/{owner}/{repo}/contents/{path}` распарсит аргумент {path} в `/repos/me/svarg/contents/src/main.cpp`
как `src/main.cpp`

## Приём запроса потоком на стороне сервера

Чтобы не только отдать ответ потоком, но и получить запрос по частям нужно спуститься на уровень ниже - в библиотеку HTTP/2 (hidi)

Для этого нужно переопределить `answer_before_data(req)` и вернуть `true` для запросов, которые будут обрабатываться потоково (для них вызовется `handle_request_stream` вместо обычной обработки)

NOTE: `answer_before_data` вызывается только для запросов с телом. Так что в обычную (непотоковую) обработку всё ещё могут попасть запросы, если тело не пришло. Так что неверно надеяться, что `handle` никогда не вызовется

```cpp
struct my_server : api::server {
  using api::server::server;

  bool answer_before_data(const hidi::http_request& req) const noexcept override {
    return svarg::cxx::match_request<api::upload>(req, base_path);
  }

  // тело потоком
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

  // запрос без тела идёт обычным путём - сюда
  dd::task<hidi::http_response> handle(api::upload, hidi::http_request, hidi::request_context) override {
    ...
  }
};
```
