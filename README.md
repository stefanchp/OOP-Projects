# OOP Projects (C++)

Three C++ projects from the first-year Object-Oriented Programming course at the University of Bucharest (spring 2025), reworked afterwards. CI builds all three and runs the vector tests with AddressSanitizer and UndefinedBehaviorSanitizer on g++ and clang++.

## Dynamic Vector Implementation

`vector<T>`: a dynamic array with the core interface of `std::vector` (`push_back`, `emplace_back`, `pop_back`, `insert`, `erase`, `resize`, `reserve`, `shrink_to_fit`, `at`, `operator[]`, `front`, `back`, `data`, iterators, `swap`, `operator==`, `operator<<`, plus `binary_search` on a sorted vector).

Design:
- Storage is raw memory from `::operator new`; elements are constructed with placement new and destroyed one by one, so any `T` works (tested with `std::string` and a type that counts its live objects).
- Rule of five: deep copy, copy-and-swap assignment, `noexcept` move construction and assignment.
- Growth doubles the capacity. Reallocation builds the new buffer first and switches to it only when every element is in place, moving elements only when `T`'s move constructor is `noexcept` (`std::move_if_noexcept`). So `push_back`, `reserve`, `resize` and copy assignment give the strong exception guarantee: if anything throws, the vector is unchanged. The test suite proves it with a type whose copies throw on demand.
- `push_back(v[0])` and `insert(pos, v.back())` are safe: the new element is constructed before the old buffer moves.
- `begin() == end()` for an empty vector; `pop_back` never shrinks; `shrink_to_fit` is the only operation that releases memory.

Build and test (needs a C++20 compiler):

```
cd "Dynamic Vector Implementation"
make test        # 21 tests under ASan + UBSan, -Wall -Wextra -Wconversion -Werror
make demo && ./demo
```

## Student-Course Management System

Abstract `Curs` with `CursObligatoriu` and `CursOptional` (virtual `calcul_nota_finala`, virtual `clone` for deep copies), `Student` owning its courses through `std::shared_ptr`, with copy-and-swap assignment and `noexcept` moves, `Facultate` with faculty-level aggregation (faculty average, best student), and a custom exception hierarchy (`Exceptii.h`) used for validation.

## E-Commerce Backend System

`InventoryManager` as a CRTP singleton, `OrderBuilder` (Builder pattern), `PaymentStrategy` with two strategies (Strategy pattern), and `ProductAttribute<T>` with SFINAE-selected overloads for arithmetic, dimension and other attribute types.
