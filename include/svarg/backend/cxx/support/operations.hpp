// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 kelbon (github.com/kelbon)

#pragma once

#include "svarg/backend/cxx/support/concepts.hpp"
#include "svarg/backend/cxx/support/nonbody.hpp"
#include "svarg/backend/cxx/support/body.hpp"
#include "svarg/backend/cxx/support/param_style.hpp"
#include "svarg/backend/cxx/support/utility_for_generated.hpp"
#include "svarg/backend/cxx/support/x_www_form_urlencoded.hpp"
#include "svarg/backend/cxx/support/names.hpp"
#include "svarg/backend/cxx/support/hooks.hpp"
#include "svarg/backend/cxx/support/json_stream.hpp"

#include "svarg/utils/path_tools.hpp"

#include "svarg/backend/cxx/support/any_client.hpp"

#include <hidi/http_base.hpp>

namespace svarg::cxx {

template <an_operation Op>
constexpr http_method_e get_operation_method() {
  http_method_e method;
  if (!efromstr(Op::method, method))
    throw "invalid method";
  return method;
}

template <an_operation Op>
struct serialize_path_visitor {
  const Op& p;
  std::string result;

  void substr(std::string_view s) {
    result += s;
  }
  // значения кодируются (percent_encode_path_value), литералы шаблона уже валидны
  template <size_t I>
  void param(std::index_sequence<I>) {
    static_assert(has_path_params<Op>);
    result += serialize_param_field<param_location_e::path, I>(p.path);
  }
  template <size_t I>
  void param(std::index_sequence<I>, std::string_view separator) {
    static_assert(has_path_params<Op>);
    result += serialize_param_field<param_location_e::path, I>(p.path, separator);
    substr(separator);
  }
};

template <an_operation Op>
auto make_path(const Op& op) {
  if constexpr (!has_path<Op>) {
    return std::string_view{};
  } else {
    if constexpr (!has_path_params<Op>) {
      return std::string_view(Op::path_expr);
    } else {
      serialize_path_visitor<Op> vtor(op);
      Op::visit_path(vtor);
      return std::move(vtor.result);
    }
  }
}

template <an_operation Op>
struct parse_path_visitor {
  Op& op;
  std::string_view path;
  error_code ec;

  template <size_t I>
  void parse_param(std::index_sequence<I>, std::string_view raw) {
    ec = parse_param_field<param_location_e::path, I>(raw, op.path);
  }

  // visit_path не проверяет is_done, поэтому после ошибки все вызовы пропускаются
  void substr(std::string_view s) {
    if (ec)
      return;
    if (!path.starts_with(s)) [[unlikely]] {
      ec = parse_error("path `{}` does not match `{}`", path, s);
      return;
    }
    path.remove_prefix(s.size());
  }
  template <size_t I>
  void param(std::index_sequence<I> field_index) {
    static_assert(has_path_params<Op>);
    if (ec)
      return;
    parse_param(field_index, path);
    path = {};
  }
  template <size_t I>
  void param(std::index_sequence<I> field_index, std::string_view separator) {
    static_assert(has_path_params<Op>);
    if (ec)
      return;
    auto pos = path.find(separator);
    if (pos == path.npos) {
      ec = parse_error("path `{}` does not contain separator `{}`", path, separator);
      return;
    }
    std::string_view arg = path.substr(0, pos);
    path.remove_prefix(pos + separator.size());
    parse_param(field_index, arg);
  }

  bool is_done() const {
    return ec.failed();
  }
  void error(std::string_view msg) {
    ec = parse_error("{}", msg);
  }
};

// ожидает на вход path без query и фрагментов
template <an_operation Op>
[[nodiscard]] error_code parse_path_params(std::string_view path, Op& op) {
  if constexpr (!has_path<Op>)
    return {};
  else {
    if constexpr (!has_path_params<Op>) {
      assert(path == Op::path_expr);  // сервер не должен вызывать такой парсинг
      return {};
    } else {
      parse_path_visitor<Op> vtor{.op = op, .path = path};
      Op::visit_path(vtor);
      if (!vtor.ec && !vtor.path.empty())
        return parse_error("unexpected path suffix `{}`", vtor.path);
      return std::move(vtor.ec);
    }
  }
}

template <typename T>
void serialize_headers_of(T&& v, headers_vector& out) {
  if constexpr (has_header_params<std::decay_t<T>>) {
    FOR_EACH_FIELD_INDEX_OF(headers_t<T>) {
      if (is_field_present<I>(v.headers))
        out.push_back(get_field_name<I, headers_t<T>>(),
                      serialize_param_field<param_location_e::header, I>(v.headers));
    };
  }
}

namespace noexport {

// медиа тип единственного тела операции/ответа T и тела-обёртки B (если тел несколько) для codec_for
template <typename T>
constexpr auto single_body_media_type_v = constexpr_string<T::body_content_type.size()>(T::body_content_type);

template <typename B>
constexpr auto body_wrapper_media_type_v =
    constexpr_string<get_content_type<B>().size()>(get_content_type<B>());

// вызывает vtor.template operator()<MediaType>(значение тела), если тело присутствует. MediaType -
// constexpr_string, медиа тип тела
template <typename T, typename Vtor>
void visit_body(const T& x, Vtor&& vtor) {
  if (!is_body_present(x)) {
    if constexpr (is_body_required<T>())
      throw serialize_error("body is required for `{}`, but not present", type_name<T>());
    return;
  }
  if constexpr (has_single_body<T>()) {
    if constexpr (is_body_required<T>())
      vtor.template operator()<single_body_media_type_v<T>>(x.body);
    else
      vtor.template operator()<single_body_media_type_v<T>>(*x.body);
  } else {
    std::visit(metel::matcher{
                   [](std::monostate) { metel::unreachable(); },
                   [&]<typename B>(const B& b) {
                     vtor.template operator()<body_wrapper_media_type_v<B>>(get_special_field(b));
                   },
               },
               x.body);
  }
}

// если тело присутствует, дописывает его в `body` и возвращает content-type, иначе пустую строку
template <typename T>
[[nodiscard]] std::string serialize_body_of(const T& x, const content_type_params& ctparams,
                                            http_body& body) {
  std::string content_type;
  visit_body(x, [&]<constexpr_string MediaType>(const auto& value) {
    // кодек может дополнить параметры хедера (boundary у multipart)
    content_type_params params = ctparams;
    serialize_body<MediaType>(value, params, body);
    content_type = media_type_to_hdr_value(MediaType.str(), params);
  });
  return content_type;
}

}  // namespace noexport

// Парсит тело запроса/ответа в `x`
// `content_type` должен быть значением хедера content-type целиком
// Пустые content type и данные означают отсутствие тела
template <typename T>
[[nodiscard]] error_code parse_body_of(std::string_view content_type, std::string_view data, T& x) {
  if (content_type.empty() && data.empty()) {
    if constexpr (is_body_required<T>())
      return parse_error("body is required for `{}`", type_name<T>());
    else
      return {};
  }
  auto not_matched = [&] {
    return parse_error("content type `{}` not matched any body of `{}`", content_type, type_name<T>());
  };
  if constexpr (has_single_body<T>()) {
    // учитывает регистр и параметры (application/json; charset=utf-8)
    if (!match_content_type(T::body_content_type, content_type))
      return not_matched();
    if constexpr (is_body_required<T>())
      return parse_body<noexport::single_body_media_type_v<T>>(content_type, data, x.body);
    else
      return parse_body<noexport::single_body_media_type_v<T>>(content_type, data, x.body.emplace());
  } else {
    return T::select_body_type(content_type, [&]<typename B>() -> error_code {
      if constexpr (std::is_void_v<B>)
        return not_matched();
      else
        return parse_body<noexport::body_wrapper_media_type_v<B>>(
            content_type, data, get_special_field(x.body.template emplace<B>()));
    });
  }
}

// не заполняет req.path, если у операции нет пути (вебхук...)
// не выставляет req.scheme и req.authority, это должно заполняться уже клиентом при отправке
// в конце вызывает хук operation_hooks<Op>::before_send, если он есть (см. hooks.hpp)
// `base_path` - путь из url сервера (например "/v1"), добавляется перед путём операции
template <an_operation Op>
http_request make_request(const Op& op, const content_type_params& ctparams = {},
                          std::string_view base_path = {}) {
  http_request req;

  req.path = base_path;
  req.path += make_path<Op>(op);
  if constexpr (has_query_params<Op>) {
    application_x_www_form_urlencoded query;
    FOR_EACH_FIELD_INDEX_OF(query_t<Op>) {
      if (is_field_present<I>(op.query)) {
        serialize_param_pairs<param_location_e::query, I>(
            op.query, [&](std::string_view k, std::string_view v) { query.encoded_arg(k, v); });
      }
    };

    std::string q = query.take();
    if (!q.empty()) {
      req.path.push_back('?');
      req.path += q;
      // нужно только если дальше fragment
      // req.path.push_back('#');
    }
  }

  req.method = get_operation_method<Op>();

  serialize_headers_of(op, req.headers);

  if constexpr (has_cookie_params<Op>) {
    std::string cookie_header;
    FOR_EACH_FIELD_INDEX_OF(cookies_t<Op>) {
      if (is_field_present<I>(op.cookies)) {
        // clang-format off
        serialize_param_pairs<param_location_e::cookie, I>(
            op.cookies, [&](std::string_view k, std::string_view v) {
              if (!cookie_header.empty()) {
                // https://datatracker.ietf.org/doc/html/rfc6265.html#section-4.2.1
                // формально по грамматике пробел действительно обязателен
                cookie_header += "; ";
              }
              cookie_header += k;
              cookie_header += '=';
              cookie_header += v;
            });
        // clang-format on
      }
    };
    if (!cookie_header.empty())
      req.headers.push_back_lowercase(cookie_hdr, std::move(cookie_header));
  }

  if constexpr (has_body<Op>) {
    std::string ct = noexport::serialize_body_of(op, ctparams, req.body);
    if (!ct.empty())
      req.headers.push_back_lowercase(content_type_hdr, std::move(ct));
  }

  before_send(op, req);
  return req;
}

namespace noexport {

parse_error unparsed_error(const auto& unparsed, std::string_view what) {
  assert(unparsed.any());
  return parse_error("not all required {} args are present, unparsed fields: {}", what, unparsed.to_string());
}

}  // namespace noexport

// `base_path` - путь из url сервера (например "/v1"), с которого начинается req.path
// если `ParseBody` false req.body не затрагивается (например его ещё нет)
// отдельно body распарсить можно потом parse_body_of
template <an_operation Op, bool ParseBody = true>
[[nodiscard]] error_code from_request(const http_request& req, Op& op, std::string_view base_path = {}) {
  assert(req.method == get_operation_method<Op>());

  error_code ec;

  [[maybe_unused]] std::string_view path = path_and_query(req.path).first;
  if (!path.starts_with(base_path))
    return parse_error("path `{}` does not start with base path `{}`", path, base_path);
  path.remove_prefix(base_path.size());

  if constexpr (has_path_params<Op>) {
    ec = parse_path_params(path, op);
    if (ec)
      return ec;
  }

  if constexpr (has_query_params<Op>) {
    // дополнительные аргументы игнорируются
    param_pairs_parser<param_location_e::query, query_t<Op>> query{.out = op.query};
    ec = visit_query_raw(get_query(req.path),
                         [&](std::string_view k, std::string_view v) { return query.on_pair(k, v); });
    if (!ec)
      ec = query.finish();
    if (ec)
      return ec;
  }

  auto cookies = [&] {
    if constexpr (has_cookie_params<Op>) {
      return param_pairs_parser<param_location_e::cookie, cookies_t<Op>>{.out = op.cookies};
    } else {
      return std::monostate{};
    }
  }();
  auto unparsed_headers = [] {
    if constexpr (has_header_params<Op>) {
      return get_required_bits_mask<headers_t<Op>>();
    } else {
      return std::monostate{};
    }
  }();

  [[maybe_unused]] std::string_view content_type;
  for (auto&& [name, value] : req.headers) {
    if (!is_lowered(name)) [[unlikely]] {
      // привязано к HTTP/2
      ec = parse_error("header name `{}` is not lowered, HTTP/2 requires lower case", name);
      return ec;
    }
    if constexpr (has_body<Op> && ParseBody) {
      // первый хедер content-type выигрывает, как в from_response
      if (content_type.empty() && name == content_type_hdr) {
        content_type = value;
        continue;
      }
    }
    if constexpr (has_cookie_params<Op>) {
      if (name == cookie_hdr) {
        ec = visit_cookies(value,
                           [&](std::string_view k, std::string_view v) { return cookies.on_pair(k, v); });
        if (ec)
          return ec;
        continue;
      }
    }
    if constexpr (has_header_params<Op>) {
      std::optional index = get_field_index<headers_t<Op>>(name);
      if (index) {
        unparsed_headers.set(*index, false);
        ec = visit_field_index<fields_count<headers_t<Op>>()>(
            [&]<size_t I>() { return parse_param_field<param_location_e::header, I>(value, op.headers); },
            *index);
        if (ec)
          return ec;
      }
      continue;
    }
  }
  if constexpr (has_cookie_params<Op>) {
    ec = cookies.finish();
    if (ec)
      return ec;
  }
  if constexpr (has_header_params<Op>) {
    if (unparsed_headers.any())
      return noexport::unparsed_error(unparsed_headers, "header");
  }

  if constexpr (has_body<Op> && ParseBody) {
    ec = parse_body_of(content_type, req.body_strview(), op);
    if (ec)
      return ec;
  }

  return ec;
}

// проверяет метод, путь и content-type на соответствие Op
template <an_operation Op>
[[nodiscard]] bool match_request(const http_request& req, std::string_view base_path = {}) noexcept {
  static_assert(has_path<Op>, "webhook is not received by server");
  if (req.method != get_operation_method<Op>())
    return false;
  std::string_view path = path_and_query(req.path).first;
  if (!path.starts_with(base_path))
    return false;
  path.remove_prefix(base_path.size());
  if (!match_path_pattern<constexpr_string<Op::path_expr.size()>(Op::path_expr)>(path))
    return false;
  if constexpr (has_body<Op>) {
    const std::string* content_type = req.headers.find_content_type();
    if (!content_type)
      return false;
    if constexpr (has_single_body<Op>())
      return match_content_type(Op::body_content_type, *content_type);
    else
      return Op::select_body_type(*content_type, []<typename B>() { return !std::is_void_v<B>; });
  } else {
    return true;
  }
}

namespace noexport {

// тип значения единственного тела `R` (необязательное - в optional)
template <typename R>
using single_body_t = decltype([] {
  using body_t = std::remove_cvref_t<decltype(std::declval<R&>().body)>;
  if constexpr (is_body_required<R>())
    return std::type_identity<body_t>{};
  else
    return std::type_identity<typename body_t::value_type>{};
}())::type;

template <typename B>
using body_wrapper_value_t = std::remove_cvref_t<decltype(get_special_field(std::declval<B&>()))>;

}  // namespace noexport

// у ответа одно тело, и оно - поток: make_response для него не компилируется
template <typename R>
constexpr bool is_stream_only_response = [] {
  if constexpr (has_body<R> && has_single_body<R>())
    return std::is_same_v<noexport::single_body_t<R>, stream_body>;
  else
    return false;
}();

// тело ответа `R` с хедером content-type `content_type` - поток
template <typename R>
[[nodiscard]] constexpr bool is_stream_body_of(std::string_view content_type) {
  if constexpr (!has_body<R>) {
    return false;
  } else if constexpr (has_single_body<R>()) {
    return std::is_same_v<noexport::single_body_t<R>, stream_body> &&
           match_content_type(R::body_content_type, content_type);
  } else {
    return R::select_body_type(content_type, []<typename B>() {
      if constexpr (std::is_void_v<B>)
        return false;
      else
        return std::is_same_v<noexport::body_wrapper_value_t<B>, stream_body>;
    });
  }
}

// хедеры ответа и content-type тела потоком: для ctx.stream_response(rsp.status, make_response_headers(rsp),
// body). Если у ответа несколько тел, медиа тип потока выбирается телом: rsp.body.emplace<..._body>()
template <a_response R>
[[nodiscard]] headers_vector make_response_headers(const R& rsp) {
  headers_vector headers;
  serialize_headers_of(rsp, headers);
  if constexpr (has_body<R>) {
    noexport::visit_body(rsp, [&]<constexpr_string MediaType>(const auto& value) {
      if constexpr (!std::is_same_v<std::remove_cvref_t<decltype(value)>, stream_body>)
        throw serialize_error("body of media type `{}` is not a stream: send it by make_response(rsp)",
                              MediaType.str());
      else
        headers.push_back_lowercase(content_type_hdr, MediaType.str());
    });
  }
  return headers;
}

// использует blank только как заготовку (оптимизация)
template <a_response R>
[[nodiscard]] http_response make_response(const R& rsp, http_response blank,
                                          const content_type_params& ctparams = {}) {
  static_assert(
      !is_stream_only_response<R>,
      "response body is a stream: return ctx.stream_response(rsp.status, make_response_headers(rsp), "
      "body)");
  assert(rsp.status != 0);  // unset
  blank.status = rsp.status;
  blank.headers.clear();
  blank.body.clear();
  serialize_headers_of(rsp, blank.headers);

  if constexpr (has_body<R>) {
    std::string ct = noexport::serialize_body_of(rsp, ctparams, blank.body);
    if (!ct.empty())
      blank.headers.push_back_lowercase(content_type_hdr, std::move(ct));
  }
  return blank;
}

template <a_response R>
[[nodiscard]] http_response make_response(const R& rsp, const content_type_params& ctparams = {}) {
  return make_response(rsp, http_response{}, ctparams);
}

[[nodiscard]] inline http_response bad_request_response(const error_code& ec) {
  http_response rsp{.status = 400};
  std::string body = boost::json::serialize(boost::json::object{
      {"title", "Bad Request"},
      {"status", 400},
      {"detail", ec.message()},
  });
  rsp.headers.push_back_lowercase(content_type_hdr, "application/problem+json");
  rsp.body.assign(body.begin(), body.end());
  return rsp;
}

// `ParseBody` = false: тело уже разобрано потоком, разбираются только статус и хедеры
template <a_response R, bool ParseBody = true>
error_code from_response(const http_response& rawrsp, R& rsp) {
  static_assert(metel::is_decayed_v<R>);

  error_code ec;

  if constexpr (requires { rsp.status = 0; }) {  // не static constexpr status
    if constexpr (requires { R::status_range; }) {
      if (!match_status_range<R::status_range>(rawrsp.status)) {
        return parse_error("status `{}` do not match status range `{}`", rawrsp.status,
                           e2str(R::status_range));
      }
    }
    rsp.status = rawrsp.status;
  }

  [[maybe_unused]] std::string_view content_type;
  auto unparsed = [] {
    if constexpr (has_header_params<R>)
      return get_required_bits_mask<headers_t<R>>();
    else
      return std::monostate{};
  }();

  for (auto&& [name, value] : rawrsp.headers) {
    if (!is_lowered(name)) {
      return validate_error("HTTP/2 requires all header names to be lowercase, name `{}` is not lowercase",
                            name);
    }
    if constexpr (has_body<R> && ParseBody) {
      // первый хедер content-type выигрывает
      if (content_type.empty() && name == content_type_hdr) {
        content_type = value;
        continue;
      }
    }
    if constexpr (has_header_params<R>) {
      std::optional index = get_field_index<headers_t<R>>(name);
      if (index) {
        unparsed.set(*index, false);
        ec = visit_field_index<fields_count<headers_t<R>>()>(
            [&]<size_t I>() { return parse_param_field<param_location_e::header, I>(value, rsp.headers); },
            *index);
        if (ec)
          return ec;
      }
    }
  }
  if constexpr (has_header_params<R>) {
    if (unparsed.any())
      return noexport::unparsed_error(unparsed, "header");
  }
  if constexpr (has_body<R> && ParseBody) {
    ec = parse_body_of(content_type, rawrsp.body_strview(), rsp);
    if (ec)
      return ec;
  }
  return {};
}

// бросается клиентом, если статус ответа не описан для операции (и у неё нет default ответа)
struct unexpected_response : svarg_exception {
  http_response response;

  unexpected_response(http_response rsp, std::string_view operation)
      : svarg_exception("status `{}` is not described for operation `{}`", rsp.status, operation),
        response(std::move(rsp)) {
  }
};

// описанные в спецификации ответы операции: сам ответ, либо структура с вариантом ответов
template <an_operation Op>
using operation_result = typename Op::result_t;

namespace noexport {

template <typename Result, typename T>
[[nodiscard]] Result make_result(T&& v) {
  if constexpr (std::is_same_v<Result, std::decay_t<T>>)
    return std::forward<T>(v);
  else
    return Result{.data = std::forward<T>(v)};
}

}  // namespace noexport

// разбирает ответ операции: выбирает описанный в спецификации ответ по статусу, тело - по content-type, и
// разбирает их. Тело потокового медиа типа - stream_body без данных. Неописанный статус -
// unexpected_response. Статус - HTTP статус ответа, ошибки транспорта бросаются раньше (rethrow_if_bad)
template <an_operation Op>
[[nodiscard]] operation_result<Op> parse_response(http_response& rsp) {
  return Op::visit_response_status(rsp.status, [&]<typename T>() -> operation_result<Op> {
    if constexpr (std::is_void_v<T>) {
      throw unexpected_response(std::move(rsp), type_name<Op>());
    } else {
      T v;
      from_response(rsp, v).rethrow_if_failed();
      return noexport::make_result<operation_result<Op>>(std::move(v));
    }
  });
}

// тело ответа операции со статусом `status` и хедером content-type `content_type` - поток. Ответ выбирается
// по статусу, тело ответа - по content-type, как в спецификации: responses[статус].content[медиа тип]
template <an_operation Op>
[[nodiscard]] constexpr bool is_stream_body_of(int status, std::string_view content_type) {
  return Op::visit_response_status(status, [&]<typename R>() {
    if constexpr (std::is_void_v<R>)
      return false;  // статус не из спецификации
    else
      return is_stream_body_of<R>(content_type);
  });
}

// кусок тела потокового ответа: `status` и `content_type` - какой ответ и тело спецификации идут, `last` -
// последний кусок
using on_stream_part_fn_ptr = hidi::fn_ptr<void(int status, std::string_view content_type,
                                                std::span<const hidi::byte_t> part, bool last)>;

namespace noexport {

template <typename Codec, typename T>
concept has_stream_parser = requires { typename Codec::template stream_parser<T>; };

// куда идут данные тела ответа: колбэк потокового медиа типа, парсер кодека или буфер. Ошибка - исключение:
// hidi прерывает запрос и отдаёт его из send_request
anyany_method2_n(feed_m, feed,
                 (&self, std::string_view part, bool last) requires(self.feed(part, last))->void);

using body_sink = aa::any_with<feed_m>;

struct body_buffer {
  http_body* body;

  void feed(std::string_view part, bool) {
    body->insert(body->end(), part.begin(), part.end());
  }
};

struct stream_part_callback {
  on_stream_part_fn_ptr on_part;
  int status;
  std::string content_type;

  void feed(std::string_view part, bool last) {
    (*on_part)(status, content_type, std::span((const hidi::byte_t*)part.data(), part.size()), last);
  }
};

// R внутри результата операции: сам результат, если ответ один, иначе альтернатива варианта
template <typename R, typename Result>
R& emplace_response(Result& result) {
  if constexpr (std::is_same_v<Result, R>)
    return result;
  else
    return result.data.template emplace<R>();
}

template <typename R, typename Result>
R& get_response(Result& result) {
  if constexpr (std::is_same_v<Result, R>)
    return result;
  else
    return std::get<R>(result.data);
}

// парсер кодека тела ответа `R` с этим content type, если кодек разбирает потоком. Тело выбирается, как в
// parse_body_of, R создаётся в `result`
template <typename R, typename Result>
bool emplace_body_parser(body_sink& sink, Result& result, std::string_view content_type) {
  if constexpr (!has_body<R>) {
    return false;
  } else if constexpr (has_single_body<R>()) {
    using C = codec_for<single_body_media_type_v<R>>;
    using T = single_body_t<R>;
    if constexpr (has_stream_parser<C, T>) {
      if (!match_content_type(R::body_content_type, content_type))
        return false;
      R& r = emplace_response<R>(result);
      if constexpr (is_body_required<R>())
        sink.emplace<typename C::template stream_parser<T>>(content_type, r.body);
      else
        sink.emplace<typename C::template stream_parser<T>>(content_type, r.body.emplace());
      return true;
    } else {
      return false;
    }
  } else {
    return R::select_body_type(content_type, [&]<typename B>() -> bool {
      if constexpr (std::is_void_v<B>) {
        return false;
      } else {
        using C = codec_for<body_wrapper_media_type_v<B>>;
        using T = body_wrapper_value_t<B>;
        if constexpr (has_stream_parser<C, T>) {
          sink.emplace<typename C::template stream_parser<T>>(
              content_type, get_special_field(emplace_response<R>(result).body.template emplace<B>()));
          return true;
        } else {
          return false;
        }
      }
    });
  }
}

// выбирает, куда идут данные тела. true - тело разбирается потоком в `result`
template <an_operation Op>
bool select_body_sink(body_sink& sink, operation_result<Op>& result, http_response& rsp, int status,
                      on_stream_part_fn_ptr on_part) {
  // первый content-type, как в from_response
  const std::string* ct = rsp.headers.find_content_type();
  std::string_view content_type = ct ? std::string_view(*ct) : std::string_view{};
  if (on_part && is_stream_body_of<Op>(status, content_type)) {
    sink.emplace<stream_part_callback>(on_part, status, std::string(content_type));
    return false;
  }
  bool parsed = Op::visit_response_status(status, [&]<typename R>() {
    if constexpr (std::is_void_v<R>)
      return false;  // неописанный статус: тело уйдёт в unexpected_response
    else
      return emplace_body_parser<R>(sink, result, content_type);
  });
  if (!parsed)
    sink.emplace<body_buffer>(&rsp.body);
  return parsed;
}

// тело потокового медиа типа отдаётся в `on_part` (если он есть), тело, которое кодек разбирает потоком, -
// разбирается по мере прихода, остальное собирается и разбирается целиком
template <an_operation Op, typename Ctx>
dd::task<operation_result<Op>, Ctx> receive_response(any_client& client, http_request req,
                                                     on_stream_part_fn_ptr on_part, deadline_t deadline) {
  static_assert(metel::is_decayed_v<Op>);
  hidi::client_request_context ctx;
  http_response rsp;
  operation_result<Op> result;
  body_sink sink;            // выбирается на первом куске данных
  bool body_parsed = false;  // тело уже разобрано в result
  auto on_header = [&](std::string_view name, std::string_view value) {
    // трейлеры и промежуточные ответы могут примешаться, можно обработать в мидлваре
    rsp.headers.push_back(name, value);
  };
  // DATA приходит после HEADERS: статус и content-type уже известны
  auto on_data_part = [&](std::span<const hidi::byte_t> part, bool last) {
    if (!sink)
      body_parsed = select_body_sink<Op>(sink, result, rsp, ctx.status(), on_part);
    sink.feed(std::string_view((const char*)part.data(), part.size()), last);
  };
  hidi::status_t status =
      co_await client.send_request(ctx, &on_header, &on_data_part, std::move(req), deadline);
  status.rethrow_if_bad();
  rsp.status = status.code;
  if (!body_parsed)
    co_return parse_response<Op>(rsp);
  // остались статус и хедеры
  Op::visit_response_status(rsp.status, [&]<typename R>() {
    if constexpr (!std::is_void_v<R>)
      from_response<R, /*ParseBody=*/false>(rsp, get_response<R>(result)).rethrow_if_failed();
  });
  co_return std::move(result);
}

}  // namespace noexport

// отдельно принимает операцию и отдельно make_request чтобы легче контролировать параметры content_type
// бросает исключение при ошибке транспорта, неразобранном ответе и unexpected_response. Тело, кодек которого
// умеет разбирать потоком (JSON), разбирается по мере прихода
// Ctx - контекст возвращаемой задачи (см. svarg --task-context)
template <an_operation Op, typename Ctx = dd::null_context>
[[nodiscard]] dd::task<operation_result<Op>, Ctx> send_request(any_client& client, http_request req,
                                                               deadline_t deadline) {
  return noexport::receive_response<Op, Ctx>(client, std::move(req), nullptr, deadline);
}

// для операций с потоковыми телами ответов. Тело потокового медиа типа (по статусу и content-type) отдаётся в
// `on_part` по мере прихода, любое другое разбирается, как в send_request. Исключения - как у send_request
template <an_operation Op, typename Ctx = dd::null_context>
[[nodiscard]] dd::task<operation_result<Op>, Ctx> send_streaming(any_client& client, http_request req,
                                                                 on_stream_part_fn_ptr on_part,
                                                                 deadline_t deadline) {
  return noexport::receive_response<Op, Ctx>(client, std::move(req), on_part, deadline);
}

}  // namespace svarg::cxx
