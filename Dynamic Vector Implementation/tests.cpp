// Tests for vector<T>. Each test throws on failure; main returns the number of
// failed tests, so the process exit code is non-zero when anything is wrong.
// Build and run with the Makefile: `make test` (AddressSanitizer + UBSan on).

#include "vector.h"

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <numeric>
#include <sstream>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>

namespace {

int failed_tests = 0;

void check(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

// Counts live objects, so a test can prove that every constructed element was
// destroyed exactly once (no leak, no double destroy).
struct Counted {
    static int live;
    static int copies;
    static int moves;
    std::string payload;

    explicit Counted(std::string p = "x") : payload(std::move(p)) { ++live; }
    Counted(const Counted& other) : payload(other.payload) { ++live; ++copies; }
    Counted(Counted&& other) noexcept : payload(std::move(other.payload)) { ++live; ++moves; }
    Counted& operator=(const Counted&) = default;
    Counted& operator=(Counted&&) noexcept = default;
    ~Counted() { --live; }
    bool operator==(const Counted& other) const { return payload == other.payload; }
};
int Counted::live = 0;
int Counted::copies = 0;
int Counted::moves = 0;

// Copying throws when the countdown reaches zero. Its move constructor is not
// noexcept and empties its source, so vector must copy it during reallocation
// (std::move_if_noexcept) to keep the strong exception guarantee.
struct ThrowingCopy {
    static int copies_until_throw;  // -1 disables throwing
    int value;

    explicit ThrowingCopy(int v) : value(v) {}
    ThrowingCopy(const ThrowingCopy& other) : value(other.value) {
        if (copies_until_throw == 0) {
            throw std::runtime_error("ThrowingCopy: copy failed on purpose");
        }
        if (copies_until_throw > 0) {
            --copies_until_throw;
        }
    }
    ThrowingCopy(ThrowingCopy&& other) : value(other.value) {
        other.value = -1;  // a real move: the source loses its value
        if (copies_until_throw == 0) {
            throw std::runtime_error("ThrowingCopy: move failed on purpose");
        }
        if (copies_until_throw > 0) {
            --copies_until_throw;
        }
    }
    ThrowingCopy& operator=(const ThrowingCopy&) = default;
    ThrowingCopy& operator=(ThrowingCopy&&) = default;
};
int ThrowingCopy::copies_until_throw = -1;

template <class Test>
void run(const std::string& name, Test&& test) {
    const int live_before = Counted::live;
    try {
        test();
        check(Counted::live == live_before, "Counted objects leaked or double-destroyed");
        std::cout << "ok   " << name << '\n';
    } catch (const std::exception& e) {
        ++failed_tests;
        std::cout << "FAIL " << name << ": " << e.what() << '\n';
    }
}

vector<int> iota_vector(std::size_t n) {
    vector<int> v;
    for (std::size_t i = 0; i < n; ++i) {
        v.push_back(static_cast<int>(i));
    }
    return v;
}

}  // namespace

namespace test {

void type_properties() {
    run("type properties", [] {
        static_assert(std::is_nothrow_default_constructible_v<vector<int>>);
        static_assert(std::is_nothrow_move_constructible_v<vector<int>>);
        static_assert(std::is_nothrow_move_assignable_v<vector<int>>);
        static_assert(std::is_copy_constructible_v<vector<std::string>>);
        static_assert(std::is_copy_assignable_v<vector<std::string>>);
        static_assert(!std::is_convertible_v<int, vector<int>>, "size constructor must be explicit");
    });
}

void default_constructor() {
    run("default constructor", [] {
        vector<Counted> v;
        check(v.empty() && v.size() == 0 && v.capacity() == 0, "not empty");
        check(v.begin() == v.end(), "begin() != end() on an empty vector");
        check(v.data() == nullptr, "data() not null when empty");
        int steps = 0;
        for (const Counted& c : v) {
            (void)c;
            ++steps;
        }
        check(steps == 0, "range-for iterated over an empty vector");
    });
}

void sized_constructors() {
    run("sized constructors", [] {
        for (std::size_t n = 1; n < 50; ++n) {
            vector<int> zeros(n);
            check(zeros.size() == n && zeros.capacity() == n, "wrong size after vector(n)");
            check(std::all_of(zeros.begin(), zeros.end(), [](int x) { return x == 0; }), "not value-initialized");

            vector<int> filled(n, static_cast<int>(25 - n));
            check(filled.size() == n, "wrong size after vector(n, value)");
            check(std::all_of(filled.begin(), filled.end(), [n](int x) { return x == static_cast<int>(25 - n); }),
                  "wrong fill value");
        }
        vector<std::string> words(3, "abc");
        check(words[0] == "abc" && words[2] == "abc", "fill with std::string failed");
        vector<Counted> counted(7);
        check(Counted::live >= 7, "Counted elements not constructed");
    });
}

void initializer_list_constructor() {
    run("initializer_list constructor", [] {
        vector<int> v{3, 1, 4, 1, 5};
        check(v.size() == 5 && v[0] == 3 && v[4] == 5, "wrong contents");
        vector<std::string> s{"a", "bb"};
        check(s.size() == 2 && s[1] == "bb", "wrong string contents");
    });
}

void copy_constructor_is_deep() {
    run("copy constructor is deep", [] {
        vector<std::string> a{"one", "two", "three"};
        vector<std::string> b(a);
        b[0] = "changed";
        b.push_back("four");
        check(a.size() == 3 && a[0] == "one", "original changed through the copy");
        check(b.size() == 4 && b[0] == "changed", "copy has wrong contents");
        check(a.data() != b.data(), "copy shares the buffer");
    });
}

void copy_assignment() {
    run("copy assignment (deep, self, shrink, grow)", [] {
        vector<Counted> a(3, Counted("a"));
        vector<Counted> b(2, Counted("b"));
        a = b;
        check(a.size() == 2 && a[0].payload == "b", "copy assignment wrong contents");
        check(a.data() != b.data(), "copy assignment shares the buffer");
        b[0].payload = "changed";
        check(a[0].payload == "b", "copy assignment is shallow");

        vector<Counted>& alias = a;
        a = alias;  // self-assignment
        check(a.size() == 2 && a[0].payload == "b", "self-assignment broke the vector");

        vector<Counted> big(100, Counted("big"));
        a = big;
        check(a.size() == 100 && a[99].payload == "big", "assignment from a larger vector failed");
        vector<Counted> empty;
        a = empty;
        check(a.empty(), "assignment from an empty vector failed");
    });
}

void move_semantics() {
    run("move constructor and move assignment", [] {
        vector<Counted> source(4, Counted("m"));
        const Counted* buffer = source.data();
        vector<Counted> moved(std::move(source));
        check(moved.size() == 4 && moved.data() == buffer, "move constructor did not steal the buffer");
        check(source.empty() && source.data() == nullptr && source.capacity() == 0, "moved-from vector not empty");

        vector<Counted> target(10, Counted("t"));
        target = std::move(moved);
        check(target.size() == 4 && target.data() == buffer, "move assignment did not steal the buffer");
        check(moved.empty() && moved.data() == nullptr, "moved-from vector not empty after move assignment");
        source.push_back(Counted("reuse"));  // a moved-from vector is usable
        check(source.size() == 1, "moved-from vector cannot be reused");
    });
}

void element_access() {
    run("operator[], at, front, back, data", [] {
        vector<int> v(4);
        v[0] = 3; v[1] = 4; v[2] = 2; v[3] = 1;
        check(v[0] == 3 && v[1] == 4 && v[2] == 2 && v[3] == 1, "operator[] get/set");
        check(v.front() == 3 && v.back() == 1, "front/back get");
        v.front() = 7;
        v.back() = 9;
        check(v[0] == 7 && v[3] == 9, "front/back set");
        check(v.at(2) == 2, "at() get");
        v.at(2) = 5;
        check(v[2] == 5, "at() set");
        check(v.data()[1] == 4, "data() pointer");

        const vector<int> c(5, 3);
        check(c.front() == 3 && c.back() == 3 && c[4] == 3 && c.at(0) == 3, "const access");

        bool threw = false;
        try {
            v.at(4);
        } catch (const std::out_of_range&) {
            threw = true;
        }
        check(threw, "at() did not throw out_of_range");
        threw = false;
        try {
            c.at(5);
        } catch (const std::out_of_range&) {
            threw = true;
        }
        check(threw, "const at() did not throw out_of_range");
    });
}

void iterators_and_algorithms() {
    run("iterators work with <algorithm>", [] {
        vector<int> v{5, 3, 9, 1, 7};
        std::sort(v.begin(), v.end());
        check(std::is_sorted(v.cbegin(), v.cend()), "std::sort over begin/end failed");
        check(std::accumulate(v.begin(), v.end(), 0) == 25, "std::accumulate failed");
        int steps = 0;
        for (int x : v) {
            (void)x;
            ++steps;
        }
        check(steps == 5, "range-for took the wrong number of steps");
        const vector<int>& cv = v;
        check(*cv.begin() == 1 && *(cv.end() - 1) == 9, "const iterators");
        check(std::distance(v.begin(), v.end()) == 5, "distance");
    });
}

void push_back_growth() {
    run("push_back grows and keeps every element (int, string, Counted)", [] {
        vector<int> ints;
        for (int i = 0; i < 1000; ++i) {
            ints.push_back(3 * i - 5);
            check(ints.size() == static_cast<std::size_t>(i) + 1, "wrong size after push_back");
            check(ints.capacity() >= ints.size(), "capacity below size");
        }
        for (std::size_t i = 0; i < ints.size(); ++i) {
            check(ints[i] == 3 * static_cast<int>(i) - 5, "wrong value after reallocations");
        }

        vector<std::string> strings;
        for (int i = 0; i < 300; ++i) {
            strings.push_back("string number " + std::to_string(i) + " long enough to be heap allocated");
        }
        check(strings[0] == "string number 0 long enough to be heap allocated", "first string corrupted");
        check(strings[299] == "string number 299 long enough to be heap allocated", "last string corrupted");

        vector<Counted> counted;
        Counted::moves = 0;
        for (int i = 0; i < 100; ++i) {
            counted.emplace_back("c" + std::to_string(i));
        }
        check(counted.size() == 100 && counted[42].payload == "c42", "Counted contents");
        check(Counted::moves > 0, "elements were copied instead of moved on reallocation");
    });
}

void push_back_of_own_element() {
    run("push_back(v[0]) when full", [] {
        vector<std::string> v{"first"};
        v.shrink_to_fit();
        check(v.size() == v.capacity(), "setup: vector should be full");
        v.push_back(v[0]);
        check(v.size() == 2 && v[0] == "first" && v[1] == "first", "aliasing push_back lost the value");
        vector<int> w = iota_vector(8);
        w.shrink_to_fit();
        w.push_back(w.back());
        check(w.size() == 9 && w[8] == 7, "aliasing push_back(back()) lost the value");
    });
}

void emplace_back_constructs_in_place() {
    run("emplace_back", [] {
        vector<std::pair<int, std::string>> v;
        auto& ref = v.emplace_back(1, "one");
        check(ref.first == 1 && ref.second == "one", "emplace_back returned the wrong reference");
        v.emplace_back(2, "two");
        check(v.size() == 2 && v[1].second == "two", "emplace_back contents");
    });
}

void pop_back_and_clear() {
    run("pop_back and clear", [] {
        vector<Counted> v(50, Counted("p"));
        const std::size_t cap = v.capacity();
        for (int i = 0; i < 50; ++i) {
            v.pop_back();
            check(v.size() == static_cast<std::size_t>(49 - i), "wrong size after pop_back");
            check(Counted::live == 49 - i, "pop_back did not destroy the element");
        }
        check(v.empty() && v.capacity() == cap, "pop_back changed the capacity");
        v.push_back(Counted("again"));
        check(v.size() == 1 && v[0].payload == "again", "push_back after popping to empty failed");

        vector<Counted> w(20, Counted("w"));
        w.clear();
        check(w.empty() && w.capacity() >= 20, "clear changed the capacity");
        check(Counted::live == 1, "clear did not destroy the elements");
    });
}

void resize_grows_and_shrinks() {
    run("resize", [] {
        vector<int> v;
        v.resize(5, 3);
        check(v.size() == 5 && std::all_of(v.begin(), v.end(), [](int x) { return x == 3; }), "resize grow");
        v.resize(10, 2);
        check(v.size() == 10 && v[4] == 3 && v[5] == 2 && v[9] == 2, "resize grow keeps old values");
        v.resize(7, 9);
        check(v.size() == 7 && v[6] == 2, "resize shrink");
        v.resize(9);
        check(v.size() == 9 && v[7] == 0 && v[8] == 0, "resize(n) value-initializes");
        v.resize(0);
        check(v.empty(), "resize(0)");

        vector<Counted> c(10, Counted("r"));
        c.resize(3);
        check(Counted::live == 3, "resize shrink did not destroy the elements");
        c.resize(40, c[0]);  // the fill value lives inside the vector
        check(c.size() == 40 && c[39].payload == "r", "resize with an element of the vector as value");
    });
}

void reserve_and_shrink_to_fit() {
    run("reserve and shrink_to_fit", [] {
        vector<int> v = iota_vector(5);
        const std::size_t old_cap = v.capacity();
        v.reserve(3);
        check(v.capacity() == old_cap, "reserve shrank the capacity");
        v.reserve(17);
        check(v.capacity() == 17 && v.size() == 5, "reserve(17)");
        for (std::size_t i = 0; i < v.size(); ++i) {
            check(v[i] == static_cast<int>(i), "reserve lost a value");
        }
        v.shrink_to_fit();
        check(v.capacity() == v.size() && v.size() == 5, "shrink_to_fit");

        vector<Counted> e(4, Counted("e"));
        e.clear();
        e.shrink_to_fit();
        check(e.capacity() == 0 && e.data() == nullptr, "shrink_to_fit on an empty vector should release memory");
        e.push_back(Counted("after"));
        check(e.size() == 1, "push_back after shrink_to_fit to zero");
    });
}

void insert_positions() {
    run("insert at begin, middle, end, with and without reallocation", [] {
        vector<std::string> v{"b", "d"};
        v.shrink_to_fit();
        auto it = v.insert(v.begin(), "a");  // reallocates
        check(*it == "a" && v.size() == 3 && v[0] == "a" && v[1] == "b" && v[2] == "d", "insert at begin");
        v.reserve(10);
        it = v.insert(v.begin() + 2, "c");  // in place
        check(*it == "c" && v[2] == "c" && v[3] == "d", "insert in the middle");
        it = v.insert(v.end(), "e");
        check(*it == "e" && v.back() == "e" && v.size() == 5, "insert at end");
        v.insert(v.begin(), v.back());  // element of the vector itself
        check(v.size() == 6 && v[0] == "e" && v[5] == "e", "insert of own element");

        vector<Counted> c;
        for (int i = 0; i < 64; ++i) {
            c.insert(c.begin(), Counted(std::to_string(i)));
        }
        check(c.size() == 64 && c[0].payload == "63" && c[63].payload == "0", "repeated insert at begin");
    });
}

void erase_positions() {
    run("erase single, range, all", [] {
        vector<int> v = iota_vector(10);
        auto it = v.erase(v.begin() + 3);
        check(*it == 4 && v.size() == 9 && v[3] == 4, "erase single");
        it = v.erase(v.begin() + 1, v.begin() + 4);
        check(*it == 5 && v.size() == 6 && v[0] == 0 && v[1] == 5, "erase range");
        it = v.erase(v.begin(), v.begin());
        check(it == v.begin() && v.size() == 6, "empty erase changed the vector");
        it = v.erase(v.end() - 1);
        check(it == v.end() && v.size() == 5, "erase last");
        v.erase(v.begin(), v.end());
        check(v.empty(), "erase all");

        vector<Counted> c(10, Counted("e"));
        c.erase(c.begin() + 2, c.begin() + 7);
        check(c.size() == 5 && Counted::live == 5, "erase did not destroy the removed elements");
    });
}

void binary_search_cases() {
    run("binary_search (empty, first, last, absent, random sorted)", [] {
        vector<int> empty;
        check(empty.binary_search(3) == -1, "binary_search on empty vector");
        vector<int> v{1, 3, 5, 7, 9};
        check(v.binary_search(1) == 0, "find first");
        check(v.binary_search(9) == 4, "find last");
        check(v.binary_search(5) == 2, "find middle");
        check(v.binary_search(0) == -1 && v.binary_search(4) == -1 && v.binary_search(10) == -1, "absent values");

        std::srand(12345);
        vector<unsigned> big(static_cast<std::size_t>(std::rand() % 5000) + 1);
        big[0] = static_cast<unsigned>(std::rand() % 10);
        for (std::size_t i = 1; i < big.size(); ++i) {
            big[i] = big[i - 1] + static_cast<unsigned>(std::rand() % 10) + 1;
        }
        for (int round = 0; round < 100; ++round) {
            const std::size_t pos = static_cast<std::size_t>(std::rand()) % big.size();
            check(big.binary_search(big[pos]) == static_cast<std::ptrdiff_t>(pos), "random sorted search");
        }
    });
}

void equality_and_printing() {
    run("operator==, operator!= and operator<<", [] {
        vector<int> a{1, 2, 3};
        vector<int> b{1, 2, 3};
        vector<int> c{1, 2};
        check(a == b && !(a != b), "equal vectors compare unequal");
        check(a != c && !(a == c), "different vectors compare equal");
        std::ostringstream out;
        out << a;
        check(out.str() == "1 2 3", "operator<< printed '" + out.str() + "'");
        std::ostringstream empty_out;
        empty_out << vector<int>{};
        check(empty_out.str().empty(), "operator<< on an empty vector printed something");
    });
}

void swap_vectors() {
    run("swap", [] {
        vector<int> a{1, 2};
        vector<int> b{3, 4, 5};
        const int* pa = a.data();
        const int* pb = b.data();
        swap(a, b);
        check(a.size() == 3 && b.size() == 2 && a.data() == pb && b.data() == pa, "swap did not exchange buffers");
    });
}

void strong_guarantee_on_reallocation() {
    run("push_back keeps the vector unchanged when a copy throws during reallocation", [] {
        ThrowingCopy::copies_until_throw = -1;
        vector<ThrowingCopy> v;
        for (int i = 0; i < 4; ++i) {
            v.push_back(ThrowingCopy(i));
        }
        v.shrink_to_fit();
        const ThrowingCopy* buffer = v.data();
        const std::size_t cap = v.capacity();

        // The new element is constructed first (1 copy), then the 4 existing
        // elements are copied; the third of those copies throws.
        ThrowingCopy::copies_until_throw = 1 + 2;
        bool threw = false;
        try {
            v.push_back(ThrowingCopy(99));
        } catch (const std::runtime_error&) {
            threw = true;
        }
        ThrowingCopy::copies_until_throw = -1;
        check(threw, "the throwing copy did not propagate");
        check(v.size() == 4 && v.capacity() == cap && v.data() == buffer, "vector changed after a failed push_back");
        for (int i = 0; i < 4; ++i) {
            check(v[static_cast<std::size_t>(i)].value == i, "element lost after a failed push_back");
        }

        ThrowingCopy::copies_until_throw = 0;
        threw = false;
        try {
            v.reserve(100);
        } catch (const std::runtime_error&) {
            threw = true;
        }
        ThrowingCopy::copies_until_throw = -1;
        check(threw && v.size() == 4 && v.capacity() == cap, "vector changed after a failed reserve");
    });
}

}  // namespace test

int main() {
    test::type_properties();
    test::default_constructor();
    test::sized_constructors();
    test::initializer_list_constructor();
    test::copy_constructor_is_deep();
    test::copy_assignment();
    test::move_semantics();
    test::element_access();
    test::iterators_and_algorithms();
    test::push_back_growth();
    test::push_back_of_own_element();
    test::emplace_back_constructs_in_place();
    test::pop_back_and_clear();
    test::resize_grows_and_shrinks();
    test::reserve_and_shrink_to_fit();
    test::insert_positions();
    test::erase_positions();
    test::binary_search_cases();
    test::equality_and_printing();
    test::swap_vectors();
    test::strong_guarantee_on_reallocation();

    if (failed_tests == 0) {
        std::cout << "all tests passed\n";
    } else {
        std::cout << failed_tests << " test(s) failed\n";
    }
    return failed_tests;
}
