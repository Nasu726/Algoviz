// 前に描いた状態と今の状態が同じかを調べる。同じなら描き直さない。
//
// 使う項目だけを選んで比べると、GraphState に項目を足したときに比べ忘れて、
// 画面が古いまま止まる。だから中身を問わず、返ってきたものを全部比べる。

const sameValue = (a: unknown, b: unknown): boolean => {
    // 未到達の距離などで NaN や Infinity が来る。NaN 同士も「変わっていない」とみなす
    if (Object.is(a, b)) return true;
    if (typeof a !== 'object' || typeof b !== 'object' || a === null || b === null) {
        return a === b; // +0 と -0 は見た目が同じ
    }
    if (ArrayBuffer.isView(a) || Array.isArray(a)) {
        const x = a as ArrayLike<unknown>, y = b as ArrayLike<unknown>;
        if (x.length !== y.length) return false;
        for (let i = 0; i < x.length; i++) {
            if (!sameValue(x[i], y[i])) return false;
        }
        return true;
    }
    return sameState(a, b);
};

export const sameState = (a: object, b: object): boolean => {
    const x = a as Record<string, unknown>, y = b as Record<string, unknown>;
    const keys = Object.keys(x);
    return keys.length === Object.keys(y).length &&
        keys.every((k) => k in y && sameValue(x[k], y[k]));
};

// 後で比べるために取っておく。型付き配列は WASM のメモリを直接見ているので、
// 写さないと次に比べるときには中身が今の値に変わっている
export const snapshotState = <T extends object>(state: T): T => {
    const copy: Record<string, unknown> = {};
    for (const [key, value] of Object.entries(state)) {
        copy[key] = value instanceof Float32Array ? value.slice() : value;
    }
    return copy as T;
};
