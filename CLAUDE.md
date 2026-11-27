# CLAUDE.md

## Project

This is a Nucleo-G474RE STM32 projetc.
The project is generated with CubeMX, for CMake, to be used on VSCode.

## Modification of code

Don't modify the code unless asked to.

## Language

All code and comments in English only.

## Error handling

We don't try to recover from major errors such as OOM or task could not create.
Such errors should trigger a fatalError.
This simplifies the code : functions that are necessary for the system to function normally
are not allowed to return errors, they must fail with fatalError.

## naming

object foo is a typedef struct foo {...} foo_t;
methods prototype is like foo_somemethod(foo_t \*foo, ...);

my objects and files are prefixed with ato\_
struct ato_bar {...} ato_bar_t;
ato_bar_somemethod(ato_bar_t \* bar);

## headers

headers are self-sufficient

## comments

Comments should be as concise as possible. Prefer self-explanatory code to comments.
