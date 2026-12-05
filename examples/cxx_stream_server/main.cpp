// Сервер с потоками в обе стороны: GET /files/{name} отдаёт файл (здесь - строку в памяти) по кускам, 404 -
// обычный JSON ответ. PUT /files/{name} принимает тело файла потоком. Клиент к нему - пример
// cxx_stream_client

#include <map>
#include <ranges>

#include "api/server.hpp"

using svarg::cxx::make_response;
using svarg::cxx::make_response_headers;

static std::map<std::string, std::string, std::less<>> files = {
    {"hello.txt", "hello from svarg, streamed in parts\n"},
};

// тело потоком: каждый co_yield - отдельный кусок, клиент получает их по мере отправки
static hidi::streaming_body_t parts(std::string data) {
  for (auto part : data | std::views::chunk(8))
    co_yield hidi::chunk(part, /*stable=*/true);
}

struct stream_server : api::server {
  using api::server::server;

  dd::task<hidi::http_response> handle(api::getFile op, hidi::http_request,
                                       hidi::request_context ctx) override {
    auto file = files.find(op.path.name);
    if (file == files.end())
      co_return make_response(api::getFile::response_404{.body = {.message = "no file " + op.path.name}});
    // у потокового ответа нет тела, только хедеры (и статус)
    api::getFile::response_200 rsp;
    rsp.headers.x_file_size = file->second.size();
    // make_response_headers - хедеры из спеки и content-type
    co_return ctx.stream_response(rsp.status, make_response_headers(rsp), parts(file->second));
  }

  bool answer_before_data(const hidi::http_request& req) const noexcept override {
    return svarg::cxx::match_request<api::putFile>(req, base_path);
  }

  dd::task<hidi::http_response> handle_request_stream(hidi::http_request req, hidi::memory_queue_ptr body,
                                                      hidi::request_context ctx) override {
    api::putFile op;
    if (svarg::error_code ec =
            svarg::cxx::from_request<api::putFile, /*ParseBody=*/false>(req, op, base_path))
      co_return co_await on_bad_request(std::move(req), std::move(ec), std::move(ctx));
    std::string data;
    while (!body->last_chunk_received()) {
      hidi::bytes_t chunk = co_await body->next_chunk();
      data.append((const char*)chunk.data(), chunk.size());
    }
    // клиент оборвал стрим (RST_STREAM, разрыв): тело не целое, ответ уже некому отправить
    if (body->aborted())
      co_return hidi::http_response{.status = 400};
    files[op.path.name] = std::move(data);
    co_return make_response(api::putFile::response_201{});
  }

  // PUT без тела answer_before_data не видит, он приходит сюда: пустой файл
  dd::task<hidi::http_response> handle(api::putFile op, hidi::http_request req,
                                       hidi::request_context) override {
    files[op.path.name].clear();
    co_return make_response(api::putFile::response_201{}, req.reuse_for_response());
  }
};

int main() {
  stream_server server(hidi::server_ssl_context_ptr(nullptr));  // http, без tls
  server.listen(hidi::server_endpoint{.addr = {boost::asio::ip::address_v4::loopback(), 8080}});
  server.run();
}
