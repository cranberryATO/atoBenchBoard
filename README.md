# README

## Goal

This project aims to provide CLI commands to access basic hardware functionality on STM32 Nucleo boards.

Provided functionnality would include : configuring and using the GPIOS, ADCs, DACs, PWM.

The project includes a python interface that can automate the CLI commands on a PC connected
to the board ; a small server relay to make the CLI available through a web API ; a web app
to access some of the CLI functions in a user-friendly way.

It is a learning project, more features will be added as I develop them.

## Hardware

Currently the project is developped on a Nucleo-G474RE board and only supports that board. Other
Nucleo boards might be added later.

You will need a serial adapter to access the board, for instance a USB-serial adapter such as a CP2102.

The current project uses two UARTS (LPUART for printf() and USART 1 for the CLI) set by default at 996200 8N1.

USART1_TX is on PC4
USART1_RX is on PC5

On the Nucleo board that's pins TX/D1 and RX/D0 on the ARDUINO CN9 or pins 35 and 37 on ST Morpho connector C10.

## CLI

To connect to the CLI you'll need picocom or your favourite serial com app.

Connect to the CLI through serial :

    picocom -b 996200 /dev/ttyUSB0 (replace /dev/ttyUSB0 with whatever port you use for serial)

## Web app

The project includes a vibe-coded web app that makes access to the CLI more user-friendly.
The web app is composed of :

1. A small web server relay written in Python / FastAPI that exposes the CLI
   on a web API.
2. A frontend built in React / Typescript using Shadcn / Tailwind.
   For python environment the project uses uv.

To run the web app (in dev mode) you need to run both the web server for the API and the Vite server for the frontend.

    cd tools/bench/server
    ATO_CLI_PORT=/dev/ttyUSB0 uv run fastapi dev app.py # replace /dev/ttyUSB0 with the CLI port

    cd tools/bench/ui
    npm install # once
    npm run dev

Then open your web browser on localhost:5173

## Build environment

The project is based on a CMake project generated from CubeMX. It will compile and run on VSCode on Linux
after installing the _STM32CubeIDE for Visual Studio Code_ extension.

## Coding

### Error handling

We don't try to recover from major errors such as OOM or task could not create.
Such errors should trigger a fatalError.
This simplifies the code : functions that are necessary for the system to function normally
are not allowed to return errors, they must fail with fatalError.

### naming

object foo is a typedef struct foo {...} foo_t;
methods prototype is like foo_somemethod(foo_t \*foo, ...);

my objects and files are prefixed with ato\_
struct ato_bar {...} ato_bar_t;
ato_bar_somemethod(ato_bar_t \* bar);

### headers

headers are self-sufficient

### comments

All code and comments in English only.
Comments should be as concise as possible. Prefer self-explanatory code to comments.

### globals / memory allocation

No globals in modules. modules (objects) don't allocate their memory, they expose
their struct in headers to allow for static allocation.

top-level object `ato_app_t` includes all the objects it needs. One single global,
`ato_app_t app` holds all the objects of the app.

objects don't use static variables (except constants) and are reentrant.

Use FreeRTOS static memory allocation rather than heap (heap works but static
is consistent with the app no-heap architecture);

### memory allocation

The app uses static memory allocation but objects could be allocated on the heap.
