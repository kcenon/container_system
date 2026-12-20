---
doc_id: "CNT-GUID-004"
doc_title: "ArrayValue Implementation Guide"
doc_version: "1.0.0"
doc_date: "2026-04-04"
doc_status: "Released"
project: "container_system"
category: "GUID"
---

# ArrayValue Implementation Guide

> **SSOT**: This document is the single source of truth for **ArrayValue Implementation Guide**.

## Table of Contents

- [Overview](#overview)
- [Quick Start](#quick-start)
- [Architecture](#architecture)
- [Wire Protocol Format](#wire-protocol-format)
- [Usage Examples](#usage-examples)
- [API Reference](#api-reference)
- [Deserialization](#deserialization)
- [Cross-Language Interoperability](#cross-language-interoperability)
- [Error Handling](#error-handling)
- [Best Practices](#best-practices)
- [Performance Considerations](#performance-considerations)
- [Troubleshooting](#troubleshooting)
- [Migration Guide](#migration-from-containervalue)
- [See Also](#see-also)

## Overview

`ArrayValue` (type 15) is a container type that stores ordered collections of heterogeneous or homogeneous values, providing JSON-array-like functionality with full cross-language compatibility across C++, Rust, Go, Python, .NET, and Node.js implementations.

**Key Features:**
- ✅ Heterogeneous element support (mix different value types)
- ✅ Dynamic resizing with `push_back()`
- ✅ Index-based access with `at()`
- ✅ Full serialization support (binary, JSON, XML, wire protocol)
- ✅ Cross-language data exchange compatibility
- ✅ Automatic parent-child relationship management

## Quick Start

### 5-Minute Introduction

```cpp
#include "container/values/array_value.h"
#include "container/values/numeric_value.h"
#include "container/values/string_value.h"

using namespace container_module;

// 1. Create an empty array
auto numbers = std::make_shared<array_value>("numbers");

// 2. Add elements
numbers->push_back(std::make_shared<int_value>("", 42));
numbers->push_back(std::make_shared<int_value>("", 100));

// 3. Access elements
auto first = numbers->at(0);
std::cout << "First: " << first->to_long() << std::endl;

// 4. Check size
std::cout << "Size: " << numbers->size() << std::endl;

// 5. Serialize
auto bytes = numbers->serialize();
std::cout << "Serialized " << bytes.size() << " bytes" << std::endl;
```

**That's it!** You're now using ArrayValue. Read on for advanced features.

## Architecture

### Class Hierarchy

```
Value (abstract base)
├── BoolValue (type 1)
├── NumericValue (types 2-11)
├── BytesValue (type 12)
├── StringValue (type 13)
├── ContainerValue (type 14)
└── ArrayValue (type 15)  ← New heterogeneous collection type
```

### Class Diagram

```
┌─────────────────────────────────────┐
│           value (base)              │
├─────────────────────────────────────┤
│ - name_: string                     │
│ - type_: value_types                │
│ - data_: string                     │
├─────────────────────────────────────┤
│ + type(): value_types               │
│ + serialize(): vector<uint8_t>      │
│ + is_container(): bool              │
│ + is_array(): bool                  │
└─────────────────────────────────────┘
                ▲
                │
                │ inherits
                │
┌─────────────────────────────────────┐
│         array_value                 │
├─────────────────────────────────────┤
│ - values_: vector<shared_ptr<value>>│
├─────────────────────────────────────┤
│ + array_value(name)                 │
│ + array_value(name, values)         │
│ + push_back(value): void            │
│ + at(index): shared_ptr<value>      │
│ + size(): size_t                    │
│ + empty(): bool                     │
│ + clear(): void                     │
│ + values(): vector&                 │
│ + serialize(): vector<uint8_t>      │
│ + deserialize(bytes): shared_ptr    │
└─────────────────────────────────────┘
```

## Wire Protocol Format

### Binary Format

```
[type:1 byte = 15]
[name_length:4 bytes LE]
[name:UTF-8 string]
[value_size:4 bytes LE]
[element_count:4 bytes LE]
[element1_serialized]
[element2_serialized]
...
[elementN_serialized]
```

### Text Format (C++ Wire Protocol)

```
[name,array_value,count];[element1][element2]...[elementN]
```

**Example:**
```
[colors,array_value,3];[,string_value,red];[,string_value,green];[,string_value,blue];
```

## Usage Examples

### Basic Creation and Population

```cpp
#include "container/values/array_value.h"
#include "container/values/numeric_value.h"
#include "container/values/string_value.h"

using namespace container_module;

// Create empty array
auto numbers = std::make_shared<array_value>("numbers");

// Add elements
numbers->push_back(std::make_shared<int_value>("", 10));
numbers->push_back(std::make_shared<int_value>("", 20));
numbers->push_back(std::make_shared<int_value>("", 30));

std::cout << "Size: " << numbers->size() << std::endl; // Output: Size: 3
```

### Constructor with Initial Values

```cpp
// Create array with initial values
std::vector<std::shared_ptr<value>> initial_values = {
    std::make_shared<string_value>("", "Alice"),
    std::make_shared<string_value>("", "Bob"),
    std::make_shared<string_value>("", "Charlie")
};

auto names = std::make_shared<array_value>("names", initial_values);
```

### Heterogeneous Arrays

```cpp
// Mix different value types in one array
auto mixed = std::make_shared<array_value>("mixed_data");

mixed->push_back(std::make_shared<int_value>("", 42));
mixed->push_back(std::make_shared<string_value>("", "hello"));
mixed->push_back(std::make_shared<double_value>("", 3.14));
mixed->push_back(std::make_shared<bool_value>("", true));

// Access elements
auto first = mixed->at(0);  // int_value with value 42
auto second = mixed->at(1); // string_value with value "hello"
```

### Using with ValueContainer

```cpp
#include "container/core/container.h"

// Create container
auto container = std::make_shared<value_container>();
container->set_message_type("user_data");

// Create and populate array
auto scores = std::make_shared<array_value>("test_scores");
scores->push_back(std::make_shared<int_value>("", 95));
scores->push_back(std::make_shared<int_value>("", 87));
scores->push_back(std::make_shared<int_value>("", 92));

// Add to container
container->add(scores);

// Serialize to binary
auto serialized = container->serialize();

// Serialize to text format (cross-language compatible)
auto wire_format = container->to_string();
// Output: @header={{...}};@data={{[test_scores,array_value,3];...}};
```

### Iteration and Access

```cpp
auto array = std::make_shared<array_value>("data");
// ... populate array ...

// Iterate through elements
for (size_t i = 0; i < array->size(); ++i) {
    auto element = array->at(i);
    std::cout << "Element " << i << ": "
              << element->to_string() << std::endl;
}

// Access all values
const auto& all_values = array->values();
for (const auto& val : all_values) {
    // Process each value
}

// Check if empty
if (array->empty()) {
    std::cout << "Array is empty" << std::endl;
}

// Clear all elements
array->clear();
```

## Deserialization

### From Binary Format

```cpp
// Binary data received from network or file
std::vector<uint8_t> binary_data = /* ... */;

// Deserialize
auto restored = array_value::deserialize(binary_data);

std::cout << "Array name: " << restored->name() << std::endl;
std::cout << "Element count: " << restored->size() << std::endl;
```

### From Value Container

```cpp
// Receive serialized container
std::vector<uint8_t> container_data = /* ... */;

// Deserialize container
auto container = std::make_shared<value_container>(container_data);

// Extract array
auto array = container->value("test_scores");
if (auto arr = std::dynamic_pointer_cast<array_value>(array)) {
    std::cout << "Found array with " << arr->size() << " elements" << std::endl;
}
```

## Integration with Factory Pattern

The `array_value` is automatically registered in the container's factory pattern:

```cpp
// In container.cpp constructor
data_type_map_.insert(
    { value_types::array_value,
      [this](const std::string& n, const std::string& d)
      {
          return std::make_shared<array_value>(n);
      } });
```

This enables automatic deserialization when parsing binary or text formats.

## Cross-Language Interoperability

### Sending from C++ to Python

```cpp
// C++ side
auto container = std::make_shared<value_container>();
auto array = std::make_shared<array_value>("colors");
array->push_back(std::make_shared<string_value>("", "red"));
array->push_back(std::make_shared<string_value>("", "blue"));
container->add(array);

auto wire_data = container->to_string();
// Send wire_data to Python...
```

```python
# Python side
from container_module import ValueContainer

# Receive wire_data from C++
container = ValueContainer.from_string(wire_data)
array = container.get_value("colors")

print(f"Received {array.count()} colors")
for i in range(array.count()):
    print(f"  Color {i}: {array.at(i).to_string()}")
```

### Sending from Python to C++

```python
# Python side
from container_module import ValueContainer
from container_module.values import ArrayValue, IntValue

container = ValueContainer()
numbers = ArrayValue("scores")
numbers.push_back(IntValue("", 100))
numbers.push_back(IntValue("", 95))
container.add(numbers)

wire_data = container.serialize()
# Send to C++...
```

```cpp
// C++ side
std::vector<uint8_t> received_data = /* ... */;
auto container = std::make_shared<value_container>(received_data);

auto scores = std::dynamic_pointer_cast<array_value>(
    container->value("scores"));

std::cout << "Received " << scores->size() << " scores" << std::endl;
```

## Performance Considerations

### Memory Management

- Uses `std::shared_ptr` for automatic memory management
- Elements maintain parent-child relationships
- Copy constructor performs deep copy of all elements

### Capacity Planning

```cpp
// For large arrays, consider pre-allocation
auto large_array = std::make_shared<array_value>("large");
// Note: Current implementation uses std::vector default growth
// Elements are added dynamically via push_back()

for (int i = 0; i < 10000; ++i) {
    large_array->push_back(std::make_shared<int_value>("", i));
}
```

## Error Handling

### Bounds Checking

```cpp
auto array = std::make_shared<array_value>("data");
array->push_back(std::make_shared<int_value>("", 42));

// Safe access with bounds checking
try {
    auto element = array->at(10); // Index out of range
} catch (const std::out_of_range& e) {
    std::cerr << "Index error: " << e.what() << std::endl;
}
```

### Type Checking

```cpp
auto element = array->at(0);

// Check value type before casting
if (element->type() == value_types::int_value) {
    if (auto int_val = std::dynamic_pointer_cast<int_value>(element)) {
        int value = int_val->to_long();
    }
}
```

## Best Practices

1. **Naming**: Use descriptive names for arrays to aid debugging and serialization
   ```cpp
   // Good
   auto user_ids = std::make_shared<array_value>("user_ids");

   // Avoid
   auto arr = std::make_shared<array_value>("a");
   ```

2. **Type Consistency**: For homogeneous arrays, maintain consistent element types
   ```cpp
   auto integers = std::make_shared<array_value>("integers");
   integers->push_back(std::make_shared<int_value>("", 1));
   integers->push_back(std::make_shared<int_value>("", 2));
   // Don't mix: integers->push_back(std::make_shared<string_value>("", "three"));
   ```

3. **Empty Checks**: Always check before accessing elements
   ```cpp
   if (!array->empty()) {
       auto first = array->at(0);
       // Process first element
   }
   ```

4. **Clear Resources**: Use clear() when reusing arrays
   ```cpp
   array->clear();
   // Array is now empty, ready for reuse
   ```

## API Reference

### Constructor Methods

| Method | Description | Example |
|--------|-------------|---------|
| `array_value(name)` | Create empty array | `auto arr = std::make_shared<array_value>("data");` |
| `array_value(name, values)` | Create with initial values | `auto arr = std::make_shared<array_value>("data", vec);` |
| `array_value(const array_value&)` | Copy constructor (deep copy) | `auto copy = std::make_shared<array_value>(*original);` |

### Element Manipulation

| Method | Return Type | Description |
|--------|-------------|-------------|
| `push_back(value)` | `void` | Add element to end of array |
| `at(index)` | `shared_ptr<value>` | Get element at index (throws on invalid index) |
| `size()` | `size_t` | Get number of elements |
| `empty()` | `bool` | Check if array is empty |
| `clear()` | `void` | Remove all elements |
| `values()` | `const vector<shared_ptr<value>>&` | Get reference to all elements |

### Type Information

| Method | Return Type | Description |
|--------|-------------|-------------|
| `type()` | `value_types` | Returns `value_types::array_value` (15) |
| `name()` | `string` | Get array name |

### Serialization Methods

| Method | Return Type | Description |
|--------|-------------|-------------|
| `serialize()` | `vector<uint8_t>` | Serialize to binary format |
| `to_string()` | `string` | Convert to text representation |
| `deserialize(bytes)` | `shared_ptr<array_value>` | Static method to deserialize from binary |

### Inherited from value

| Method | Description |
|--------|-------------|
| `is_array()` | Returns `true` for ArrayValue |
| `is_container()` | Returns `false` for ArrayValue |
| `set_parent(parent)` | Set parent container |
| `parent()` | Get parent container |

## Troubleshooting

### Common Issues and Solutions

#### Issue: "Index out of range" exception

**Problem:**
```cpp
auto array = std::make_shared<array_value>("data");
auto elem = array->at(0); // Throws std::out_of_range
```

**Solution:**
```cpp
if (!array->empty()) {
    auto elem = array->at(0); // Safe
}
// Or check size
if (array->size() > index) {
    auto elem = array->at(index);
}
```

#### Issue: Type casting fails for elements

**Problem:**
```cpp
auto elem = array->at(0);
auto int_val = std::dynamic_pointer_cast<int_value>(elem);
// int_val is nullptr
```

**Solution:**
```cpp
// Always check type first
if (elem->type() == value_types::int_value) {
    auto int_val = std::dynamic_pointer_cast<int_value>(elem);
    // Now safe to use
}
```

#### Issue: Memory leak suspicions

**Problem:** Worried about circular references with parent-child relationships.

**Solution:**
ArrayValue uses `shared_ptr` with proper ownership. Parent pointers are raw pointers to avoid cycles. No manual cleanup needed.

```cpp
{
    auto array = std::make_shared<array_value>("data");
    array->push_back(std::make_shared<int_value>("", 42));
    // Automatically cleaned up when array goes out of scope
}
```

#### Issue: Cross-language deserialization fails

**Problem:** Wire format from Python cannot be parsed in C++.

**Solution:** Check wire format differences:
- Python uses type IDs (e.g., "15")
- C++ uses type names (e.g., "array_value")

Use the appropriate deserializer for the source format.

#### Issue: Serialized size is larger than expected

**Problem:** Binary serialization produces large output.

**Solution:** ArrayValue stores complete element serialization. Each element includes:
- Type (1 byte)
- Name length and name
- Value size and value data

For large arrays of simple types, consider custom serialization or compression.

#### Issue: Compilation errors with array_value.h

**Problem:**
```
error: 'override' only for virtual member functions
```

**Solution:** Make sure you're using the latest version. The `override` keywords were removed from non-virtual methods in commit `264f9914`.

### Debugging Tips

1. **Print array contents:**
   ```cpp
   std::cout << "Array: " << array->to_string() << std::endl;
   ```

2. **Check element types:**
   ```cpp
   for (size_t i = 0; i < array->size(); ++i) {
       auto elem = array->at(i);
       std::cout << "Element " << i << " type: "
                 << elem->type() << std::endl;
   }
   ```

3. **Validate serialization:**
   ```cpp
   auto bytes = array->serialize();
   auto restored = array_value::deserialize(bytes);
   assert(restored->size() == array->size());
   ```

## Language-Specific API Comparison

| Operation | C++ | Rust | Go | Python |
|-----------|-----|------|-----|--------|
| Create empty | `make_shared<array_value>("name")` | `ArrayValue::new("name", vec![])` | `NewArrayValue("name")` | `ArrayValue("name")` |
| Add element | `push_back(elem)` | `push(elem)` | `Push(elem)` | `push_back(elem)` |
| Get element | `at(index)` | `at(index)` (returns `Option`) | `At(index)` (returns `error`) | `at(index)` |
| Get size | `size()` | `count()` | `Count()` | `count()` |
| Check empty | `empty()` | `is_empty()` | `IsEmpty()` | `is_empty()` |
| Clear | `clear()` | `clear()` | `Clear()` | `clear()` |

## Migration from ContainerValue

If you were using `container_value` for array-like storage:

### Before (using container_value)

```cpp
auto container = std::make_shared<container_value>("items", 3);
container->add(std::make_shared<int_value>("0", 10));
container->add(std::make_shared<int_value>("1", 20));
container->add(std::make_shared<int_value>("2", 30));
```

### After (using array_value)

```cpp
auto array = std::make_shared<array_value>("items");
array->push_back(std::make_shared<int_value>("", 10));
array->push_back(std::make_shared<int_value>("", 20));
array->push_back(std::make_shared<int_value>("", 30));
```

**Benefits:**
- Cleaner API (no need for numeric string keys)
- Explicit array semantics
- Better cross-language mapping to native arrays
- Index-based access with `at(index)`

## See Also

- [API Reference](../API_REFERENCE.md)
- [Container Architecture](../ARCHITECTURE.md)
- [Binary Serialization Format](../ARCHITECTURE.md#binary-serialization-format)
- [Long/ULong Type Policy and Cross-Language Compatibility](../ARCHITECTURE.md#longulong-type-policy-and-cross-language-compatibility)
