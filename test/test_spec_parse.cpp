#include "svarg/frontend/openapi/openapi.hpp"
#include <moko3/moko3.hpp>
#include "svarg/to_json_value.hpp"
#include "svarg/frontend/openapi/generate_ir.hpp"
#include "svarg/utils/json_pretty.hpp"
#include <format>
#include <fstream>
#include <stdexcept>

#include "svarg/ir/ir_object.hpp"
#include "svarg/utils/json_text.hpp"

#ifdef SVARG_ENABLE_NETWORK_REFS
  #include <latch>
  #include <thread>

  #include <hidi/h2server.hpp>
#endif

TEST("json is an yaml") {
  std::string json = R"({"name":"Alice","age":30,"tags":["dev","cpp"]})";
  std::string out = svarg::yaml2json(json);
  REQUIRE(boost::json::parse(json) == boost::json::parse(out));
}

TEST("yaml with document marker") {
  // так начинается, например, спека GitHub
  REQUIRE(boost::json::parse(svarg::yaml2json("---\na: 1\n")) == boost::json::parse(R"({"a": 1})"));
  bool thrown = false;
  try {
    (void)svarg::yaml2json("---\na: 1\n---\nb: 2\n");
  } catch (std::exception&) {
    thrown = true;
  }
  REQUIRE(thrown);
}

TEST("generate ir from openapi") {
  svarg::ir::ir_object o = svarg::openapi2ir(
      std::filesystem::current_path(),
      {"./test_specs/TS29510_Nnrf_NFDiscovery.yaml", "./test_specs/TS29571_CommonData.yaml"},
      {.ir_opts = {.allow_rm_unused = svarg::ir::remove_category_e::noone}});

  REQUIRE(o.schemas && o.schemas->size() == 2124);
  REQUIRE(o.operations && o.operations->size() == 6);
  REQUIRE(o.webhooks && o.webhooks->size() == 1);
}

TEST("generate ir with allofs") {
  // сложный случай с allOf когда должно сработать объединение в один объект
  svarg::ir::ir_object o =
      svarg::openapi2ir(std::filesystem::current_path(), {"./test_specs/TS26512_EventExposure.yaml"},
                        {.ir_opts = {.allow_rm_unused = svarg::ir::remove_category_e::noone}});

  REQUIRE(o.schemas && o.schemas->size() == 188);
  REQUIRE(!o.operations);
  REQUIRE(!o.webhooks);
}

TEST("operations with the same method and path shape") {
  // /a/{x} и /a/{y} - один путь (path-templating), вторая операция не должна молча пропасть
  svarg::write_into("conflicting_paths.yaml", R"(
openapi: 3.1.0
info: {title: c, version: "1"}
servers: [{url: /}]
paths:
  /a/{x}:
    get:
      operationId: one
      parameters: [{name: x, in: path, required: true, schema: {type: string}}]
      responses: {"200": {description: ok}}
  /a/{y}:
    get:
      operationId: two
      parameters: [{name: y, in: path, required: true, schema: {type: string}}]
      responses: {"200": {description: ok}}
)");
  std::string error;
  try {
    (void)svarg::openapi2ir(std::filesystem::current_path(), {"./conflicting_paths.yaml"}, {});
  } catch (std::exception& e) {
    error = e.what();
  }
  REQUIRE(error.contains("conflicts with"));
}

TEST("callbacks with the same method") {
  // у калбеков нет пути, они различаются по id
  svarg::write_into("same_method_callbacks.yaml", R"(
openapi: 3.1.0
info: {title: cb, version: "1"}
servers: [{url: /}]
paths:
  /sub:
    post:
      operationId: sub
      responses: {"200": {description: ok}}
      callbacks:
        onA:
          '{$request.body#/a}':
            post:
              operationId: cbA
              responses: {"200": {description: ok}}
        onB:
          '{$request.body#/b}':
            post:
              responses: {"200": {description: ok}}
)");
  svarg::ir::ir_object o =
      svarg::openapi2ir(std::filesystem::current_path(), {"./same_method_callbacks.yaml"}, {});
  REQUIRE(o.webhooks && o.webhooks->size() == 2);
}

TEST("discriminator with inline schemas is ignored") {
  // как POST /repos/{owner}/{repo}/check-runs в спеке GitHub
  svarg::write_into("inline_discriminator.yaml", R"(
openapi: 3.0.3
info: {title: d, version: "1"}
paths: {}
components:
  schemas:
    Run:
      type: object
      discriminator: {propertyName: status}
      oneOf:
        - properties: {status: {enum: [completed]}}
          required: [status, conclusion]
        - properties: {status: {enum: [queued, in_progress]}}
)");
  svarg::openapi_options opts;
  opts.ir_opts.enable_optimizations = false;
  svarg::ir::ir_object o =
      svarg::openapi2ir(std::filesystem::current_path(), {"./inline_discriminator.yaml"}, opts);
  bool found = false;
  for (const svarg::ir::schema& s : *o.schemas) {
    if (const auto* oneof = s.type.if_oneof()) {
      found = true;
      REQUIRE(!oneof->discriminator);
    }
  }
  REQUIRE(found);
}

TEST("several types with object and array") {
  // OpenAPI 3.1, как custom-property-value в спеке GitHub; null - это nullable, items может не быть
  svarg::write_into("several_types.yaml", R"(
openapi: 3.1.0
info: {title: t, version: "1"}
paths: {}
components:
  schemas:
    Multi:
      type: [string, array, object, "null"]
      properties:
        a: {type: integer}
      required: [a, b]
    NoItems:
      type: array
)");
  svarg::openapi_options opts;
  opts.ir_opts.enable_optimizations = false;
  svarg::ir::ir_object o = svarg::openapi2ir(std::filesystem::current_path(), {"./several_types.yaml"}, opts);
  auto get = [&](std::string_view ptr) -> const svarg::ir::schema& {
    for (const svarg::ir::schema& s : *o.schemas)
      if (s.jsonptr.escaped() == ptr)
        return s;
    throw std::runtime_error(std::string(ptr));
  };
  const auto* anyof = get("/components/schemas/Multi").type.if_anyof();
  REQUIRE(anyof && anyof->schemas.size() == 3);
  const auto* arr = get("/components/schemas/Multi/@array").type.if_array();
  REQUIRE(arr && arr->element.is_fundamental(svarg::ir::fundamental_e::any));
  // b только в required - обязательное поле any
  const auto* obj = get("/components/schemas/Multi/@object").type.if_object();
  REQUIRE(obj && obj->fields.size() == 2 && obj->find_field("b") && obj->find_field("b")->required &&
          obj->find_field("b")->type.is_fundamental(svarg::ir::fundamental_e::any));
  const auto* no_items = get("/components/schemas/NoItems").type.if_array();
  REQUIRE(no_items && no_items->element.is_fundamental(svarg::ir::fundamental_e::any));
}

TEST("error location") {
  // место ошибки - JSON указатель места ссылки и сама схема, на которую ссылаются
  svarg::write_into("error_location.yaml", R"(
openapi: 3.1.0
info: {title: t, version: "1"}
paths:
  /a/{x}:
    get:
      parameters: [{name: x, in: path, required: true, schema: {type: string}}]
      responses:
        "200":
          description: ok
          content:
            application/json:
              schema:
                $ref: '#/components/schemas/Bad'
components:
  schemas:
    Bad:
      type: [string, foo]
)");
  std::string error;
  try {
    (void)svarg::openapi2ir(std::filesystem::current_path(), {"./error_location.yaml"}, {});
  } catch (std::exception& e) {
    error = e.what();
  }
  REQUIRE(error.contains("#/paths/~1a~1{x}/get/") &&
          error.contains("in error_location.yaml#/components/schemas/Bad: "));
}

TEST("spec is searched in specs dir") {
  // одноимённый файл уровнем выше specs dir не должен подменять спеку
  std::filesystem::create_directories("specs_subdir");
  svarg::write_into("same_name.yaml", "openapi: 3.1.0\ninfo: {title: wrong, version: '1'}\npaths: {}\n");
  svarg::write_into("specs_subdir/same_name.yaml", R"(
openapi: 3.1.0
info: {title: right, version: "1"}
paths: {}
components:
  schemas:
    S: {type: object}
)");
  svarg::ir::ir_object o =
      svarg::openapi2ir(std::filesystem::current_path() / "specs_subdir", {"same_name.yaml"}, {});
  REQUIRE(o.schemas && o.schemas->size() == 1);
}

// схема в IR как JSON по спеке и указателю
static const boost::json::object& ir_schema(const boost::json::value& ir, std::string_view spec,
                                            std::string_view ptr) {
  for (const boost::json::value& s : ir.at("schemas").as_array())
    if (s.at("spec").as_string() == spec && s.at("jsonptr").as_string() == ptr)
      return s.as_object();
  throw std::runtime_error(std::format("no schema {}#{}", spec, ptr));
}

static const boost::json::value& field_ref(const boost::json::object& schema, std::string_view name) {
  for (const boost::json::value& f : schema.at("type").at("object").at("fields").as_array())
    if (f.at("name").as_string() == name)
      return f.at("type");
  throw std::runtime_error(std::format("no field {}", name));
}

TEST("$ref: overrides and references remapped across files") {
  // lib.yaml находится только через include dir. У каждого файла своя схема Local
  std::filesystem::create_directories("remap/specs");
  std::filesystem::create_directories("remap/lib");
  svarg::write_into("remap/specs/main.yaml", R"(
openapi: 3.1.0
info: {title: m, version: "1"}
paths: {}
components:
  schemas:
    Local: {type: string, maxLength: 3}
    # тип создаётся здесь (первая ссылка с перекрытием), а перекрытие properties написано в mid.yaml:
    # его '#/...' - это mid.yaml
    UsesLib:
      $ref: 'mid.yaml#/components/schemas/Mid'
      maxProperties: 5
    ViaLib: {$ref: 'lib.yaml#/components/schemas/Wrapper'}
    # тип создаётся здесь, но '#/...' внутри Wrapper - это lib.yaml
    Extended: {$ref: 'lib.yaml#/components/schemas/Wrapper', maxProperties: 1}
    Base: {type: string}
    Narrow: {$ref: '#/components/schemas/Base', maxLength: 2}
    # перекрытия всей цепочки ссылок складываются
    Chain: {$ref: '#/components/schemas/Narrow', minLength: 1}
)");
  svarg::write_into("remap/specs/mid.yaml", R"(
openapi: 3.1.0
info: {title: mid, version: "1"}
paths: {}
components:
  schemas:
    Local: {type: string, maxLength: 7}
    Mid:
      $ref: 'lib.yaml#/components/schemas/Wrapper'
      properties:
        extra: {$ref: '#/components/schemas/Local'}
)");
  svarg::write_into("remap/lib/lib.yaml", R"(
openapi: 3.1.0
info: {title: l, version: "1"}
paths: {}
components:
  schemas:
    Local: {type: integer, minimum: 5}
    Wrapper:
      type: object
      properties:
        inner: {$ref: '#/components/schemas/Local'}
)");
  svarg::openapi_options opts;
  opts.include_dirs = {std::filesystem::current_path() / "remap/lib"};
  opts.ir_opts.enable_optimizations = false;
  opts.ir_opts.allow_rm_unused = svarg::ir::remove_category_e::noone;
  boost::json::value ir =
      svarg::to_json(svarg::openapi2ir(std::filesystem::current_path() / "remap/specs", {"main.yaml"}, opts));

  auto ref = [](std::string_view spec, std::string_view ptr) {
    return boost::json::value{{"name", "Local"}, {"spec", spec}, {"jsonptr", ptr}};
  };
  REQUIRE(field_ref(ir_schema(ir, "main", "/components/schemas/UsesLib"), "extra") ==
          ref("mid", "/components/schemas/Local"));
  REQUIRE(field_ref(ir_schema(ir, "lib", "/components/schemas/Wrapper"), "inner") ==
          ref("lib", "/components/schemas/Local"));
  REQUIRE(field_ref(ir_schema(ir, "main", "/components/schemas/Extended"), "inner") ==
          ref("lib", "/components/schemas/Local"));
  auto constraints = [&](std::string_view ptr) {
    return ir_schema(ir, "main", std::string(ptr) + "/constraints").at("type").at("constraints");
  };
  REQUIRE(constraints("/components/schemas/Narrow") == boost::json::parse(R"({"maxLength": 2})"));
  REQUIRE(constraints("/components/schemas/Chain") ==
          boost::json::parse(R"({"minLength": 1, "maxLength": 2})"));
}

TEST("$ref with overrides inside the schema it refers to") {
  // копия Node с перекрытым полем снова содержит такую же ссылку на Node
  svarg::write_into("recursive_override.yaml", R"(
openapi: 3.1.0
info: {title: t, version: "1"}
paths: {}
components:
  schemas:
    Node:
      type: object
      properties:
        left:
          $ref: "#/components/schemas/Node"
          x-test: 1
)");
  svarg::ir::ir_object o =
      svarg::openapi2ir(std::filesystem::current_path(), {"./recursive_override.yaml"}, {});
  // Node.left - копия Node с x-test, а left копии ссылается на неё же
  constexpr std::string_view copy = "/components/schemas/Node/properties/left";
  REQUIRE(o.schemas && o.schemas->size() == 2);
  for (const svarg::ir::schema& s : *o.schemas)
    REQUIRE(s.type.if_object()->find_field("left")->type.jsonptr->escaped() == copy);
}

TEST("parse_spec") {
  svarg::openapi_options options;
  svarg::openapi_object o1 = svarg::parse_spec_file("./test_specs/TS29510_Nnrf_NFDiscovery.yaml", options);
  svarg::openapi_object o2 = svarg::parse_spec_file("./test_specs/TS29510_Nnrf_NFManagement.yaml", options);
  (void)o1, (void)o2;

  // пока просто должно распарситься
}

TEST("raw_refs") {
  svarg::openapi_options options;
  std::filesystem::path p = "./test_raw_links_specs/openapi/openapi.yaml";
  boost::json::value v;
  svarg::pass_as_json(p, [&](std::string_view str) { v = boost::json::parse(str); });
  v = svarg::resolve_raw_references(std::move(v), p, options);
  svarg::write_into("mdamda.json", svarg::to_json_text(v));
  svarg::openapi_object o = svarg::parse_spec(std::move(v), options);
  svarg::write_into("mdamdaout.json", svarg::to_json_text(o));
}

#ifdef SVARG_ENABLE_NETWORK_REFS

struct schemas_server : hidi::h2server {
  using hidi::h2server::h2server;

  std::string_view common = R"(
type: object
properties:
  person:
    $ref: "./person.yaml"
)";
  std::string_view person = R"(
type: object
properties:
  name:
    type: string
)";

  dd::task<hidi::http_response> handle_request(hidi::http_request req, hidi::request_context) override {
    if (req.path == "/schemas/common.yaml")
      co_return hidi::http_response{.status = 200, .body = hidi::http_body(std::span(common))};
    if (req.path == "/schemas/person.yaml")
      co_return hidi::http_response{.status = 200, .body = hidi::http_body(std::span(person))};
    co_return hidi::http_response{.status = 404};
  }
};

TEST("network links") {
  // svarg загружает ссылку блокирующе, поэтому сервер работает в своём потоке
  std::latch listening(1);
  std::jthread server_thread([&](std::stop_token stop) {
    schemas_server server(hidi::server_ssl_context_ptr(nullptr));
    server.listen(hidi::server_endpoint{.addr = {boost::asio::ip::address_v4::loopback(), 47321}});
    listening.count_down();
    while (!stop.stop_requested())
      server.ioctx().poll();
  });
  listening.wait();

  constexpr std::string_view api = R"(
openapi: "3.1.0"
info:
  title: Test API
  version: "1.0.0"
paths:
  /person:
    get:
      responses:
        "200":
          description: OK
          content:
            application/json:
              schema:
                $ref: "http://127.0.0.1:47321/schemas/common.yaml"
)";

  svarg::openapi_options options;
  options.resolve_url_refs = true;
  boost::json::value o = svarg::to_json(svarg::parse_yaml_spec(api, ".", options));
  REQUIRE(o.at_pointer("/paths/~1person/get/responses/200/content/application~1json/schema") ==
          boost::json::parse(R"({"type": "object", "properties": {"person": {"type": "object",
                                  "properties": {"name": {"type": "string"}}}}})"));

  options.resolve_url_refs = false;
  try {
    (void)svarg::parse_yaml_spec(api, ".", options);
    FAIL();
  } catch (std::exception&) {
    //
  }
}
#endif

REGISTER_TEST_LISTENER(moko3::gtest_listener);
MOKO3_MAIN;
