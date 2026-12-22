#include <moko3/moko3.hpp>

// сгенерировано из generated_api/status_ranges.yaml
#include "status_ranges/client.hpp"
#include "status_ranges/server.hpp"

using status_ranges::getX;

TEST("response is selected by status range") {
  auto parse = [](int status) {
    hidi::http_response rsp{.status = status};
    return svarg::cxx::parse_response<getX>(rsp);
  };
  // точный статус важнее диапазона
  REQUIRE(parse(200).get_if_200());
  REQUIRE(parse(404).get_if_4XX()->status == 404);
  REQUIRE(parse(500).get_if_default()->status == 500);

  getX::response_2XX created;
  created.status = 201;
  created.body.a = "x";
  hidi::http_response raw = svarg::cxx::make_response(created);
  REQUIRE(raw.status == 201);
  getX::result_t result = svarg::cxx::parse_response<getX>(raw);
  REQUIRE(result.get_if_2XX() && result.get_if_2XX()->status == 201 && result.get_if_2XX()->body.a == "x");
}

TEST("status outside of the only range") {
  hidi::http_response rsp{.status = 503};
  REQUIRE(svarg::cxx::parse_response<status_ranges::onlyRange>(rsp).status == 503);
  rsp = hidi::http_response{.status = 200};
  bool thrown = false;
  try {
    (void)svarg::cxx::parse_response<status_ranges::onlyRange>(rsp);
  } catch (svarg::cxx::unexpected_response&) {
    thrown = true;
  }
  REQUIRE(thrown);
}

REGISTER_TEST_LISTENER(moko3::gtest_listener);
MOKO3_MAIN;
