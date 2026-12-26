#ifndef TESTS_CHECK_H
#define TESTS_CHECK_H

// A tiny assert harness: CHECK records a failure and carries on, and main()
// returns failures() so CTest sees a non-zero exit code.

#include <cmath>
#include <iostream>

inline int& failures() {
    static int n = 0;
    return n;
}

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            ++failures();                                                    \
            std::cerr << __FILE__ << ":" << __LINE__ << ": CHECK(" #cond     \
                      << ") failed\n";                                       \
        }                                                                    \
    } while (0)

#define CHECK_NEAR(a, b, eps)                                                \
    do {                                                                     \
        const double a_ = (a), b_ = (b);                                     \
        if (!(std::fabs(a_ - b_) <= (eps))) {                                \
            ++failures();                                                    \
            std::cerr << __FILE__ << ":" << __LINE__ << ": " #a " = " << a_  \
                      << ", expected " << b_ << "\n";                        \
        }                                                                    \
    } while (0)

inline int report(const char* name) {
    if (failures() == 0) std::cout << name << ": all checks passed\n";
    else std::cout << name << ": " << failures() << " check(s) failed\n";
    return failures() == 0 ? 0 : 1;
}

#endif // TESTS_CHECK_H
