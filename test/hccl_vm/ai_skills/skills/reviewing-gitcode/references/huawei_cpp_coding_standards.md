# Huawei C++ Coding Standards

This reference document contains Huawei's C++ coding standards for code review.

## Overview

These coding standards are based on Huawei's internal C++ coding specifications and best practices. Code reviews should ensure compliance with these standards.

## Naming Conventions

### File Naming
- Header files: `.h` or `.hpp` extension
- Source files: `.cc` or `.cpp` extension
- File names should be in lowercase with underscores: `my_class.h`, `my_class.cc`

### Class Naming
- Use PascalCase (UpperCamelCase): `class MyClass {}`
- Abbreviations should be fully capitalized: `class HTTPClient {}`

### Variable and Function Naming
- Local variables: `snake_case` - `my_variable`
- Member variables: `snake_case_` (trailing underscore) - `member_variable_`
- Member functions: `PascalCase` - `GetValue()`
- Parameters: `snake_case` - `input_param`

### Constants and Macros
- Constants: `kPascalCase` - `const int kMaxValue = 100;`
- Macros: `UPPER_SNAKE_CASE` - `#define MAX_SIZE 100`

### Namespace Naming
- `lower_snake_case` - `namespace my_namespace {}`

## Formatting Standards

### Indentation
- Use 4 spaces for indentation
- Do NOT use tabs

### Line Length
- Maximum line length: 120 characters

### Braces
- Opening brace on the same line (K&R style):
  ```cpp
  if (condition) {
      // code
  }

  class MyClass {
  public:
      MyClass();
  };
  ```

### Spacing
- Space after keywords: `if (`, `while (`, `for (`, `switch (`
- Space around operators: `a + b`, `a == b`, `a = b`
- No space after function name: `myFunction(param)`
- Space after comma: `function(a, b, c)`

## Header File Standards

### Include Guards
- Use `#pragma once` instead of include guards
- Or use traditional include guards:
  ```cpp
  #ifndef PROJECT_DIR_FILE_H_
  #define PROJECT_DIR_FILE_H_

  // content

  #endif  // PROJECT_DIR_FILE_H_
  ```

### Include Order
1. Corresponding header file (if .cc file)
2. C system headers
3. C++ standard library headers
4. Third-party library headers
5. Project headers

Example:
```cpp
#include "my_class.h"

#include <unistd.h>

#include <algorithm>
#include <string>

#include <glog/logging.h>

#include "project/other_header.h"
```

## C++ Standards

### Use C++11 Features
- Use `auto` for type deduction where appropriate
- Use `nullptr` instead of `NULL` or `0`
- Use `override` and `final` keywords
- Use range-based for loops
- Use smart pointers (`std::unique_ptr`, `std::shared_ptr`)

### Use C++17 Features
- `std::optional` for optional values
- `std::string_view` for string references
- Structured bindings

## Code Organization

### Class Layout
1. Public member functions
2. Protected member functions
3. Private member functions
4. Public member variables (avoid when possible)
5. Protected member variables (avoid when possible)
6. Private member variables

### Access Control
- Prefer private members over protected
- Minimize public member variables

## Common Coding Rules

### Memory Management
- Use smart pointers for automatic memory management
- Avoid raw `new` and `delete`
- Use `std::make_unique` and `std::make_shared`

### Const Correctness
- Mark member functions as `const` if they don't modify object state
- Use const references for read-only function parameters: `const std::string&`
- Use const for local variables that are not modified

### Error Handling
- Use exceptions for error handling
- Validate input parameters
- Use `DCHECK`, `CHECK` from glog for assertions in debug builds

### Comments
- Use `//` for single-line comments
- Use `/* */` for multi-line comments
- Comment non-obvious logic
- Add function header comments for complex functions:
  ```cpp
  // Brief description
  //
  // Detailed description if needed
  // @param param1 Description of parameter
  // @return Description of return value
  ReturnType FunctionName(ParamType param1);
  ```

### Code Readability
- **Variable Naming**: Use descriptive names that clearly indicate purpose
  - Avoid single-letter variables except for loop counters
  - Use `is/has/can` prefix for boolean variables: `isValid`, `hasData`, `canExecute`
  - Avoid abbreviations unless widely understood: `ctx` for context is OK, `x` for arbitrary value is not
- **Function Comments**: All public functions must have header comments
  - Brief description of function purpose
  - Parameter descriptions
  - Return value description
  - Error conditions if applicable
- **Function Length**: Split functions exceeding 50 lines into smaller, focused functions
  - Each function should have a single responsibility
  - Extract common logic into helper functions
- **Code Structure**
  - Avoid nested if/else > 3 levels
  - Use early return for error conditions
  - Prefer switch over long if-else chains when appropriate
- **Indentation**: Consistent 4-space indentation throughout

### Performance Optimization
- **Loop Optimization**
  - Avoid unnecessary nested loops
  - Move invariant calculations outside loops
  - Use range-based for loops with const reference for non-primitive types
- **Object Creation**
  - Avoid creating temporary objects in hot paths
  - Use move semantics for large objects: `std::move(obj)`
  - Reserve capacity for containers when size is known: `vector.reserve(n)`
  - Use emplace_back instead of push_back for in-place construction
- **Smart Pointer Selection**
  - Use `std::unique_ptr` for exclusive ownership (default choice)
  - Use `std::shared_ptr` for shared ownership only when necessary
  - Use `std::weak_ptr` to break reference cycles
  - Avoid raw pointers and manual memory management
- **Const Correctness**
  - Pass large objects by const reference to avoid copies
  - Use const for variables that don't change
  - Mark member functions const when they don't modify object state

## Prohibited Practices

### Do Not Use
- C-style casts - use `static_cast`, `dynamic_cast`, `const_cast`, `reinterpret_cast`
- `goto` statements
- Variable-length arrays (VLAs)
- Multiple inheritance (use with extreme caution)
- `using namespace std` - use specific using declarations instead

### Avoid
- Global variables
- Magic numbers - use named constants
- Deeply nested code (>4 levels)
- Functions longer than 50 lines (split into smaller functions)

## Code Review Checklist

### Naming
- [ ] File names follow convention
- [ ] Class names use PascalCase
- [ ] Variables use snake_case with descriptive names
- [ ] Constants use kPascalCase
- [ ] Boolean variables use is/has/can prefix

### Formatting
- [ ] 4-space indentation
- [ ] No tabs
- [ ] Line length ≤ 120
- [ ] Consistent brace style
- [ ] Proper spacing around operators
- [ ] No trailing whitespace

### Code Quality
- [ ] Use of smart pointers (unique_ptr/shared_ptr as appropriate)
- [ ] Proper const correctness
- [ ] No memory leaks
- [ ] Proper error handling
- [ ] No prohibited constructs
- [ ] Functions ≤ 50 lines (split if longer)

### Code Readability
- [ ] Descriptive variable names (no single-letter except loop counters)
- [ ] Public functions have header comments
- [ ] Non-obvious logic is commented
- [ ] No deeply nested code (>3 levels)
- [ ] Functions have single responsibility
- [ ] Consistent naming patterns across codebase

### Performance
- [ ] No unnecessary loops
- [ ] Invariant calculations outside loops
- [ ] Appropriate use of move semantics (std::move)
- [ ] Container capacity reserved when size known
- [ ] emplace_back for in-place construction
- [ ] Proper smart pointer type selection
- [ ] Pass large objects by const reference
- [ ] Avoid creating temporary objects in hot paths

### C++ Standards
- [ ] Use of C++11/17 features where appropriate
- [ ] No deprecated features
- [ ] Modern C++ best practices

### Comments
- [ ] Non-obvious logic commented
- [ ] Function headers for all public functions
- [ ] No commented-out code

## Style Reference

For code style examples, reference the `cann/hcomm/src` directory in the Gitcode repository. Follow the patterns and conventions used in that codebase.

Common patterns to observe:
- Include file organization
- Class declaration structure
- Function naming conventions
- Error handling patterns
- Smart pointer usage
- Logging patterns
