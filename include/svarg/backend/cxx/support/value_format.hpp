// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 kelbon (github.com/kelbon)

#pragma once

#include <string>
#include <string_view>

#include <boost/json/parse.hpp>

#include "svarg/errors.hpp"
#include "svarg/utils/media_types.hpp"
#include "svarg/backend/cxx/support/codec.hpp"
#include "svarg/backend/cxx/support/concepts.hpp"
#include "svarg/backend/cxx/support/nonbody.hpp"
#include "svarg/backend/cxx/support/json_stream.hpp"
#include "svarg/backend/cxx/support/json_writer.hpp"

// встроенные кодеки значений (json_codec, raw_codec) и медиа типы свойств: параметр с `content:`, поле
// form-urlencoded тела, часть multipart

namespace svarg::cxx {

namespace noexport {

template <typename T>
constexpr bool plain_value = has_to_text_value<T> && has_from_text_value<T>;
template <typename T>
constexpr bool plain_value<std::optional<T>> = plain_value<std::remove_cv_t<T>>;
template <typename T>
constexpr bool plain_value<metel::box<T>> = plain_value<std::remove_cv_t<T>>;

}  // namespace noexport

// значение, которое кодируется текстом (а не json)
template <typename T>
constexpr bool is_plain_value = noexport::plain_value<std::remove_cv_t<T>>;

// свойство multipart тела, у которого в encoding описаны хедеры части. Вне multipart (JSON) это просто
// `value`, хедеры игнорируются
template <typename T, typename Headers>
struct part {
  Headers headers;
  T value;

  bool operator==(const part&) const = default;
};

// в JSON часть - просто значение
template <typename T, typename H>
struct from_tokens<part<T, H>> {
  static tokens_consumer operator()(part<T, H>& v, sax_token& tok, dd::with_stack_resource r) {
    return from_tokens_subobject(v.value, tok, r);
  }
};

template <typename T>
constexpr bool is_part = false;

template <typename T, typename H>
constexpr bool is_part<part<T, H>> = true;

template <typename T>
struct part_value : std::type_identity<T> {};

template <typename T, typename H>
struct part_value<part<T, H>> : std::type_identity<T> {};

// медиа тип значения, если он не указан (encoding без contentType): text/plain для простых значений,
// application/json для остальных, как и в OpenAPI
template <typename T>
constexpr std::string_view default_media_type() {
  return is_plain_value<T> ? "text/plain" : "application/json";
}

template <size_t I, typename T>
using deoptional_field_type =
    std::remove_cvref_t<decltype(deoptional(get_field<I>(std::declval<std::remove_cv_t<T>&>())))>;

// медиа тип свойства I объекта T (поле form/multipart тела): encoding.contentType или по умолчанию
template <typename T, size_t I>
constexpr std::string_view field_media_type() {
  if constexpr (constexpr std::string_view enc = get_field_encoding<I, T>(); !enc.empty()) {
    return enc;
  } else {
    using F = deoptional_field_type<I, T>;
    return default_media_type<typename part_value<F>::type>();
  }
}

// то же как constexpr_string, для codec_for
template <typename T>
constexpr auto default_media_type_v =
    constexpr_string<default_media_type<T>().size()>(default_media_type<T>());

template <typename T, size_t I>
constexpr auto field_media_type_v =
    constexpr_string<field_media_type<T, I>().size()>(field_media_type<T, I>());

template <typename T, size_t I>
constexpr auto field_encoding_v =
    constexpr_string<get_field_encoding<I, T>().size()>(get_field_encoding<I, T>());

struct json_codec {
  template <typename T>
  static void serialize(const T& value, std::string_view, content_type_params&, http_body& out) {
    to_json_raw(value, out);
  }
  template <typename T>
  [[nodiscard]] static error_code parse(std::string_view content_type, std::string_view data, T& out) {
    try {
      json_stream_parser<T>(content_type, out).feed(data, /*last=*/true);
    } catch (parse_error& e) {
      return std::move(e);
    } catch (validate_error& e) {
      return std::move(e);
    }
    return {};
  }
  template <typename T>
  using stream_parser = json_stream_parser<T>;
};

// значение как есть (text/plain "abc", а не "\"abc\""), для медиа типов без своего кодека
struct raw_codec {
  template <typename T>
  static void serialize(const T& value, std::string_view, content_type_params&, http_body& out) {
    check<T>();
    append(out, to_text(value));
  }
  template <typename T>
  [[nodiscard]] static error_code parse(std::string_view, std::string_view data, T& out) {
    check<T>();
    return from_text(data, out);
  }

 private:
  template <typename T>
  static consteval void check() {
    static_assert(
        is_plain_value<T>,
        "media type without codec (text/plain, application/octet-stream...) requires string, number, "
        "boolean or enum schema. For other schemas specialize svarg::cxx::media_codec "
        "for this media type (see codec.hpp)");
  }
};

// параметр с `content:` (encoding поля не пуст) кодируется его кодеком, остальные - как текст
template <size_t FieldIndex, typename T>
std::string serialize_nonbody_field(const T& f) {
  if constexpr (!get_field_encoding<FieldIndex, T>().empty())
    return encode_value<field_encoding_v<T, FieldIndex>>(deoptional(get_field<FieldIndex>(f)));
  else  // вызывается только если филд присутствует
    return to_text(deoptional(get_field<FieldIndex>(f)));
}

// обратное к serialize_nonbody_field
template <size_t FieldIndex, typename T>
[[nodiscard]] error_code parse_nonbody_field(std::string_view value, T& f) {
  if constexpr (!get_field_encoding<FieldIndex, T>().empty())
    return decode_value<field_encoding_v<T, FieldIndex>>(value, get_field<FieldIndex>(f));
  else
    return from_text(value, get_field<FieldIndex>(f));
}

}  // namespace svarg::cxx
