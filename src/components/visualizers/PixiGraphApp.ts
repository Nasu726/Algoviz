import * as PIXI from 'pixi.js';
import type { VisualizerEngine, GraphState } from '../../types/engine';
import { sameState, snapshotState } from './stateDiff';

// C++ 側 GraphData の配列レイアウト。ここを変えるときは GraphData.hpp も揃える。
const NODE_STRIDE = 4; // [x, y, weight, colorId]
const EDGE_STRIDE = 4; // [from, to, weight, colorId]

// colorId → 実際の配色。C++ 側 (GraphColors.hpp) は「意味」だけを持ち、
// 見た目はここで決める。並び順は GraphColors.hpp の enum と揃えること。
//
//   0 未訪問 / 1 フロンティア / 2 訪問中 / 3 訪問済み / 4 経路上 / 5 始点 / 6 終点
export const NODE_STROKE = [0x263238, 0xf39c12, 0xe74c3c, 0x90a4ae, 0x27ae60, 0x2980b9, 0x8e44ad];
const NODE_FILL   = [0xffffff, 0xfff3e0, 0xffebee, 0xeceff1, 0xe8f5e9, 0xe3f2fd, 0xf3e5f5];

//   0 通常 / 1 探索木 / 2 今たどっている / 3 調べ終わった / 4 経路上
export const EDGE_COLOR  = [0x999999, 0x3498db, 0xe74c3c, 0xcfd8dc, 0x27ae60];
const EDGE_WIDTH  = [2, 3, 4, 2, 4];

// 上へ動く値を塗る色。節点ごと色を変えても、値のどれが上がるのかは分からない。
const RISING_FILL = 0xffcc80;

// 値を並べる節点 (B木) のセルの寸法。C++ の BTreeVisualizer と同じ値にする。
// 節点の幅は C++ が決めるので、ずれるとセルが箱からはみ出す。
const DIGIT_W  = 9.0;  // 16px 太字の数字1文字
const CELL_PAD = 7.0;  // 区切り線と数字の間
// 目標へ寄せる割合。EasedLayout::EASE と同じにして、値と節点の速さを揃える。
const VALUE_EASE = 0.203;
// 取り出した値を配列の上に浮かせる高さ (挿入ソート)
const HELD_LIFT = 58;
// 差し込むときに落ちるのにかけるフレーム数。VALUE_EASE で浮きの高さぶんを
// 詰めるのにかかる数に合わせてある。距離で終わりを決めると、落とす先の
// マス自身も動いている間は縮まらず、いつまでも消えないことがある。
const DROP_FRAMES = 24;
// 浮かせた値が落ち着いたとみなす、目標までの距離。最大まで拡大しても
// 1ピクセルに届かないので、ここで止めても跳ねて見えない
const HELD_EPSILON = 0.01;

// この縮尺より小さいと文字が数ピクセルにしか描かれず読めない。
// 描いても情報にならないうえに、辺の多いグラフでは描画コストの主因になる。
const TEXT_MIN_SCALE = 0.4;

// 倍率の上下限。ホイールとピンチで共有する。
const MIN_SCALE = 0.05;
const MAX_SCALE = 10;
const WHEEL_ZOOM_STEP = 1.1;

// 文字のテクスチャを拡大率に合わせて描き直す上限。文字は画面の倍率に関係なく
// devicePixelRatio の解像度で作られるので、拡大するとにじむ。
// 2 の冪の段でだけ描き直し、ズームの途中で毎フレーム作り直さないようにする。
const MAX_TEXT_ZOOM = 4;

// 頂点の脇に出す数値。ダイクストラの未到達は Infinity で渡ってくる。
const formatNodeValue = (v: number) => (Number.isFinite(v) ? v.toString() : '\u221e');

const nodeStroke = (id: number) => NODE_STROKE[id] ?? NODE_STROKE[0];
const nodeFill   = (id: number) => NODE_FILL[id] ?? NODE_FILL[0];
const edgeColor  = (id: number) => EDGE_COLOR[id] ?? EDGE_COLOR[0];
const edgeWidth  = (id: number) => EDGE_WIDTH[id] ?? EDGE_WIDTH[0];

export class PixiGraphApp {
    private app: PIXI.Application;
    private container: HTMLDivElement;
    private engine: VisualizerEngine;
    
    // PixiJSのオブジェクト群
    private world!: PIXI.Container;
    private edgeGraphics!: PIXI.Graphics;
    private nodeContainer!: PIXI.Container;
    private nodeSprites: PIXI.Container[] = [];
    private edgeWeightTexts: PIXI.Text[] = [];
    // FPS と描画数はデバッグ用。本番では作らない。
    // グラフに重なって読みづらくなるうえ、見れば分かる情報でもある。
    private fpsText?: PIXI.Text;
    private nodeRadius: number = 20.0;
    private isDirected: boolean = false;
    private isAutomaton: boolean = false;
    private edgeSymbols: boolean = false;
    private nodeLabels: string[] = [];
    private halfWidths: Float32Array = new Float32Array(0);
    // 上へ動く値 (B木の分割)。節点の番号と、その節点の何番目の値か
    private risingNode: number = -1;
    private risingSlot: number = -1;
    // 親へ移っている最中の値。行き先の節点とセル、今いる座標
    private flying: boolean = false;
    private flyNode: number = -1;
    private flySlot: number = -1;
    private flyX: number = 0;
    private flyY: number = 0;
    private flyGeneration: number = -1;
    private flySprite!: PIXI.Container;
    // 節点に属さない文字 (バケットの範囲など)。世界座標に置く。
    // 文字列が変わったときだけ作り直す
    private labelLayer!: PIXI.Container;
    private labelKey = '';
    // 配列から取り出して持ち上げている値 (挿入ソート)。空になるマスと、
    // 差し込むときに上から落ちる動き
    private holeIndex: number = -1;
    // 値の入っていないマス。空の箱として描く (マージソートの作業用の段など)
    private emptySlots: Set<number> = new Set();
    // 無いものとして扱うマス (スタック / キュー / デック)。使っていない節点は
    // 描かない。空の箱として描くと、入れ物の大きさが決まっているように見える
    private hiddenSlots: Set<number> = new Set();
    // 値を何桁で書くか (0 埋め) と、下線を引く桁 (右から数えて 0 始まり、-1 なら無し)。
    // 基数ソートが「今見ている桁」を示すのに使う
    private digitCount = 0;
    private digitFocus = -1;
    private digitBase = 10;
    private helding: boolean = false;
    // 浮かせた値が、目標の場所へ動いている途中か
    private heldMoving: boolean = false;
    private dropFrames: number = 0;
    private dropIndex: number = -1;
    private labelMode: GraphState['labelMode'] = 'index';
    private showWeights: boolean = false;
    
    // 状態管理フラグ
    private isInitialized = false;
    private isDestroyed = false;

    // グラフが差し替わったらカメラを合わせ直すための状態
    private lastGeneration = -1;
    // 直前に合わせた viewBounds。変わったときだけカメラを動かす
    private lastViewBounds = '';
    private needsFit = false;
    // 利用者が自分でカメラを動かしたか。動かしたなら自動の追従はやめる
    private userAdjusted = false;

    // 最後に描いたときの状態と見え方。どちらも変わっていなければ描き直さない
    private drawnState: GraphState | null = null;
    private drawnView = '';
    // 状態も見え方も同じでも、次のフレームを描く必要があるか
    private needsRedraw = true;

    // マウス操作用
    private isDragging = false;
    private lastPos = { x: 0, y: 0 };

    // タッチ操作用。1本指なら指の位置、2本指なら2点の中点を入れる。
    // TouchEvent.touches は常に「今触れている指」そのものなので、
    // pointerId を自前で数える方式と違って取りこぼしで状態が壊れない。
    private lastTouchPos: { x: number; y: number } | null = null;
    private lastPinchDist = 0;

    // 数字を下付き文字（Unicode）に変換する関数
    // 節点の半幅。指定が無ければ半径と同じ (今までどおりの円)
    // 値ごとのセルの境目と中心を、節点の中心から見た x で返す。
    // 文字は測らず、C++ と同じ式で並べる。測ると C++ の決めた箱の幅とずれる。
    private cellLayout(parts: string[]): { edges: number[]; centers: number[] } {
        const edges: number[] = [];
        const centers: number[] = [];
        const widths = parts.map((p) => p.length * DIGIT_W + CELL_PAD * 2);
        let x = -widths.reduce((a, b) => a + b, 0) / 2;
        for (const w of widths) {
            edges.push(x);
            centers.push(x + w / 2);
            x += w;
        }
        edges.push(x);
        return { edges, centers };
    }

    // 表示名を値ごとに分ける。値を持たない節点 (trie など) は空になる
    private valueParts(label: string): string[] {
        return label.length > 0 ? label.split(/ +/) : [];
    }

    // 親へ移った値を、元いた節点から入った先のセルまで動かす。
    // 高さの変わらない分割では節点がほとんど動かないので、
    // これが無いと値が一瞬で親に現れる。
    private updateFlyingValue(state: GraphState, nodeArray: Float32Array) {
        const generation = state.generation ?? 0;
        if (generation !== this.flyGeneration) {
            this.flyGeneration = generation;
            const from = state.landedFrom ?? -1;
            const to   = state.landedNode ?? -1;
            this.flying = from >= 0 && to >= 0;
            this.flyNode = to;
            this.flySlot = state.landedSlot ?? -1;
            if (this.flying) {
                this.flyX = nodeArray[from * NODE_STRIDE];
                this.flyY = nodeArray[from * NODE_STRIDE + 1];
            }
        }
        if (!this.flying) { this.flySprite.visible = false; return; }

        const parts = this.valueParts(this.nodeLabels[this.flyNode] ?? '');
        if (this.flySlot < 0 || this.flySlot >= parts.length ||
            this.flyNode * NODE_STRIDE >= nodeArray.length) {
            this.flying = false;
            this.flySprite.visible = false;
            return;
        }

        const { edges, centers } = this.cellLayout(parts);
        const tx = nodeArray[this.flyNode * NODE_STRIDE] + centers[this.flySlot];
        const ty = nodeArray[this.flyNode * NODE_STRIDE + 1];
        this.flyX += (tx - this.flyX) * VALUE_EASE;
        this.flyY += (ty - this.flyY) * VALUE_EASE;

        if (Math.hypot(tx - this.flyX, ty - this.flyY) < 0.5) {
            this.flying = false;
            this.flySprite.visible = false;
            return;
        }

        this.flySprite.visible = true;
        this.flySprite.position.set(this.flyX, this.flyY);
        const bg = this.flySprite.children[0] as PIXI.Graphics;
        const text = this.flySprite.children[1] as PIXI.Text;
        const w = edges[this.flySlot + 1] - edges[this.flySlot];
        bg.clear()
          .roundRect(-w / 2 + 2, -this.nodeRadius + 4, w - 4, this.nodeRadius * 2 - 8, 6)
          .fill(RISING_FILL).stroke({ width: 2, color: nodeStroke(1) });
        text.text = parts[this.flySlot];
    }

    // 配列から取り出した値を、空いたマスの上に浮かせる。差し込むときは
    // そこへ落とす。持ち上げた値は配列の中では空きになるので、
    // 動く様子が無いと値が瞬間移動して見える。
    //
    // B木の飛ぶ値とは同じ部品を使う。どちらか一方しか起きない。
    private updateHeldValue(state: GraphState, nodeArray: Float32Array): boolean {
        const held = state.heldValue ?? -1;
        const hole = state.holeIndex ?? -1;
        this.holeIndex = hole;
        this.heldMoving = false;

        const at = (i: number, dy: number) => ({
            x: nodeArray[i * NODE_STRIDE], y: nodeArray[i * NODE_STRIDE + 1] + dy,
        });
        const inRange = (i: number) => i >= 0 && i * NODE_STRIDE < nodeArray.length;

        // 持ち上げている間は、空いたマスの上に浮かせておく。
        // 空きが左へ移るとこちらも横に付いていく
        if (held >= 0 && inRange(hole)) {
            if (!this.helding) {
                const from = at(hole, 0); // 持ち上げ始め。マスの位置から浮き上がる
                this.flyX = from.x;
                this.flyY = from.y;
            }
            this.helding = true;
            this.dropFrames = 0;
            const to = at(hole, -HELD_LIFT);
            this.flyX += (to.x - this.flyX) * VALUE_EASE;
            this.flyY += (to.y - this.flyY) * VALUE_EASE;
            this.heldMoving = Math.hypot(to.x - this.flyX, to.y - this.flyY) >= HELD_EPSILON;
            // 十分近づいたら、ぴったり合わせて終わりにする
            if (!this.heldMoving) { this.flyX = to.x; this.flyY = to.y; }
            this.drawHeld(held);
            return true;
        }

        // 差し込んだ。浮いていた場所から、置かれたマスへ落とす
        if (this.helding) {
            this.helding = false;
            this.dropIndex = state.droppedAt ?? -1;
            this.dropFrames = inRange(this.dropIndex) ? DROP_FRAMES : 0;
        }

        if (this.dropFrames > 0 && inRange(this.dropIndex)) {
            this.dropFrames--;
            const to = at(this.dropIndex, 0);
            this.flyX += (to.x - this.flyX) * VALUE_EASE;
            this.flyY += (to.y - this.flyY) * VALUE_EASE;
            if (this.dropFrames > 0) {
                this.drawHeld(this.valueOf(nodeArray, this.dropIndex));
                return true;
            }
        }

        this.dropFrames = 0;
        this.flySprite.visible = false;
        return false;
    }

    private valueOf(nodeArray: Float32Array, i: number): number {
        return nodeArray[i * NODE_STRIDE + 2];
    }

    private drawHeld(value: number) {
        this.flySprite.visible = true;
        this.flySprite.position.set(this.flyX, this.flyY);
        const bg = this.flySprite.children[0] as PIXI.Graphics;
        const text = this.flySprite.children[1] as PIXI.Text;
        const w = this.nodeRadius * 2.2;
        bg.clear()
          .roundRect(-w / 2, -this.nodeRadius, w, this.nodeRadius * 2, this.nodeRadius * 0.6)
          .fill(RISING_FILL).stroke({ width: 3, color: nodeStroke(1) });
        text.text = formatNodeValue(value);
    }

    private halfWidthOf(i: number): number {
        const w = this.halfWidths[i];
        return Number.isFinite(w) && w > 0 ? w : this.nodeRadius;
    }

    // 節点の中心から、外周までの距離を向き (dx, dy) について返す。
    // 円なら半径そのもの、横長の箱なら箱との交点までの距離。
    private edgeInset(i: number, dx: number, dy: number): number {
        const hw = this.halfWidthOf(i);
        const hh = this.nodeRadius;
        if (hw <= hh + 0.01) return hh + 2; // 円のまま

        const len = Math.hypot(dx, dy);
        if (len < 1e-6) return hh + 2;
        const nx = Math.abs(dx) / len, ny = Math.abs(dy) / len;
        // 箱の縁に当たるまでの距離。x か y のどちらが先に縁へ届くか
        const tx = nx > 1e-6 ? hw / nx : Infinity;
        const ty = ny > 1e-6 ? hh / ny : Infinity;
        return Math.min(tx, ty) + 2;
    }

    private toSubscript(num: number): string {
        const subscripts = ['₀', '₁', '₂', '₃', '₄', '₅', '₆', '₇', '₈', '₉'];
        return num.toString().split('').map(digit => subscripts[parseInt(digit, 10)]).join('');
    }

    // 描画ループで例外が出たときに呼ぶ。PixiJS の ticker は例外が出ると次のフレームを
    // 予約しないので、黙ってキャンバスが止まらないよう React 側へ知らせる
    private onError?: (error: unknown) => void;

    constructor(container: HTMLDivElement, engine: VisualizerEngine, onError?: (error: unknown) => void) {
        this.container = container;
        this.engine = engine;
        this.onError = onError;
        this.app = new PIXI.Application();
    }

    // ==========================================
    // Reactから設定を受け取るメソッド
    // ==========================================
    public updateSettings(settings: { showWeights: boolean }) {
        this.showWeights = settings.showWeights;
    }

    // キャンバスのサイズを外側の要素に合わせる
    public resize(width: number, height: number) {
        if (!this.isInitialized || this.isDestroyed) return;
        if (width <= 0 || height <= 0) return;
        this.app.renderer.resize(width, height);
        this.app.stage.hitArea = new PIXI.Rectangle(0, 0, this.app.screen.width, this.app.screen.height);
        // 表示領域が変わったので、全体が収まるよう合わせ直す
        this.needsFit = true;
        this.userAdjusted = false;
        // 収める範囲を自分で決めているもの (スタックなど) は、範囲が変わったときしか
        // 合わせない。範囲が同じでも合わせ直させる
        this.lastViewBounds = '';
        // 大きさを変えるとキャンバスの中身は消える。同じ大きさでも消える
        this.needsRedraw = true;
    }

    // 初期化処理（Reactから呼ばれる）
    public async init() {
        await this.app.init({ 
            // 置かれた場所の大きさで作る。固定値だと初期表示だけコンテナと食い違う
            // (ResizeObserver の初回通知は下の await より前に来るので、そこでは直せない)。
            width: this.container.clientWidth || 800,
            height: this.container.clientHeight || 600,
            backgroundColor: 0xfcfcfc,
            antialias: true,
            resolution: window.devicePixelRatio || 1,
            autoDensity: true
        });
        
        // 初期化を待っている間にReactがコンポーネントを破棄していたら、即座に終了する
        if (this.isDestroyed) {
            this.app.destroy({ removeView: true });
            return;
        }

        this.container.appendChild(this.app.canvas);
        
        this.world = new PIXI.Container();
        this.app.stage.addChild(this.world);

        this.edgeGraphics = new PIXI.Graphics();
        this.world.addChild(this.edgeGraphics);

        this.nodeContainer = new PIXI.Container();
        this.world.addChild(this.nodeContainer);

        // 親へ移っている最中の値。節点の上に描く
        this.flySprite = new PIXI.Container();
        this.flySprite.visible = false;
        this.flySprite.addChild(new PIXI.Graphics());
        const flyLabel = new PIXI.Text({ text: '', style: { fontSize: 16, fill: 0x333333, fontWeight: 'bold' } });
        flyLabel.anchor.set(0.5);
        this.flySprite.addChild(flyLabel);
        this.world.addChild(this.flySprite);

        this.labelLayer = new PIXI.Container();
        this.world.addChild(this.labelLayer);

        if (import.meta.env.DEV) {
            this.fpsText = new PIXI.Text({ text: 'FPS: 0', style: { fontSize: 16, fill: 0x000000 } });
            this.fpsText.x = 10;
            this.fpsText.y = 20;
            this.app.stage.addChild(this.fpsText);
        }

        this.setupEvents();
        
        // ゲームループの登録。PixiJS は放っておくと毎フレーム画面全体を描くので、
        // それを外して、変化があったときだけ renderFrame から描く
        this.app.ticker.remove(this.app.render, this.app);
        this.app.ticker.add(this.renderLoop);
        
        this.isInitialized = true;

        // init を待っている間にレイアウトが確定していることがあるので、
        // 最後にもう一度コンテナに合わせる
        this.resize(this.container.clientWidth, this.container.clientHeight);
    }

    // ノード1個分の表示部品をまとめて作る。
    // 頂点数はグラフごとに変わるので、必要になった分だけ作って使い回す
    // (エッジの重みテキストと同じ方式)。
    private createNodeGroup(): PIXI.Container {
        const nodeGroup = new PIXI.Container();

        // 1. 白抜きの円
        const bg = new PIXI.Graphics();
        nodeGroup.addChild(bg);

        // 2. 二重丸（Accepting）用の輪っか
        const acceptRing = new PIXI.Graphics();
        acceptRing.label = "acceptRing";
        nodeGroup.addChild(acceptRing);

        // 値を並べる節点 (B木) の区切り線と、上へ動く値の塗り
        const cells = new PIXI.Graphics();
        cells.label = "cells";
        nodeGroup.addChild(cells);

        // 値ごとのテキスト。必要になった節点だけが中身を持つ
        const valueTexts = new PIXI.Container();
        valueTexts.label = "valueTexts";
        nodeGroup.addChild(valueTexts);

        // 3. "start ->" の矢印
        const startArrow = new PIXI.Graphics();
        startArrow.label = "startArrow";
        nodeGroup.addChild(startArrow);

        // 矢印用のテキスト
        const startText = new PIXI.Text({ text: 'start', style: { fontSize: 14, fill: 0x555555, fontWeight: 'bold' } });
        startText.label = "startText";
        startText.anchor.set(0.5, 0.5);
        nodeGroup.addChild(startText);

        // 4. ノードのラベルテキスト
        const labelText = new PIXI.Text({ text: '', style: { fontSize: 16, fill: 0x333333, fontWeight: 'bold' } });
        labelText.anchor.set(0.5);
        labelText.label = "labelText";
        nodeGroup.addChild(labelText);

        // 5. ノードの重みテキスト（緑色）
        const weightText = new PIXI.Text({ text: '', style: { fontSize: 13, fill: 0x27ae60, stroke: { color: 0xffffff, width: 3 }, fontWeight: 'bold' } });
        weightText.anchor.set(0.5);
        weightText.label = "weightText";
        nodeGroup.addChild(weightText);

        nodeGroup.visible = false;
        this.nodeContainer.addChild(nodeGroup);
        return nodeGroup;
    }

    // マスの中の値。桁数が決まっているときは、その基数で書いて 0 で埋める
    // (基数ソートの 0101 など)
    private formatCellValue(v: number): string {
        if (!Number.isFinite(v) || this.digitCount <= 0) return formatNodeValue(v);
        return Math.trunc(v).toString(this.digitBase).padStart(this.digitCount, '0');
    }

    // 節点に属さない文字を置き直す。既定は右端を x に揃える (段の左に書く用途)。
    // 見出しとして列の上に置くときは中央に揃える
    private updateLabels(labels: { x: number; y: number; text: string; align?: string }[]) {
        const key = labels.map((l) => `${l.x},${l.y},${l.text},${l.align ?? ''}`).join('|');
        if (key === this.labelKey) return;
        this.labelKey = key;

        this.labelLayer.removeChildren().forEach((c) => c.destroy());
        for (const l of labels) {
            const t = new PIXI.Text({
                text: l.text, style: { fontSize: 14, fill: 0x546e7a, fontWeight: 'bold' },
            });
            t.anchor.set(l.align === 'center' ? 0.5 : 1, 0.5);
            t.position.set(l.x, l.y);
            this.labelLayer.addChild(t);
        }
    }

    // グラフ全体が画面に収まるようにカメラを合わせる
    private fitToView(nodeArray: Float32Array) {
        if (nodeArray.length === 0) return;

        let minX = Infinity, maxX = -Infinity, minY = Infinity, maxY = -Infinity;
        for (let i = 0; i < nodeArray.length; i += NODE_STRIDE) {
            const x = nodeArray[i], y = nodeArray[i + 1];
            if (!Number.isFinite(x) || !Number.isFinite(y)) continue;
            minX = Math.min(minX, x); maxX = Math.max(maxX, x);
            minY = Math.min(minY, y); maxY = Math.max(maxY, y);
        }
        if (!Number.isFinite(minX)) return;

        // 節点に属さない文字も収める。段の左に書く範囲は節点より左に出る
        if (this.labelLayer.children.length > 0) {
            const lb = this.labelLayer.getLocalBounds();
            minX = Math.min(minX, lb.x); maxX = Math.max(maxX, lb.x + lb.width);
            minY = Math.min(minY, lb.y); maxY = Math.max(maxY, lb.y + lb.height);
        }
        this.fitToBox(minX, minY, maxX, maxY);
    }

    // 指定した範囲が画面に収まるようにカメラを合わせる
    private fitToBox(minX: number, minY: number, maxX: number, maxY: number) {
        const pad = this.nodeRadius + 40;
        const w = (maxX - minX) + pad * 2;
        const h = (maxY - minY) + pad * 2;
        const vw = this.app.screen.width;
        const vh = this.app.screen.height;

        const scale = Math.max(0.05, Math.min(2, Math.min(vw / w, vh / h)));
        this.world.scale.set(scale);
        this.world.position.set(
            vw / 2 - ((minX + maxX) / 2) * scale,
            vh / 2 - ((minY + maxY) / 2) * scale
        );
    }

    // ★ イベント設定
    private setupEvents() {
        this.app.stage.eventMode = 'static';
        // canvas.width は devicePixelRatio 倍のデバイスピクセル。
        // 当たり判定やカリングは論理サイズ (app.screen) で見る。
        this.app.stage.hitArea = new PIXI.Rectangle(0, 0, this.app.screen.width, this.app.screen.height);

        // マウスのパン。タッチは下の onTouch* が見るので、ここでは弾く。
        // 弾かないと、2本指のときにパンとピンチが同時に走って画面が跳ねる。
        this.app.stage.on('pointerdown', (e) => {
            if (e.pointerType === 'touch') return;
            this.isDragging = true;
            this.lastPos = { x: e.global.x, y: e.global.y };
        });
        this.app.stage.on('pointermove', (e) => {
            if (!this.isDragging || e.pointerType === 'touch') return;
            const dx = e.global.x - this.lastPos.x;
            const dy = e.global.y - this.lastPos.y;
            if (dx !== 0 || dy !== 0) this.userAdjusted = true;
            this.world.position.x += dx;
            this.world.position.y += dy;
            this.lastPos = { x: e.global.x, y: e.global.y };
        });
        this.app.stage.on('pointerup', () => (this.isDragging = false));
        this.app.stage.on('pointerupoutside', () => (this.isDragging = false));

        // passive を明示する。既定に任せると preventDefault() が効くかがブラウザ任せになる。
        const opts = { passive: false } as const;
        this.app.canvas.addEventListener('wheel', this.onWheel, opts);
        this.app.canvas.addEventListener('touchstart', this.onTouchStart, opts);
        this.app.canvas.addEventListener('touchmove', this.onTouchMove, opts);
        this.app.canvas.addEventListener('touchend', this.onTouchEnd, opts);
        this.app.canvas.addEventListener('touchcancel', this.onTouchEnd, opts);
        this.app.canvas.addEventListener('webglcontextrestored', this.onContextRestored);
    }

    // GPU 側の中身が失われたあとは、何も変わっていなくても描き直す
    private onContextRestored = () => { this.needsRedraw = true; };

    // クライアント座標をキャンバス内の座標へ。autoDensity なので CSS ピクセル = 論理ピクセル。
    private toCanvas(clientX: number, clientY: number) {
        const rect = this.app.canvas.getBoundingClientRect();
        return { x: clientX - rect.left, y: clientY - rect.top };
    }

    // 画面上の (px, py) を固定したまま倍率を変える。ホイールもピンチもここを通る。
    private zoomAround(px: number, py: number, scaleChange: number) {
        const oldScale = this.world.scale.x;
        const newScale = Math.max(MIN_SCALE, Math.min(oldScale * scaleChange, MAX_SCALE));
        const actual = newScale / oldScale;

        this.world.position.x = px - (px - this.world.position.x) * actual;
        this.world.position.y = py - (py - this.world.position.y) * actual;
        this.world.scale.set(newScale);
    }

    private panBy(x: number, y: number) {
        if (!this.lastTouchPos) return;
        this.world.position.x += x - this.lastTouchPos.x;
        this.world.position.y += y - this.lastTouchPos.y;
    }

    // 指の数が変わったら基準を取り直す。取り直さないと、
    // 残った指の位置へ world が一気に飛ぶ。
    private syncTouch(e: TouchEvent) {
        if (e.touches.length >= 2) {
            const a = this.toCanvas(e.touches[0].clientX, e.touches[0].clientY);
            const b = this.toCanvas(e.touches[1].clientX, e.touches[1].clientY);
            this.lastTouchPos = { x: (a.x + b.x) / 2, y: (a.y + b.y) / 2 };
            this.lastPinchDist = Math.hypot(b.x - a.x, b.y - a.y);
        } else if (e.touches.length === 1) {
            this.lastTouchPos = this.toCanvas(e.touches[0].clientX, e.touches[0].clientY);
            this.lastPinchDist = 0;
        } else {
            this.lastTouchPos = null;
            this.lastPinchDist = 0;
        }
    }

    // ★ アロー関数にしておくことで、thisのスコープが外れない＆イベント解除が簡単に！
    private onWheel = (e: WheelEvent) => {
        e.preventDefault();
        this.userAdjusted = true;
        const p = this.toCanvas(e.clientX, e.clientY);
        this.zoomAround(p.x, p.y, e.deltaY < 0 ? WHEEL_ZOOM_STEP : 1 / WHEEL_ZOOM_STEP);
    };

    private onTouchStart = (e: TouchEvent) => this.syncTouch(e);
    private onTouchEnd = (e: TouchEvent) => this.syncTouch(e);

    private onTouchMove = (e: TouchEvent) => {
        // ブラウザ既定のピンチやページスクロールに持っていかれないようにする
        e.preventDefault();
        this.userAdjusted = true;

        if (e.touches.length >= 2) {
            const a = this.toCanvas(e.touches[0].clientX, e.touches[0].clientY);
            const b = this.toCanvas(e.touches[1].clientX, e.touches[1].clientY);
            const mid = { x: (a.x + b.x) / 2, y: (a.y + b.y) / 2 };
            const dist = Math.hypot(b.x - a.x, b.y - a.y);

            if (this.lastPinchDist > 0) {
                // 先に中点の移動ぶんを平行移動し、そのあと中点を固定して拡大する。
                // この順にすると、指の下にあった点が指の下に残る。
                this.panBy(mid.x, mid.y);
                this.zoomAround(mid.x, mid.y, dist / this.lastPinchDist);
            }
            this.lastTouchPos = mid;
            this.lastPinchDist = dist;
            return;
        }

        const p = this.toCanvas(e.touches[0].clientX, e.touches[0].clientY);
        this.panBy(p.x, p.y);
        this.lastTouchPos = p;
        this.lastPinchDist = 0;
    };

    private isVisible(x: number, y: number): boolean {
        const screenX = x * this.world.scale.x + this.world.position.x;
        const screenY = y * this.world.scale.y + this.world.position.y;
        return screenX >= -50 && screenX <= this.app.screen.width + 50 &&
               screenY >= -50 && screenY <= this.app.screen.height + 50;
    }

    // ノードの座標(fx, fy)と、既に使用されている角度の配列から、最大の隙間の角度を返す関数
    private getLargestGapAngle(angles: number[] | undefined, fx: number, fy: number): number {
        let baseAngle = -Math.PI / 2; // デフォルトは真上

        if (angles && angles.length > 0) {
            if (angles.length === 1) {
                // 辺が1本ならその真逆
                baseAngle = angles[0] + Math.PI;
            } else {
                const sortedAngles = angles.map(a => a >= 0 ? a : a + 2 * Math.PI).sort((a, b) => a - b);
                let maxGap = 0;
                
                for (let j = 0; j < sortedAngles.length; j++) {
                    const a1 = sortedAngles[j];
                    const a2 = sortedAngles[(j + 1) % sortedAngles.length];
                    let gap = a2 - a1;
                    if (gap < 0) gap += 2 * Math.PI; 
                    
                    if (gap > maxGap) {
                        maxGap = gap;
                        baseAngle = a1 + gap / 2; // 隙間の中央
                    }
                }
            }
        } else {
            // 辺が全く無い場合はキャンバスの外側へ
            const outX = fx - 400; 
            const outY = fy - 300;
            if (outX !== 0 || outY !== 0) {
                baseAngle = Math.atan2(outY, outX);
            }
        }
        return baseAngle;
    }

    // world の中の文字を、今の拡大率で読める解像度にそろえる。
    // 文字は描くたびに増減するので、描く直前に全部を確かめる (変わったものだけ描き直る)
    private syncTextResolution() {
        const zoom = Math.min(MAX_TEXT_ZOOM, 2 ** Math.ceil(Math.log2(Math.max(1, this.world.scale.x))));
        const resolution = (window.devicePixelRatio || 1) * zoom;
        const visit = (node: PIXI.Container) => {
            for (const child of node.children) {
                if (child instanceof PIXI.Text) {
                    if (child.resolution !== resolution) child.resolution = resolution;
                } else {
                    visit(child);
                }
            }
        };
        visit(this.world);
    }

    private renderLoop = () => {
        if (this.isDestroyed) return;
        try {
            this.renderFrame();
        } catch (error) {
            this.app.ticker.remove(this.renderLoop);
            console.error(error);
            this.onError?.(error);
        }
    };

    // 状態とは別に見た目を決めるもの。カメラは操作の種類ごとに印を付けず、結果の値で比べる
    private viewKey(): string {
        const { position, scale } = this.world;
        const { width, height } = this.app.screen;
        return [position.x, position.y, scale.x, width, height,
                window.devicePixelRatio, this.showWeights].join(',');
    }

    private renderFrame() {
        // レイアウトの収束計算だけを進める。アルゴリズムの1手 (step) は
        // 再生コントロール側が叩くので、描画ループからは呼ばない。
        this.engine.prepare();
        const state = this.engine.getState<GraphState>({});

        // 止まっている間は描かない。見ているだけで電池を使ってしまうため
        if (!this.needsRedraw && this.drawnState && this.viewKey() === this.drawnView &&
            sameState(this.drawnState, state)) return;

        const nodeArray = new Float32Array(state.nodes);
        const edgeArray = new Float32Array(state.edges);

        // ==========================================
        // 1. 表示部品プールの準備（頂点数・辺数に合わせて伸ばす）
        // ==========================================
        const nodeCount = nodeArray.length / NODE_STRIDE;
        while (this.nodeSprites.length < nodeCount) {
            this.nodeSprites.push(this.createNodeGroup());
        }

        // グラフが作り直されたら全体を画面に収め直す
        if (state.generation !== this.lastGeneration) {
            this.lastGeneration = state.generation;
            this.needsFit = true;
            this.userAdjusted = false;
            this.lastViewBounds = '';
        }

        // カメラは文字も収まるように合わせるので、合わせる前に置く。
        // 後にすると、開いた直後だけ文字を数えずに合わせてしまう
        this.updateLabels(state.labels ?? []);

        // 収束を待たずに追従させる。木は挿入のたびに形が変わるので、
        // 安定するまで待つと育った先が画面の外へ出たままになる。
        //
        // ただし利用者がカメラを動かしたらそこで追従をやめる。
        // 力学モデルの収束は最大 LAYOUT_FRAME_LIMIT フレームかかるので、
        // 待たずに合わせ続けると、その間ずっとドラッグやホイールが打ち消される。
        // 収める範囲を自分で決めているものは、そちらに従う。
        // 節点の今いる場所に毎フレーム合わせると、マスが1つ入るあいだ画面全体が
        // 横へ流れ続け、出し入れの動きと紛れる (スタック / キュー / デック)
        const box = state.viewBounds;
        if (box && box.length === 4) {
            const key = box.join(',');
            if (key !== this.lastViewBounds && !this.userAdjusted) {
                this.lastViewBounds = key;
                this.fitToBox(box[0], box[1], box[2], box[3]);
            }
        } else if (this.needsFit && !this.userAdjusted) {
            this.fitToView(nodeArray);
            if (state.layoutStable) this.needsFit = false;
        }

        // グラフ自身の性質は C++ が唯一の情報源
        this.isDirected = !!state.isDirected;
        this.isAutomaton = !!state.isAutomaton;
        this.labelMode = state.labelMode ?? 'index';
        this.edgeSymbols = !!state.edgeSymbols;
        this.nodeLabels = state.nodeLabels ?? [];
        this.halfWidths = state.nodeHalfWidths ?? new Float32Array(0);
        this.risingNode = state.risingNode ?? -1;
        this.risingSlot = state.risingSlot ?? -1;
        this.emptySlots = new Set(state.emptySlots ?? []);
        this.hiddenSlots = new Set(state.hiddenSlots ?? []);
        this.digitCount = state.digitCount ?? 0;
        this.digitFocus = state.digitFocus ?? -1;
        this.digitBase = state.digitBase ?? 10;

        // 節点を描く前に進める。飛んでいる値のマスは節点側で描かない
        if (!this.updateHeldValue(state, nodeArray)) {
            this.updateFlyingValue(state, nodeArray);
        }
        const startIdx: number = state.startNodeIndex ?? -1;
        const accepting: Set<number> = new Set(state.acceptingStates ?? []);

        // 縮尺が小さいときは文字を全部省く
        const readable = this.world.scale.x >= TEXT_MIN_SCALE;
        // 何が「重み」として意味を持つかはグラフ側の性質で決まる。
        // 重み無しグラフに辺の重みは無いし、頂点の脇の数字はダイクストラの
        // 暫定距離か、入力された頂点の重みのどちらかがあるときだけ意味を持つ。
        // 辺に載っているのが記号のとき (オートマトンの遷移記号、trie の文字) は、
        // それが無いと図が読めないので表示の好みでは消さない。
        const showEdgeWeight = readable &&
            (this.edgeSymbols || (this.showWeights && !!state.weighted));
        const hasNodeValue = state.nodeValueMode === 'distance' || !!state.hasNodeWeights;
        const showNodeValue = this.showWeights && readable && hasNodeValue;

        const edgeCount = edgeArray.length / EDGE_STRIDE;
        while (this.edgeWeightTexts.length < edgeCount) {
            const text = new PIXI.Text({ text: '', style: { fontSize: 13, fill: 0xe74c3c, stroke: { color: 0xffffff, width: 3 }, fontWeight: 'bold' } });
            text.anchor.set(0.5);
            this.edgeWeightTexts.push(text);
            this.world.addChild(text);
        }
        for (let i = edgeCount; i < this.edgeWeightTexts.length; i++) this.edgeWeightTexts[i].visible = false;

        // ==========================================
        // 2. 各ノードに繋がっている辺の角度を収集 ＆ 多重辺のカウント
        // ==========================================
        const nodeAngles: { [nodeIdx: number]: number[] } = {};
        const edgeTotalCounts: { [key: string]: number } = {}; // ★追加: ペア間の辺の総数

        for (let i = 0; i < edgeArray.length; i += EDGE_STRIDE) {
            const fromIdx = edgeArray[i], toIdx = edgeArray[i + 1];
            
            // ペア間の辺の総数をカウント（A->BもB->Aも同じペアとしてまとめる）
            const minIdx = Math.min(fromIdx, toIdx), maxIdx = Math.max(fromIdx, toIdx);
            const edgeKey = `${minIdx}-${maxIdx}`;
            edgeTotalCounts[edgeKey] = (edgeTotalCounts[edgeKey] || 0) + 1;

            if (fromIdx !== toIdx) { // 自己ループ以外
                const fx = nodeArray[fromIdx * NODE_STRIDE], fy = nodeArray[fromIdx * NODE_STRIDE + 1];
                const tx = nodeArray[toIdx * NODE_STRIDE], ty = nodeArray[toIdx * NODE_STRIDE + 1];
                
                const angleFrom = Math.atan2(ty - fy, tx - fx);
                const angleTo = Math.atan2(fy - ty, fx - tx);

                if (!nodeAngles[fromIdx]) nodeAngles[fromIdx] = [];
                nodeAngles[fromIdx].push(angleFrom);

                if (!nodeAngles[toIdx]) nodeAngles[toIdx] = [];
                nodeAngles[toIdx].push(angleTo);
            }
        }

        // ==========================================
        // 3. エッジの更新
        // ==========================================
        this.edgeGraphics.clear();
        const edgeCounts: { [key: string]: number } = {};
        const arrowPolygons: { pts: number[]; color: number }[] = [];
        const selfLoopBaseAngles: { [nodeIdx: number]: number } = {};

        for (let i = 0; i < edgeArray.length; i += EDGE_STRIDE) {
            const fromIdx = edgeArray[i], toIdx = edgeArray[i + 1], weight = edgeArray[i + 2];
            const fx = nodeArray[fromIdx * NODE_STRIDE], fy = nodeArray[fromIdx * NODE_STRIDE + 1];
            const tx = nodeArray[toIdx * NODE_STRIDE], ty = nodeArray[toIdx * NODE_STRIDE + 1];

            const colorId = edgeArray[i + 3];
            const strokeStyle = { width: edgeWidth(colorId) / this.world.scale.x, color: edgeColor(colorId) };
            const textObj = this.edgeWeightTexts[i / EDGE_STRIDE];

            // 画面外の辺のテキストも必ず隠す。ここで落とさないと
            // 前のグラフの重みが画面に取り残される。
            const onScreen = this.isVisible(fx, fy) || this.isVisible(tx, ty);
            textObj.visible = onScreen && showEdgeWeight;

            if (onScreen) {
                const minIdx = Math.min(fromIdx, toIdx), maxIdx = Math.max(fromIdx, toIdx);
                const edgeKey = `${minIdx}-${maxIdx}`;
                const count = edgeCounts[edgeKey] || 0;
                edgeCounts[edgeKey] = count + 1;
                const totalEdges = edgeTotalCounts[edgeKey]; // ★そのペア間に何本の辺があるか

                const actualRadius = this.nodeRadius + 2;
                // 3列目の意味はグラフの種類で変わる (C++ 側 usesSymbols)
                textObj.text = this.edgeSymbols
                    ? String.fromCharCode(weight)
                    : weight.toString();

                if (fromIdx === toIdx) {
                    // ----------------------------------------
                    // 自己ループの処理
                    // ----------------------------------------
                    let baseAngle: number;
                    
                    if (selfLoopBaseAngles[fromIdx] !== undefined) {
                        // 2本目以降の自己ループなら、記憶しておいた同じ角度を使う
                        baseAngle = selfLoopBaseAngles[fromIdx];
                    } else {
                        // 1本目の自己ループなら最大の隙間を探して記憶する
                        baseAngle = this.getLargestGapAngle(nodeAngles[fromIdx], fx, fy);
                        selfLoopBaseAngles[fromIdx] = baseAngle;
                        
                        if (!nodeAngles[fromIdx]) nodeAngles[fromIdx] = [];
                        nodeAngles[fromIdx].push(baseAngle);
                    }

                    // countが0（1本目）なら常に基本サイズ。多重ループ（count > 0）の時だけ大きくなる
                    const loopDistance = actualRadius * 3.5 + count * (actualRadius * 1.5); 
                    const spread = Math.PI / 5;
                    const outAngle = baseAngle + spread, inAngle = baseAngle - spread;

                    const cp1X = fx + loopDistance * Math.cos(outAngle), cp1Y = fy + loopDistance * Math.sin(outAngle);
                    const cp2X = fx + loopDistance * Math.cos(inAngle), cp2Y = fy + loopDistance * Math.sin(inAngle);
                    const startX = fx + actualRadius * Math.cos(outAngle), startY = fy + actualRadius * Math.sin(outAngle);
                    const endX = fx + actualRadius * Math.cos(inAngle), endY = fy + actualRadius * Math.sin(inAngle);

                    this.edgeGraphics.moveTo(startX, startY).bezierCurveTo(cp1X, cp1Y, cp2X, cp2Y, endX, endY).stroke(strokeStyle);
                    
                    // テキストの距離を、実際の曲線の頂点（loopDistanceの約75%）に合わせる
                    const textDist = loopDistance * 0.75 + 10; 
                    textObj.position.set(fx + textDist * Math.cos(baseAngle), fy + textDist * Math.sin(baseAngle));

                    if (this.isDirected) {
                        const dirX = endX - cp2X, dirY = endY - cp2Y;
                        const arrowAngle = Math.atan2(dirY, dirX), arrowSize = 10, wingAngle = Math.PI / 6;
                        arrowPolygons.push({ color: edgeColor(colorId), pts: [endX, endY, endX - arrowSize * Math.cos(arrowAngle - wingAngle), endY - arrowSize * Math.sin(arrowAngle - wingAngle), endX - arrowSize * Math.cos(arrowAngle + wingAngle), endY - arrowSize * Math.sin(arrowAngle + wingAngle)] });
                    }
                } else {
                    // ----------------------------------------
                    // 通常の辺・多重辺の処理
                    // ----------------------------------------
                    const dx = tx - fx, dy = ty - fy;
                    const dist = Math.sqrt(dx * dx + dy * dy);
                    const midX = (fx + tx) / 2, midY = (fy + ty) / 2;

                    // 総数に応じて対称的なオフセットを計算する
                    let offset = 0;
                    if (totalEdges > 1) {
                        const spacing = 22; // 曲線の膨らみ幅
                        if (totalEdges % 2 === 1) {
                            // 奇数本 (例: 3本なら 0, +22, -22)
                            if (count > 0) {
                                const pair = Math.ceil(count / 2);
                                offset = (count % 2 === 1 ? 1 : -1) * pair * spacing;
                            }
                        } else {
                            // 偶数本 (例: 2本なら +11, -11)
                            const pair = Math.floor(count / 2);
                            const base = spacing / 2 + pair * spacing;
                            offset = (count % 2 === 0 ? 1 : -1) * base;
                        }
                    }

                    // A->B と B->A で曲がる方向が同じ側にならないように反転処理
                    const isReversed = fromIdx > toIdx;
                    const actualOffset = isReversed ? -offset : offset;

                    if (actualOffset === 0) {
                        // 直線
                        const ndx = dx / dist, ndy = dy / dist;
                        // 節点ごとに形が違うので、端点はそれぞれの縁で止める
                        const fromInset = this.edgeInset(fromIdx, ndx, ndy);
                        const toInset   = this.edgeInset(toIdx, ndx, ndy);
                        const startX = fx + ndx * fromInset, startY = fy + ndy * fromInset;
                        const endX = tx - ndx * toInset, endY = ty - ndy * toInset;

                        this.edgeGraphics.moveTo(startX, startY).lineTo(endX, endY).stroke(strokeStyle);

                        // 直線の場合は進行方向の左側に配置
                        const nx = -ndy, ny = ndx;
                        textObj.position.set(midX + nx * 12, midY + ny * 12);

                        if (this.isDirected) {
                            const arrowAngle = Math.atan2(ndy, ndx), arrowSize = 10, wingAngle = Math.PI / 6;
                            arrowPolygons.push({ color: edgeColor(colorId), pts: [endX, endY, endX - arrowSize * Math.cos(arrowAngle - wingAngle), endY - arrowSize * Math.sin(arrowAngle - wingAngle), endX - arrowSize * Math.cos(arrowAngle + wingAngle), endY - arrowSize * Math.sin(arrowAngle + wingAngle)] });
                        }
                    } else {
                        // 曲線
                        const normalX = -dy / dist, normalY = dx / dist;
                        const controlX = midX + normalX * actualOffset, controlY = midY + normalY * actualOffset;
                        
                        const vFromControlX = controlX - fx, vFromControlY = controlY - fy;
                        const lenFrom = Math.sqrt(vFromControlX ** 2 + vFromControlY ** 2);
                        const fromInset = this.edgeInset(fromIdx, vFromControlX, vFromControlY);
                        const startX = fx + (vFromControlX / lenFrom) * fromInset, startY = fy + (vFromControlY / lenFrom) * fromInset;

                        const vToControlX = controlX - tx, vToControlY = controlY - ty;
                        const lenTo = Math.sqrt(vToControlX ** 2 + vToControlY ** 2);
                        const toInset = this.edgeInset(toIdx, vToControlX, vToControlY);
                        const endX = tx + (vToControlX / lenTo) * toInset, endY = ty + (vToControlY / lenTo) * toInset;

                        this.edgeGraphics.moveTo(startX, startY).quadraticCurveTo(controlX, controlY, endX, endY).stroke(strokeStyle);

                        // 曲線の頂点にテキストを配置
                        const apexX = 0.25 * startX + 0.5 * controlX + 0.25 * endX;
                        const apexY = 0.25 * startY + 0.5 * controlY + 0.25 * endY;
                        const cdx = controlX - midX, cdy = controlY - midY;
                        const clen = Math.sqrt(cdx * cdx + cdy * cdy);
                        const ncx = clen > 0 ? cdx / clen : 0, ncy = clen > 0 ? cdy / clen : 0;
                        
                        // 曲がっている方向の外側に自然に配置される
                        textObj.position.set(apexX + ncx * 12, apexY + ncy * 12);

                        if (this.isDirected) {
                            const dirX = endX - controlX, dirY = endY - controlY;
                            const arrowAngle = Math.atan2(dirY, dirX), arrowSize = 10, wingAngle = Math.PI / 6;
                            arrowPolygons.push({ color: edgeColor(colorId), pts: [endX, endY, endX - arrowSize * Math.cos(arrowAngle - wingAngle), endY - arrowSize * Math.sin(arrowAngle - wingAngle), endX - arrowSize * Math.cos(arrowAngle + wingAngle), endY - arrowSize * Math.sin(arrowAngle + wingAngle)] });
                        }
                    }
                }
            }
        }
        
        for (const arrow of arrowPolygons) {
            this.edgeGraphics.poly(arrow.pts).fill({ color: arrow.color });
        }

        // ==========================================
        // 4. ノードの更新 (ここで重みテキストを配置する)
        // ==========================================
        let visibleNodeCount = 0;
        let nodeIndex = 0;

        for (let i = 0; i < nodeArray.length; i += NODE_STRIDE) {
            const x = nodeArray[i], y = nodeArray[i + 1], weight = nodeArray[i + 2], colorId = nodeArray[i + 3];
            const group = this.nodeSprites[nodeIndex];

            if (this.isVisible(x, y) && !this.hiddenSlots.has(nodeIndex)) {
                group.visible = true;
                group.x = x; group.y = y;

                const borderColor = nodeStroke(colorId);
                const halfWidth = this.halfWidthOf(nodeIndex);
                const bg = group.children[0] as PIXI.Graphics;
                bg.clear();
                if (halfWidth > this.nodeRadius + 0.01) {
                    // 値を並べる節点 (B木) は角丸の長方形。高さは円と同じ
                    bg.roundRect(-halfWidth, -this.nodeRadius,
                                 halfWidth * 2, this.nodeRadius * 2, this.nodeRadius * 0.6);
                } else {
                    bg.circle(0, 0, this.nodeRadius);
                }
                bg.fill(nodeFill(colorId)).stroke({ width: 3, color: borderColor });

                
                // labelText のみを取得してテキストを更新する
                const labelText = group.getChildByLabel("labelText") as PIXI.Text;
                if (labelText) {
                    labelText.visible = readable;
                    // 何を表示名にするかは分類で決まる (C++ 側 labelMode)。
                    // グラフの頂点は 0,1,2、オートマトンの状態は q₀,q₁,q₂、木は節点の値。
                    labelText.text =
                        this.labelMode === 'state' ? `q${this.toSubscript(nodeIndex)}`
                        // 値の入っていないマスは空にする。持ち上げている値
                        // (挿入ソート) と、作業用の空き (マージソート)
                        : this.labelMode === 'value'
                            ? (nodeIndex === this.holeIndex ||
                               this.emptySlots.has(nodeIndex) ||
                               (this.dropFrames > 0 && nodeIndex === this.dropIndex)
                                ? '' : this.formatCellValue(nodeArray[i + 2]))
                        // ハフマン木の葉は文字、内部の節点は空
                        : this.labelMode === 'text' ? (this.nodeLabels[nodeIndex] ?? '')
                        // trie の節点には名前が無い。根からの道がその接頭辞を表す
                        : this.labelMode === 'none' ? ''
                        : `${nodeIndex}`;

                    // 今見ている桁の下線 (基数ソート)。文字は中央揃えなので、
                    // 右から k 桁目の中心は (桁数/2 - k - 0.5) × 1文字の幅
                    const shown = labelText.text;
                    if (this.digitFocus >= 0 && this.labelMode === 'value' && readable &&
                        shown.length > this.digitFocus) {
                        const cx = (shown.length / 2 - this.digitFocus - 0.5) * DIGIT_W;
                        bg.moveTo(cx - DIGIT_W / 2 + 1, 12).lineTo(cx + DIGIT_W / 2 - 1, 12)
                          .stroke({ width: 2.5, color: NODE_STROKE[1] });
                    }
                }

                // 値を並べる節点 (B木) は値ごとにセルへ区切る。1つの文字列を
                // 中央に置くだけでは、区切り線と数字の間隔を決められない。
                const cells = group.getChildByLabel("cells") as PIXI.Graphics;
                const valueTexts = group.getChildByLabel("valueTexts") as PIXI.Container;
                const parts = this.valueParts(labelText ? labelText.text : '');
                const flyingHere = this.flying && nodeIndex === this.flyNode;
                const useCells = parts.length > 1 || (flyingHere && parts.length === 1);

                if (labelText) labelText.visible = readable && !useCells;
                if (valueTexts) valueTexts.visible = readable && useCells;
                if (cells) cells.visible = readable && useCells;

                if (useCells && valueTexts && cells) {
                    const { edges, centers } = this.cellLayout(parts);

                    // 値ごとのテキスト。数が変わるのは分割のときだけ
                    while (valueTexts.children.length < parts.length) {
                        const t = new PIXI.Text({
                            text: '', style: { fontSize: 16, fill: 0x333333, fontWeight: 'bold' },
                        });
                        t.anchor.set(0.5);
                        valueTexts.addChild(t);
                    }
                    while (valueTexts.children.length > parts.length) {
                        valueTexts.removeChildAt(valueTexts.children.length - 1).destroy();
                    }

                    cells.clear();
                    for (let k = 0; k < parts.length; k++) {
                        const t = valueTexts.children[k] as PIXI.Text;
                        t.text = parts[k];
                        t.position.set(centers[k], 0);
                        // 移っている最中の値は、飛んでいる方だけを描く
                        t.visible = !(flyingHere && k === this.flySlot);

                        // 上へ動く値。節点ごと塗るとどの値が上がるのか分からない
                        if (nodeIndex === this.risingNode && k === this.risingSlot) {
                            cells.roundRect(edges[k] + 2, -this.nodeRadius + 4,
                                            edges[k + 1] - edges[k] - 4, this.nodeRadius * 2 - 8, 6)
                                 .fill(RISING_FILL).stroke({ width: 2, color: nodeStroke(1) });
                        }
                    }
                    for (let k = 1; k < parts.length; k++) {
                        cells.moveTo(edges[k], -this.nodeRadius + 4)
                             .lineTo(edges[k], this.nodeRadius - 4);
                    }
                    cells.stroke({ width: 1.5, color: borderColor });
                }

                const acceptRing = group.getChildByLabel("acceptRing") as PIXI.Graphics;
                if (acceptRing) {
                    acceptRing.clear();
                    if (accepting.has(nodeIndex)) {
                        acceptRing.circle(0, 0, this.nodeRadius - 4).stroke({ width: 2, color: borderColor });
                        acceptRing.visible = true;
                    } else acceptRing.visible = false;
                }

                const startArrow = group.getChildByLabel("startArrow") as PIXI.Graphics;
                const startText = group.getChildByLabel("startText") as PIXI.Text;
                if (this.isAutomaton && nodeIndex === startIdx) {
                    if (startArrow) startArrow.visible = true;
                    if (startText) startText.visible = true;

                    const bestAngle = this.getLargestGapAngle(nodeAngles[nodeIndex], x, y);

                    if (startArrow && startText) { 
                        startArrow.clear();
                        // 矢印の寸法と配置（近すぎる問題を解決するためギャップを広げる）
                        const gap = 20;         // ノードとの隙間
                        const arrowLen = 45;    // 矢印の長さ
                        
                        // 矢印の先端（ノード側）と後端（外側）の座標
                        const tipX = Math.cos(bestAngle) * (this.nodeRadius + gap);
                        const tipY = Math.sin(bestAngle) * (this.nodeRadius + gap);
                        const tailX = Math.cos(bestAngle) * (this.nodeRadius + gap + arrowLen);
                        const tailY = Math.sin(bestAngle) * (this.nodeRadius + gap + arrowLen);

                        startArrow.moveTo(tailX, tailY).lineTo(tipX, tipY);

                        // 矢印の傘（先端から後端に向けて描画）
                        const headAngle = bestAngle + Math.PI; // 矢印の進行方向
                        const wingAngle = Math.PI / 6;
                        const arrowSize = 10;
                        startArrow.moveTo(tipX, tipY).lineTo(tipX - arrowSize * Math.cos(headAngle - wingAngle), tipY - arrowSize * Math.sin(headAngle - wingAngle));
                        startArrow.moveTo(tipX, tipY).lineTo(tipX - arrowSize * Math.cos(headAngle + wingAngle), tipY - arrowSize * Math.sin(headAngle + wingAngle));
                        startArrow.stroke({ width: 2, color: 0x555555 });

                        // テキストの配置（常に水平で読みやすく、矢印のさらに外側に置く）
                        const textDist = this.nodeRadius + gap + arrowLen + 18;
                        startText.position.set(Math.cos(bestAngle) * textDist, Math.sin(bestAngle) * textDist);
                    }
                } else {
                    if (startArrow) startArrow.visible = false;
                    if (startText) startText.visible = false;
                }

                const wText = group.getChildByLabel("weightText") as PIXI.Text;
                if (wText) {
                    wText.visible = showNodeValue;
                    wText.text = formatNodeValue(weight);
                    
                    // ★ 自己ループも含めた上で、最も広く空いている角度を再計算！
                    const bestAngle = this.getLargestGapAngle(nodeAngles[nodeIndex], x, y);
                    
                    // その角度に向かって、ノードの半径＋15ピクセルの距離に配置
                    wText.position.set(Math.cos(bestAngle) * (this.nodeRadius + 15), Math.sin(bestAngle) * (this.nodeRadius + 15));
                }
                visibleNodeCount++;
            } else {
                group.visible = false;
            }
            nodeIndex++;
        }

        for (let i = nodeIndex; i < this.nodeSprites.length; i++) this.nodeSprites[i].visible = false;

        if (import.meta.env.DEV && this.fpsText) {
            this.fpsText.text = `FPS: ${Math.round(this.app.ticker.FPS)} / Visible: ${visibleNodeCount}`;
        }

        this.syncTextResolution();
        this.app.render();

        // 描画側だけで進む動きと、収束を待っているカメラは、状態が同じでも次を描く
        const fitting = !(box && box.length === 4) && this.needsFit && !this.userAdjusted;
        this.needsRedraw = this.flying || this.heldMoving || this.dropFrames > 0 || fitting;
        this.drawnState = snapshotState(state);
        this.drawnView = this.viewKey();
    }

    // ★ 破棄処理（Reactから呼ばれる）
    public destroy() {
        this.isDestroyed = true;
        if (this.isInitialized) {
            this.app.canvas.removeEventListener('wheel', this.onWheel);
            this.app.canvas.removeEventListener('touchstart', this.onTouchStart);
            this.app.canvas.removeEventListener('touchmove', this.onTouchMove);
            this.app.canvas.removeEventListener('touchend', this.onTouchEnd);
            this.app.canvas.removeEventListener('touchcancel', this.onTouchEnd);
            this.app.canvas.removeEventListener('webglcontextrestored', this.onContextRestored);
            this.app.ticker.remove(this.renderLoop);
            this.app.stage.destroy({ children: true });
            this.app.destroy({ removeView: true });
        }
    }
}