## Formats

`format` applies to `string`, `integer`, `number` or `object` and is passed to `FORMATS` (`svarg_generate_cxx`) in this format:

`<type>+<format>=<C++ type>`

For example:

`string+date=my::date`

`object+abc=my::abc` - the object schema is rendered as `my::abc` as is. The other properties are ignored in this case

Example:

```yaml
  # FORMATS object+point=my::point
  Point:
    type: object
    format: point
  # the C++ code will have `using Point = my::point`
```

Supported by default: `int32`, `int64`, `float`,`double`.

Your own type needs specializations (to avoid ODR problems, the header with them is better included via `FILE_PREFIX`):

```cpp
// text: parameters, form fields, text/plain, multipart parts
template <>
struct svarg::cxx::to_text_value<my::date> {
  std::string operator()(const my::date&) const;
};
template <>
struct svarg::cxx::from_text_value<my::date> {
  svarg::error_code operator()(std::string_view, my::date&) const;
};
// JSON
template <>
struct svarg::to_json_value<my::date> {
  boost::json::value operator()(const my::date&) const;
};
template <>
struct svarg::from_json_value<my::date> {
  svarg::error_code operator()(const boost::json::value&, my::date&) const;
};
```

`application/json` bodies are written directly into the buffer, without `boost::json::value`: the value is traversed with `to_tokens` events (see `to_tokens.hpp`), and `json_writer` writes JSON from them. A type without its own `to_tokens` specialization is traversed via `to_json_value`, which is slower. Direct traversal:

```cpp
template <>
struct svarg::cxx::to_tokens<my::date> {
  static void operator()(const my::date& v, auto& w) {
    w.on_string(svarg::cxx::to_text_value<my::date>{}(v));
  }
};
```

Custom formats disable the checks for `minimum`, `pattern` and the like
