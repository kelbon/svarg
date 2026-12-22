
#include <moko3/moko3.hpp>

#include <print>

#include "svarg/frontend/openapi/generate_ir.hpp"
#include "svarg/ir/optimization_passes.hpp"

#include "svarg/ir/ir_object.hpp"

#include "svarg/backend/cxx/render.hpp"

// без проходов в IR есть все схемы, в том числе простые (их убирает pass_rm_trivial_schemas)
std::unordered_set<std::string> a_jsonptrs{
    "/paths/~1users~1{userId}/get/parameters/1/schema",
    "/components/schemas/User",
    "/components/schemas/UserPatch",
    "/components/schemas/OrderStatusEvent",
    "/paths/~1users~1{userId}/get/parameters/0/schema",
    ("/paths/~1orders/post/callbacks/orderStatus/{$request.body#~1callbackUrl}/post/requestBody/content/"
     "application~1json/schema"),
    "/webhooks/newOrderWebhook/post/requestBody/content/application~1json/schema",
    "/components/responses/NotFound/content/application~1json/schema",
    "/components/requestBodies/OrderCreate/content/application~1json/schema",
    "/components/schemas/User/properties/favoriteItem",
    "/components/schemas/UserPatch/properties/name",
    "/components/schemas/User/properties/id",
    "/components/schemas/User/properties/name",
    "/components/schemas/OrderStatusEvent/properties/status",
    "/components/requestBodies/OrderCreate/content/application~1json/schema/properties/itemId",
    "/components/requestBodies/OrderCreate/content/application~1json/schema/properties/callbackUrl",
    "/components/requestBodies/OrderCreate/content/application~1json/schema/properties/quantity",
    "/webhooks/newOrderWebhook/post/requestBody/content/application~1json/schema/properties/orderId",
    "/webhooks/newOrderWebhook/post/requestBody/content/application~1json/schema/properties/event",
    "/components/parameters/LimitParam/schema",
    "/components/headers/X-Request-Id/schema",
    "/paths/~1users~1{userId}/get/responses/200/headers/X-Rate-Limit/schema",
    "/paths/~1users~1{userId}/get/parameters/0/schema/items",
    "/paths/~1users~1{userId}/parameters/0/schema",
    "/components/schemas/UserPatch/additionalProperties",
    "/components/headers/X-Request-Id/schema/constraints",
    "/components/parameters/LimitParam/schema/constraints",
    "/components/requestBodies/OrderCreate/content/application~1json/schema/properties/itemId/constraints",
    "/components/requestBodies/OrderCreate/content/application~1json/schema/properties/quantity/constraints",
    "/components/responses/NotFound/content/application~1json/schema/constraints",
    "/components/schemas/User/properties/id/constraints",
    "/components/schemas/User/properties/name/constraints",
    "/components/schemas/UserPatch/properties/name/constraints",
    "/paths/~1users~1{userId}/get/parameters/0/schema/items/constraints",
    "/paths/~1users~1{userId}/get/responses/200/headers/X-Rate-Limit/schema/constraints",
    "/webhooks/newOrderWebhook/post/requestBody/content/application~1json/schema/properties/orderId/"
    "constraints",
};

std::unordered_set<std::string> b_jsonptrs{
    "/components/schemas/Item",
    "/components/schemas/Money",
    "/components/schemas/Order",
    "/components/schemas/Error",
    "/paths/~1items~1{itemId}/get/responses/default/content/application~1json/schema",
    "/paths/~1orders~1{orderId}/get/responses/200/content/application~1json/schema",
    "/components/schemas/Item/properties/tags/items",
    "/components/schemas/Item/properties/id",
    "/components/schemas/Item/properties/title",
    "/components/schemas/Item/properties/tags",
    "/components/schemas/Money/properties/amount",
    "/components/schemas/Money/properties/currency",
    "/components/schemas/Order/properties/id",
    "/components/schemas/Order/properties/status",
    "/components/schemas/Error/properties/code",
    "/components/schemas/Error/properties/message",
    "/paths/~1items~1{itemId}/get/parameters/1/schema",
    "/paths/~1orders~1{orderId}/get/parameters/0/schema",
    "/components/schemas/Unused",
    "/components/schemas/Unused/properties/f1",
    "/components/schemas/Unused/properties/f2",
    "/components/schemas/UnusedSelfRecursive",
    "/paths/~1items~1{itemId}/get/responses/200/content/application~1json/schema",
    // сгенерированные через $ref с перекрытым полем
    // т.е. инлайн схемы продублированы, указывает поинтер в объект которого в ямле нет
    "/components/schemas/Order/properties/item/properties/id",
    "/components/schemas/Order/properties/item/properties/tags",
    "/components/schemas/Order/properties/item/properties/title",
    "/components/schemas/Order/properties/item/properties/tags/items",
    "/components/schemas/Order/properties/item",
    "/components/schemas/Error/properties/code/constraints",
    "/components/schemas/Error/properties/message/constraints",
    "/components/schemas/Item/properties/id/constraints",
    "/components/schemas/Item/properties/tags/items/constraints",
    "/components/schemas/Item/properties/title/constraints",
    "/components/schemas/Money/properties/amount/constraints",
    "/components/schemas/Order/properties/id/constraints",
    "/components/schemas/Order/properties/item/properties/id/constraints",
    "/components/schemas/Order/properties/item/properties/tags/items/constraints",
    "/components/schemas/Order/properties/item/properties/title/constraints",
    "/components/schemas/Order/properties/status/constraints",
    "/paths/~1items~1{itemId}/get/parameters/1/schema/constraints",
    "/paths/~1orders~1{orderId}/get/parameters/0/schema/constraints",
    "/paths/~1orders~1{orderId}/get/responses/200/content/application~1json/schema/constraints",
};
using namespace svarg;

static bool expect_json_ptrs(const ir::ir_object& ir, const std::unordered_set<std::string> aptrs,
                             const std::unordered_set<std::string>& bptrs) {
  std::unordered_set<std::string> gota;
  std::unordered_set<std::string> gotb;

  for (auto&& s : ir.schemas.value()) {
    if (s.spec == "api-a")
      gota.insert(std::string(s.jsonptr.escaped()));
    else if (s.spec == "api-b")
      gotb.insert(std::string(s.jsonptr.escaped()));
    else
      return false;
  }
  for (auto&& got : gota) {
    if (!aptrs.contains(got)) {
      std::println("UNEXPECTED A: {}", got);
    }
  }

  for (auto&& got : gotb) {
    if (!bptrs.contains(got)) {
      std::println("UNEXPECTED B: {}", got);
    }
  }
  for (auto&& expected : aptrs) {
    if (!gota.contains(expected)) {
      std::println("NOT FOUND A: {}", expected);
    }
  }
  for (auto&& expected : bptrs) {
    if (!gotb.contains(expected)) {
      std::println("NOT FOUND B: {}", expected);
    }
  }
  return gota == aptrs && gotb == bptrs;
}

TEST("json pointers are correct") {
  // делаем без оптимизаций здесь
  ir::ir_object ir = openapi2ir_raw("./test_api", {"api-a.yaml", "api-b.yaml"});

  REQUIRE(expect_json_ptrs(ir, a_jsonptrs, b_jsonptrs));
}

std::unordered_set<std::string> a_jsonptrs_optimized{
    "/components/schemas/User",
    "/components/schemas/UserPatch",
    "/components/schemas/OrderStatusEvent",
    "/paths/~1users~1{userId}/get/parameters/0/schema",
    ("/paths/~1orders/post/callbacks/orderStatus/{$request.body#~1callbackUrl}/post/requestBody/content/"
     "application~1json/schema"),
    "/webhooks/newOrderWebhook/post/requestBody/content/application~1json/schema",
    "/components/requestBodies/OrderCreate/content/application~1json/schema",
    "/components/schemas/OrderStatusEvent/properties/status",
    "/webhooks/newOrderWebhook/post/requestBody/content/application~1json/schema/properties/event",
    "/paths/~1users~1{userId}/get/parameters/0/schema/items",
    "/components/schemas/User/properties/id",
    "/paths/~1users~1{userId}/parameters/0/schema",
    "/components/headers/X-Request-Id/schema",
    "/components/headers/X-Request-Id/schema/constraints",
    "/components/parameters/LimitParam/schema",
    "/components/parameters/LimitParam/schema/constraints",
    "/components/requestBodies/OrderCreate/content/application~1json/schema/properties/itemId",
    "/components/requestBodies/OrderCreate/content/application~1json/schema/properties/callbackUrl",
    "/components/schemas/User/properties/favoriteItem",
    "/components/requestBodies/OrderCreate/content/application~1json/schema/properties/itemId/constraints",
    "/components/requestBodies/OrderCreate/content/application~1json/schema/properties/quantity",
    "/components/requestBodies/OrderCreate/content/application~1json/schema/properties/quantity/constraints",
    "/components/responses/NotFound/content/application~1json/schema",
    "/components/responses/NotFound/content/application~1json/schema/constraints",
    "/components/schemas/User/properties/id/constraints",
    "/components/schemas/User/properties/name",
    "/components/schemas/User/properties/name/constraints",
    "/components/schemas/UserPatch/properties/name",
    "/components/schemas/UserPatch/properties/name/constraints",
    "/paths/~1users~1{userId}/get/parameters/0/schema/items/constraints",
    "/paths/~1users~1{userId}/get/responses/200/headers/X-Rate-Limit/schema",
    "/paths/~1users~1{userId}/get/responses/200/headers/X-Rate-Limit/schema/constraints",
    "/webhooks/newOrderWebhook/post/requestBody/content/application~1json/schema/properties/orderId",
    "/webhooks/newOrderWebhook/post/requestBody/content/application~1json/schema/properties/orderId/"
    "constraints",
};

std::unordered_set<std::string> b_jsonptrs_optimized{
    "/components/schemas/Item",
    "/components/schemas/Money",
    "/components/schemas/Order",
    "/components/schemas/Error",
    "/components/schemas/Item/properties/tags",
    "/components/schemas/Money/properties/currency",
    "/components/schemas/Unused",
    "/components/schemas/UnusedSelfRecursive",
    // сгенерированные через $ref с перекрытым полем
    // т.е. инлайн схемы продублированы, указывает поинтер в объект которого в ямле нет
    "/components/schemas/Order/properties/item/properties/tags",
    "/components/schemas/Order/properties/item",
    "/components/schemas/Error/properties/code",
    "/components/schemas/Error/properties/code/constraints",
    "/components/schemas/Error/properties/message",
    "/components/schemas/Error/properties/message/constraints",
    "/components/schemas/Item/properties/id",
    "/components/schemas/Item/properties/id/constraints",
    "/components/schemas/Item/properties/tags/items",
    "/components/schemas/Item/properties/tags/items/constraints",
    "/components/schemas/Item/properties/title",
    "/components/schemas/Item/properties/title/constraints",
    "/components/schemas/Money/properties/amount",
    "/components/schemas/Money/properties/amount/constraints",
    "/components/schemas/Order/properties/id",
    "/components/schemas/Order/properties/id/constraints",
    "/components/schemas/Order/properties/item/properties/id",
    "/components/schemas/Order/properties/item/properties/id/constraints",
    "/components/schemas/Order/properties/item/properties/tags/items",
    "/components/schemas/Order/properties/item/properties/tags/items/constraints",
    "/components/schemas/Order/properties/item/properties/title",
    "/components/schemas/Order/properties/item/properties/title/constraints",
    "/components/schemas/Order/properties/status",
    "/components/schemas/Order/properties/status/constraints",
    "/paths/~1items~1{itemId}/get/parameters/1/schema",
    "/paths/~1items~1{itemId}/get/parameters/1/schema/constraints",
    "/paths/~1orders~1{orderId}/get/parameters/0/schema",
    "/paths/~1orders~1{orderId}/get/parameters/0/schema/constraints",
    "/paths/~1orders~1{orderId}/get/responses/200/content/application~1json/schema",
    "/paths/~1orders~1{orderId}/get/responses/200/content/application~1json/schema/constraints",
};

TEST("json pointers are correct (optimized)") {
  ir::ir_object ir = openapi2ir_raw("./test_api", {"api-a.yaml", "api-b.yaml"});
  ir = ir::pass_rm_trivial_schemas(std::move(ir), {}).ir;
  REQUIRE(expect_json_ptrs(ir, a_jsonptrs_optimized, b_jsonptrs_optimized));
}

std::unordered_set<std::string> a_jsonptrs_optimized2{
    "/components/schemas/User",
    "/components/schemas/UserPatch",
    "/paths/~1users~1{userId}/get/parameters/0/schema",
    ("/paths/~1orders/post/callbacks/orderStatus/{$request.body#~1callbackUrl}/post/requestBody/content/"
     "application~1json/schema"),
    "/components/requestBodies/OrderCreate/content/application~1json/schema",
    "/paths/~1users~1{userId}/get/parameters/0/schema/items",
    "/components/schemas/OrderStatusEvent/properties/status",
    "/components/schemas/OrderStatusEvent",
    "/components/schemas/User/properties/id",
    "/paths/~1users~1{userId}/parameters/0/schema",
    "/components/parameters/LimitParam/schema",
    "/components/parameters/LimitParam/schema/constraints",
    "/components/requestBodies/OrderCreate/content/application~1json/schema/properties/itemId",
    "/components/requestBodies/OrderCreate/content/application~1json/schema/properties/callbackUrl",
    "/components/schemas/User/properties/favoriteItem",
    "/components/requestBodies/OrderCreate/content/application~1json/schema/properties/itemId/constraints",
    "/components/requestBodies/OrderCreate/content/application~1json/schema/properties/quantity",
    "/components/requestBodies/OrderCreate/content/application~1json/schema/properties/quantity/constraints",
    "/components/responses/NotFound/content/application~1json/schema",
    "/components/responses/NotFound/content/application~1json/schema/constraints",
    "/components/schemas/User/properties/id/constraints",
    "/components/schemas/User/properties/name",
    "/components/schemas/User/properties/name/constraints",
    "/components/schemas/UserPatch/properties/name",
    "/components/schemas/UserPatch/properties/name/constraints",
    "/paths/~1users~1{userId}/get/parameters/0/schema/items/constraints",
    "/paths/~1users~1{userId}/get/responses/200/headers/X-Rate-Limit/schema",
    "/paths/~1users~1{userId}/get/responses/200/headers/X-Rate-Limit/schema/constraints",
    // используются вебхуком
    "/webhooks/newOrderWebhook/post/requestBody/content/application~1json/schema",
    "/webhooks/newOrderWebhook/post/requestBody/content/application~1json/schema/properties/event",
    "/webhooks/newOrderWebhook/post/requestBody/content/application~1json/schema/properties/orderId",
    "/webhooks/newOrderWebhook/post/requestBody/content/application~1json/schema/properties/orderId/"
    "constraints",
};

std::unordered_set<std::string> a_jsonptrs_optimized_no_exception2{
    "/components/schemas/User",
    "/components/schemas/UserPatch",
    "/paths/~1users~1{userId}/get/parameters/0/schema",
    ("/paths/~1orders/post/callbacks/orderStatus/{$request.body#~1callbackUrl}/post/requestBody/content/"
     "application~1json/schema"),
    "/components/requestBodies/OrderCreate/content/application~1json/schema",
    "/paths/~1users~1{userId}/get/parameters/0/schema/items",
    "/paths/~1users~1{userId}/parameters/0/schema",
    "/components/schemas/User/properties/id",
    "/components/parameters/LimitParam/schema",
    "/components/parameters/LimitParam/schema/constraints",
    "/components/requestBodies/OrderCreate/content/application~1json/schema/properties/itemId",
    "/components/requestBodies/OrderCreate/content/application~1json/schema/properties/callbackUrl",
    "/components/schemas/User/properties/favoriteItem",
    "/components/requestBodies/OrderCreate/content/application~1json/schema/properties/itemId/constraints",
    "/components/requestBodies/OrderCreate/content/application~1json/schema/properties/quantity",
    "/components/requestBodies/OrderCreate/content/application~1json/schema/properties/quantity/constraints",
    "/components/responses/NotFound/content/application~1json/schema",
    "/components/responses/NotFound/content/application~1json/schema/constraints",
    "/components/schemas/User/properties/id/constraints",
    "/components/schemas/User/properties/name",
    "/components/schemas/User/properties/name/constraints",
    "/components/schemas/UserPatch/properties/name",
    "/components/schemas/UserPatch/properties/name/constraints",
    "/paths/~1users~1{userId}/get/parameters/0/schema/items/constraints",
    "/paths/~1users~1{userId}/get/responses/200/headers/X-Rate-Limit/schema",
    "/paths/~1users~1{userId}/get/responses/200/headers/X-Rate-Limit/schema/constraints",
    // используются вебхуком
    "/webhooks/newOrderWebhook/post/requestBody/content/application~1json/schema",
    "/webhooks/newOrderWebhook/post/requestBody/content/application~1json/schema/properties/event",
    "/webhooks/newOrderWebhook/post/requestBody/content/application~1json/schema/properties/orderId",
    "/webhooks/newOrderWebhook/post/requestBody/content/application~1json/schema/properties/orderId/"
    "constraints",
};

std::unordered_set<std::string> b_jsonptrs_optimized2_no_exception{
    "/components/schemas/Error",
    "/components/schemas/Money",
    "/components/schemas/Money/properties/currency",
    "/components/schemas/Order",
    "/components/schemas/Order/properties/item/properties/tags",
    "/components/schemas/Order/properties/item",
    "/components/schemas/Unused",  // <- остаётся (marksed_used)
    "/components/schemas/Error/properties/code",
    "/components/schemas/Error/properties/code/constraints",
    "/components/schemas/Error/properties/message",
    "/components/schemas/Error/properties/message/constraints",
    "/components/schemas/Money/properties/amount",
    "/components/schemas/Money/properties/amount/constraints",
    "/components/schemas/Order/properties/id",
    "/components/schemas/Order/properties/id/constraints",
    "/components/schemas/Order/properties/item/properties/id",
    "/components/schemas/Order/properties/item/properties/id/constraints",
    "/components/schemas/Order/properties/item/properties/tags/items",
    "/components/schemas/Order/properties/item/properties/tags/items/constraints",
    "/components/schemas/Order/properties/item/properties/title",
    "/components/schemas/Order/properties/item/properties/title/constraints",
    "/components/schemas/Order/properties/status",
    "/components/schemas/Order/properties/status/constraints",
    "/paths/~1items~1{itemId}/get/parameters/1/schema",
    "/paths/~1items~1{itemId}/get/parameters/1/schema/constraints",
    "/paths/~1orders~1{orderId}/get/parameters/0/schema",
    "/paths/~1orders~1{orderId}/get/parameters/0/schema/constraints",
    "/paths/~1orders~1{orderId}/get/responses/200/content/application~1json/schema",
    "/paths/~1orders~1{orderId}/get/responses/200/content/application~1json/schema/constraints",
};
std::unordered_set<std::string> b_jsonptrs_optimized2_with_exception{
    "/components/schemas/Order",
    "/components/schemas/Error",
    "/components/schemas/Money/properties/currency",
    "/components/schemas/Order/properties/item/properties/tags",
    "/components/schemas/Money",
    "/components/schemas/Order/properties/item",
    "/components/schemas/Item/properties/tags",
    "/components/schemas/Item",
    "/components/schemas/Unused",               // <- остаётся (marksed_used)
    "/components/schemas/UnusedSelfRecursive",  // именованный, поэтому остаётся
    "/components/schemas/Error/properties/code",
    "/components/schemas/Error/properties/code/constraints",
    "/components/schemas/Error/properties/message",
    "/components/schemas/Error/properties/message/constraints",
    "/components/schemas/Item/properties/id",
    "/components/schemas/Item/properties/id/constraints",
    "/components/schemas/Item/properties/tags/items",
    "/components/schemas/Item/properties/tags/items/constraints",
    "/components/schemas/Item/properties/title",
    "/components/schemas/Item/properties/title/constraints",
    "/components/schemas/Money/properties/amount",
    "/components/schemas/Money/properties/amount/constraints",
    "/components/schemas/Order/properties/id",
    "/components/schemas/Order/properties/id/constraints",
    "/components/schemas/Order/properties/item/properties/id",
    "/components/schemas/Order/properties/item/properties/id/constraints",
    "/components/schemas/Order/properties/item/properties/tags/items",
    "/components/schemas/Order/properties/item/properties/tags/items/constraints",
    "/components/schemas/Order/properties/item/properties/title",
    "/components/schemas/Order/properties/item/properties/title/constraints",
    "/components/schemas/Order/properties/status",
    "/components/schemas/Order/properties/status/constraints",
    "/paths/~1items~1{itemId}/get/parameters/1/schema",
    "/paths/~1items~1{itemId}/get/parameters/1/schema/constraints",
    "/paths/~1orders~1{orderId}/get/parameters/0/schema",
    "/paths/~1orders~1{orderId}/get/parameters/0/schema/constraints",
    "/paths/~1orders~1{orderId}/get/responses/200/content/application~1json/schema",
    "/paths/~1orders~1{orderId}/get/responses/200/content/application~1json/schema/constraints",
};

TEST("json pointers are correct (optimized + rm unused)") {
  ir::ir_object ir = openapi2ir_raw("./test_api", {"api-a.yaml", "api-b.yaml"});
  ir::ir_options opts;
  ir = ir::pass_rm_trivial_schemas(std::move(ir), opts).ir;

  opts.marked_used.insert(ir::schema_ref{
      .name = "Unused",
      .spec = "api-b",
      .jsonptr = "/components/schemas/Unused"_jp,
  });
  ir::ir_object ir2 = ir::pass_rm_unused_schemas(ir, opts).ir;
  REQUIRE(expect_json_ptrs(ir2, a_jsonptrs_optimized2, b_jsonptrs_optimized2_with_exception));
  opts.allow_rm_unused = svarg::ir::remove_category_e::any;
  ir::ir_object ir3 = ir::pass_rm_unused_schemas(ir, opts).ir;
  REQUIRE(expect_json_ptrs(ir3, a_jsonptrs_optimized_no_exception2, b_jsonptrs_optimized2_no_exception));
}

TEST("json repr") {
  openapi_options opts{.ir_opts{.allow_rm_unused = svarg::ir::remove_category_e::noone}};
  // std::print("{}", to_yaml_string(openapi2ir("./test_api", {"api-a.yaml"}, opts)));
  // std::print("{}", to_yaml_string(openapi2ir("./test_api", {"api-b.yaml"})));
  // return;
  ir::ir_object ir = openapi2ir("./test_api", {"api-a.yaml"}, opts);
  // cxx::renderer r(ir, {});
  // r.render2cxx("svarg/build/render_test_result");
  pass_as_json("./test_api/a_expected.yaml", [&](std::string_view data) {
    boost::json::value j = boost::json::parse(data);
    REQUIRE(j == to_json(ir));
    auto ir2 = from_json<ir::ir_object>(j);
    REQUIRE(ir2 == ir);
  });
  ir = openapi2ir("./test_api", {"api-b.yaml"}, opts);
  pass_as_json("./test_api/b_expected.yaml", [&](std::string_view data) {
    boost::json::value j = boost::json::parse(data);
    REQUIRE(j == to_json(ir));
    auto ir2 = from_json<ir::ir_object>(j);
    REQUIRE(ir2 == ir);
  });
  ir = openapi2ir("./test_api", {"d.yaml"}, opts);
  pass_as_json("./test_api/d_expected.yaml", [&](std::string_view data) {
    boost::json::value j = boost::json::parse(data);
    REQUIRE(j == to_json(ir));
    auto ir2 = from_json<ir::ir_object>(j);
    REQUIRE(ir2 == ir);
  });
}

REGISTER_TEST_LISTENER(moko3::gtest_listener);
MOKO3_MAIN;
