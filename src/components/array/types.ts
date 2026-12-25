// 配列のビジュアライザで共有する型。1ページ1アルゴリズムなので、
// variant がそのままページの中身を決める。

import type { OpTable } from '../../utils/parseInput';

export type ArrayVariant =
    'bubble' | 'selection' | 'insertion' | 'shaker' | 'quick' | 'merge' | 'bucket' | 'radix'
    | 'linear' | 'binary'
    | 'stack' | 'queue' | 'deque' | 'unionfind';

/** 値を並べ替えるものか、値を探すものか。入力欄と凡例の言葉が変わる */
export const isSearch = (v: ArrayVariant): boolean => v === 'linear' || v === 'binary';

/** 値の並びではなく、操作の並びを入れるものか */
export const usesOps = (v: ArrayVariant): boolean =>
    v === 'stack' || v === 'queue' || v === 'deque' || v === 'unionfind';

/** 使える値の範囲が狭く、外れた値を C++ 側が端に寄せるものか */
export const clampsValues = (v: ArrayVariant): boolean => v === 'bucket' || v === 'radix';

const pushPop: OpTable = {
    push: { args: 1 }, pushl: { args: 1 }, pushr: { args: 1 },
    pop: { args: 0 }, popl: { args: 0 }, popr: { args: 0 },
};

/** usesOps のときに書ける操作 */
export const opTable: Partial<Record<ArrayVariant, OpTable>> = {
    stack: pushPop,
    queue: pushPop,
    deque: pushPop,
    unionfind: { union: { args: 2, clamp: true }, find: { args: 1, clamp: true } },
};

export const ARRAY_TITLE: Record<ArrayVariant, string> = {
    bubble: 'バブルソート',
    selection: '選択ソート',
    insertion: '挿入ソート',
    shaker: 'シェーカーソート',
    quick: 'クイックソート',
    merge: 'マージソート',
    bucket: 'バケットソート',
    radix: '基数ソート',
    linear: '線形探索',
    binary: '二分探索',
    stack: 'スタック',
    queue: 'キュー',
    deque: 'デック',
    unionfind: 'Union-Find',
};

/** C++ 側の setAlgorithm へ渡す名前 */
export const arrayAlgorithm = (v: ArrayVariant): string => v;

// 灰色の意味は3通りある。
//   ソート        … その位置が確定した
//   挿入 / マージ … その中では並んでいるだけ (後から来た値が割り込む)
//   探索          … もう見ない
const greyMeaning = (v: ArrayVariant): 'settled' | 'ordered' | 'skipped' =>
    isSearch(v) ? 'skipped'
    : v === 'insertion' || v === 'merge' ? 'ordered'
    : 'settled';

export const settledLabel = (v: ArrayVariant): string => {
    const kind = greyMeaning(v);
    return kind === 'skipped' ? 'もう見ない範囲'
        : kind === 'ordered' ? '並んでいる範囲'
        : '位置が確定した値';
};

export const settledCountLabel = (v: ArrayVariant): string => {
    const kind = greyMeaning(v);
    return kind === 'skipped' ? '見終わった個数'
        : kind === 'ordered' ? '並んでいる個数'
        : '位置が確定した個数';
};

/** 既定で入れておく値。動きが分かりやすい並びにしてある */
export const defaultValues: Record<ArrayVariant, string> = {
    bubble: '5 2 9 1 7 3 8 4',
    selection: '5 2 9 1 7 3 8 4',
    insertion: '5 2 9 1 7 3 8 4',
    // 小さい値が右端にある並び。左向きの走査の効きどころ
    shaker: '2 3 4 5 6 7 8 1',
    quick: '5 2 9 1 7 3 8 4',
    merge: '5 2 9 1 7 3 8 4',
    // 同じ値を混ぜてある。頻度が 2 以上になるところが見どころ
    bucket: '7 3 9 7 0 2 3 5 7 1',
    // 下のビットが同じ値が複数ある並び。安定に並ぶことが見える
    radix: '5 12 3 10 7 1 14 6 9 2',
    linear: '5 2 9 1 7 3 8 4',
    // 二分探索は並んでいることが前提
    binary: '1 2 3 4 5 7 8 9',
    stack: 'push 5\npush 2\npop\npush 9\npop\npop',
    queue: 'push 5\npush 2\npop\npush 9\npop\npop',
    deque: 'pushR 5\npushL 2\npushR 9\npopL\npopR\npopL',
    // 同じ大きさどうしを付けてから合わせると、find で圧縮する節点が出る
    unionfind: 'union 0 1\nunion 2 3\nunion 1 3\nfind 0\nunion 4 5\nunion 3 5\nfind 4',
};

/** 探すものの既定の値。値の中に在るものにしてある */
export const defaultTarget: Record<ArrayVariant, string> = {
    bubble: '', selection: '', insertion: '', shaker: '', quick: '', merge: '', bucket: '',
    radix: '',
    linear: '7', binary: '7',
    stack: '', queue: '', deque: '', unionfind: '',
};
