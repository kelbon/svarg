# jinja backend

[jinja_backend](../../jinja_backend/) reads svarg IR and renders your own jinja2 templates from it. It does not
generate into any language by itself

```
cd jinja_backend/src
python -m generator.cli --ir api.yaml --templates templates/ --output out/ [--var ns=my_api] [--debug]
```
Requires jinja2 and pyyaml

- `--ir` - svarg IR (YAML or JSON), e.g. the output of svarg-ir
- `--var key=value` - a variable in all templates, can be given several times
- `--debug` - do not delete files on error. By default all files written by this run are deleted

## Templates

The backend uses these user-defined files:
```
templates/
  schema/      # each .j2 is rendered for each schema
  operation/   # for each operation
  webhook/     # for each webhook. If the directory is absent, webhooks are rendered with the operation/ templates
  filters.py   # optional: FILTERS = {"name": function}
  globals.py   # optional: GLOBALS = {"name": value}
```

Each template calls `set_output_path(path)` exactly once, the path is relative to `--output`.
`set_output_path(none)` - no file is created. Renders into the same path are appended to one file in order

```jinja
{{ set_output_path("handlers/" ~ (operation.id | snake_case) ~ ".py") }}
def {{ operation.id | snake_case }}(request):
    ...
```

Available in a template:

- `schema`, `operation` or `webhook` - an [svarg IR](svarg_ir.md) entity. A webhook rendered with a template from
  operation/ is called `operation`
- `ir_kind` - `"schema"`, `"operation"` or `"webhook"`
- variables from `--var`
- the filters and functions of the same name `snake_case`, `camel_case`, `pascal_case`, `upper_case`
- the `indent(width=4, first=False)` filter, empty lines do not get indented

Your own filters and functions with the same names are overridden by the built-in ones. Accessing an undefined variable is an error
