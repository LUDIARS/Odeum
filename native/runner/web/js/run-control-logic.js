/**
 * Kill が止める相手を選ぶ。動いているアプリが先で、無ければテスト、ビルドの順。
 *
 * @param {Record<string, {state: string} | null> | undefined} ops サーバーの status の `ops`
 * @returns {"kill" | "test/cancel" | "build/cancel"} `/api/apps/:id/` に続く口
 */
export function stopAction(ops) {
    const running = (kind) => ops?.[kind]?.state === "running";
    if (!running("run")) {
        if (running("test")) return "test/cancel";
        if (running("build")) return "build/cancel";
    }
    return "kill";
}
