# How to use

A typical C++ project uses svarg by adding it via CPM:

```cmake
CPMAddPackage("gh:kelbon/svarg@1.0.0")

svarg_generate_cxx(
    TARGET               api_generated
    SPECS_DIR            ${CMAKE_CURRENT_SOURCE_DIR}/openapi
    OUT_DIR              ${CMAKE_CURRENT_BINARY_DIR}/generated
    SPECS                api.yaml admin/*                  # relative to SPECS_DIR, admin/* - all files in admin recursively

    # these parameters are optional, they map to [svarg CLI arguments](openapi2cxx.md#svarg-cli)

    INCLUDE_DIRS         path/one path/two                 # -I, relative to CMAKE_CURRENT_SOURCE_DIR
    STREAM_CONTENT_TYPES text/abc application/x-ndjson     # --stream-content-type
    FORMATS              string+date=my::date              # --add-format
                         string+uuid=my::uuid
    FILE_PREFIX          "#include \"my_codecs.hpp\""      # --file-prefix
    SOURCES_PER_SPEC     4                                 # --sources-per-spec
    TASK_CONTEXT         my::task_ctx                      # --task-context
    UNIQUE_NAMES         <false/true>                      # --simple-identifiers true/false
    ALLOW_REMOVE         only_inline_schemas               # --allow-remove, default "simple"
)
target_link_libraries(my_app PRIVATE api_generated)
```

Multiple values are separated by spaces, a value with a space goes in quotes:

```cmake
svarg_generate_cxx(
    TARGET               shop_api
    SPECS_DIR            ${CMAKE_CURRENT_SOURCE_DIR}/openapi
    OUT_DIR              ${CMAKE_CURRENT_BINARY_DIR}/generated
    SPECS                users.yaml orders.yaml admin/*  # admin/* - all specs in openapi/admin
    INCLUDE_DIRS         ${CMAKE_CURRENT_SOURCE_DIR}/common ${CMAKE_CURRENT_SOURCE_DIR}/third_party/specs
    STREAM_CONTENT_TYPES text/event-stream application/x-ndjson
    FORMATS              string+date=my::date string+uuid=my::uuid "integer+unix-time=std::chrono::sys_seconds"
    FILE_PREFIX          "#include \"my_codecs.hpp\""  # a single line: include several headers from it
    SOURCES_PER_SPEC     4
)
```

The `svarg_generate_cxx` function takes care of the dependencies, the list of generated files and correct regeneration after the specs change, and it tracks exactly which spec changes actually affect the generation

## OpenAPI support

 ✔ any `$ref`s and any number of spec files, `$ref` with additional fields

 ✔ `anyOf`, `oneOf`, `allOf`, `not`. `allOf` is supported both as "inheritance" and as a merge of schemas

 ✔ OAuth2 and other kinds of authorization (generated in C++ as optional parameters - checking them is the server's job, convenient in [hooks](cxx_client.md#hooks))

 ✔ recursive schemas

 ✔ format - including [any custom ones](cxx_format.md)

 ✔ custom [media types](cxx_media_types.md) (content-type)

 ✔ `path`, `header`, `cookie`, `query` parameters

 ✔ parameter `style` and `explode`: `simple`, `form`, `label`, `matrix`, `spaceDelimited`, `pipeDelimited`, `deepObject`

 ✔ default responses

 ✔ constraints `minLength`/`maxLength`, `pattern` (ECMAScript), `minimum`/`maximum`/`exclusive*`, `multipleOf`, `minItems`/`maxItems`, `uniqueItems`, `minProperties`/`maxProperties`. The `--ignore-requirements` option disables the checks

 ✔ complex schemas with only required and other ways to express a requirement with a schema

 ✔ `type: ["string", "null"]`

 ✔ `discriminator` and `mapping`

 ✔ `callbacks` and `webhooks` - generated as schemas, sent by the user

 ✔ `nullable` sends `null` for an empty value (on receive the parser treats it as equivalent to an absent field)

 ✔ `additionalProperties`: `false`, `true` or a schema

 ✔ a schema given as `true`/`false` is supported too

 ✔ OpenAPI files in JSON format

## Not supported

 ✘ Swagger 2.0 (it can be converted to OpenAPI 3, e.g. with [swagger2openapi](https://github.com/Mermade/oas-kit))

 ✘ `if`/`then`/`else`, `patternProperties` and the like in JSON Schema, which nobody supports or uses, are ignored

## Extensions

#### x-name-hint

Gives a proper name to the generated structure

Example:
```yaml
    OrderStatusEvent:
      type: object
      properties:
        status:
          type: string
          enum: [pending, shipped, delivered]
          x-name-hint: orderStatusEvent_e
```

## What the generated C++ code supports

The generated clients and servers use [hidi](https://github.com/kelbon/hidi)

✔ HTTP/2

✔ SSL/TLS

✔ streaming sending by the server, streaming receiving of data by the client

✔ for large specs the .cpp can be split into any number of parts (`SOURCES_PER_SPEC`) to speed up compilation

#### If you get build errors

(most likely on Windows) about nasm not being installed or the `CMAKE_ASM_*` variable not being set:

Make sure nasm is installed - it is needed for openSSL

```cpp
choco install nasm
-- OR
winget install nasm
```

If the error persists, enable_language in CMake probably conflicts with boost context (which might have come to you via boost asio)

Solution (for Windows):

```cmake
if (WIN32)
  set(BOOST_CONTEXT_IMPLEMENTATION winfib CACHE STRING "Boost.Context implementation (fcontext, ucontext, winfib)" FORCE)
endif()
```

## svarg CLI

The svarg cli converts OpenAPI (YAML/JSON) specifications to C++, svarg-ir converts only up to the svarg IR level, and svarg-ir-cxx converts IR -> C++ code

```
svarg -s <specs directory> -o <code directory> [options] api.yaml [other specs...]
```

Specs from the command line are looked up in `-s` (then in `-I`), `$ref`s - relative to the file they are written in

The same in two steps, via IR:

```
svarg-ir -s <specs directory> --optimize -o api.ir.yaml [spec reading options] api.yaml
svarg-ir-cxx -o <code directory> [C++ generation options] api.ir.yaml
```

svarg-ir accepts the spec reading options (`-s`, `-I`, `--allow-remove`, `--allow-network-refs`,
`--references-max-recursion-depth`), svarg-ir-cxx - the options that affect the generated code (except `--allow-remove`).
Both have `--depfile`, svarg-ir-cxx has `--dry-run`. Unlike svarg, optimization is off by default in them

Options that affect the generated code:

| Option | Default | What it does |
|---|---|---|
| `--optimize` | `true` | simplifies schemas before generation (fewer types) |
| `--simple-identifiers` | `true` | false adds a guarantee that the names of the generated types do not clash with each other |
| `--unsetted-additional-properties` | `true` | if `additionalProperties` is not set, is it true or false? |
| `--sources-per-spec N` | `1` | into how many `.cpp` files the code of each spec is split (to speed up compilation) |
| `--stream-content-type` | | streaming response media types |
| `--file-prefix` | | text at the beginning of every header, e.g. `#include` for your own codecs and hooks |
| `--task-context` | | task context: server handlers and client `send` return `dd::task<T, context>` (e.g. for tracing). The type is declared in `--file-prefix` |
| `--add-format` | | C++ type of a format: `string+date=my::date`, see [formats](cxx_format.md) |
| `--ignore-requirements` | | do not check schema constraints and requirements: less code, incomplete validation |
| `--allow-remove` | `only_inline_schemas` | which schemas the optimization may remove: `noone`, `only_inline_schemas`, `simple`, `any` |

Other options:

| Option | Default | What it does |
|---|---|---|
| `--out` (`-o`) | | directory for the generated code |
| `--specs-dir` (`-s`) | current directory | specs directory |
| `--include-dirs` (`-I`) | | additional directories to look for specs in |
| `--allow-network-refs` | `false` | `$ref` by URL (`https://...`), svarg must be built with `SVARG_ENABLE_NETWORK_REFS`. `svarg_generate_cxx` enables it by itself if svarg is built with this option |
| `--references-max-recursion-depth` | `50` | maximum nesting depth of `$ref` |
| `--depfile` | | write a depfile: which of the read specs the generated `.cpp` files depend on (for `DEPFILE` in CMake) |
| `--dry-run` | | generate nothing, only write the list of files to `generated_files.txt` |
| `--help` (`-h`) | | list of all options |
