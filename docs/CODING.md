# Coding conventions

These conventions apply to the firmware modules, the `ato_*` files.

## Error handling

Major errors, such as running out of memory or failing to create a task, are
not recovered from: they call `fatalError`.

Functions that the system needs in order to work are therefore not allowed to
return an error: they fail with `fatalError`. This keeps the code simple.

## Naming

```c
typedef struct foo {...} foo_t;                  // object foo
void foo_some_method(foo_t *foo, ...);           // method of foo

typedef struct ato_bar {...} ato_bar_t;          // my objects and files are prefixed with ato_
void ato_bar_some_method(ato_bar_t *bar, ...);
```

## Headers

Headers are self-sufficient: each one includes what it needs.

## Comments

- All code and comments are in English.
- Comments are as concise as possible. Self-explanatory code is preferred to
  comments.

## Memory allocation and globals

- **No globals in modules.** Objects don't use static variables, except for
  constants, and are reentrant.
- **Static tables only for hardware and library limits.** They are limited to
  what the hardware has (the number of UARTs or ADCs) and to the constraints of
  third-party libraries (HAL, TinyUSB callbacks).
- **Modules don't allocate their own memory.** They expose their struct in
  their header, so that the caller allocates it, statically or on the heap.
- **A single global holds everything.** The top-level object `ato_app_t`
  contains all the objects of the application, and its one instance,
  `ato_app_t app`, is the only global.
- **FreeRTOS objects are allocated statically.** The heap would work, but
  static allocation is consistent with the rest of the application.
