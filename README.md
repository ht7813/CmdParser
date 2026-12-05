# CmdParser v2

> **⚠️ IMPORTANT: This is v2 (breaking changes from v1)**
> 
> CmdParser v2 introduces several breaking changes to improve API design and POSIX compliance.
> If you're upgrading from v1, please read [MIGRATION.md](MIGRATION.md) for detailed upgrade instructions.
> 
> **📌 Note for all developers (Windows, Linux, macOS):**
> As of commit `431d5f844`, all source files have been normalized to **LF (Unix-style) line endings**.
> This change does not affect the API or ABI, but ensures consistent builds across all platforms.
> - **Windows**: Please set `git config core.autocrlf true` **before** pulling this update.
> - **Linux/macOS**: No action required.
> - **Reviewers**: Use `git blame -w` to ignore whitespace changes.
> 
> For v1 users, please stick with the v1 branch/tag.

A lightweight C++ CLI command parser library supporting subcommands, positional arguments, flag arguments, and type-safe parameter retrieval.

## Features

- **Subcommand support** - Register nested commands like `git commit`, `git push`
- **Multiple argument types** - Positional arguments, optional arguments, and boolean flags
- **Type-safe retrieval** - Get arguments with automatic type conversion
- **Custom type converters** - Register converters for user-defined types ✨ NEW in v2
- **Alias support** - Create command aliases (e.g., `ci` → `commit`)
- **Parameter aliases** - Create aliases for arguments (e.g., `-m` → `--message`) ✨ NEW in v2
- **POSIX `--` support** - Stop parsing options, treat rest as positional arguments ✨ NEW in v2
- **Unclosed quote detection** - Clear error messages for syntax errors ✨ NEW in v2
- **Help generation** - Built-in help text support
- **Exception handling** - Clear error messages for syntax errors

## Quick Start

### Installation

Copy `cmdparser.hpp` into your project include directory or next to your source files.

### Basic Usage

```cpp
#include "cmdparser.hpp"
#include <iostream>

int main(int argc, char* argv[]) {
    using namespace cmdparser;

    CommandParser parser("mycli");

    // Register a command
    parser.registerCommand("greet")
        .description("Greet someone")
        .argument<std::string>("-n")  // Named argument
        .execute([](CommandArgument& args) -> bool {
            std::string name = args.get<std::string>("-n");
            std::cout << "Hello, " << name << "!" << std::endl;
            return true;
        });

    try {
        return parser.parse(argc, argv) ? 0 : 1;
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }
}
```

### Compile and Run

```bash
g++ -std=c++17 -o mycli main.cpp
./mycli greet -n World
# Output: Hello, World!
```

## API Reference

### CommandParser

```cpp
CommandParser parser("program_name");
```

| Method | Description |
|--------|-------------|
| `registerCommand(name)` | Register a new command, returns `CommandRegister` |
| `registerAlias(alias, command)` | Create alias for existing command |
| `parse(argc, argv)` | Parse standard main() arguments |
| `parse(cmdLine)` | Parse command line string |

### CommandRegister

Chainable builder for command configuration:

```cpp
parser.registerCommand("cmd")
    .description("Description text")
    .argument<T>("name")           // Required named argument
        .alias("alias")            // Alias
        .argDescription("description") // Description for argument
    .argumentOptional<T>("name")   // Optional named argument
        .defaultValue("value")     // Default Value
    .flag("name")       // Flag argument (boolean)
    .positional<T>("name")          // Required positional argument
    .positionalOptional<T>("name")  // Optional positional argument
    .execute(handler);
```

### CommandArgument

Access parsed arguments in your handler:

```cpp
execute([](CommandArgument& args) -> bool {
    // Named arguments
    std::string value = args.get<std::string>("arg_name");
    bool flag = args.has("flag_name");
    
    // Positional arguments
    std::string pos = args.getPositional<std::string>(0);
    size_t count = args.positionalCount();
    
    // Check existence
    if (args.has("optional_arg")) {
        // ...
    }
    
    return true; // Return bool to show command execution result
});
```

## Examples

### Example 1: Git-like Commit Command

```cpp
parser.registerCommand("commit")
    .description("Commit changes")
    .argument<std::string>("--message")           // Required message
        .alias("-m")
    .flag("--all")                             // Optional all flag
        .alias("-a")
    .positional<std::string>("file")        // Required file
    .execute([](CommandArgument& args) -> bool {
        std::string message = args.get<std::string>("--message");
        bool all = args.has("--all");
        std::string file = args.getPositional<std::string>(0);
        
        std::cout << "Committing: " << file << std::endl;
        std::cout << "Message: " << message << std::endl;
        std::cout << "All: " << (all ? "yes" : "no") << std::endl;
        return true;
    });
```

Usage:
```bash
mycli commit -m "Initial commit" README.md
mycli commit -a -m "Update all" .
```

### Example 2: Push Command with Optional Arguments

```cpp
parser.registerCommand("push")
    .description("Push to remote")
    .flag("--force")
        .alias("-f")
    .argumentOptional<std::string>("--remote")
        .alias("-r")
    .positional<std::string>("branch")
    .execute([](CommandArgument& args) -> bool {
        std::string branch = args.getPositional(0);
        bool force = args.has("--force");
        std::string remote = args.has("--remote") 
            ? args.get<std::string>("--remote") 
            : "origin";

        std::cout << "Pushing to " << remote << "/" << branch;
        if (force) std::cout << " (force)";
        std::cout << std::endl;
        return true;
    });
```

Usage:
```bash
mycli push main
mycli push --remote origin --force feature-branch
```

### Example 3: Command Aliases

```cpp
parser.registerCommand("commit")
    .description("Commit changes")
    // ... arguments ...

parser.registerAlias("ci", "commit");  // 'ci' is now alias for 'commit'
```

Usage:
```bash
mycli ci -m "Quick commit" file.txt
```

### Example 4: Parse Command Line String

```cpp
// Useful for embedded shells or REPLs
bool result = parser.parse("commit -m \"Fix bug\" main.cpp");
```

## Argument Types

The library stores values in `std::any` and ships converters for these common types:

| Type | Usage | Description |
|------|-------|-------------|
| `std::string` | `.argument<std::string>("-n")` | String values |
| `int`, `long`, `long long`, unsigned variants, `float`, `double`, `long double`, `size_t` | `.argument<int>("--port")` | Numeric values |
| `bool` | `.flag("-v")` | Boolean flags |

Type conversion is performed when calling `args.get<T>()`.

## Custom Type Converters

Register a converter for your own type and it works everywhere a built-in type
does — `.argument<T>()`, `.positional<T>()`, `.defaultValue()` and `args.get<T>()`:

```cpp
#include "cmdparser.hpp"

struct Point { int x, y; };

Point parsePoint(const std::string& s) { /* parse "(x,y)" */ }
std::string pointToString(const Point& p) { /* -> "(x,y)" */ }

int main(int argc, char** argv) {
    // Register before any parse() call. The stringify callback is optional:
    // by default operator<< is used, or "<type>" if the type is not streamable.
    cmdparser::registerConverter<Point>(parsePoint, pointToString);

    cmdparser::CommandParser parser("app");
    parser.registerCommand("draw")
        .argument<Point>("--point")
        .argumentOptional<Point>("--origin").defaultValue(Point{0, 0})
        .execute([](cmdparser::CommandArgument& args) {
            Point p = args.get<Point>("--point");
            return true;
        });
    return parser.parse(argc, argv) ? 0 : 1;
}
```

API (also available as `ArgumentValue::registerConverter<T>`):

| Function | Description |
|---|---|
| `registerConverter<T>(parse)` | Register `T parse(const std::string&)`; uses `operator<<` for output |
| `registerConverter<T>(parse, stringify)` | Also supply `std::string stringify(const T&)` |
| `unregisterConverter<T>()` | Remove the converter; returns `true` if one existed |
| `hasConverter<T>()` | Check whether a converter is registered |

Notes:

- Registration is global and should be done **before** any `parse()` call.
- Registering an existing type (including a built-in one) overrides it.
- `parse` should return `T` and may throw; exceptions propagate to the caller.
- Callbacks must be copyable (`std::function` is used internally), and `T` must be
  copy-constructible so it can be stored in `std::any`.
- `.defaultValue()` serializes with the registered `stringify`, so it round-trips
  through the registered `parse` — make sure the two formats agree.
- See [examples/4-custom.cpp](examples/4-custom.cpp) for a complete example.

## Exception Handling

```cpp
try {
    parser.parse(argc, argv);
} catch (const exceptions::UnknownCommand& e) {
    // Command not found
} catch (const exceptions::MissingRequiredArgument& e) {
    // Required argument missing
} catch (const exceptions::InvalidCommandSyntax& e) {
    // Other Syntax errors (missing args, invalid format)
} catch (const std::exception& e) {
    // Other errors
}
```

## Building

### Requirements
- C++17 or later
- Standard library only (no external dependencies)

### Compilation

```bash
# Simple compilation
g++ -std=c++17 -o myapp main.cpp

# With optimizations
g++ -std=c++17 -O2 -o myapp main.cpp
```

## Architecture

```
CommandParser
    └── Command (registered commands)
            ├── ArgumentDef (parameter definitions)
            └── Handler (executed function)
    └── CommandArgument (parsed values)
            ├── Named args (unordered_map)
            └── Positional args (vector)
```

## License

This project is licensed under the MIT License.
See the [LICENSE](LICENSE) file for details.