// 入力欄の文字列を、C++ の load に渡せる形へそろえる。
//
// C++ 側は空白区切りの整数だけを読み、読めないものに当たるとそこで止まる。
// そのまま渡すと「50,30,70」が 50 だけになり、残りは黙って消える。
// 読めないものはここで見つけて、どれが原因かを利用者に返す。

/** 丸や箱に収まるのは4文字まで (-999 を含む) */
export const MAX_ABS = 999;

/** error が空でなければ、text を C++ に渡してはいけない */
export interface Parsed { text: string; error: string }

const fail = (error: string): Parsed => ({ text: '', error });

// 全角の数字と空白は半角に、カンマと読点は区切りにする
const tokens = (input: string): string[] =>
    input.normalize('NFKC').replace(/−/g, '-').split(/[\s,、]+/).filter((t) => t !== '');

const notInteger = (t: string) => `「${t}」は整数として読めません。`;

const readInteger = (t: string, clamp: boolean): { value: number; error: string } => {
    if (!/^[+-]?\d+$/.test(t)) return { value: 0, error: notInteger(t) };
    const value = Number(t);
    if (Math.abs(value) <= MAX_ABS) return { value, error: '' };
    if (clamp) return { value: Math.sign(value) * MAX_ABS, error: '' };
    return { value, error: `「${t}」は使えません。使える値は -${MAX_ABS}〜${MAX_ABS} です。` };
};

/**
 * 値の並び。
 * clamp は、範囲が狭く決まっていて C++ 側が端に寄せるもの (バケットソートなど) に使う
 */
export const parseValues = (input: string, clamp = false): Parsed => {
    const out: number[] = [];
    for (const t of tokens(input)) {
        const { value, error } = readInteger(t, clamp);
        if (error) return fail(error);
        out.push(value);
    }
    return { text: out.join(' '), error: '' };
};

/** 値を1つだけ入れる欄 */
export const parseSingle = (input: string): Parsed =>
    tokens(input).length === 1 ? parseValues(input) : fail('値を1つだけ入れてください。');

/** 操作の名前 (小文字) と、続けて書く値の数。clamp は番号のように C++ 側が端に寄せるもの */
export type OpTable = Record<string, { args: number; clamp?: boolean }>;

/** 操作の並び */
export const parseOps = (input: string, table: OpTable): Parsed => {
    const out: string[] = [];
    const rest = tokens(input);
    while (rest.length > 0) {
        const word = rest.shift()!;
        const name = word.toLowerCase();
        if (!Object.hasOwn(table, name)) return fail(`「${word}」は操作として読めません。`);
        const { args, clamp = false } = table[name];
        const line = [word];
        for (let i = 0; i < args; i++) {
            const next = rest.shift();
            if (next === undefined || Object.hasOwn(table, next.toLowerCase())) {
                return fail(`「${line.join(' ')}」に続く値が足りません。`);
            }
            const { value, error } = readInteger(next, clamp);
            if (error) return fail(error);
            line.push(String(value));
        }
        out.push(line.join(' '));
    }
    return { text: out.join('\n'), error: '' };
};

/** C++ の文字列の位置 (UTF-8 のバイト数) を、JS の文字列の位置に直す */
export const byteToIndex = (s: string, byte: number): number => {
    let index = 0;
    for (const c of s) {
        const code = c.codePointAt(0)!;
        byte -= code < 0x80 ? 1 : code < 0x800 ? 2 : code < 0x10000 ? 3 : 4;
        if (byte < 0) break;
        index += c.length;
    }
    return index;
};
