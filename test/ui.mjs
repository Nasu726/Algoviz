// 画面のテスト。ビルドした dist を本物のブラウザで開いて操作する。
//
// test/smoke.mjs は C++ と WASM までしか見ない。計算が合っていても
// 画面に出ない、ずれる、古いまま残る、という壊れ方はここで見つける。
//
//   npm run build && npm run test:ui
//
// 初回だけ `npx playwright install chromium` が要る。
//
// 見本の画像は置かない。文字の形が OS で違うので、手元と CI で合わなくなる。
// 代わりに、同じ実行の中で撮った2枚を比べる。たとえば「途中で大きさを変えた画面」は
// 「その大きさで最初からやり直した画面」と1ピクセルも違わないはず、という比べ方をする。
import { mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { availableParallelism } from 'node:os';
import { chromium } from 'playwright';
import { preview } from 'vite';

const verbose = process.argv.includes('--verbose') || process.argv.includes('-v');
// --only=stack のように、名前の一部でページを絞る
const only = process.argv.find((a) => a.startsWith('--only='))?.slice('--only='.length);
const OUT = new URL('./out/ui/', import.meta.url);

const DESKTOP = { width: 1200, height: 760 };
const PHONE = { width: 390, height: 844 };

let checks = 0;
let failures = 0;

// ページの一覧は App.tsx から読む。ページを足したら自動でここに入る
const paths = (file) => [...readFileSync(new URL(file, import.meta.url), 'utf8')
    .matchAll(/path(?:=|: )["']([^"']+)["']/g)].map((m) => m[1]);
const routes = paths('../src/App.tsx').filter((p) => p !== '/' && p !== '*');

// ページのスクリプトより先に動かす。乱数を固定し、描いた回数を数える
function instrument() {
    let seed = 7;
    const next = () => (seed = (seed * 48271) % 2147483647);
    Math.random = () => next() / 2147483647;
    crypto.getRandomValues = (a) => { for (let i = 0; i < a.length; i++) a[i] = next(); return a; };

    window.__draws = 0;
    const gl = WebGL2RenderingContext.prototype;
    const clear = gl.clear;
    gl.clear = function (...args) { window.__draws++; return clear.apply(this, args); };
}

class Screen {
    constructor(name, page) {
        this.name = name;
        this.page = page;
        this.errors = [];
        this.failed = false;
        page.on('pageerror', (e) => this.errors.push(String(e)));
        page.on('console', (m) => { if (m.type() === 'error') this.errors.push(m.text()); });
    }

    get canvas() { return this.page.locator('canvas').first(); }

    check(label, ok, shots = {}) {
        checks++;
        if (ok) return;
        failures++;
        this.failed = true;
        console.error(`\nFAIL: ${this.name}\n  ${label}`);
        for (const [key, png] of Object.entries(shots)) {
            const file = `${this.name.replaceAll('/', '_').replace(/^_/, '')}-${key}.png`;
            writeFileSync(new URL(file, OUT), png);
            console.error(`    test/out/ui/${file}`);
        }
    }

    // 動きが終わるのを待つ。止まっている間は描かない作りなので、
    // 描いた回数が増えなくなったら終わり。増え続けるなら、それ自体が壊れている
    async settle() {
        const stopped = await this.page.evaluate(async () => {
            const frame = () => new Promise(requestAnimationFrame);
            const limit = performance.now() + 20000;
            let last = -1, still = 0;
            while (still < 15) {
                if (performance.now() > limit) return false;
                await frame();
                still = window.__draws === last ? still + 1 : 0;
                last = window.__draws;
            }
            return true;
        });
        if (!stopped) throw new Error('止まっているのに描き続けている');
    }

    async shot() {
        await this.settle();
        return this.canvas.screenshot();
    }

    // 背景と違う色の画素の数。0 なら何も描かれていないか、画面の外に出ている
    async ink(png) {
        return this.page.evaluate(async (base64) => {
            const img = new Image();
            img.src = `data:image/png;base64,${base64}`;
            await img.decode();
            const c = new OffscreenCanvas(img.width, img.height).getContext('2d');
            c.drawImage(img, 0, 0);
            const m = 8; // 枠線と角丸を除く
            const { data } = c.getImageData(m, m, img.width - m * 2, img.height - m * 2);
            let n = 0;
            for (let i = 0; i < data.length; i += 4) {
                if (data[i] < 240 || data[i + 1] < 240 || data[i + 2] < 240) n++;
            }
            return n;
        }, png.toString('base64'));
    }

    button(name) { return this.page.getByRole('button', { name, exact: true }); }

    async press(name, times = 1) {
        for (let i = 0; i < times; i++) await this.button(name).click();
    }

    async open(path, size = DESKTOP) {
        await this.page.setViewportSize(size);
        await this.page.goto(path);
        await this.canvas.waitFor();
    }
}

const same = (a, b) => a.equals(b);

// どのビジュアライザでも成り立つこと
async function visualizer(s, path) {
    await s.open(path);
    const start = await s.shot();
    if (path === '/graph') { // 再生するものの無い遊び場
        s.check('グラフが描かれる', await s.ink(start) > 0, { start });
        await s.page.setViewportSize(PHONE);
        const phone = await s.shot();
        s.check('画面を縦にしても描かれる', await s.ink(phone) > 0, { phone });
        return;
    }

    // 二分探索や DFA は2手ほどで終わるので、1手目で比べる
    await s.press('進む');
    const first = await s.shot();
    s.check('1手進めると何か描かれている', await s.ink(first) > 0, { first });

    await s.press('進む');
    await s.settle();
    await s.press('戻る');
    const back = await s.shot();
    s.check('1手進めて1手戻ると同じ絵になる', same(first, back), { first, back });

    await s.page.setViewportSize(PHONE);
    const rotated = await s.shot();
    await s.press('最初から');
    const reset = await s.shot();
    await s.press('進む');
    const fresh = await s.shot();
    s.check('途中で画面の大きさを変えても、その大きさでやり直したのと同じ絵になる',
        same(rotated, fresh), { rotated, fresh });

    await s.press('一気に実行');
    const end = await s.shot();
    if (['/array/stack', '/array/queue', '/array/deque'].includes(path)) {
        // 出し入れする入れ物は、最初と最後が空。途中で中身が見えることを確かめる
        s.check('入れると見える', !same(reset, fresh), { reset, fresh });
        return;
    }
    s.check('最後まで進めても描かれている', await s.ink(end) > 0, { end });
    s.check('最後まで進めると絵が変わる', !same(reset, end), { reset, end });
}

const cases = routes.filter((p) => p !== '/brainfuck').map((p) => [p, (s) => visualizer(s, p)]);

cases.push(['カメラの操作', async (s) => {
    await s.open('/tree/bst');
    await s.press('一気に実行');
    const before = await s.shot();
    const box = await s.canvas.boundingBox();
    const x = box.x + box.width / 2, y = box.y + box.height / 2;

    await s.page.mouse.move(x, y);
    await s.page.mouse.wheel(0, -100);
    const zoomed = await s.shot();
    s.check('ホイールで拡大される', await s.ink(zoomed) > await s.ink(before), { before, zoomed });

    await s.page.mouse.wheel(0, 100);
    const unzoomed = await s.shot();
    s.check('逆に回すと元の大きさに戻る', same(before, unzoomed), { before, unzoomed });

    await s.page.mouse.down();
    await s.page.mouse.move(x + 60, y + 40, { steps: 3 });
    const dragged = await s.shot();
    s.check('ドラッグで動く', !same(before, dragged), { before, dragged });
    await s.page.mouse.move(x, y, { steps: 3 });
    await s.page.mouse.up();
    const returned = await s.shot();
    s.check('同じだけ戻すと元の位置に戻る', same(before, returned), { before, returned });
}]);

cases.push(['重みの表示', async (s) => {
    await s.open('/graph/dijkstra');
    const shown = await s.shot();
    const box = s.page.getByRole('checkbox', { name: '重みと距離を表示' });
    await box.click();
    const hidden = await s.shot();
    s.check('切り替えるとすぐ絵に出る', !same(shown, hidden), { shown, hidden });
    await box.click();
    const again = await s.shot();
    s.check('もう一度切り替えると元に戻る', same(shown, again), { shown, again });
}]);

cases.push(['再生', async (s) => {
    await s.open('/array/bubble');
    const start = await s.shot();
    await s.press('実行');
    await s.page.waitForTimeout(1000);
    await s.press('停止');
    const stopped = await s.shot();
    s.check('実行すると進む', !same(start, stopped), { start, stopped });
}]);

cases.push(['/brainfuck', async (s) => {
    await s.page.setViewportSize(DESKTOP);
    await s.page.goto('/brainfuck');
    await s.press('一気に実行');
    const text = await s.page.waitForFunction(
        () => [...document.querySelectorAll('textarea')].map((t) => t.value).find((v) => v.startsWith('Hello')),
        null, { timeout: 10000 }).then((h) => h.jsonValue());
    s.check(`最初に入っているコードが動く (出力: ${text})`, text.trim() === 'Hello, World!');
}]);

cases.push(['読めない入力', async (s) => {
    const alert = s.page.getByRole('alert');
    const says = async (label, text) => s.check(`${label} (実際: ${await alert.allInnerTexts()})`,
        (await alert.allInnerTexts()).join() === text);
    const box = s.page.locator('textarea').first();

    await s.open('/tree/bst');
    await box.fill('50 30 70');
    await s.press('📝 この値で作り直す');
    await s.press('一気に実行');
    const spaces = await s.shot();
    await box.fill('50,30、７０');
    await s.press('📝 この値で作り直す');
    await s.press('一気に実行');
    const commas = await s.shot();
    s.check('カンマと全角でも同じ木になる', same(spaces, commas), { spaces, commas });

    await box.fill('50 1234 70');
    await s.press('📝 この値で作り直す');
    await says('大きすぎる値を知らせる', '「1234」は使えません。使える値は -999〜999 です。図は前の値のままです。');
    const kept = await s.shot();
    s.check('知らせている間は図が変わらない', same(commas, kept), { commas, kept });

    await box.fill('50 999 -999');
    await s.press('📝 この値で作り直す');
    await says('直すと消える', '');
    await s.press('一気に実行');
    const fixed = await s.shot();
    s.check('直すと図が変わる', !same(kept, fixed), { kept, fixed });

    await s.open('/array/linear');
    await box.fill('5 2 x 9');
    await s.press('📝 この値で作り直す');
    await says('文字を知らせる', '「x」は整数として読めません。図は前の値のままです。');
    await s.press('ランダム生成');
    await says('ランダム生成で消える', '');
    await s.page.locator('input').first().fill('');
    await s.press('🔍 この値を探す');
    await says('探す値が空', '値を1つだけ入れてください。図は前の値のままです。');

    await s.open('/tree/fenwick');
    await s.page.locator('textarea').nth(1).fill('add 3');
    await s.press('📝 この配列と操作で動かす');
    await says('操作の値が足りない', '「add 3」に続く値が足りません。図は前の値のままです。');

    await s.open('/array/stack');
    await box.fill('push 5\npsh 2');
    await s.press('📝 この並びで動かす');
    await says('知らない操作を知らせる', '「psh」は操作として読めません。図は前の値のままです。');
}]);

cases.push(['閉じていない括弧', async (s) => {
    await s.page.setViewportSize(DESKTOP);
    await s.page.goto('/brainfuck');
    const seen = [];
    s.page.on('dialog', (d) => { seen.push(d.message()); d.accept(); });
    for (const button of ['一気に実行', '進む']) {
        await s.page.locator('textarea').first().fill('こめんと\n+++[>+<-');
        await s.press(button);
        await s.page.waitForTimeout(300);
    }
    s.check(`押すたびに1回だけ位置を知らせる (${seen.join(' / ')})`, seen.length === 2
        && seen.every((m) => m === '2行目の4文字目の [ に対応する ] がありません'));
    const marked = await s.page.locator('span[style*="outline"]').innerText();
    s.check(`原因の括弧に色が付く (${marked})`, marked === '[');
}]);

cases.push(['一覧', async (s) => {
    const listed = new Set(paths('../src/pages/Menu.tsx'));
    const missing = routes.filter((p) => p !== '/graph' && !listed.has(p));
    s.check(`全部のページが一覧に載っている (無いもの: ${missing.join(' ')})`, missing.length === 0);

    await s.page.setViewportSize(DESKTOP);
    await s.page.goto('/');
    await s.page.getByText('幅優先探索 (BFS)').click();
    await s.canvas.waitFor();
    const png = await s.shot();
    s.check('一覧から開ける', await s.ink(png) > 0, { png });
}]);

// ---- 実行 ----
rmSync(OUT, { recursive: true, force: true });
mkdirSync(OUT, { recursive: true });

const server = await preview({ preview: { port: 0, host: '127.0.0.1' }, logLevel: 'error' });
const baseURL = `http://127.0.0.1:${server.httpServer.address().port}`;
// GPU の無い CI でも手元でも同じ絵になるよう、ソフトウェアで描かせる
const browser = await chromium.launch({
    args: ['--use-gl=angle', '--use-angle=swiftshader', '--enable-unsafe-swiftshader'],
});

const queue = cases.filter(([name]) => !only || name.includes(only));
const total = queue.length;
if (total === 0) {
    console.error(`--only=${only} に当てはまるページが無い`);
    process.exit(1);
}
async function worker() {
    for (let next; (next = queue.shift());) {
        const [name, run] = next;
        const began = performance.now();
        const context = await browser.newContext({ baseURL });
        await context.addInitScript(instrument);
        const s = new Screen(name, await context.newPage());
        s.page.setDefaultTimeout(15000);
        try {
            await run(s);
        } catch (e) {
            const now = await s.page.screenshot().catch(() => null);
            s.check(String(e?.message ?? e).split('\n')[0], false, now ? { now } : {});
        }
        s.check(`エラーが出ない: ${s.errors.join(' / ')}`, s.errors.length === 0);
        if (verbose) console.log(`${s.failed ? 'x' : '-'} ${name} (${((performance.now() - began) / 1000).toFixed(1)}s)`);
        await context.close();
    }
}
await Promise.all(Array.from({ length: Math.min(4, availableParallelism()) }, worker));
await browser.close();
await server.close();

if (failures === 0) {
    console.log(`ui: OK (${total} 画面, ${checks} checks)`);
    process.exit(0);
}
console.error(`\nui: FAILED ${failures} / ${checks} checks`);
process.exit(1);
