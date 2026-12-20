# svarg IR

IR is a YAML or JSON file. To see the IR of your spec:

```
svarg-ir -s <specs directory> --optimize -o api.ir.yaml api.yaml
```

For this spec:

```yaml
openapi: 3.1.0
info:
  title: items
  version: "1.0"
paths:
  /items/{id}:
    get:
      operationId: getItem
      parameters:
        - {name: id, in: path, required: true, schema: {type: integer}}
      responses:
        "200":
          description: found
          content:
            application/json:
              schema: {$ref: "#/components/schemas/Item"}
        "404":
          description: no such item
components:
  schemas:
    Item:
      type: object
      required: [id, name]
      properties:
        id: {type: integer}
        name: {type: string, maxLength: 64}
        kind: {type: string, enum: [book, pen]}
```

The IR looks like this:

```yaml
"schemas":
  - "spec": "items"
    "jsonptr": "/components/schemas/Item"
    "name": "Item"
    "type":
      "object":
        "fields":
          - "type":
              "spec": "@integer@"
            "name": "id"
            "required": true
            "declaration_index": 0
          - "type":
              "spec": "items"
              "jsonptr": "/components/schemas/Item/properties/kind"
            "name": "kind"
            "required": false
            "declaration_index": 2
          - "type":
              "spec": "items"
              "jsonptr": "/components/schemas/Item/properties/name"
            "name": "name"
            "required": true
            "declaration_index": 1
  - "spec": "items"
    "jsonptr": "/components/schemas/Item/properties/kind"
    "type":
      "enum":
        "type":
          "spec": "@string@"
        "values":
          - "book"
          - "pen"
  - "spec": "items"
    "jsonptr": "/components/schemas/Item/properties/name"
    "type":
      "fundamental": "string"
    "required":
      - "spec": "items"
        "jsonptr": "/components/schemas/Item/properties/name/constraints"
  - "spec": "items"
    "jsonptr": "/components/schemas/Item/properties/name/constraints"
    "type":
      "constraints":
        "maxLength": 64
"operations":
  - "id": "getItem"
    "spec": "items"
    "servers":
      - "url": "/"
    "path": "/items/{id}"
    "method": "GET"
    "parameters":
      - "location": "path"
        "name": "id"
        "schema":
          "spec": "@integer@"
        "required": true
    "responses":
      - "status": "200"
        "bodies":
          - "contentType": "application/json"
            "schema":
              "name": "Item"
              "spec": "items"
              "jsonptr": "/components/schemas/Item"
            "required": true
      - "status": "404"
    "priority": 0
```

Description of all fields - [ir_object.hpp](../../include/svarg/ir/ir_object.hpp)

## Top level

- `schemas` - all schemas
- `operations` - operations
- `webhooks` - webhooks and callbacks: the same operations, but without `path`
- `specs_meta` - map spec name -> x-* root fields

## Schema

A schema is identified by the pair `spec` (the spec file name without extension) + `jsonptr` (where it is in the spec). Schemas
refer to each other with the same pair (`name` can be added for readability). A reference to a simple type is
`{spec: "@integer@"}`: `@null@`, `@boolean@`, `@integer@`, `@number@`, `@string@`, `@any@` (any value),
`@never@` (no value)

- `name` - present in named schemas (`components/schemas/...`), absent in inline schemas
- `type` - the representation of the value, exactly one of:
  - `fundamental` - `null`, `boolean`, `integer`, `number`, `string`, `any`, `never`
  - `enum` - `type` (reference to the type of the values), `values`, `open` (a value not listed is allowed too)
  - `object` - `fields` (`name`, `type`, `required`, `default_value`, `declaration_index` - index in declaration order),
    `additional_properties` (a reference to a schema or none)
  - `array` - `element`
  - `oneOf`, `anyOf` - `schemas`, `discriminator` (`propertyName`, `mapping`: value -> schema)
  - `allOf` - `schemas`
  - `not` - `type`
  - `constraints` - `minLength`, `maxLength`, `pattern`, `minimum`, `maximum`, `exclusiveMinimum`,
    `exclusiveMaximum`, `multipleOf`, `minItems`, `maxItems`, `uniqueItems`, `minProperties`,
    `maxProperties`. Occurs only as a requirement
- `required` - requirements: schemas that the value must also match, but which do not change its
  representation. E.g. `type: string, maxLength: 64` is a string with a `constraints` requirement
- `meta` - whatever is specific to the specification language and may be useful to a backend, e.g. `svarg-format-hint`
  (`format` from OpenAPI)

## Operation

- `id`, `spec`, `method` (uppercase), `path` (relative to the server), `servers`
- `parameters` - `location` (`path`, `query`, `header`, `cookie`), `name`, `schema`, `required`, `encoding`
  (media type of the value), `auth_related` (an authorization parameter), `default_value`, `meta`
- `bodies` - one body per media type: `contentType`, `schema`, `required`, `membersEncoding` and `membersHeaders`
  (media types and headers of multipart parts)
- `responses` - `status` (`"200"`, `"2XX"`), `headers` (`name`, `schema`, `required`), `bodies`
- `defaultResponse` - the response for any other status
- `priority` - selection order if operation paths are ambiguous (lower - earlier)
