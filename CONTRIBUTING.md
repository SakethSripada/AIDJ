# Contributing

Read [docs/architecture.md](docs/architecture.md) first. For anything larger than a fix, open an issue
before writing code.

## Rules

**The audio thread** never allocates, locks, waits, touches a file or logs. `tests/Allocations.h` checks it.

**One way to do a thing.** The window, controllers and agents go through the booth and the session. If
something can only be done with the mouse, it isn't finished.

**Sound decides.** Test what is heard: render, then measure timing, level and clicks. A feature that changes
how music sounds needs somebody to listen to it as well.

**Fix causes.** A workaround needs a comment that says what it works around and what would let it go. A bug
fix comes with a test that fails without it.

**Keep files focused.** A file much beyond 500 lines usually holds more than one idea.

**Comments** explain why, or a constraint that the code can't show. They don't restate the code.

**Third-party code.** The project is under the AGPL. Libraries need a compatible license and are pinned to a
commit in `cmake/Dependencies.cmake`. List them in [docs/credits.md](docs/credits.md). Don't copy code without
saying where it came from.

## Style

Four spaces, braces on their own line, a space before call parentheses: `foo (bar)`. Types are `PascalCase`,
functions and variables `camelCase`. Names are written out. Spelling is American.

Commit messages have an imperative subject under 72 characters and, where it isn't obvious, a body that says
why.

## Building and testing

```bash
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```

Most of the program doesn't need JUCE. `-DSPRITZ_CORE_ONLY=ON` leaves the window out and builds much faster.
