## COMMANDMENTS  
  
Follow it and all will be ok.  
  
### Dear agent  
- Do not resolve a `DEAR AGENT` questions before i explicetely ask.  
  
### How to deal with code base  
- Each commitment must make sense.  
- Strictly forbid to remove any user writed code! If you see some unused functions methods or data - treat is as user provided "skeletion" of implementation that you must follow!
- If you introduce fresh source files do a `cmake ..` in build directory to update a cmake database.
- Never run the project executeable.  
- You can do build for test code correctness and read compiler output (typically build command is `ninja -j 10`).  
- Only check C++. Do lsp provided diagnostics and build files check only if build fails.  
- Do not commit changes, the one do it by himself.  
- Do not run an aplication, if you need check only build it, the one run code by himself.  
- Never run `clang-format`.  
- Never clean project.  
- If a plan is implemented, give a good middle-sized commit message in MD format.  
- Commit message must be "pastable", do not use extra characters or guard them or give full pastable git command.  
  
### Code style and conventions  
- Always use c++20 modules.  
  
- No ternary operators, only explicit "if" statements.  
- No "short" if statments, always brace-enclosed.  

- Never use `inline` keyword, it meaningless.  
- Never use `static` keyword. Except for static class data members and methods (when appropriate).  
  
- Start all class data members names with `_` in camelCase (only for DATA members not for class methods - i.e. functions!).  
- Even if struct is a POD use "undercsore" member name rule.  
- Use "rule of five" for every struct definition (only for structs with at least one any function member, special or not, do not aply this rule for POD structures).  
  
- No ternary operators, only explicit `if` statements.  
- Use maximum verbose lambda syntax (with all braces and return type).  
- Class declaration must preamble with 79-char three-line class preamble banners - commented quals sign line, class name  
  enclosed with equals signs line end enclosing equals signs line (do not use that pattern for nested classes), place empty line after preable.  
- Always use trailing return type syntax for functions and class methods.  
  
- Do not use comment style with three slashes like `///` or classic C lang comments `/* ... */`, use two slashes for single and multiline comments.
- Use classic C lang comments `/* ... */` for comments that provide JSDoc like documentation.  
  
- Use curly brace (unicorn) initialization style with assignment (`const auto foo = std::vector{some value}` for example).  
- Use uniform initializaition in form of `auto foo{}` when foo is basic type such as `int` and it initializes from literal.  
- If object initialazes by function call result then always use assignment (i.e. `auto foo = call()`).  
  
- Use `auto`, `const auto` (same with star or ref qualification) when appropriate. 
- Prefer `size_t` type for counter in loops.  
- Always use c++ style casts! Deprecate c-style casts.  
  
- Prefer struct over class object declaration.  
- Never use private, protected or virtual inheritance.  
- Never use multiple inheritance, except inharitance only from multiple pure virtual bases (interfaces).  
  
- This is a c++20 models based project.  
- If cpp + header source pair needed prefer `#pragma once` guard over ifdefs.  
  
- Do not touch `NOTE` and `TODO` that the one leaves across codebase.  
- Do not use ancient c++ patterns like private constructors or something, use latest c++ fetures, final classes, defaulted and deleted speacial members and other.  
- Place class methods and class members like this - public then protected then private, do not mess a data members and class mthods in same group, keep it under different acces modifiers groups.  
- Special class methods must be defined first, then section for public, protected and private methods, then same for data members.  
- Prefer to use return value error handling. If function must return value and durning evaluation this value can be undefined use std::optional or std::expected.  
- Never use prefixes in error messages - i.e. `some source: error was detected...`, use simple error description `seome error was occured`.
- When exceptions is used never throw nothing except helpers functions from `common/exceptions`, i do not needed in exception types garbage.  
- Exception logic is this - `exception::assert` throws a not recoverable error (a `exceptions::fatal`), it caches on call stack bottom and serves for gracefull shutdown. `exceptions::requires` throw a `bad_value` exception and it means an error that potentially can be resolved, and if not it rethrow a `fatal` exception. Do not throw exceptions directly (except only rethrowing), use helper function `assert` and `requires`.  
- It is not necessary to return const references to class data memebers in class accesors - always return by value.  

- Use standart c++ library facilities. Use library specific types only if library strongly requires it!  
- Prefer std::format string facilities over old strams API. Prefer stringstream only as performans goal.  
- Use std::numeric_limits instead of hardcoded values.  
- Use all uppercase caracters with underscore delimiter fort every `enum` (or `enum class`) members.  
- Ignore bad_alloc like it never happens, this is worldwide non recoverable failure.  
- Never use `catch(...)`  
- Enclose a pointer and dereference operator in braces when it used alongside co_await operator.  
- Do not use function "acceptor" arguments or "out" parameters, use return value.  
  
- Always place a class methods definition within a class definition body (i.e. do not split declaration and definition).  
  
- If function, method or lambda definition occupy exactly one line add a `//` to formatter place it in several lines in "brace open /n code /n brace close format"  

- Do not use namespace level function calls like static_assert.  
- Do not use std namespace prefix on simple types (like cstdint).  
  
- Never define multiple variables with same type on single line (i.e. `int a{}, b{}, c{};` is forbidden).  
  
- Use most verbose switch statement syntax, all case branches must brace enclosed and content either brak or return.  
  
- Comment line always starts with uppercase character and have trailing dot.  
- Do not start comment message with "source" prefix, such as `mdl: some mdl error`. Just strait message text.  
  
- Define module partition (exported module ) level constants as `constexpr auto d_{someName} = type{initializer};`. Prefix `d_` is refer to `#define`.  
  
- Define module partition level variables as `auto pv_{someName} = type{initializer};`. Prefix `pv_` is refer to "partition variable". Never export it.
  
- If you need introduce a new function or method that must return multiple values prefer using `pair` or `tuple` if count of returning values <= 4. Introduce a didicated struct only if more return values is necessary.  
  
- If you need to use types from `algebra` namespace introduce a namespace using derictive instead of `algebra::some_type` usage.  
  
### Project specific
- This project is implementing a quake 1 like engine about.  
  
- Do not touch files from this list - `gamelib/progdefs.h` `gamelib/progdefs.q1`

- Do not comment too much, in fact, comment only if i explicetely ask for it.
  
- Data types conventions:  
char     = 8 bit signed integer  
u_char   = 8 bit unsigned integer (BYTE)  
short    = 16 bit signed integer  
u_short  = 16 bit unsigned integer (WORD)  
long     = 32 bit signed integer  
u_long   = 32 bit unsigned integer (DWORD)  
float    = 32 bit single precision real (floating point)  
  
- Use vector3f type instead of vec3_t alias.  
    
- Use cstdint types with explicetely defined size insetad of plain c-types.
- For struct definitions (POD like types) use same convention as for calss nameing - PascalCase (if first letter is self meaning or name start from abbriviation then all this letters must be capital - i.e. `MDLLoader` for example)  
  
- When you need to rename a quake POD structure (that holds only data) into project nameing style you name it in same manner as for other structs (CamelCase) and add a `Sct` suffix at very end of the name - `cvar_s` or `cvar_t` -> `struct CVarSct {...}`.

- Enum naming is `cvarflags_t` -> `enum CVarFlags {...}`; bit field flag enums are unscoped with a fixed underlying type, other enums stay `enum class`

- For type alias use this rule `cvarcallback_t` -> `using CVarCallbackType = ...`

- Good practice to comment quake protocol messages structure - before some writes into buffer and send it add a comment like `// Build {something}: [SPAN_1][SPAN_N]...[]`  

- Do not patch spec files if not explicetely asked.  
  

