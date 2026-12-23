// C++ 側 (cpp/main.cpp の VisualizerEngine) が embind で公開している API の型。
//
// WASM との境界は実行時には型が無いので、ここで書いた形が唯一の仕様書になる。
// C++ 側を変えたらこのファイルも必ず揃えること。スモークテスト
// (test/smoke.mjs) が実際のバインディングとの食い違いを検出する。

/** テープ表示用のセル1つ (Brainfuck) */
export interface TapeCell {
    index: number;
    value: number;
    exists: boolean;
    name: string;
}

export interface BrainfuckState {
    pc: number;
    ptr: number;
    tape: TapeCell[];
    stepCount: bigint;
    code: string;
    isError: boolean;
    errorMessage: string;
    /** runToEnd がステップ上限で打ち切られた */
    interrupted: boolean;
    stepLimit: bigint;
}

export interface GraphState {
    /** [x, y, weight, colorId] * V。WASM のメモリを直接見ているビュー */
    nodes: Float32Array;
    /** [from, to, weight, colorId] * E */
    edges: Float32Array;
    /** 節点ごとの半幅。既定は 20 (半径と同じ)。広いものは角丸の長方形で描く */
    nodeHalfWidths: Float32Array;
    nodeCount: number;
    edgeCount: number;
    maxNodes: number;
    maxEdges: number;
    layoutStable: boolean;
    /** グラフを作り直すたびに増える */
    generation: number;
    startNodeIndex: number;
    isDirected: boolean;
    isAutomaton: boolean;
    /** 頂点に出す表示名。分類ごとに C++ 側が決める */
    labelMode: 'index' | 'state' | 'value' | 'none' | 'text';
    /** labelMode が text のときに使う、節点ごとの表示名 */
    nodeLabels?: string[];
    /** 辺の3列目が重みではなく記号 (1文字) か */
    edgeSymbols: boolean;
    /** テキスト入力で頂点の重みを受け取ったか */
    hasNodeWeights: boolean;
    /** 重み付きグラフか。重み無しならテキストにも表示にも重みは出ない */
    weighted: boolean;

    /** getState({ withText: true }) のときだけ */
    graphText?: string;

    /** AutomatonVisualizer のときだけ */
    acceptingStates?: number[];
    /** アルファベットと入力の長さの上限。C++ 側が唯一の情報源 */
    maxAlphabet?: number;
    maxInput?: number;
    /** 実際に使われている遷移記号を並べたもの */
    alphabet?: string;
    inputString?: string;
    /** 入力を何文字目まで消費したか */
    inputPos?: number;
    currentState?: number;
    accepted?: boolean;
    /** 遷移が定義されていなくて止まった */
    stuck?: boolean;
    /** 同じ状態・同じ記号の遷移が2本以上ある。DFA の前提を外れる */
    hasNondeterminism?: boolean;

    /** TraversalVisualizer のときだけ */
    algorithm?: 'bfs' | 'dfs' | 'dijkstra';
    startNode?: number;
    goalNode?: number;
    current?: number;
    finished?: boolean;
    found?: boolean;
    canStepBack?: boolean;
    /** 頂点の脇に出す数値が何を表しているか */
    nodeValueMode?: 'weight' | 'distance';
    /** ダイクストラの前提を外れる負の重みが混ざっているか */
    hasNegativeEdge?: boolean;

    /** HuffmanVisualizer のときだけ */
    counts?: { ch: string; count: number }[];
    /** まだ繋がっていない木の数 */
    rootCount?: number;
    selectedA?: number;
    selectedB?: number;
    maxLeaves?: number;

    /** TrieVisualizer のときだけ */
    words?: string[];
    /** 今いる節点までに読んだ接頭辞 */
    prefix?: string;
    maxWords?: number;

    /** AvlVisualizer のときだけ */
    checking?: number;
    /** 直前の回転。0 無し / 1 右 / 2 左 / 3 左右 / 4 右左 */
    rotation?: number;
    treeHeight?: number;

    /** BTreeVisualizer のときだけ */
    order?: number;
    /** 直前の手があふれた節点の分割だった */
    splitting?: boolean;
    /** 上へ動く値を持つ節点と、その節点の何番目の値か。無いときは -1 */
    risingNode?: number;
    risingSlot?: number;
    /** 直前の手で親へ移った値。元いた節点と、入った先の節点・セル */
    landedFrom?: number;
    landedNode?: number;
    landedSlot?: number;

    /** ソートのビジュアライザのときだけ */
    /** その手で見ている位置。無ければ -1 */
    focusA?: number;
    focusB?: number;
    /** 直前の手で入れ替えたか */
    swapped?: boolean;
    /** 位置が確定した (挿入ソートでは並んでいる) 個数 */
    settledCount?: number;
    /** まだ値の入っていないマス。描画側が空の箱にする */
    emptySlots?: number[];
    /** 無いものとして扱うマス。描かない (スタック / キュー / デック) */
    hiddenSlots?: number[];
    /** 画面に収める範囲 [minX, minY, maxX, maxY]。節点の目標の座標で決める */
    viewBounds?: number[];
    /** 節点に属さない文字。世界座標。既定は右端を x に揃え、center なら中央 (見出し) */
    labels?: { x: number; y: number; text: string; align?: 'right' | 'center' }[];
    /** 値を何桁で書くか (0 埋め) と基数。下線を引く桁 (右から 0 始まり、-1 なら無し) */
    digitCount?: number;
    digitBase?: number;
    digitFocus?: number;
    /** 配列そのものの長さ。作業用のマスはこの後ろに並ぶ */
    rowSize?: number;
    /** 選択ソート: 今のところ最小の値がある位置 / 次の手で入れ替えるか */
    minIndex?: number;
    swapping?: boolean;
    /** 挿入ソート: これから入れる値の位置 */
    insertingAt?: number;
    /** 挿入ソート: 取り出して持ち上げている値と、その値が空けているマス */
    heldValue?: number;
    holeIndex?: number;
    /** 挿入ソート: この手で差し込んだ場所。-1 なら差し込んでいない */
    droppedAt?: number;
    /** シェーカーソート: 今どちら向きに走査しているか */
    movingRight?: boolean;
    /** クイックソート: 今並べている範囲。無ければ -1 */
    rangeLo?: number;
    rangeHi?: number;
    /** クイックソート: 基準の値の位置 / 次の手で基準を置くか */
    pivotIndex?: number;
    placingPivot?: boolean;
    /** クイックソート: 取り出した範囲が空か1つだけだった */
    skippedRange?: boolean;
    /** クイックソート: まだ並べていない範囲の数 */
    pendingRanges?: number;
    /** マージソート: 今の範囲の真ん中。[rangeLo, rangeMid) と [rangeMid, rangeHi) に分かれる */
    rangeMid?: number;
    /** マージソート: 直前の手が「半分に分ける」/「1つ以下なので並んでいる」だったか */
    dividing?: boolean;
    leafRange?: boolean;
    /** マージソート: 次の手が書き戻しか */
    copyingBack?: boolean;
    /** マージソート: まだ片付けていない仕事の数 */
    pendingTasks?: number;

    /** バケットソート / ヒープソート / セグメント木 / Fenwick 木: 局面 / 値の範囲 (0..range-1) */
    phase?: 'count' | 'expand' | 'zeros' | 'ones' | 'copy' | 'build' | 'extract'
        | 'update' | 'query' | 'add' | 'sum' | 'done';
    /** ヒープソート: 未確定の数 / 直前に比べた子 / 直前に入れ替えた相手 (-1 なら無し) */
    heapSize?: number;
    compared?: number;
    lastSwap?: number;
    range?: number;
    /** バケットソート: 直前の手で数えた値 / 書き出した値 (-1 なら無し) / 頻度 0 を見た */
    counted?: number;
    written?: number;
    sawZero?: boolean;
    /** バケットソート: 展開中に見ている添字 (-1 なら展開中でない) / 数え終えた数 */
    expandAt?: number;
    countedTotal?: number;

    /** 基数ソート: 今のビット (0 が下から1ビット目) / ビットの数 / 見た・置いた値のビット */
    pass?: number;
    digits?: number;
    bit?: number;
    /** 基数ソート: ここまでに見つけた 0 の数 */
    zeros?: number;
    /** 基数ソート: 直前の手が 見て残した / 別配列に置いた / まとめて元に戻した */
    looked?: boolean;
    placed?: boolean;
    copied?: boolean;

    /** 探索: 探す値 / 見つけた位置 (-1 なら見つかっていない) / 入力が昇順か */
    target?: number;
    foundAt?: number;
    sorted?: boolean;
    /** 二分探索: 今見ている真ん中と、まだ見ていない場所の数 */
    midIndex?: number;
    rangeSize?: number;
    /** スタック / キュー / デック: 操作の並びと、次に実行する位置 */
    ops?: string[];
    opIndex?: number;
    /** 入れ物の中身 */
    held?: number[];
    heldCount?: number;
    /** 出した数と、直前の手で出した値 (出していなければ -1) */
    poppedCount?: number;
    poppedValue?: number;
    /** 空なのに取り出そうとした */
    emptyPop?: boolean;

    /** Union-Find: 親と大きさ / 要素の数 / 集合の数 */
    parent?: number[];
    size?: number[];
    elements?: number;
    setCount?: number;
    /** Union-Find: 直前の手 (無ければ -1)。上がった元と先 / 見つけた根 / 圧縮した節点 / 付けた子と根 */
    climbedFrom?: number;
    climbedTo?: number;
    foundRoot?: number;
    compressed?: number;
    linkedChild?: number;
    linkedRoot?: number;
    /** Union-Find: 根が同じだった */
    sameSet?: boolean;
    maxOps?: number;

    /** BstVisualizer のときだけ */
    values?: number[];
    /** これから挿入する値が values の何番目か */
    pending?: number;
    /** 今比べている節点。-1 なら次の値の挿入前 */
    cursor?: number;
    /** 直前の値が既にあったので捨てた */
    duplicate?: boolean;
    insertedCount?: number;
    maxValues?: number;

    /** TraversalVisualizer かつ getState({ withProgress: true }) のときだけ */
    frontier?: number[];
    visitOrder?: number[];
    path?: number[];
    /** ダイクストラの暫定距離。未到達は Infinity */
    distances?: number[];
    goalDistance?: number;

    /** クラスカル法: 見ている途中か / 直前の判断 / 採用した本数と合計 */
    looking?: boolean;
    decision?: 'accept' | 'reject' | '';
    treeEdges?: number;
    treeWeight?: number;
    /** クラスカル法かつ withProgress: 軽い順の辺の番号 / 辺ごとの 0 未処理 1 採用 2 却下 */
    edgeOrder?: number[];
    edgeStatus?: number[];

    /** 二部グラフ判定: 結果 (finished のときに意味を持つ) / この手で見た辺 / 矛盾した辺 */
    bipartite?: boolean;
    lookingEdge?: number;
    conflictEdge?: number;
    /** 二部グラフ判定: この手でしたこと (成分を始めた / 隣を塗った / 問題なし / 矛盾 / 見終えた) と、その頂点 */
    action?: '' | 'start' | 'paint' | 'fine' | 'clash' | 'done';
    actionVertex?: number;
    /** 二部グラフ判定: 始めた成分の数 / 塗った頂点の数 */
    componentCount?: number;
    coloredCount?: number;
    /** 二部グラフ判定かつ withProgress: 頂点ごとの -1 未着色 0 青 1 橙 */
    sides?: number[];

    /** セグメント木: 節点ごとの受け持ち [segL, segR) / 子 (葉は -1) / 値 (未計算は null) */
    segL?: number[];
    segR?: number[];
    segLeft?: number[];
    segRight?: number[];
    segValue?: (number | null)[];
    /** セグメント木 / Fenwick 木: 今の段階 (組み立て / 今の操作) を終えたか */
    opComplete?: boolean;
    /** セグメント木: 直前の手で扱った節点 (-1 なら無し) と、したこと */
    lastNode?: number;
    lastKind?: '' | 'build' | 'leaf' | 'recompute' | 'in' | 'out' | 'partial'
        | 'add' | 'sum' | 'empty';
    /** セグメント木: query の区間 [queryL, queryR) / 答えに使った節点 / 答え (最小・最大の単位元は null) */
    queryL?: number;
    queryR?: number;
    takenNodes?: number[];
    answer?: number | null;
    monoid?: 'sum' | 'min' | 'max';

    /** Fenwick 木: a[1..n] と ft[1..n] (どちらも 0 始まりの配列で、添字 i は i-1 番目) */
    fenA?: number[];
    fenTree?: number[];
    /** Fenwick 木: 直前の手で書いた / 足した箱、組み立てで読んだ箱、次に触る箱 (無ければ 0) */
    lastIndex?: number;
    lastFrom?: number;
    nextIndex?: number;
    /** Fenwick 木: sum で足した箱 */
    taken?: number[];
}

/** getState に渡せるパラメータ。どれも省略可能 */
export interface StateParams {
    /** Brainfuck: テープの表示開始位置 */
    start?: number;
    /** Brainfuck: テープの表示セル数 */
    range?: number;
    /** グラフ: テキスト表現を組み立てる */
    withText?: boolean;
    /** 探索: キュー・訪問順・経路を組み立てる */
    withProgress?: boolean;
}

export interface VisualizerEngine {
    /** "brainfuck" | "graph" | "traversal" | "automaton" */
    setAlgorithm(name: string): void;
    load(source: string, input: string): void;
    /** 事前計算 (グラフならレイアウト収束) を1単位進める。準備完了なら true */
    prepare(): boolean;
    /** アルゴリズムを1手進める。継続可能なら true */
    step(): boolean;
    runToEnd(): void;
    stepBack(): void;
    /**
     * 現在の状態を受け取る。
     * 返る形はどのビジュアライザが動いているかで変わるので、
     * 呼び出し側が期待する型を指定する。
     */
    getState<T = GraphState>(params: StateParams): T;
    getOutput(): string;
    setBrainfuckModint(mod256: boolean): void;
}

/** core.js が window に生やすファクトリ */
export interface VisualizerModule {
    VisualizerEngine: new () => VisualizerEngine;
}

export type CreateVisualizerModule = (options?: {
    /** core.js が読むファイル (core.wasm) の URL を決める */
    locateFile?: (file: string) => string;
}) => Promise<VisualizerModule>;

declare global {
    /** App.tsx が読み込む /wasm/core.js が生やす */
    var createVisualizerModule: CreateVisualizerModule | undefined;
    /** public/wasm/ の中身のハッシュ。vite.config.ts が埋め込む */
    const __WASM_HASH__: string;
}
