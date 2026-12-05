# The concept

svarg converts the specification description languages given as input into svarg IR files (OpenAPI is just one example of such a language)

then svarg IR is converted into the required programming language (e.g. C++)

This is the classic idea of compilers applied to specification languages

GRPC    -> IR

OpenAPI -> IR

...     -> IR

IR -> C++

IR -> Java

IR -> ...

## svarg IR

svarg IR does not depend on the API description language and is much simpler than an openapi description - without complex references, schemas, ambiguities and hacks, so it is easier to work with and to generate code from

The IR format with an example - [svarg IR](svarg_ir.md)

Optimizations and transformations are performed on svarg IR to simplify the resulting code. You can get the IR and play with the optimizations by running svarg-ir (built together with svarg). svarg-ir --help gives all the necessary information

## Writing a frontend

To write your own frontend, it is enough to write a program that produces svarg IR files from your language. A ready example is [frontend/openapi](../../include/svarg/frontend/)

## Writing a backend

A backend takes IR files as input and produces code in the target language. Ready examples: [backend/cxx](../../include/svarg/backend/cxx) and [jinja_backend](jinja_backend.md). jinja_backend contains the code for parsing and serializing svarg IR ported to Python and does not generate into any language by itself, it only lets you define your own jinja templates and make a backend "quick and dirty"

## Writing an svarg IR optimization

An optimization is just svarg IR -> <...> -> svarg IR. The optimizations built into svarg can be found in [svarg/ir/optimization_passes.hpp](../../include/svarg/ir/optimization_passes.hpp)
