// Domain: test-support
// @implements SPEC-ODEUM-NATIVE-REVIEW-TESTS
#pragma once
#include "augur/contract_runtime.hpp"
#include "check.hpp"
#include <concepts>

// What Augur would record for one call: the predicates in contracts/ read the way
// `augur inject apply` wraps a function, without writing to a log.
template<class Set, class... Args> bool holds(const Set& set, const Args&... args) {
    return !augur::detail::violated(augur::detail::failure(set.post(args...)));
}
// The refusal of `action`, checked by a predicate over the exception it throws.
template<class Error, std::invocable Function, std::predicate<const Error&> Predicate> bool refuses(Function action, Predicate allowed) {
    try { action(); } catch (const Error& error) { return allowed(error); }
    return false;
}
