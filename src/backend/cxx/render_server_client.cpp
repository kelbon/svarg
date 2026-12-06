// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 kelbon (github.com/kelbon)

// СЕРВЕР И КЛИЕНТ: server.hpp, client.hpp и их определения в .cpp спеки

#include "render_common.hpp"

#include "svarg/backend/cxx/support/route_trie.hpp"

namespace svarg::cxx {

// путь из url сервера без завершающего '/', переменные заменяются значениями по умолчанию
// "https://api.example.com/v1/" -> "/v1", "/" -> ""
static std::string server_base_path(const server_object& s) {
  std::string url;
  std::string_view tmpl = s.url;
  while (!tmpl.empty()) {
    size_t open = tmpl.find('{');
    url += tmpl.substr(0, open);
    if (open == tmpl.npos)
      break;
    size_t close = tmpl.find('}', open);
    if (close == tmpl.npos)
      throw render_error("invalid server url `{}`", s.url);
    std::string_view name = tmpl.substr(open + 1, close - open - 1);
    auto var = s.variables ? s.variables->find(name) : decltype(s.variables->find(name)){};
    if (!s.variables || var == s.variables->end())
      throw render_error("server url `{}` uses undefined variable `{}`", s.url, name);
    url += var->second.default_;
    tmpl.remove_prefix(close + 1);
  }
  std::string_view path = url;
  if (!is_relative_url(url))
    path = parse_absolute_url(url).path;
  path = path.substr(0, path.find_first_of("?#"));
  while (path.ends_with('/'))
    path.remove_suffix(1);
  if (!path.empty() && !path.starts_with('/'))
    throw render_error("server url `{}` has path not starting with '/'", s.url);
  return std::string(path);
}

namespace {

// операция по полному пути (base path сервера + путь операции)
struct route {
  const ir::operation* op;
  std::string base_path;
  std::string path;  // включая base_path
};

using servers_groups = std::map<std::set<server_object>, std::vector<const ir::operation*>>;

}  // namespace

// операции по наборам серверов
static servers_groups group_by_servers(const std::vector<const ir::operation*>& operations) {
  servers_groups groups;
  for (auto* op : operations)
    groups[*op->servers].push_back(op);
  return groups;
}

// группа с наибольшим числом операций (обычно глобальные `servers`)
static servers_groups::const_iterator main_group_of(const servers_groups& groups) {
  return std::ranges::max_element(groups, std::less{}, [](auto& g) { return g.second.size(); });
}

// возвращает мапу метод -> маршруты (сначала не шаблонные пути, затем шаблонные сортированные по
// специализации и приоритету). Для роутера важен только порядок шаблонов со смешанными сегментами: они
// проверяются линейно и выигрывает первый подошедший
static string_map<std::vector<route>> order_routes_for_path_matching(std::vector<route> routes) {
  auto is_not_templated = [](const route& r) { return !is_template_path(r.path); };

  auto by_priority = [](const route& a, const route& b) {
    // меньше приоритет - выше в списке. У всех должен быть назначен приоритет, так как вебхуки не должны
    // быть присоединены к серверу
    return a.op->priority.value() < b.op->priority.value();
  };
  auto by_specialization = [by_priority](const route& a, const route& b) {
    auto order = compare_paths_specialized(a.path, b.path);
    if (order != std::strong_ordering::equivalent)
      // в начале самые приоритетные
      return order == std::strong_ordering::greater;
    return by_priority(a, b);
  };

  // метод -> маршруты
  string_map<std::vector<route>> ordered;
  for (auto& r : routes)
    ordered[r.op->method].push_back(std::move(r));
  // сортируем внутри вектора по специализации и приоритету
  for (auto& [method, rs] : ordered) {
    // сначала не шаблонизированные пути
    auto templated = std::ranges::partition(rs, is_not_templated);
    std::ranges::stable_sort(rs.begin(), templated.begin(), by_priority);
    std::ranges::stable_sort(templated, by_specialization);
  }
  return ordered;
}

// сегмент шаблона не литерал и не параметр целиком ("{name}.{ext}", "v{version}"): такой маршрут не идёт в
// trie роутера, а проверяется линейно (router::add_before)
static bool has_mixed_segment(std::string_view path) {
  bool mixed = false;
  visit_path_segments(path, [&](std::string_view seg) {
    if (!cxx::is_param_segment(seg) && (seg.contains('{') || seg.contains('}')))
      mixed = true;
  });
  return mixed;
}

// форма шаблона для поиска конфликтов: /a/{x}/b и /a/{y}/b - одна форма
static std::string path_shape(std::string_view path) {
  std::string shape;
  bool in_param = false;
  for (char c : path) {
    if (c == '{')
      in_param = true, shape += "{}";
    else if (c == '}')
      in_param = false;
    else if (!in_param)
      shape += c;
  }
  return shape;
}

std::string renderer::render_server(const std::vector<const ir::operation*>& operations,
                                    std::string_view spec, std::string& source) const {
  assert(!operations.empty());

  // маршрут на каждый (операция, base path сервера). Индекс маршрута - его id в роутере
  std::vector<route> routes;
  for (auto* op : operations) {
    std::set<std::string> base_paths;
    for (auto& srv : *op->servers)
      base_paths.insert(server_base_path(srv));
    for (auto& bp : base_paths)
      routes.push_back(route{.op = op, .base_path = bp, .path = bp + deescape_path(op->path)});
  }
  std::vector<std::pair<std::string, route>> ordered;  // (метод, маршрут)
  for (auto& [method, rs] : order_routes_for_path_matching(std::move(routes)))
    for (auto& r : rs)
      ordered.emplace_back(method, std::move(r));
  // одна форма пути с одним методом: роутер отверг бы такой маршрут при создании сервера
  std::set<std::pair<std::string, std::string>> shapes;
  for (auto& [method, r] : ordered) {
    if (!shapes.emplace(method, path_shape(r.path)).second)
      throw render_error("operation `{}`: {} `{}` conflicts with another operation of the same path shape",
                         r.op->id, method, r.path);
  }

  std::string result = render_file_begin();
  result += "#include \"svarg/backend/cxx/support/router.hpp\"\n\n";
  for (auto* op : operations)
    result += std::format("#include \"{}\"\n", make_file_path(*op, options, /*is_webhook=*/false));
  result += std::format("namespace {} {{\n\n", make_namespace(spec, {}));

  result +=
      "// операции спеки - перегрузки виртуального handle по типу операции. Маршрут каждой операции в "
      "routes()\n"
      "// с id < user_route_begin, свои маршруты можно добавить туда же с id от user_route_begin, их\n"
      "// обрабатывает on_user_route\n"
      "struct server : hidi::h2server {\nusing hidi::h2server::h2server;\n\n";

  for (auto* op : operations) {
    assert(op);
    // возвращает http_response чтобы пользователь мог гибче назначить всякие параметры content type
    // или сделать что-то неподдерживаемое библиотекой
    // перегрузка в наследнике скрывает остальные при вызове через наследника (нужен using server::handle),
    // сам сервер вызывает их через базу
    result += std::format("virtual {} handle({}, hidi::http_request, hidi::request_context) = 0;\n\n",
                          task_type("hidi::http_response"), make_cxx_ident(op->id, options));
  }

  result += std::format(
      "// путь и метод не подошли ни к одной операции\n"
      "virtual {1} on_unknown_operation(hidi::http_request, "
      "hidi::request_context) {{\n"
      "co_return hidi::http_response{{.status = 404}};\n}}\n\n"
      "// операция найдена, но запрос не соответствует ей (параметры, тело...)\n"
      "virtual {1} on_bad_request(hidi::http_request, svarg::error_code ec, "
      "hidi::request_context) {{\n"
      "co_return ::svarg::cxx::bad_request_response(ec);\n}}\n\n"
      "// маршрут пользователя: id >= user_route_begin\n"
      "virtual {1} on_user_route(size_t, hidi::http_request req, "
      "hidi::request_context ctx) {{\n"
      "return on_unknown_operation(std::move(req), std::move(ctx));\n}}\n\n"
      "dd::task<hidi::http_response> handle_request(hidi::http_request req, hidi::request_context ctx) "
      "override;\n\n"
      "static constexpr size_t user_route_begin = {0};\n\n"
      "static constexpr std::string_view base_path = {2};\n\n"
      "::svarg::cxx::router& routes() noexcept {{\nreturn routes_;\n}}\n\n"
      "const ::svarg::cxx::router& routes() const noexcept {{\nreturn routes_;\n}}\n\n"
      "private:\n"
      "static ::svarg::cxx::router make_routes();\n\n"
      "::svarg::cxx::router routes_ = make_routes();\n",
      ordered.size(), task_type("hidi::http_response"),
      render_string(server_base_path(*main_group_of(group_by_servers(operations))->first.begin())));
  result += "};\n\n}\n";  // end struct, namespace

  std::string& impl = source;
  impl += std::format("namespace {} {{\n\n", make_namespace(spec, {}));
  impl += "::svarg::cxx::router server::make_routes() {\n::svarg::cxx::router r;\n";
  for (size_t i = 0; i < ordered.size(); ++i) {
    auto& [method, r] = ordered[i];
    impl +=
        std::format("r.{}(hidi::http_method_e::{}, {}, {});\n",
                    has_mixed_segment(r.path) ? "add_before" : "add_route", method, render_string(r.path), i);
  }
  impl += "return r;\n}\n\n";

  // обработчики с контекстом задачи возвращаются из handle_request (виртуальная функция hidi) обычной
  // dd::task
  auto plain = [&](std::string call) {
    if (options.task_context.empty())
      return call;
    return std::format("svarg::cxx::to_plain_task({})", call);
  };
  // значения параметров пути роутер не возвращает: from_request разбирает путь по шаблону операции
  impl += std::format(
      "dd::task<hidi::http_response> server::handle_request(hidi::http_request req, hidi::request_context "
      "ctx) {{\n"
      "std::optional id = routes_.find(req.method, svarg::path_and_query(req.path).first);\n"
      "if (!id) return {};\n"
      "switch (*id) {{\n",
      plain("on_unknown_operation(std::move(req), std::move(ctx))"));
  for (size_t i = 0; i < ordered.size(); ++i) {
    auto& [method, r] = ordered[i];
    impl += std::format(
        "case {}: {{\n"
        "{} op;\n"
        "svarg::error_code ec = svarg::cxx::from_request(req, op, {});\n"
        "if (ec) return {};\n"
        "if (dd::task t = svarg::cxx::do_handle_request(op, req, *this, ctx))\n"
        "return t;\n"
        "return {};\n"
        "}}\n",
        i, make_cxx_ident(r.op->id, options), render_string(r.base_path),
        plain("on_bad_request(std::move(req), std::move(ec), std::move(ctx))"),
        plain("handle(std::move(op), std::move(req), std::move(ctx))"));
  }
  impl += "default: break;\n}\n";  // end switch
  impl += std::format("return {};\n", plain("on_user_route(*id, std::move(req), std::move(ctx))"));
  impl += "}\n\n}\n";  // end fn, namespace
  return result;
}

std::string renderer::render_client(const std::vector<const ir::operation*>& operations,
                                    std::string_view spec, std::string& source) const {
  assert(!operations.empty());
  std::string res;

  res += render_file_begin();
  for (auto* op : operations)
    res += std::format("#include \"{}\"\n", make_file_path(*op, options, /*is_webhook=*/false));

  res += std::format("namespace {} {{\n\n", make_namespace(spec, {}));
  source += std::format("namespace {} {{\n\n", make_namespace(spec, {}));

  // клиент отправляет на один адрес, поэтому операции группируются по набору серверов
  servers_groups groups = group_by_servers(operations);
  // основная группа - просто `client`
  auto main_group = main_group_of(groups);

  for (auto it = groups.begin(); it != groups.end(); ++it) {
    auto& [servers, ops] = *it;
    const server_object& first = *servers.begin();
    res += "// servers:\n";
    for (auto& srv : servers)
      res += std::format("//   {}\n", srv.url);
    std::string name = "client";
    if (it != main_group) {
      // без схемы: client_upload_example_com_v2
      std::string_view url = first.url;
      if (auto pos = url.find("://"); pos != url.npos)
        url.remove_prefix(pos + 3);
      name = std::format("client_{}", make_cxx_ident(url, options));
    }
    res += std::format("struct {} {{\n", name);
    res += "svarg::cxx::any_client transport;\n";
    res += "// путь из url сервера, добавляется перед путём каждой операции\n";
    res += std::format("std::string base_path = {};\n\n", render_string(server_base_path(first)));

    for (auto* op : ops) {
      auto opname = make_cxx_ident(op->id, options);
      // перегрузки send по типу операции. Если среди ответов есть поток, его тело отдаётся колбэком по мере
      // прихода, остальные ответы разбираются как обычно
      if (has_stream_responses(*op)) {
        res += std::format(
            "// тело ответа потоком отдаётся в on_part по мере прихода, остальные ответы разбираются\n"
            "{2} send(const {0}& op, svarg::cxx::on_stream_part_fn_ptr on_part, "
            "hidi::deadline_t deadline, const svarg::content_type_params& ctp = {{}});\n",
            opname, name, task_type(opname + "::result_t"));
        source += std::format(
            "{2} {1}::send(const {0}& op, svarg::cxx::on_stream_part_fn_ptr "
            "on_part, "
            "hidi::deadline_t deadline, const svarg::content_type_params& ctp) {{\n"
            "return svarg::cxx::send_streaming<{3}>(transport, "
            "svarg::cxx::make_request(op, ctp, base_path), on_part, deadline);\n"
            "}}\n\n",
            opname, name, task_type(opname + "::result_t"), send_template_args(opname));
        continue;
      }
      res += std::format(
          "{1} send(const {0}& op, hidi::deadline_t deadline, "
          "const svarg::content_type_params& ctp = {{}});\n",
          opname, task_type(opname + "::result_t"));
      // определение в .cpp спеки
      source += std::format(
          "{2} {1}::send(const {0}& op, hidi::deadline_t deadline, "
          "const svarg::content_type_params& ctp) {{\n"
          "return svarg::cxx::send_request<{3}>(transport, "
          "svarg::cxx::make_request(op, ctp, base_path), deadline);\n"
          "}}\n\n",
          opname, name, task_type(opname + "::result_t"), send_template_args(opname));
    }
    res += "};\n\n";
  }

  res += "}\n";  // end namespace
  source += "}\n";
  return res;
}

}  // namespace svarg::cxx
