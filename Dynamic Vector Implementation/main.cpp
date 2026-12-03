// Small demo of vector<T>. The tests live in tests.cpp (`make test`).

#include "vector.h"

#include <algorithm>
#include <iostream>
#include <string>

int main() {
    vector<std::string> words{"delta", "alpha", "charlie"};
    words.push_back("bravo");
    words.insert(words.begin(), "echo");
    std::sort(words.begin(), words.end());
    std::cout << "sorted: " << words << '\n';

    words.erase(words.begin() + 1);  // removes "bravo"
    std::cout << "after erase: " << words << " (size " << words.size()
              << ", capacity " << words.capacity() << ")\n";

    vector<int> numbers;
    for (int i = 1; i <= 10; ++i) {
        numbers.push_back(i * i);
    }
    std::cout << "squares: " << numbers << '\n';
    std::cout << "index of 49: " << numbers.binary_search(49) << '\n';
    std::cout << "index of 50: " << numbers.binary_search(50) << '\n';

    vector<int> copy = numbers;  // deep copy
    copy.resize(3);
    std::cout << "copy resized: " << copy << ", original still has " << numbers.size() << " elements\n";
    return 0;
}
