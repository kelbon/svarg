#include <moko3/moko3.hpp>

#include "svarg/backend/cxx/support/common_types.hpp"

// операция повторяет то, что генерирует бекенд: структуры параметров без svarg_parse_tag,
// сначала обязательные поля, затем опциональные

using namespace svarg::cxx;

// доступ к полю по индексу, как у сгенерированных типов (svarg_field<I>)
#define TEST_FIELDS(...)                                                  \
  static constexpr bool svarg_has_field = true;                          \
  template <size_t I>                                                    \
  constexpr decltype(auto) svarg_field(this auto&& self) noexcept {      \
    return std::get<I>(std::tie(__VA_ARGS__));                           \
  }

struct name_t {
  static constexpr parse_tag_e svarg_parse_tag = parse_tag_e::fundamental;

  std::string svarg_implfield;

  static constexpr std::array<constraints_t, 1> svarg_constraints = {{
      constraints_t{.min_length = 2u, .pattern = "^[a-z]+$"},
  }};
};

struct even_t {
  static constexpr parse_tag_e svarg_parse_tag = parse_tag_e::fundamental;

  integer svarg_implfield;

  static constexpr std::array<constraints_t, 1> svarg_constraints = {{
      constraints_t{.multiple_of = bound_t(int64_t(2))},
  }};
};

struct color_t {
  static constexpr parse_tag_e svarg_parse_tag = parse_tag_e::string_enum;

  enum struct svarg_values_e { red, green };
  using enum svarg_values_e;

  static constexpr std::array<std::string_view, 2> values = {"red", "green"};

  svarg_values_e svarg_implfield;
};

// GET /v1/{id}/items/{n}
struct get_item {
  static constexpr parse_tag_e svarg_parse_tag = parse_tag_e::operation;

  static constexpr inline std::string_view method = "GET";

  static constexpr void visit_path(auto&& vtor) {
    vtor.substr("/v1/");
    vtor.param(std::index_sequence<0>{}, "/items/");
    vtor.param(std::index_sequence<1>{});
  }
  static constexpr std::string_view path_expr = "/v1/{id}/items/{n}";

  struct path_t {
    name_t id;
    even_t n;

    using svarg_additional_properties_type = void;

    static constexpr std::array<field_info, 2> svarg_fields = {
        {{.name = "id", .required = true}, {.name = "n", .required = true}}};
    TEST_FIELDS(self.id, self.n)
  };
  struct query_t {
    name_t q;
    std::optional<std::string> s;
    std::optional<color_t> c;

    using svarg_additional_properties_type = void;

    static constexpr std::array<field_info, 3> svarg_fields = {
        {{.name = "q", .required = true}, {.name = "s"}, {.name = "c"}}};
    TEST_FIELDS(self.q, self.s, self.c)
  };
  struct headers_t {
    even_t x_even;
    std::optional<color_t> x_color;

    using svarg_additional_properties_type = void;

    static constexpr std::array<field_info, 2> svarg_fields = {
        {{.name = "x-even", .required = true}, {.name = "x-color"}}};
    TEST_FIELDS(self.x_even, self.x_color)
  };
  struct cookies_t {
    std::optional<std::string> a;
    std::optional<name_t> b;

    using svarg_additional_properties_type = void;

    static constexpr std::array<field_info, 2> svarg_fields = {{{.name = "a"}, {.name = "b"}}};
    TEST_FIELDS(self.a, self.b)
  };

  path_t path;
  query_t query;
  headers_t headers;
  cookies_t cookies;
};

struct item_response {
  static constexpr parse_tag_e svarg_parse_tag = parse_tag_e::response;

  static constexpr int status = 200;

  struct headers_t {
    name_t x_name;

    using svarg_additional_properties_type = void;

    static constexpr std::array<field_info, 1> svarg_fields = {{{.name = "x-name", .required = true}}};
    TEST_FIELDS(self.x_name)
  };
  headers_t headers;

  static constexpr std::string_view body_content_type = "application/json";
  static constexpr bool body_is_required = true;
  even_t body;
};

// PUT /name с необязательным телом
struct put_name {
  static constexpr parse_tag_e svarg_parse_tag = parse_tag_e::operation;

  static constexpr inline std::string_view method = "PUT";
  static constexpr std::string_view path_expr = "/name";

  static constexpr std::string_view body_content_type = "application/json";
  static constexpr bool body_is_required = false;
  std::optional<name_t> body;

  using result_t = item_response;
};

static get_item make_op() {
  get_item op;
  op.path.id.svarg_implfield = "abc";
  op.path.n.svarg_implfield = 4;
  op.query.q.svarg_implfield = "xy";
  op.query.s = "a&b c";
  op.headers.x_even.svarg_implfield = 2;
  op.headers.x_color = color_t{color_t::green};
  op.cookies.b = name_t{"zz"};
  return op;
}

static std::string_view header(const http_request& req, std::string_view name) {
  for (auto& h : req.headers)
    if (h.name() == name)
      return h.value();
  return {};
}

static void set_header(http_request& req, std::string_view name, std::string_view value) {
  for (auto& h : req.headers)
    if (h.name() == name)
      h.hvalue = value;
}

static bool parses(const http_request& req) {
  get_item op;
  return !from_request(req, op, "").failed();
}

TEST("make_request") {
  http_request req = make_request(make_op());
  REQUIRE(req.path == "/v1/abc/items/4?q=xy&s=a%26b%20c");
  REQUIRE(header(req, "x-even") == "2");
  REQUIRE(header(req, "x-color") == "green");
  // отсутствующая первая кука не оставляет разделителя
  REQUIRE(header(req, "cookie") == "b=zz");
}

TEST("request roundtrip") {
  get_item op = make_op();
  op.cookies.a = "1";
  http_request req = make_request(op);
  REQUIRE(header(req, "cookie") == "a=1; b=zz");

  get_item out;
  REQUIRE(!from_request(req, out, "").failed());
  REQUIRE(out.path.id.svarg_implfield == "abc" && out.path.n.svarg_implfield == 4);
  REQUIRE(out.query.q.svarg_implfield == "xy" && out.query.s == "a&b c" && !out.query.c);
  REQUIRE(out.headers.x_even.svarg_implfield == 2 && out.headers.x_color->svarg_implfield == color_t::green);
  REQUIRE(out.cookies.a == "1" && out.cookies.b->svarg_implfield == "zz");
}

TEST("invalid request") {
  http_request req = make_request(make_op());
  REQUIRE(parses(req));

  http_request r = req;
  r.path = "/v1/abc/items/3?q=xy";  // multipleOf в пути
  REQUIRE(!parses(r));
  r.path = "/v1/abc/items/4?q=XY";  // pattern в query
  REQUIRE(!parses(r));
  r.path = "/v1/abc/items/4?s=x";  // нет обязательного q
  REQUIRE(!parses(r));
  r.path = "/v1/abc/items/4?q=xy&unknown=1";  // лишние аргументы игнорируются
  REQUIRE(parses(r));

  r = req;
  set_header(r, "x-color", "blue");
  REQUIRE(!parses(r));
  r = req;
  set_header(r, "cookie", "b=Z");
  REQUIRE(!parses(r));
}

static bool parses(const http_request& req, put_name& op) {
  op = {};
  return !from_request(req, op, "").failed();
}

TEST("request body") {
  put_name op;
  op.body.emplace().svarg_implfield = "abc";
  http_request req = make_request(op);
  REQUIRE(header(req, "content-type") == "application/json");
  REQUIRE(req.body_strview() == R"("abc")");

  put_name out;
  REQUIRE(parses(req, out));
  REQUIRE(out.body && out.body->svarg_implfield == "abc");

  req.headers.set_content_type("Application/JSON; charset=utf-8");
  REQUIRE(parses(req, out));

  req.headers.set_content_type("text/plain");
  REQUIRE(!parses(req, out));

  req.headers.set_content_type("application/json");
  auto set_body = [&](std::string_view b) { req.body.assign(b.begin(), b.end()); };
  set_body(R"("A")");  // pattern
  REQUIRE(!parses(req, out));
  set_body(R"("abc)");  // некорректный JSON
  REQUIRE(!parses(req, out));

  // необязательное тело отсутствует
  req = make_request(put_name{});
  REQUIRE(!req.headers.find_content_type() && req.body.empty());
  REQUIRE(parses(req, out));
  REQUIRE(!out.body);
}

TEST("response") {
  item_response rsp;
  rsp.headers.x_name.svarg_implfield = "ok";
  rsp.body.svarg_implfield = 6;
  http_response raw = make_response(rsp);
  REQUIRE(raw.status == 200);

  item_response out;
  REQUIRE(!from_response(raw, out).failed());
  REQUIRE(out.headers.x_name.svarg_implfield == "ok" && out.body.svarg_implfield == 6);

  http_response bad = raw;
  bad.headers.front().hvalue = "NO";
  REQUIRE(from_response(bad, out).failed());

  bad = raw;
  bad.body.clear();  // обязательное тело
  bad.headers.erase(bad.headers.find("content-type"));
  REQUIRE(from_response(bad, out).failed());
}

REGISTER_TEST_LISTENER(moko3::gtest_listener);
MOKO3_MAIN;
