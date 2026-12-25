// 出荷される public/wasm/core.js に対するスモークテスト。
//
// C++ を書き換えたのに WASM を再ビルドし忘れる、あるいは embind の
// バインディング定義が壊れる、という事故を検出する。
// Docker は不要で1秒で終わるので、コミット前に必ず流す。
//
//   npm run test:smoke
//
import { createRequire } from 'node:module';
import { readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { dirname, join } from 'node:path';
import { sameState, snapshotState } from '../src/components/visualizers/stateDiff.ts';
import { parseValues, parseSingle, parseOps, byteToIndex } from '../src/utils/parseInput.ts';

// core.js は emcc が吐く CommonJS だが、ルートの package.json が
// "type": "module" なので Node は .js を ESM として読み、module.exports が効かない。
// 出荷物に package.json を置いて汚したくないので、ここで CommonJS として評価する。
// core.js は node 環境で __dirname から core.wasm を探すため、それも渡す。
function loadCore() {
    const coreDir = join(dirname(fileURLToPath(import.meta.url)), '..', 'public', 'wasm');
    const corePath = join(coreDir, 'core.js');
    const src = readFileSync(corePath, 'utf8');

    const mod = { exports: {} };
    const fn = new Function('module', 'exports', 'require', '__dirname', '__filename', src);
    fn(mod, mod.exports, createRequire(corePath), coreDir, corePath);
    return mod.exports;
}

// 成功したときは1行だけ出す。読む必要があるのは失敗したときだけ。
// どこで落ちたか追いたいときは --verbose を付ける。
const verbose = process.argv.includes('--verbose') || process.argv.includes('-v');

let failures = 0;
let checks = 0;
let currentSection = '';
let sectionReported = false;

function section(name) {
    currentSection = name;
    sectionReported = false;
    if (verbose) console.log(`- ${name}`);
}

// 失敗したセクションの名前を1回だけ出す
function failHeader() {
    if (sectionReported) return;
    sectionReported = true;
    console.error(`
FAIL: ${currentSection}`);
}

function check(label, cond) {
    checks++;
    if (!cond) {
        failures++;
        failHeader();
        console.error(`  ${label}`);
    }
}

function checkEq(label, actual, expected) {
    checks++;
    if (actual !== expected) {
        failures++;
        failHeader();
        console.error(`  ${label}`);
        console.error(`    expected: ${JSON.stringify(expected)}`);
        console.error(`    actual  : ${JSON.stringify(actual)}`);
    }
}

const createVisualizerModule = loadCore();
section('モジュールの読み込み');
check('core.js が createVisualizerModule をエクスポートする', typeof createVisualizerModule === 'function');
if (typeof createVisualizerModule !== 'function') {
    console.error('\nFAILED: core.js のエクスポートが読めない。');
    process.exit(1);
}
const Module = await createVisualizerModule();

check('VisualizerEngine がエクスポートされている', typeof Module.VisualizerEngine === 'function');
if (!Module.VisualizerEngine) {
    console.error('\nFAILED: VisualizerEngine が見つからない。WASM を再ビルドしてください。');
    process.exit(1);
}

const engine = new Module.VisualizerEngine();

// --- バインディングが全部生えているか ---
for (const name of ['setAlgorithm', 'load', 'prepare', 'step', 'runToEnd', 'stepBack',
                    'getState', 'getOutput', 'setBrainfuckModint']) {
    check(`${name}() がバインドされている`, typeof engine[name] === 'function');
}

// --- Brainfuck: 実際に走らせる ---
section('Brainfuck');
engine.setAlgorithm('brainfuck');
engine.setBrainfuckModint(true);
engine.load(
    '++++++++++[>+++++++>++++++++++>+++>+<<<<-]>++.>+.+++++++..+++.>++.' +
    '<<+++++++++++++++.>.+++.------.--------.>+.>.',
    ''
);
engine.runToEnd();
checkEq('Hello World が出力される', engine.getOutput(), 'Hello World!\n');

const state = engine.getState({ start: 0, range: 8 });
check('getState が tape を返す', Array.isArray(state.tape) || state.tape.length === 8);
checkEq('tape の長さ', state.tape.length, 8);
check('getState が pc を返す', typeof state.pc === 'number');
check('getState が ptr を返す', typeof state.ptr === 'number');
check('getState が isError を返す', typeof state.isError === 'boolean');
check('getState が interrupted を返す', typeof state.interrupted === 'boolean');
checkEq('正常終了は中断扱いにならない', state.interrupted, false);

// --- 停止しないプログラムで固まらない ---
section('停止しないプログラムの打ち切り');
engine.load('+[]', '');
const started = Date.now();
engine.runToEnd();
const elapsed = Date.now() - started;
const infinite = engine.getState({ start: 0, range: 4 });
checkEq('ステップ上限で中断される', infinite.interrupted, true);
check(`妥当な時間で返る (実測 ${elapsed}ms)`, elapsed < 30000);

// --- 出力し続けるプログラムでメモリを食い潰さない ---
section('出力の上限');
engine.load('+[.]', '');
engine.runToEnd();
checkEq('出力の上限でエラーになる', engine.getState({ start: 0, range: 4 }).isError, true);
checkEq('出力は 1MB で止まる', engine.getOutput().length, 1 << 20);

// --- ステップ実行とステップバック ---
section('ステップ実行 / ステップバック');
engine.load('+++.', '');
engine.step();
engine.step();
const mid = engine.getState({ start: 0, range: 4 });
checkEq('2ステップで値が 2 になる', mid.tape[0].value, 2);
engine.stepBack();
const back = engine.getState({ start: 0, range: 4 });
checkEq('1ステップ戻ると値が 1 になる', back.tape[0].value, 1);

// --- グラフエンジンが生きているか ---
// C++ 側 GraphData の stride。ここがずれると描画が全部崩れる。
const NODE_STRIDE = 4;
const EDGE_STRIDE = 4;

section('Graph');
engine.setAlgorithm('graph');
engine.load('horizontal', 'random 6 8 1 0 0 0');
const g = engine.getState({});
check('nodes が返る', g.nodes !== undefined);
check('edges が返る', g.edges !== undefined);
checkEq('頂点数が指定通り', g.nodes.length / NODE_STRIDE, 6);
checkEq('辺数が指定通り', g.edges.length / EDGE_STRIDE, 8);
checkEq('頂点数の上限が公開されている', typeof g.maxNodes, 'number');
checkEq('graphText は既定では作られない', g.graphText, undefined);

const withText = engine.getState({ withText: true });
check('withText で graphText が返る', typeof withText.graphText === 'string');
checkEq('graphText の1行目が V E', withText.graphText.split('\n')[0], '6 8');

check('prepare() でレイアウトが収束する', engine.prepare());
checkEq('収束が state に反映される', engine.getState({}).layoutStable, true);
const coords = engine.getState({}).nodes;
check('座標が有限', [...coords].every(Number.isFinite));

// --- オートマトン ---
section('Automaton');
engine.setAlgorithm('automaton');
engine.load('horizontal', 'complete 4 1 0'); // 無向を指定しても有向になる
const a = engine.getState({});
checkEq('常に有向', a.isDirected, true);
checkEq('オートマトンとして報告される', a.isAutomaton, true);
checkEq('有向完全グラフの辺数', a.edges.length / EDGE_STRIDE, 12);

engine.load('setStartNode', '2');
engine.load('setAccepting', '1, 3, 99');
const a2 = engine.getState({});
checkEq('初期状態', a2.startNodeIndex, 2);
checkEq('受理状態は範囲内だけ', a2.acceptingStates.length, 2);

// --- BFS / DFS ---
section('Traversal');
engine.setAlgorithm('traversal');
// 0-1-2-3 の道と 0-3 の近道
engine.load('horizontal', 'custom 1 0 0 1\n4 4\n0 1\n1 2\n2 3\n0 3\n');
engine.load('setTraversal', 'bfs 0 3');

const t0 = engine.getState({ withProgress: true });
checkEq('開始時は始点を処理中でキューは空', t0.frontier.length, 0);
checkEq('処理中は始点', t0.current, 0);
check('進行状況は既定では返らない', engine.getState({}).frontier === undefined);
checkEq('まだ終わっていない', t0.finished, false);

engine.runToEnd();
const t1 = engine.getState({ withProgress: true });
checkEq('経路が見つかる', t1.found, true);
checkEq('BFS なので最短の2頂点', t1.path.length, 2);
checkEq('経路の始点', t1.path[0], 0);
checkEq('経路の終点', t1.path[t1.path.length - 1], 3);
check('戻れる履歴がある', t1.canStepBack);

engine.stepBack();
checkEq('戻ると未完了に戻る', engine.getState({}).finished, false);

engine.load('setTraversal', 'dfs 0 -1');
engine.runToEnd();
const t2 = engine.getState({ withProgress: true });
checkEq('DFS で全頂点を訪問', t2.visitOrder.length, 4);
checkEq('探索名が返る', t2.algorithm, 'dfs');

// ダイクストラ: 遠回りの方が軽い経路を選ぶ
engine.load('horizontal', 'custom 1 0 0 1\n4 4\n0 1 10\n1 2 10\n2 3 10\n0 3 100\n');
engine.load('setTraversal', 'dijkstra 0 3');
engine.runToEnd();
const t3 = engine.getState({ withProgress: true });
checkEq('ダイクストラが経路を見つける', t3.found, true);
checkEq('重みで最短の4頂点', t3.path.length, 4);
checkEq('経路長', t3.goalDistance, 30);
checkEq('頂点の脇の数値は距離', t3.nodeValueMode, 'distance');
check('距離が返る', Array.isArray(t3.distances));
checkEq('負の重みは無い', t3.hasNegativeEdge, false);

// 頂点の重み
engine.load('horizontal', 'custom 1 0 1 1\n3 1\n7 8 9\n0 1 2\n');
const nw = engine.getState({ withText: true });
checkEq('頂点の重みを受け取った', nw.hasNodeWeights, true);
checkEq('テキストに頂点の重みが載る', nw.graphText.split('\n')[1], '7 8 9');

// --- Union-Find ---
engine.setAlgorithm('unionfind');
engine.load('setValues', 'union 0 1 union 1 2');
engine.load('setOptions', '');
engine.runToEnd();
checkEq('工夫を外すと a の根が b の根の下に付く', engine.getState({}).parent[1], 2);

// --- プリム法 ---
engine.setAlgorithm('traversal');
engine.load('horizontal', 'custom 1 0 0 1\n3 3\n0 1 5\n1 2 1\n0 2 3\n');
engine.load('setTraversal', 'prim 0 -1');
engine.runToEnd();
checkEq('プリム法の合計', engine.getState({}).treeWeight, 4);

// --- ヒープソート ---
engine.setAlgorithm('heapsort');
engine.load('setValues', '3 1 2');
engine.runToEnd();
const hs = engine.getState({});
checkEq('ヒープソートで昇順', [0, 1, 2].map((i) => hs.nodes[i * NODE_STRIDE + 2]).join(' '), '1 2 3');

// --- クラスカル法 ---
engine.setAlgorithm('kruskal');
engine.load('horizontal', 'custom 1 0 0 1\n3 3\n0 1 5\n1 2 1\n0 2 3\n');
engine.runToEnd();
checkEq('最小全域木の合計', engine.getState({}).treeWeight, 4);

// --- 二部グラフ判定 ---
engine.setAlgorithm('bipartite');
engine.load('horizontal', 'custom 1 0 0 0\n4 4\n0 1\n1 2\n2 3\n3 0\n');
engine.runToEnd();
checkEq('偶数長の閉路は二部グラフ', engine.getState({}).bipartite, true);
engine.load('horizontal', 'custom 1 0 0 0\n3 3\n0 1\n1 2\n2 0\n');
engine.runToEnd();
checkEq('三角形は二部グラフでない', engine.getState({}).bipartite, false);

// --- セグメント木 ---
engine.setAlgorithm('segtree');
engine.load('setValues', '5 3 8 1');
engine.load('setOps', 'query 1 3');
engine.runToEnd();
checkEq('セグメント木の区間和', engine.getState({}).answer, 11);

// --- Fenwick 木 ---
engine.setAlgorithm('fenwick');
engine.load('setValues', '5 3 8 1');
engine.load('setOps', 'sum 3');
engine.runToEnd();
checkEq('Fenwick 木の先頭からの和', engine.getState({}).answer, 16);

// --- 出荷する名前が全部つながっているか ---
// setAlgorithm は知らない名前を渡しても落ちず、前のアルゴリズムのまま動く。
// 前のものが残っていれば気づけるように、毎回 Brainfuck へ戻してから切り替える
function runAs(name, ...loads) {
    section(name);
    engine.setAlgorithm('brainfuck');
    engine.setAlgorithm(name);
    for (const [command, value] of loads) engine.load(command, value);
    engine.runToEnd();
    const s = engine.getState({});
    check('グラフ系の状態が返る (名前がつながっている)', s.nodes !== undefined);
    checkEq('最後まで進む', s.finished, true);
    checkRedraw();
    // nodes は WASM のメモリを直接見ているので、動かしたあとは取り直す
    return engine.getState({});
}

// 描画側は、状態が前と同じなら描き直さない (PixiGraphApp.renderFrame)。
// 止まっているのに毎回違う値が返ると描き続け、1手戻しても同じに見えると画面が古いまま残る
function checkRedraw() {
    for (let i = 0; i < 5000 && !engine.prepare(); i++);
    const before = snapshotState(engine.getState({}));
    engine.prepare();
    check('止まっている間は状態が変わらない', sameState(before, engine.getState({})));
    engine.stepBack();
    check('1手戻すと状態が変わったと分かる', !sameState(before, engine.getState({})));
    engine.runToEnd();
}
const nodeValues = (s) =>
    s.nodes === undefined ? '' : [...s.nodes].filter((_, i) => i % NODE_STRIDE === 2).join(' ');

for (const name of ['bubble', 'selection', 'insertion', 'shaker', 'quick', 'merge', 'bucket', 'radix']) {
    const s = runAs(name, ['setValues', '5 3 8 1 9 2']);
    checkEq('昇順に並ぶ', nodeValues(s).split(' ').slice(0, 6).join(' '), '1 2 3 5 8 9');
}

for (const name of ['linear', 'binary']) {
    const s = runAs(name, ['setValues', '2 4 6 8'], ['setTarget', '6']);
    checkEq('見つけた位置', s.foundAt, 2);
}

checkEq('最後に入れたものから出る',
    runAs('stack', ['setValues', 'push 1 push 2 push 3 pop']).held?.join(' '), '1 2');
checkEq('最初に入れたものから出る',
    runAs('queue', ['setValues', 'push 1 push 2 push 3 pop']).held?.join(' '), '2 3');
checkEq('両端から出し入れできる',
    runAs('deque', ['setValues', 'pushR 1 pushL 2 pushR 3 popL']).held?.join(' '), '1 3');

checkEq('二分探索木に全部入る', runAs('bst', ['setValues', '4 2 6 1 3']).insertedCount, 5);
checkEq('AVL 木は昇順に入れても低いまま', runAs('avl', ['setValues', '1 2 3 4 5 6 7']).treeHeight, 3);
checkEq('B 木に全部入る',
    runAs('btree', ['setValues', '1 2 3 4 5 6 7']).nodeLabels?.join(' ').split(' ').sort().join(' '),
    '1 2 3 4 5 6 7');
checkEq('最大ヒープの根が最大値', nodeValues(runAs('heap', ['setValues', '3 1 7 5'])).split(' ')[0], '7');
checkEq('trie の単語の終わりの数', runAs('trie', ['setWords', 'car cat dog']).acceptingStates?.length, 3);
checkEq('ハフマン木が1本にまとまる', runAs('huffman', ['setText', 'aabbbc']).rootCount, 1);

section('相手のいない括弧');
engine.setAlgorithm('brainfuck');
engine.load('+++[>+<-', '');
checkEq('動かす前に位置を知らせる', engine.getState({}).errorMessage,
    '1行目の4文字目の [ に対応する ] がありません');

section('入力の読み取り');
const read = (parsed) => parsed.error || parsed.text;
checkEq('空白と改行', read(parseValues(' 5 2\n9 ')), '5 2 9');
checkEq('カンマと読点', read(parseValues('50,30、70，20')), '50 30 70 20');
checkEq('全角の数字と符号', read(parseValues('５　－３ −７ +4')), '5 -3 -7 4');
checkEq('空なら空のまま', read(parseValues('')), '');
checkEq('端の値は使える', read(parseValues('-999 999')), '-999 999');
checkEq('大きすぎる値', read(parseValues('5 1000 3')), '「1000」は使えません。使える値は -999〜999 です。');
checkEq('とても大きい値', read(parseValues('5 -99999999999')), '「-99999999999」は使えません。使える値は -999〜999 です。');
checkEq('端に寄せるもの', read(parseValues('5 99999999999 -1000', true)), '5 999 -999');
checkEq('文字', read(parseValues('5 a 3', true)), '「a」は整数として読めません。');
checkEq('小数', read(parseValues('1.5')), '「1.5」は整数として読めません。');
checkEq('1つだけの欄', read(parseSingle(' ７ ')), '7');
checkEq('1つだけの欄が空', read(parseSingle('')), '値を1つだけ入れてください。');
checkEq('1つだけの欄に2つ', read(parseSingle('1 2')), '値を1つだけ入れてください。');
const table = { push: { args: 1 }, pop: { args: 0 }, union: { args: 2, clamp: true } };
checkEq('操作', read(parseOps('Push 5,pop\nunion 0 5000', table)), 'Push 5\npop\nunion 0 999');
checkEq('知らない操作', read(parseOps('push 5\npsh 3', table)), '「psh」は操作として読めません。');
checkEq('値が無い', read(parseOps('push', table)), '「push」に続く値が足りません。');
checkEq('値の前に次の操作', read(parseOps('union 1 pop', table)), '「union 1」に続く値が足りません。');
checkEq('値が文字', read(parseOps('push x', table)), '「x」は整数として読めません。');
checkEq('値が大きい', read(parseOps('push 1234', table)), '「1234」は使えません。使える値は -999〜999 です。');
checkEq('値の並びに constructor があっても壊れない', read(parseOps('constructor', table)), '「constructor」は操作として読めません。');
checkEq('日本語の後ろの位置', byteToIndex('あ+😀-', 8), 4);
checkEq('途中を指しても文字の頭になる', byteToIndex('あ+', 1), 0);

section('状態の比較');
check('NaN 同士と Infinity 同士は同じ', sameState({ a: [NaN, Infinity] }, { a: [NaN, Infinity] }));
check('配列の中身の違いが分かる', !sameState({ a: [{ x: 1 }] }, { a: [{ x: 2 }] }));
check('項目が増えたのが分かる', !sameState({ a: 1 }, { a: 1, b: undefined }));
const live = new Float32Array([1, 2]);
const kept = snapshotState({ nodes: live });
live[0] = 9;
check('写したあとに元が変わっても気づける', !sameState(kept, { nodes: live }));

if (failures === 0) {
    console.log(`smoke: OK (${checks} checks)`);
    process.exit(0);
}
console.error(`
smoke: FAILED ${failures} / ${checks} checks`);
process.exit(1);
