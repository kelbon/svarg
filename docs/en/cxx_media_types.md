## Reusing the parsers and serializers of another media type

```cpp
// states that "application/vnd.github.object" behaves like "application/json"
template <>
struct svarg::cxx::media_type_base<"application/vnd.github.object"> {
  static constexpr std::string_view value = "application/json";
};
// states that all codecs ending with "+kv" behave like "application/json"
template <>
struct svarg::cxx::media_type_base<"+kv"> {
  static constexpr std::string_view value = "application/json";
};
// by default +json, +xml codecs already refer to json/xml respectively
```

The specializations must be visible in all generated files, don't forget to add them to `FILE_PREFIX`

## Your own format

A codec is a struct with two functions:

```cpp
struct my_xml_codec {
  // media_type - without parameters, content-type parameters can be added to params, the data goes to the end of out
  template <typename T>
  static void serialize(const T& value, std::string_view media_type, svarg::content_type_params& params,
                        hidi::http_body& out);
  // content_type - the whole header value
  template <typename T>
  static svarg::error_code parse(std::string_view content_type, std::string_view data, T& out);
};

template <>
struct svarg::cxx::media_codec<"application/xml"> : my_xml_codec {};
```

A codec can also parse as a stream - then the client parses the response body with it as it arrives, without
collecting it whole (the built-in JSON does exactly that):

```cpp
  template <typename T>
  using stream_parser = my_xml_parser<T>;

// the parser has: a constructor (std::string_view content_type, T& out), out - by reference, last - the last chunk.
// An error is an exception (svarg::parse_error, svarg::validate_error), the request is aborted
void feed(std::string_view part, bool last);
```

The codec is chosen like this: `media_codec<media type>`, then the codec of the base media type (`media_type_base` of the media
type, then of its suffix), then the built-in one. Media types are lowercase. To traverse the fields of an object, a codec has `FOR_EACH_FIELD_INDEX_OF(T)`,
`get_field_name<I, T>()`, `get_field<I>(obj)`, see `test/generated_api/test_codecs.hpp` for an example.

## Streaming media type

Whether a request is streaming or not is determined by the media type. By default only `application/octet-stream` is streaming, your own are added with the `STREAM_CONTENT_TYPES` option


An example of streaming sending and receiving can be found [here for the client](../../examples/cxx_stream_client/) and [here for the server](../../examples/cxx_stream_server/)
