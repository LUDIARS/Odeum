// Domain: test-support
// @implements SPEC-ODEUM-NATIVE-REVIEW-TESTS
#pragma once
#include <odeum/message.hpp>
#include <concepts>
#include <iostream>
#include <functional>

inline void check(bool condition, const char* description) {
    if (!condition) throw std::runtime_error(description);
}
template<std::invocable Function> void rejects(Function action, std::string_view code = {}) {
    try { action(); } catch (const odeum::ProtocolError& error) { check(code.empty() || error.code == code, "Wrong error code"); return; }
    throw std::runtime_error("Expected rejection");
}
template<std::invocable Function> int run(Function test) {
    try { test(); return 0; } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
// The main of a new test file (AIFormat RULE_CODE_CPP §C3.2): ODEUM_TEST_MAIN(function) runs that one function.
#define ODEUM_TEST_MAIN(test) int main() { return run(test); }
