import { describe, expect, it } from "./expect.mjs";
import { stopAction } from "../../web/js/run-control-logic.js";

const running = { state: "running" };
const done = { state: "succeeded" };

describe("what Kill stops", () => {
    it("stops the app first", () => {
        expect(stopAction({ build: running, run: running, test: running })).toEqual("kill");
    });
    it("cancels the test, then the build, when the app is not running", () => {
        expect(stopAction({ build: running, run: done, test: running })).toEqual("test/cancel");
        expect(stopAction({ build: running, run: null, test: done })).toEqual("build/cancel");
    });
    it("asks for kill when nothing is known to run", () => {
        expect(stopAction(undefined)).toEqual("kill");
        expect(stopAction({ build: done, run: null, test: null })).toEqual("kill");
    });
});
