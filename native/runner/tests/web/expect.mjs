// The few vitest-style assertions the browser UI tests use, on node:assert. No npm packages:
//   node --test "native/runner/tests/web/*.test.mjs"    (Node 22.7 or later)
import assert from "node:assert/strict";

export { describe, it } from "node:test";

// As vitest's toEqual: a property that is undefined equals a missing one.
function plain(value) {
    if (Array.isArray(value)) return value.map(plain);
    if (value && typeof value === "object" && Object.getPrototypeOf(value) === Object.prototype) {
        return Object.fromEntries(Object.entries(value).filter(([, v]) => v !== undefined).map(([k, v]) => [k, plain(v)]));
    }
    return value;
}

function matchers(actual) {
    return {
        toBe: (expected) => assert.ok(Object.is(actual, expected), `${String(actual)} is not ${String(expected)}`),
        toEqual: (expected) => assert.deepStrictEqual(plain(actual), plain(expected)),
        toBeNull: () => assert.equal(actual, null),
        toBeCloseTo: (expected, digits = 2) => assert.ok(Math.abs(actual - expected) < 10 ** -digits / 2, `${actual} is not close to ${expected}`),
        toBeGreaterThan: (expected) => assert.ok(actual > expected, `${actual} is not greater than ${expected}`),
        toBeLessThan: (expected) => assert.ok(actual < expected, `${actual} is not less than ${expected}`),
        toBeLessThanOrEqual: (expected) => assert.ok(actual <= expected, `${actual} is greater than ${expected}`),
        toHaveLength: (expected) => assert.equal(actual.length, expected),
        toMatchObject: (expected) => { for (const [k, v] of Object.entries(expected)) assert.deepStrictEqual(actual[k], v, k); },
        not: { toHaveProperty: (name) => assert.ok(!(name in actual), `unexpected property ${name}`) },
    };
}

export const expect = (actual) => matchers(actual);
