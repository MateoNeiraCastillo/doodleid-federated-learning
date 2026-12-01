# DoodleID

DoodleID recognizes **who** drew a doodle. Each person draws a secret doodle on one of several laptops, and the laptops train one shared neural network together with **federated learning**: the doodles never leave the laptop where they were drawn, only the model weights travel over TCP.

Everything is written in C: the neural network, the network protocol, the multithreaded server and the graphics (with [raylib](https://www.raylib.com/)).

## Requirements

- A C compiler (Clang or GCC) and CMake 3.20 or newer
- macOS or Linux (on Linux, raylib needs the X11 and OpenGL development packages)
- Internet the first time you build, so CMake can download raylib

## Build and test

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

## Usage

All laptops must be on the same network. Run every command from the repository folder.

**1. Draw the doodles** (on each laptop, numbered 1, 2, 3...):

```bash
./build/doodleid_draw <laptop-number>
```

Two people per laptop type their name and draw their doodle 15 times (Enter saves, C clears).

**2. Start the server** (on the laptop connected to the projector):

```bash
./build/doodleid_server <port> <laptops> <people> <rounds>
# example: ./build/doodleid_server 5555 4 8 20
```

**3. Connect each laptop:**

```bash
./build/doodleid_client <server-ip> <port>
```

On a Mac, `ipconfig getifaddr en0` shows the server's IP. Use `127.0.0.1` if the client runs on the server laptop.

Training starts when all laptops have joined. When it finishes, press **Space** in the server window and draw a doodle to see who drew it.

**Demo mode:** `./build/doodleid_server --demo` loads the last trained model and opens the recognition screen directly.

All files are stored in `data/`, which is not uploaded to GitHub.

## Project structure

```
src/nn/          neural network (forward pass, backpropagation, save/load)
src/training/    evaluation and training epochs
src/data/        doodle centering and doodle/name files
src/protocol/    TCP messages: framing, byte order, validation
src/server/      server: one thread per laptop, federated averaging
src/client/      client: trains on local doodles and sends updates
src/app/         raylib windows: drawing app and live dashboard
tools/           train_local, trains on one laptop with Quick, Draw! data
tests/           unit tests (network, protocol, dataset)
```

## Team

Mateo Neira, Parth Deshmukh, Jay Shankarpure, David Suarez
