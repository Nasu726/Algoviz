// AlgoViz コアエンジンのテスト
//
// ネイティブの C++ コンパイラは使わず、本番と同じ emcc で WASM にビルドして
// Node で実行する。本番と同一のコンパイラ・標準ライブラリで検証できる。
//
//   npm run test:core
//
#include <emscripten/val.h>
#include <iostream>
#include <string>
#include <vector>

#include <cmath>
#include <set>
#include <map>
#include <tuple>
#include <array>
#include <algorithm>
#include <functional>
#include <memory>

#include "../cpp/include/Brainfuck.hpp"
#include "../cpp/include/GraphVisualizer.hpp"
#include "../cpp/include/TreeLayout.hpp"
#include "../cpp/include/AutomatonVisualizer.hpp"
#include "../cpp/include/TraversalVisualizer.hpp"
#include "../cpp/include/BstVisualizer.hpp"
#include "../cpp/include/HeapVisualizer.hpp"
#include "../cpp/include/TrieVisualizer.hpp"
#include "../cpp/include/HuffmanVisualizer.hpp"
#include "../cpp/include/AvlVisualizer.hpp"
#include "../cpp/include/BTreeVisualizer.hpp"
#include "../cpp/include/LineLayout.hpp"
#include "../cpp/include/BubbleSortVisualizer.hpp"
#include "../cpp/include/SelectionSortVisualizer.hpp"
#include "../cpp/include/InsertionSortVisualizer.hpp"
#include "../cpp/include/ShakerSortVisualizer.hpp"
#include "../cpp/include/QuickSortVisualizer.hpp"
#include "../cpp/include/MergeSortVisualizer.hpp"
#include "../cpp/include/BucketSortVisualizer.hpp"
#include "../cpp/include/RadixSortVisualizer.hpp"
#include "../cpp/include/UnionFindVisualizer.hpp"
#include "../cpp/include/SegmentTreeVisualizer.hpp"
#include "../cpp/include/FenwickVisualizer.hpp"
#include "../cpp/include/KruskalVisualizer.hpp"
#include "../cpp/include/BipartiteVisualizer.hpp"
#include "../cpp/include/HeapSortVisualizer.hpp"
#include "../cpp/include/LinearSearchVisualizer.hpp"
#include "../cpp/include/BinarySearchVisualizer.hpp"
#include "../cpp/include/DequeVisualizer.hpp"

using emscripten::val;

// ==========================================
// 最小のテストハーネス
// ==========================================

// 成功したテストは何も出さない。読む必要があるのは失敗したときだけで、
// 全部の名前を並べても行数が増えるだけになる。
// どこで落ちたか追いたいときは --verbose を付けると進行が見える。

static int g_failures = 0;
static int g_checks = 0;
static std::string g_currentTest;
static bool g_currentTestReported = false;
static bool g_verbose = false;

// 失敗したテストの名前を1回だけ出す
static void failHeader() {
    if (g_currentTestReported) return;
    g_currentTestReported = true;
    std::cerr << std::endl << "FAIL: " << g_currentTest << std::endl;
}

// 手書きの比較が失敗したときに呼ぶ
static void reportFailure(const std::string& detail) {
    g_failures++;
    failHeader();
    std::cerr << "  " << detail << std::endl;
}

#define CHECK(cond)                                                        \
    do {                                                                   \
        g_checks++;                                                        \
        if (!(cond)) {                                                     \
            g_failures++;                                                  \
            failHeader();                                                  \
            std::cerr << "  L" << __LINE__ << ": " << #cond << std::endl;  \
        }                                                                  \
    } while (0)

#define CHECK_EQ(actual, expected)                                         \
    do {                                                                   \
        g_checks++;                                                        \
        if (!((actual) == (expected))) {                                   \
            g_failures++;                                                  \
            failHeader();                                                  \
            std::cerr << "  L" << __LINE__ << ": " << #actual << std::endl \
                      << "    expected: " << (expected) << std::endl       \
                      << "    actual  : " << (actual) << std::endl;        \
        }                                                                  \
    } while (0)

#define CHECK_NEAR(actual, expected, tol)                                  \
    do {                                                                   \
        g_checks++;                                                        \
        if (!(std::fabs((actual) - (expected)) <= (tol))) {                \
            g_failures++;                                                  \
            failHeader();                                                  \
            std::cerr << "  L" << __LINE__ << ": " << #actual << std::endl \
                      << "    expected: " << (expected) << " (許容 " << (tol) << ")" << std::endl \
                      << "    actual  : " << (actual) << std::endl;        \
        }                                                                  \
    } while (0)

static void beginTest(const std::string& name) {
    g_currentTest = name;
    g_currentTestReported = false;
    if (g_verbose) std::cout << "- " << name << std::endl;
}

static void beginSection(const char* name) {
    if (g_verbose) std::cout << std::endl << "=== " << name << " ===" << std::endl;
}

// ==========================================
// 観測用ヘルパー
// ==========================================

// 進行状況は要求したときだけ組み立てられる
static val progressParams() {
    val p = val::object();
    p.set("withProgress", true);
    return p;
}

// 公開APIだけを使って可視状態のスナップショットを取る。
// private メンバを覗かないので、実装を変えてもテストは壊れない。
struct Fingerprint {
    int ptr = 0;
    int pc = 0;
    bool isError = false;
    std::string errorMessage;
    std::string output;
    std::vector<int> tape;

    bool operator==(const Fingerprint& o) const {
        return ptr == o.ptr && pc == o.pc && isError == o.isError &&
               errorMessage == o.errorMessage && output == o.output &&
               tape == o.tape;
    }
};

static Fingerprint fingerprint(Brainfuck& bf, int start = 0, int range = 40) {
    val params = val::object();
    params.set("start", start);
    params.set("range", range);
    val s = bf.getState(params);

    Fingerprint f;
    f.ptr = s["ptr"].as<int>();
    f.pc = s["pc"].as<int>();
    f.isError = s["isError"].as<bool>();
    f.errorMessage = s["errorMessage"].as<std::string>();
    f.output = bf.getOutput();

    val tape = s["tape"];
    int n = tape["length"].as<int>();
    f.tape.reserve(n);
    for (int i = 0; i < n; i++) {
        f.tape.push_back(tape[i]["value"].as<int>());
    }
    return f;
}

static void describe(const char* label, const Fingerprint& f) {
    std::cerr << "    " << label << ": ptr=" << f.ptr << " pc=" << f.pc
              << " err=" << (f.isError ? "1" : "0")
              << " out=\"" << f.output << "\"" << std::endl;
}

// step() を上限まで繰り返す。上限は暴走プログラムでテストが固まらないための保険。
// step() は1回ごとに 30000 バイトのテープを丸ごと複製して履歴に積むため、
// ここを大きくするとテスト自体が現実的な時間で終わらなくなる。
static long long stepUntilHalt(Brainfuck& bf, long long limit = 100000) {
    long long n = 0;
    while (n < limit && bf.step()) n++;
    return n;
}

// ==========================================
// テスト1: step() の繰り返しと runToEnd() が完全に一致する
//
// これが最重要。step() と runToEnd() は現在70行の重複コードで、
// 1つの実行関数へ統合する予定。このテストがその安全網になる。
// ==========================================

static void testStepRunToEndEquivalence() {
    beginTest("step() の繰り返し == runToEnd()");

    struct Case { const char* name; const char* code; const char* input; };
    const Case cases[] = {
        {"HelloWorld",
         "++++++++++[>+++++++>++++++++++>+++>+<<<<-]>++.>+.+++++++..+++.>++."
         "<<+++++++++++++++.>.+++.------.--------.>+.>.", ""},
        {"単純ループ",     "+++[>++<-]>.",        ""},
        // EOF が -1 なので ,[.,] は停止しない。回数を固定した cat を使う。
        {"cat",           ",.,.,.",              "abc"},
        {"入力が尽きる",   ",,,.",                "a"},
        {"空プログラム",   "",                    ""},
        {"命令以外のみ",   "hello world",         ""},
        {"左端で範囲外",   "<",                   ""},
        {"ネストしたループ", "++[>++[>+<-]<-]>>.", ""},
        {"変数宣言",      "!Var1!+++.",          ""},
        {"変数宣言が未閉じ", "+!Var",             ""},
        {"対応しない閉じ括弧", "+]+",             ""},
        {"対応しない開き括弧", "+[+",             ""},
    };

    for (const auto& c : cases) {
        for (bool mod256 : {true, false}) {
            Brainfuck a, b;
            a.setBrainfuckModint(mod256);
            b.setBrainfuckModint(mod256);
            a.load(c.code, c.input);
            b.load(c.code, c.input);

            stepUntilHalt(a);
            b.runToEnd();

            Fingerprint fa = fingerprint(a);
            Fingerprint fb = fingerprint(b);
            g_checks++;
            if (!(fa == fb)) {
                reportFailure(std::string(c.name) + (mod256 ? " (mod256)" : " (mod128)"));
                describe("step()   ", fa);
                describe("runToEnd()", fb);
            }
        }
    }
}

// ==========================================
// テスト2: 基本的な言語仕様
// ==========================================

static void testHelloWorld() {
    beginTest("Hello World が正しく出力される");
    Brainfuck bf;
    bf.load("++++++++++[>+++++++>++++++++++>+++>+<<<<-]>++.>+.+++++++..+++.>++."
            "<<+++++++++++++++.>.+++.------.--------.>+.>.", "");
    bf.runToEnd();
    CHECK_EQ(bf.getOutput(), std::string("Hello World!\n"));
}

static void testJumpTable() {
    beginTest("[ ] の対応付け");

    // 値が0のセルで [ に入ると、対応する ] の先へ飛ぶ
    {
        Brainfuck bf;
        bf.load("[+++].", "");
        bf.runToEnd();
        Fingerprint f = fingerprint(bf);
        CHECK_EQ(f.tape[0], 0);            // ループ本体は一度も実行されない
        CHECK_EQ(f.output, std::string(1, '\0'));
    }

    // ネストしたループが正しく対応する: 2 * (2 * 1) = 4
    {
        Brainfuck bf;
        bf.load("++[>++[>+<-]<-]", "");
        bf.runToEnd();
        Fingerprint f = fingerprint(bf);
        CHECK_EQ(f.tape[2], 4);
    }

    // 単純なカウントダウンループが停止する
    {
        Brainfuck bf;
        bf.load("+++++[>+<-]", "");
        bf.runToEnd();
        Fingerprint f = fingerprint(bf);
        CHECK_EQ(f.tape[0], 0);
        CHECK_EQ(f.tape[1], 5);
    }
}

static void testEofIsMinusOne() {
    beginTest("EOF は -1 (mod256 なら 255、mod128 なら 127)");

    {
        Brainfuck bf;
        bf.setBrainfuckModint(true);
        bf.load(",", "");
        bf.runToEnd();
        CHECK_EQ(fingerprint(bf).tape[0], 255);
    }
    {
        Brainfuck bf;
        bf.setBrainfuckModint(false);
        bf.load(",", "");
        bf.runToEnd();
        CHECK_EQ(fingerprint(bf).tape[0], 127);
    }
    // 入力が尽きた後の , も EOF になる
    {
        Brainfuck bf;
        bf.setBrainfuckModint(true);
        bf.load(",>,", "a");
        bf.runToEnd();
        Fingerprint f = fingerprint(bf);
        CHECK_EQ(f.tape[0], 'a');
        CHECK_EQ(f.tape[1], 255);
    }
}

static void testCellWrapAround() {
    beginTest("セルの値が mod で循環する");

    // mod256: 0 - 1 = 255
    {
        Brainfuck bf;
        bf.setBrainfuckModint(true);
        bf.load("-", "");
        bf.runToEnd();
        CHECK_EQ(fingerprint(bf).tape[0], 255);
    }
    // mod128: 0 - 1 = 127
    {
        Brainfuck bf;
        bf.setBrainfuckModint(false);
        bf.load("-", "");
        bf.runToEnd();
        CHECK_EQ(fingerprint(bf).tape[0], 127);
    }
    // mod128: 127 + 1 = 0
    {
        Brainfuck bf;
        bf.setBrainfuckModint(false);
        bf.load(std::string(128, '+'), "");
        bf.runToEnd();
        CHECK_EQ(fingerprint(bf).tape[0], 0);
    }
}

// ==========================================
// テスト3: テープ範囲外アクセス
//
// エラー時に pc が「エラーを起こした命令そのもの」を指していること。
// 現在は範囲外エラーの分岐で余計な --pc をしており、pc が1文字手前を指す。
// さらに pc は size_t なので pc==0 での --pc は SIZE_MAX に巻き戻る。
// ==========================================

static void testOutOfRangeLeft() {
    beginTest("左端より左へ移動するとエラー");
    Brainfuck bf;
    bf.load("<", "");
    bool alive = bf.step();

    Fingerprint f = fingerprint(bf);
    CHECK(!alive);
    CHECK(f.isError);
    CHECK_EQ(f.ptr, 0);
    // エラーを起こした '<' 自身を指す。--pc されると size_t が巻き戻って壊れる。
    CHECK_EQ(f.pc, 0);
}

static void testOutOfRangeRight() {
    beginTest("右端より右へ移動するとエラー");
    Brainfuck bf;
    // テープは 30000 セル。30000 回 '>' すると最後の1回で範囲外になる。
    bf.load(std::string(30000, '>'), "");
    bf.runToEnd();

    Fingerprint f = fingerprint(bf, 29990, 12);
    CHECK(f.isError);
    CHECK_EQ(f.ptr, 29999);
    // 30000番目の '>' (0-indexed で 29999) でエラーになる
    CHECK_EQ(f.pc, 29999);
}

// ==========================================
// テスト4: stepBack の往復
// ==========================================

static void testStepBackRoundTrip() {
    beginTest("stepBack で元の状態に完全に戻る");

    Brainfuck bf;
    bf.load("++++++++++[>+++++++<-]>.", "");

    Fingerprint initial = fingerprint(bf);

    // 30ステップ進めて、そのたびの状態を覚えておく
    std::vector<Fingerprint> forward;
    for (int i = 0; i < 30; i++) {
        forward.push_back(fingerprint(bf));
        if (!bf.step()) break;
    }

    // 同じ回数だけ戻ると、各時点の状態と一致するはず
    for (int i = (int)forward.size() - 1; i >= 0; i--) {
        bf.stepBack();
        Fingerprint back = fingerprint(bf);
        g_checks++;
        if (!(back == forward[i])) {
            reportFailure("step " + std::to_string(i) + " へ戻った状態が一致しない");
            describe("expected", forward[i]);
            describe("actual  ", back);
        }
    }

    CHECK(fingerprint(bf) == initial);
}

static void testStepBackOnEmptyHistory() {
    beginTest("履歴が空でも stepBack が壊れない");
    Brainfuck bf;
    bf.load("+.", "");
    bf.stepBack();
    bf.stepBack();
    Fingerprint f = fingerprint(bf);
    CHECK_EQ(f.pc, 0);
    CHECK_EQ(f.ptr, 0);
    CHECK(!f.isError);
}

static void testStepBackAfterRunToEnd() {
    beginTest("runToEnd の直後に stepBack すると実行前へ戻る");

    Brainfuck bf;
    bf.load("+++.", "");
    Fingerprint before = fingerprint(bf);

    bf.runToEnd();
    Fingerprint after = fingerprint(bf);
    CHECK(!(after == before));  // 実行して状態が変わっている

    // 「戻る」を1回押したら、見た目が変わらなければならない。
    // 最終状態を履歴に積んでいると、1回目の戻るが何も起きないように見える。
    bf.stepBack();
    Fingerprint back = fingerprint(bf);
    g_checks++;
    if (!(back == before)) {
        reportFailure("実行前の状態に戻っていない");
        describe("expected", before);
        describe("actual  ", back);
    }
}

// ==========================================
// テスト5: runToEnd のステップ上限
//
// WASM はメインスレッドで同期実行されるため、停止しないプログラムは
// タブごと固める。上限に達したら中断して制御を返さなければならない。
// ==========================================

static void testRunToEndTerminatesOnInfiniteLoop() {
    beginTest("停止しないプログラムでも runToEnd が返ってくる");

    Brainfuck bf;
    bf.load("+[]", "");  // セルが1のまま無限ループ
    bf.runToEnd();       // 上限が無いとここで永久に返ってこない

    // ここへ到達できた時点で上限が効いている
    CHECK(true);

    val params = val::object();
    params.set("start", 0);
    params.set("range", 4);
    val s = bf.getState(params);
    CHECK(s.hasOwnProperty("interrupted"));
    if (s.hasOwnProperty("interrupted")) {
        CHECK(s["interrupted"].as<bool>());
    }
}

static void testInterruptedClearsOnStep() {
    beginTest("中断フラグは step / stepBack で消える");

    val params = val::object();
    params.set("start", 0);
    params.set("range", 4);

    Brainfuck bf;
    bf.load("+[]", "");
    bf.runToEnd();
    CHECK(bf.getState(params)["interrupted"].as<bool>());

    bf.step();
    CHECK(!bf.getState(params)["interrupted"].as<bool>());

    bf.runToEnd();
    CHECK(bf.getState(params)["interrupted"].as<bool>());

    bf.stepBack();
    CHECK(!bf.getState(params)["interrupted"].as<bool>());
}

static void testRunToEndNotInterruptedNormally() {
    beginTest("正常に停止するプログラムは中断扱いにならない");

    Brainfuck bf;
    bf.load("+++.", "");
    bf.runToEnd();

    val params = val::object();
    params.set("start", 0);
    params.set("range", 4);
    val s = bf.getState(params);
    if (s.hasOwnProperty("interrupted")) {
        CHECK(!s["interrupted"].as<bool>());
    }
}

// ==========================================
// テスト5b: 出力の上限と、履歴が出力・入力を正しく戻すこと
//
// 出力し続けるプログラムを一気に実行すると、以前は出力が際限なく伸び、
// 履歴が1ステップごとに出力全体を複製して WASM がメモリ不足で落ちた。
// ==========================================

static void testOutputLimitStopsRunaway() {
    beginTest("出力し続けるプログラムは出力の上限でエラーになって止まる");

    Brainfuck bf;
    bf.load("+[.]", "");
    bf.runToEnd();

    Fingerprint f = fingerprint(bf, 0, 4);
    CHECK(f.isError);
    CHECK(!f.errorMessage.empty());
    CHECK_EQ(f.output.size(), (std::size_t)(1 << 20));

    // エラーのあとは進まない
    CHECK(!bf.step());
    CHECK_EQ(bf.getOutput().size(), (std::size_t)(1 << 20));
}

static void testStepAfterOutputLimitStaysBounded() {
    beginTest("上限で止まったあと戻って進め直しても出力は上限を超えない");

    Brainfuck bf;
    bf.load("+[.]", "");
    bf.runToEnd();
    // 1回戻ると実行前 (出力なし) へ戻る
    bf.stepBack();
    Fingerprint back = fingerprint(bf, 0, 4);
    CHECK(!back.isError);
    CHECK_EQ(back.output, std::string(""));

    // 手で数ステップ進めると、出力は1文字ずつ増える
    for (int i = 0; i < 7; i++) bf.step();  // + [ . ] . ] .
    CHECK_EQ(bf.getOutput().size(), (std::size_t)3);
}

static void testStepBackRestoresInputAndOutput() {
    beginTest("stepBack で入力の読み位置と出力が戻り、進め直すと同じ結果になる");

    Brainfuck bf;
    bf.load(",.,.,.", "abc");
    stepUntilHalt(bf);
    CHECK_EQ(bf.getOutput(), std::string("abc"));

    // 最後の "," と "." を取り消す
    bf.stepBack();
    bf.stepBack();
    CHECK_EQ(bf.getOutput(), std::string("ab"));

    // 進め直すと、同じ入力をもう一度読んで同じ出力になる
    stepUntilHalt(bf);
    CHECK_EQ(bf.getOutput(), std::string("abc"));

    // 全部戻ると、最初の入力から読み直せる
    for (int i = 0; i < 6; i++) bf.stepBack();
    CHECK_EQ(bf.getOutput(), std::string(""));
    stepUntilHalt(bf);
    CHECK_EQ(bf.getOutput(), std::string("abc"));
}

// ==========================================
// テスト6: load でエンジンが初期状態に戻る
// ==========================================

static void testLoadResetsState() {
    beginTest("load で状態が完全に初期化される");

    Brainfuck bf;
    bf.load("+++++>+++++.", "");
    bf.runToEnd();
    CHECK(fingerprint(bf).tape[0] != 0);

    bf.load("+++++>+++++.", "");
    Fingerprint f = fingerprint(bf);
    CHECK_EQ(f.ptr, 0);
    CHECK_EQ(f.pc, 0);
    CHECK_EQ(f.output, std::string(""));
    CHECK(!f.isError);
    for (int v : f.tape) CHECK_EQ(v, 0);
}

static void testLoadSkipsToFirstCommand() {
    beginTest("load 直後の pc が最初の有効な命令を指す");
    Brainfuck bf;
    bf.load("これはコメント+.", "");
    Fingerprint f = fingerprint(bf);
    // 先頭の非命令文字は読み飛ばされ、'+' の位置を指す
    CHECK(f.pc > 0);
    CHECK_EQ(std::string("これはコメント").size(), (size_t)f.pc);
}

static void testUnclosedStopsBeforeRunning() {
    beginTest("相手のいない括弧は、動かす前に位置を知らせて止まる");

    auto params = [] { val p = val::object(); p.set("start", 0); p.set("range", 1); return p; };
    auto messageOf = [&](Brainfuck& bf) { return bf.getState(params())["errorMessage"].as<std::string>(); };

    struct Case { const char* code; int pc; const char* message; };
    const Case cases[] = {
        {"+++[>+<-",      3, "1行目の4文字目の [ に対応する ] がありません"},
        {"+]+",           1, "1行目の2文字目の ] に対応する [ がありません"},
        {"[[-]",          0, "1行目の1文字目の [ に対応する ] がありません"},
        {"+[-]\n>]",      6, "2行目の2文字目の ] に対応する [ がありません"},
        {"あい[",         6, "1行目の3文字目の [ に対応する ] がありません"},
        // 閉じ括弧が変数名に飲まれている
        {"[!a]",          1, "1行目の2文字目の 変数宣言の ! が閉じていません"},
    };
    for (const auto& c : cases) {
        for (bool toEnd : {false, true}) {
            Brainfuck bf;
            bf.load(c.code, "");
            CHECK_EQ(messageOf(bf), std::string(c.message));
            if (toEnd) bf.runToEnd(); else CHECK(!bf.step());
            Fingerprint f = fingerprint(bf);
            CHECK(f.isError);
            CHECK_EQ(f.pc, c.pc);
            CHECK_EQ(f.tape[0], 0); // 1つも実行していない
        }
    }

    // 変数名の中の括弧は数えない
    Brainfuck named;
    named.load("!a[!+[-]", "");
    named.runToEnd();
    CHECK(!fingerprint(named).isError);

    // 括弧がそろっていれば、閉じていない ! に着くまでは動く
    Brainfuck late;
    late.load("+[-]++ !x", "");
    late.runToEnd();
    CHECK_EQ(fingerprint(late).tape[0], 2);
    CHECK_EQ(messageOf(late), std::string("1行目の8文字目の 変数宣言の ! が閉じていません"));

    // 直して読み込み直せば動く
    late.load("+[-]++", "");
    late.runToEnd();
    CHECK(!fingerprint(late).isError);
}

// ==========================================
// テスト7: getState の表示範囲
// ==========================================

static void testGetStateWindow() {
    beginTest("getState がテープの指定範囲だけを返す");

    Brainfuck bf;
    bf.load("", "");

    val params = val::object();
    params.set("start", -3);
    params.set("range", 10);
    val s = bf.getState(params);
    val tape = s["tape"];

    CHECK_EQ(tape["length"].as<int>(), 10);
    // 負の番地は存在しないセルとして返る
    CHECK(!tape[0]["exists"].as<bool>());
    CHECK(!tape[2]["exists"].as<bool>());
    CHECK(tape[3]["exists"].as<bool>());
    CHECK_EQ(tape[3]["index"].as<int>(), 0);
}

// ==========================================
// グラフ: 観測用ヘルパー
// ==========================================

struct ParsedGraph {
    int v = 0;
    int declaredE = 0;
    std::vector<std::pair<int, int>> edges;
    std::vector<float> weights;
    std::vector<float> xs, ys;
};

static ParsedGraph readGraph(GraphVisualizer& g) {
    val params = val::object();
    params.set("withText", true);
    val state = g.getState(params);

    ParsedGraph pg;
    std::istringstream iss(state["graphText"].as<std::string>());
    std::string line;
    iss >> pg.v >> pg.declaredE;
    std::getline(iss, line); // "V E" の行の残り

    // 辺の行は重み付きなら3列、重み無しなら2列。
    // 頂点の重み行 (V 個の数値) が挟まることもあるので、列数で見分ける。
    while ((int)pg.edges.size() < pg.declaredE && std::getline(iss, line)) {
        std::istringstream ls(line);
        std::vector<float> nums;
        float x;
        while (ls >> x) nums.push_back(x);
        if (nums.size() < 2 || nums.size() > 3) continue;
        pg.edges.push_back({(int)nums[0], (int)nums[1]});
        pg.weights.push_back(nums.size() == 3 ? nums[2] : 1.0f);
    }

    val nodes = state["nodes"];
    int len = nodes["length"].as<int>();
    for (int i = 0; i + 3 < len; i += 4) {
        pg.xs.push_back(nodes[i].as<float>());
        pg.ys.push_back(nodes[i + 1].as<float>());
    }
    return pg;
}

// ==========================================
// グラフ生成の不変条件
//
// 乱数は random_device 由来なので、1回の生成ではなく多数回まわして
// 「どの生成結果でも成り立つ性質」を確かめる。
// ==========================================

static void testNoSelfLoopWhenDisallowed() {
    beginTest("自己ループを許さない設定なら自己ループが無い");
    for (int trial = 0; trial < 30; trial++) {
        GraphVisualizer g;
        g.load("horizontal", "random 8 20 1 0 1 0"); // selfLoop=0, sameEdge=1
        for (auto& e : readGraph(g).edges) {
            if (e.first == e.second) {
                g_checks++;
                reportFailure("自己ループ " + std::to_string(e.first));
                return;
            }
        }
    }
    CHECK(true);
}

static void testSelfLoopAppearsWhenAllowed() {
    beginTest("自己ループを許す設定なら実際に出現しうる");
    bool seen = false;
    for (int trial = 0; trial < 60 && !seen; trial++) {
        GraphVisualizer g;
        g.load("horizontal", "random 4 30 1 1 1 0"); // selfLoop=1, sameEdge=1
        for (auto& e : readGraph(g).edges) if (e.first == e.second) seen = true;
    }
    CHECK(seen);
}

static void testNoMultiEdgeWhenDisallowed() {
    beginTest("多重辺を許さない設定なら辺が重複しない");
    for (int trial = 0; trial < 30; trial++) {
        // 無向: (min,max) で正規化して重複を見る
        {
            GraphVisualizer g;
            g.load("horizontal", "random 7 40 1 1 0 0"); // sameEdge=0, 無向
            std::set<std::pair<int, int>> seen;
            for (auto& e : readGraph(g).edges) {
                auto key = std::make_pair(std::min(e.first, e.second), std::max(e.first, e.second));
                if (!seen.insert(key).second) {
                    g_checks++;
                    reportFailure("無向で重複 " + std::to_string(key.first) + "-" + std::to_string(key.second));
                    return;
                }
            }
        }
        // 有向: 順序付きの組で重複を見る
        {
            GraphVisualizer g;
            g.load("horizontal", "random 7 60 1 1 0 1"); // sameEdge=0, 有向
            std::set<std::pair<int, int>> seen;
            for (auto& e : readGraph(g).edges) {
                if (!seen.insert(e).second) {
                    g_checks++;
                    reportFailure("有向で重複 " + std::to_string(e.first) + "->" + std::to_string(e.second));
                    return;
                }
            }
        }
    }
    CHECK(true);
}

static void testEdgeCountNeverExceedsRequest() {
    beginTest("多重辺を許さないとき辺数は要求値と可能な組合せ数以下");
    GraphVisualizer g;
    // 無向・自己ループ無しの V=4 なら組合せは 6 通りしかない
    g.load("horizontal", "random 4 100 1 0 0 0");
    ParsedGraph pg = readGraph(g);
    CHECK_EQ(pg.v, 4);
    CHECK((int)pg.edges.size() <= 6);
}

static void testCompleteGraphEdgeCount() {
    beginTest("完全グラフの辺数");

    {   // 無向: V(V-1)/2
        GraphVisualizer g;
        g.load("horizontal", "complete 6 1 0");
        ParsedGraph pg = readGraph(g);
        CHECK_EQ(pg.v, 6);
        CHECK_EQ((int)pg.edges.size(), 15);
    }
    {   // 有向: V(V-1)
        GraphVisualizer g;
        g.load("horizontal", "complete 6 1 1");
        ParsedGraph pg = readGraph(g);
        CHECK_EQ(pg.v, 6);
        CHECK_EQ((int)pg.edges.size(), 30);
    }
    {   // V=1 でも壊れない
        GraphVisualizer g;
        g.load("horizontal", "complete 1 1 0");
        ParsedGraph pg = readGraph(g);
        CHECK_EQ(pg.v, 1);
        CHECK_EQ((int)pg.edges.size(), 0);
    }
}

static void testNodeCountIsClamped() {
    beginTest("頂点数の上限は C++ 側で守られる");

    {
        GraphVisualizer g;
        g.load("horizontal", "random 500 10 1 0 0 0");
        CHECK_EQ(readGraph(g).v, GraphVisualizer::MAX_NODES);
    }
    {   // テキスト入力経由でも同じ
        GraphVisualizer g;
        g.load("horizontal", "custom 1 0 0 1\n500 0\n");
        CHECK_EQ(readGraph(g).v, GraphVisualizer::MAX_NODES);
    }
    {
        GraphVisualizer g;
        g.load("horizontal", "complete 500 1 0");
        CHECK_EQ(readGraph(g).v, GraphVisualizer::MAX_NODES);
    }
}

// ==========================================
// テキスト入力のパース
// ==========================================

static void testCustomGraphParsing() {
    beginTest("テキストからグラフを生成する");

    GraphVisualizer g;
    g.load("horizontal", "custom 1 0 0 1\n4 3\n0 1 5\n1 2 7\n2 3 9\n");
    ParsedGraph pg = readGraph(g);

    CHECK_EQ(pg.v, 4);
    CHECK_EQ((int)pg.edges.size(), 3);
    if (pg.edges.size() == 3) {
        CHECK(pg.edges[0] == std::make_pair(0, 1));
        CHECK(pg.edges[2] == std::make_pair(2, 3));
        CHECK_EQ(pg.weights[1], 7.0f);
    }
}

static void testCustomGraphOptionalWeight() {
    beginTest("重みを省略した辺は 1 として扱う");

    GraphVisualizer g;
    g.load("horizontal", "custom 1 0 0 1\n3 2\n0 1\n1 2\n");
    ParsedGraph pg = readGraph(g);

    CHECK_EQ(pg.v, 3);
    CHECK_EQ((int)pg.edges.size(), 2);
    // 重み無しグラフとして 1 になる。こうするとダイクストラの結果が
    // 幅優先探索と一致して読みやすい。
    if (pg.weights.size() == 2) {
        CHECK_EQ(pg.weights[0], 1.0f);
        CHECK_EQ(pg.weights[1], 1.0f);
    }
}

static void testCustomGraphRejectsOutOfRangeVertices() {
    beginTest("範囲外の頂点番号を含む辺は捨てられる");

    // ここで弾かないと隣接リスト構築で範囲外アクセスになる
    GraphVisualizer g;
    g.load("horizontal", "custom 1 0 0 1\n3 4\n0 1\n1 99\n-5 2\n2 0\n");
    ParsedGraph pg = readGraph(g);

    CHECK_EQ(pg.v, 3);
    CHECK_EQ((int)pg.edges.size(), 2);
    for (auto& e : pg.edges) {
        CHECK(e.first >= 0 && e.first < 3);
        CHECK(e.second >= 0 && e.second < 3);
    }
}

static void testCustomGraphIgnoresJunkLines() {
    beginTest("空行やゴミ行があっても壊れない");

    GraphVisualizer g;
    g.load("horizontal", "custom 1 0 0 1\n3 2\n\n0 1 3\n\nhello\n1 2 4\n");
    ParsedGraph pg = readGraph(g);
    CHECK_EQ(pg.v, 3);
    CHECK_EQ((int)pg.edges.size(), 2);
}

// ==========================================
// レイアウト
// ==========================================

static void testLayoutProducesFiniteCoordinates() {
    beginTest("レイアウトが収束し、座標が NaN にならない");

    const char* cases[] = {
        "random 12 18 1 0 0 0",
        "random 30 40 1 1 1 1",
        "complete 10 1 0",
        "custom 1 0 0 1\n6 2\n0 1\n2 3\n",   // 非連結（孤立点あり）
        "custom 1 0 0 1\n1 0\n",             // 頂点1個
        "custom 1 0 0 1\n2 1\n0 1\n",        // 直線
        "custom 1 0 0 1\n5 0\n",             // 全部孤立
    };

    for (const char* c : cases) {
        GraphVisualizer g;
        g.load("horizontal", c);
        CHECK(g.prepare()); // skipExtension=1 なので一気に収束する

        ParsedGraph pg = readGraph(g);
        bool ok = true;
        for (size_t i = 0; i < pg.xs.size(); i++) {
            if (!std::isfinite(pg.xs[i]) || !std::isfinite(pg.ys[i])) ok = false;
        }
        g_checks++;
        if (!ok) reportFailure(std::string("座標が有限でない: ") + c);
    }
}

static void testLayoutDoesNotCollapseNodes() {
    beginTest("レイアウト後にノードが重ならない");

    GraphVisualizer g;
    g.load("horizontal", "random 20 30 1 0 0 0");
    g.prepare();

    ParsedGraph pg = readGraph(g);
    float worst = 1e9f;
    for (size_t i = 0; i < pg.xs.size(); i++) {
        for (size_t j = i + 1; j < pg.xs.size(); j++) {
            float dx = pg.xs[i] - pg.xs[j];
            float dy = pg.ys[i] - pg.ys[j];
            worst = std::min(worst, std::sqrt(dx * dx + dy * dy));
        }
    }
    // ノード半径は 20 なので、10px 未満まで寄っていたら描画が潰れている
    g_checks++;
    if (worst < 10.0f) reportFailure("最接近距離 " + std::to_string(worst));
}

static void testPrepareIsIdempotentOnceStable() {
    beginTest("収束後に prepare を繰り返しても座標が動かない");

    GraphVisualizer g;
    g.load("horizontal", "random 10 14 1 0 0 0");
    g.prepare();
    ParsedGraph a = readGraph(g);

    for (int i = 0; i < 5; i++) CHECK(g.prepare());
    ParsedGraph b = readGraph(g);

    bool same = a.xs.size() == b.xs.size();
    for (size_t i = 0; same && i < a.xs.size(); i++) {
        if (a.xs[i] != b.xs[i] || a.ys[i] != b.ys[i]) same = false;
    }
    CHECK(same);
}

// ==========================================
// 基底クラスとしての振る舞い
// ==========================================

static void testGraphHasNoAlgorithmStep() {
    beginTest("基底クラスは進めるアルゴリズムを持たない");
    GraphVisualizer g;
    CHECK(!g.step());
    g.runToEnd();   // 無限ループしないこと
    CHECK(true);
}

static void testGraphTextOnlyWhenRequested() {
    beginTest("graphText は要求したときだけ作られる");

    GraphVisualizer g;
    g.load("horizontal", "complete 5 1 0");

    CHECK(!g.getState(progressParams()).hasOwnProperty("graphText"));

    val params = val::object();
    params.set("withText", true);
    CHECK(g.getState(params).hasOwnProperty("graphText"));
}

// ==========================================
// 色チャンネル
//
// アルゴリズムの可視化はノードと辺の colorId だけで表現する。
// C++ で塗った色が JS 側の配列に載ることを確かめる。
// ==========================================

// protected な graph を触るためのテスト用サブクラス
class ColorProbe : public GraphVisualizer {
public:
    void paintNode(int i, int c) { graph->setNodeColor(i, c); }
    void paintEdge(int i, int c) { graph->setEdgeColor(i, c); }
    void clearColors()           { graph->resetColors(); }
    int  readNode(int i) const   { return graph->nodeColor(i); }
    int  readEdge(int i) const   { return graph->edgeColor(i); }
};

static void testColorChannelReachesTheView() {
    beginTest("塗った色が JS へ渡す配列に載る");

    ColorProbe g;
    g.load("horizontal", "custom 1 0 0 1\n4 3\n0 1\n1 2\n2 3\n");

    g.paintNode(0, NODE_START);
    g.paintNode(1, NODE_FRONTIER);
    g.paintEdge(0, EDGE_PATH);
    g.paintEdge(2, EDGE_TREE);

    val state = g.getState(progressParams());
    val nodes = state["nodes"];
    val edges = state["edges"];

    // nodeData = [x, y, weight, colorId] * V
    CHECK_EQ((int)nodes[3].as<float>(), (int)NODE_START);
    CHECK_EQ((int)nodes[7].as<float>(), (int)NODE_FRONTIER);
    CHECK_EQ((int)nodes[11].as<float>(), (int)NODE_DEFAULT);

    // edgeData = [from, to, weight, colorId] * E
    CHECK_EQ((int)edges[3].as<float>(), (int)EDGE_PATH);
    CHECK_EQ((int)edges[7].as<float>(), (int)EDGE_DEFAULT);
    CHECK_EQ((int)edges[11].as<float>(), (int)EDGE_TREE);
}

static void testResetColors() {
    beginTest("resetColors で全部が既定色に戻る");

    ColorProbe g;
    g.load("horizontal", "custom 1 0 0 1\n3 2\n0 1\n1 2\n");
    g.paintNode(0, NODE_PATH);
    g.paintNode(2, NODE_VISITED);
    g.paintEdge(1, EDGE_ACTIVE);

    g.clearColors();
    for (int i = 0; i < 3; i++) CHECK_EQ(g.readNode(i), (int)NODE_DEFAULT);
    for (int i = 0; i < 2; i++) CHECK_EQ(g.readEdge(i), (int)EDGE_DEFAULT);
}

static void testColorSettersIgnoreOutOfRange() {
    beginTest("範囲外の添字に色を塗っても壊れない");

    ColorProbe g;
    g.load("horizontal", "custom 1 0 0 1\n2 1\n0 1\n");
    g.paintNode(-1, NODE_PATH);
    g.paintNode(99, NODE_PATH);
    g.paintEdge(-1, EDGE_PATH);
    g.paintEdge(99, EDGE_PATH);

    CHECK_EQ(g.readNode(0), (int)NODE_DEFAULT);
    CHECK_EQ(g.readEdge(0), (int)EDGE_DEFAULT);
}

static void testGenerationChangesOnRebuild() {
    beginTest("グラフを作り直すと generation が進む");

    GraphVisualizer g;
    int before = g.getState(progressParams())["generation"].as<int>();

    g.load("horizontal", "random 6 8 1 0 0 0");
    int after = g.getState(progressParams())["generation"].as<int>();
    CHECK(after > before);

    // レイアウトの向きを変えただけでは作り直さない
    g.load("vertical", "");
    CHECK_EQ(g.getState(progressParams())["generation"].as<int>(), after);
}

// ==========================================
// オートマトン
// ==========================================

static void testAutomatonIsAlwaysDirected() {
    beginTest("オートマトンは無向を指定しても有向になる");

    AutomatonVisualizer a;
    a.load("horizontal", "complete 5 1 0"); // dir=0 を指定
    ParsedGraph pg = readGraph(a);
    // 有向完全グラフなので V(V-1) = 20 本
    CHECK_EQ((int)pg.edges.size(), 20);
    CHECK(a.getState(progressParams())["isDirected"].as<bool>());
    CHECK(a.getState(progressParams())["isAutomaton"].as<bool>());
}

static void testAutomatonStartAndAcceptingStates() {
    beginTest("初期状態と受理状態を C++ が保持する");

    AutomatonVisualizer a;
    a.load("horizontal", "custom 1 0 0 1\n5 2\n0 1\n1 2\n");

    a.load("setStartNode", "2");
    CHECK_EQ(a.getState(progressParams())["startNodeIndex"].as<int>(), 2);

    // 範囲外は -1 に落とす
    a.load("setStartNode", "99");
    CHECK_EQ(a.getState(progressParams())["startNodeIndex"].as<int>(), -1);

    // カンマ区切りを受け付け、範囲外は捨てる
    a.load("setAccepting", "1, 3, 99");
    val accepting = a.getState(progressParams())["acceptingStates"];
    CHECK_EQ(accepting["length"].as<int>(), 2);
    if (accepting["length"].as<int>() == 2) {
        CHECK_EQ(accepting[0].as<int>(), 1);
        CHECK_EQ(accepting[1].as<int>(), 3);
    }
}

static void testAutomatonDropsStaleStatesOnRegenerate() {
    beginTest("グラフを作り直すと範囲外になった状態指定が消える");

    AutomatonVisualizer a;
    a.load("horizontal", "custom 1 0 0 1\n10 0\n");
    a.load("setStartNode", "8");
    a.load("setAccepting", "7, 9");
    CHECK_EQ(a.getState(progressParams())["startNodeIndex"].as<int>(), 8);

    // 3頂点に作り直すと 7,8,9 は存在しなくなる
    a.load("horizontal", "custom 1 0 0 1\n3 0\n");
    CHECK_EQ(a.getState(progressParams())["startNodeIndex"].as<int>(), -1);
    CHECK_EQ(a.getState(progressParams())["acceptingStates"]["length"].as<int>(), 0);
}

// ==========================================
// BFS / DFS
// ==========================================

// テキスト形式のグラフを参照実装で解くためのヘルパー
struct RefGraph {
    int v = 0;
    std::vector<std::pair<int, int>> edges;
    std::vector<std::vector<int>> adj;

    RefGraph(int v_, std::vector<std::pair<int, int>> es, bool directed) : v(v_), edges(es) {
        adj.assign(v, {});
        for (auto& e : es) {
            adj[e.first].push_back(e.second);
            if (!directed && e.first != e.second) adj[e.second].push_back(e.first);
        }
    }

    // 到達可能な頂点集合（参照実装）
    std::vector<char> reachableFrom(int s) const {
        std::vector<char> seen(v, 0);
        if (s < 0 || s >= v) return seen;
        std::vector<int> stack{s};
        seen[s] = 1;
        while (!stack.empty()) {
            int u = stack.back(); stack.pop_back();
            for (int w : adj[u]) if (!seen[w]) { seen[w] = 1; stack.push_back(w); }
        }
        return seen;
    }

    bool hasEdge(int a, int b, bool directed) const {
        for (auto& e : edges) {
            if (e.first == a && e.second == b) return true;
            if (!directed && e.first == b && e.second == a) return true;
        }
        return false;
    }
};

static std::string traversalCmd(const std::string& mode, int s, int g) {
    std::ostringstream oss;
    oss << mode << " " << s << " " << g;
    return oss.str();
}

// 探索を最後まで進める。
// 探索を完了させた step は false を返すが、その1手も状態を変えている
// (履歴にも積まれる) ので、呼んだ回数をそのまま返す。
static int runTraversal(TraversalVisualizer& t, int limit = 200000) {
    int steps = 0;
    while (steps < limit) {
        bool alive = t.step();
        steps++;
        if (!alive) break;
    }
    return steps;
}

// 比較したい可視状態だけを抜き出す
struct TravRec {
    std::vector<int> order, frontier, path;
    int current = -1;
    bool finished = false, found = false;

    bool operator==(const TravRec& o) const {
        return order == o.order && frontier == o.frontier && path == o.path &&
               current == o.current && finished == o.finished && found == o.found;
    }
};

static std::vector<int> valToVector(val arr) {
    std::vector<int> out;
    int n = arr["length"].as<int>();
    for (int i = 0; i < n; i++) out.push_back(arr[i].as<int>());
    return out;
}

static TravRec readTrav(TraversalVisualizer& t) {
    val s = t.getState(progressParams());
    TravRec r;
    r.order    = valToVector(s["visitOrder"]);
    r.frontier = valToVector(s["frontier"]);
    r.path     = valToVector(s["path"]);
    r.current  = s["current"].as<int>();
    r.finished = s["finished"].as<bool>();
    r.found    = s["found"].as<bool>();
    return r;
}

static void testTraversalVisitsExactlyTheReachableSet() {
    beginTest("到達可能な頂点集合が参照実装と一致する");

    struct Case { const char* text; int v; std::vector<std::pair<int,int>> es; bool directed; };
    const Case cases[] = {
        // 連結
        {"custom 1 0 0 1\n5 4\n0 1\n1 2\n2 3\n3 4\n", 5, {{0,1},{1,2},{2,3},{3,4}}, false},
        // 非連結（4,5 は孤立した別成分）
        {"custom 1 0 0 1\n6 3\n0 1\n1 2\n4 5\n",      6, {{0,1},{1,2},{4,5}},       false},
        // 有向。0 からは 3 に届かない
        {"custom 1 1 0 1\n4 3\n0 1\n1 2\n3 0\n",      4, {{0,1},{1,2},{3,0}},       true},
        // 自己ループと多重辺
        {"custom 1 0 0 1\n3 4\n0 0\n0 1\n0 1\n1 2\n", 3, {{0,0},{0,1},{0,1},{1,2}}, false},
        // 孤立点のみ
        {"custom 1 0 0 1\n3 0\n",                     3, {},                        false},
    };

    for (const auto& c : cases) {
        RefGraph ref(c.v, c.es, c.directed);
        std::vector<char> expected = ref.reachableFrom(0);

        for (const char* mode : {"bfs", "dfs"}) {
            TraversalVisualizer t;
            t.load("horizontal", c.text);
            t.load("setTraversal", traversalCmd(mode, 0, -1));
            runTraversal(t);

            std::vector<int> order = valToVector(t.getState(progressParams())["visitOrder"]);
            std::vector<char> got(c.v, 0);
            for (int u : order) got[u] = 1;

            g_checks++;
            if (got != expected) reportFailure(std::string(mode) + " : " + c.text);
        }
    }
}

static void testTraversalVisitsEachVertexOnce() {
    beginTest("各頂点をちょうど1回だけ訪問する");

    for (const char* mode : {"bfs", "dfs"}) {
        TraversalVisualizer t;
        t.load("horizontal", "custom 1 0 0 1\n8 10\n0 1\n0 2\n1 3\n2 3\n3 4\n4 5\n5 6\n6 7\n7 4\n2 6\n");
        t.load("setTraversal", traversalCmd(mode, 0, -1));
        runTraversal(t);

        std::vector<int> order = valToVector(t.getState(progressParams())["visitOrder"]);
        std::set<int> unique(order.begin(), order.end());
        CHECK_EQ(order.size(), unique.size());
        CHECK_EQ((int)order.size(), 8);
    }
}

static void testBfsFindsShortestPath() {
    beginTest("BFS が見つける経路は最短");

    // 0-1-2-3 の道と 0-3 の近道。BFS なら 0->3 の1辺で着く
    TraversalVisualizer t;
    t.load("horizontal", "custom 1 0 0 1\n4 4\n0 1\n1 2\n2 3\n0 3\n");
    t.load("setTraversal", traversalCmd("bfs", 0, 3));
    runTraversal(t);

    val state = t.getState(progressParams());
    CHECK(state["found"].as<bool>());
    std::vector<int> path = valToVector(state["path"]);
    CHECK_EQ((int)path.size(), 2);
    if (path.size() >= 2) {
        CHECK_EQ(path.front(), 0);
        CHECK_EQ(path.back(), 3);
    }
}

static void testPathIsActuallyWalkable() {
    beginTest("見つかった経路が実際に辺を辿れる");

    struct Case { const char* text; int v; std::vector<std::pair<int,int>> es; bool directed; int s, g; };
    const Case cases[] = {
        {"custom 1 0 0 1\n6 6\n0 1\n1 2\n2 3\n3 4\n4 5\n0 5\n", 6, {{0,1},{1,2},{2,3},{3,4},{4,5},{0,5}}, false, 0, 4},
        {"custom 1 1 0 1\n5 5\n0 1\n1 2\n2 3\n3 4\n0 4\n",      5, {{0,1},{1,2},{2,3},{3,4},{0,4}},       true,  0, 3},
        {"custom 1 0 0 1\n7 6\n0 1\n1 2\n2 3\n3 4\n4 5\n5 6\n", 7, {{0,1},{1,2},{2,3},{3,4},{4,5},{5,6}}, false, 0, 6},
    };

    for (const auto& c : cases) {
        RefGraph ref(c.v, c.es, c.directed);
        for (const char* mode : {"bfs", "dfs"}) {
            TraversalVisualizer t;
            t.load("horizontal", c.text);
            t.load("setTraversal", traversalCmd(mode, c.s, c.g));
            runTraversal(t);

            val state = t.getState(progressParams());
            CHECK(state["found"].as<bool>());
            std::vector<int> path = valToVector(state["path"]);

            g_checks++;
            bool ok = path.size() >= 2 && path.front() == c.s && path.back() == c.g;
            for (size_t i = 0; ok && i + 1 < path.size(); i++) {
                if (!ref.hasEdge(path[i], path[i + 1], c.directed)) ok = false;
            }
            if (!ok) reportFailure(std::string(mode) + " の経路が辿れない: " + c.text);
        }
    }
}

static void testNoPathWhenUnreachable() {
    beginTest("到達できない終点なら経路は見つからない");

    for (const char* mode : {"bfs", "dfs"}) {
        TraversalVisualizer t;
        t.load("horizontal", "custom 1 0 0 1\n5 2\n0 1\n3 4\n");
        t.load("setTraversal", traversalCmd(mode, 0, 4));
        runTraversal(t);

        val state = t.getState(progressParams());
        CHECK(!state["found"].as<bool>());
        CHECK(state["finished"].as<bool>());
        CHECK_EQ(state["path"]["length"].as<int>(), 0);
    }
}

static void testDfsGoesDeepBeforeWide() {
    beginTest("DFS は横に広がる前に深く潜る");

    // 0 から 1 と 4 へ。1 の先は 2 -> 3 と続く。
    // DFS なら 0,1,2,3 と潜ってから 4 に来る。BFS なら 0,1,4 が先。
    const char* text = "custom 1 1 0 1\n5 4\n0 1\n1 2\n2 3\n0 4\n";

    {
        TraversalVisualizer t;
        t.load("horizontal", text);
        t.load("setTraversal", traversalCmd("dfs", 0, -1));
        runTraversal(t);
        std::vector<int> order = valToVector(t.getState(progressParams())["visitOrder"]);
        CHECK_EQ((int)order.size(), 5);
        if (order.size() == 5) {
            CHECK(order[0] == 0 && order[1] == 1 && order[2] == 2 && order[3] == 3 && order[4] == 4);
        }
    }
    {
        TraversalVisualizer t;
        t.load("horizontal", text);
        t.load("setTraversal", traversalCmd("bfs", 0, -1));
        runTraversal(t);
        std::vector<int> order = valToVector(t.getState(progressParams())["visitOrder"]);
        CHECK_EQ((int)order.size(), 5);
        // 0 の隣 (1 と 4) が先に並ぶ
        if (order.size() == 5) {
            CHECK(order[0] == 0 && order[1] == 1 && order[2] == 4);
        }
    }
}

static void testStepCountIsBounded() {
    beginTest("ステップ数が頂点数と辺数で抑えられる");

    // 1ステップ = 「辺を1本見る」か「頂点を1つ処理し終える」なので
    // 概ね V + 2E に収まる (無向は両向きから見るので 2E)
    for (const char* mode : {"bfs", "dfs"}) {
        TraversalVisualizer t;
        t.load("horizontal", "random 20 30 1 0 0 0");
        t.load("setTraversal", traversalCmd(mode, 0, -1));
        int steps = runTraversal(t);
        CHECK(steps <= 20 + 2 * 30 + 5);
    }
}

static void testStepBackReturnsToInitialState() {
    beginTest("stepBack を戻しきると初期状態に一致する");

    for (const char* mode : {"bfs", "dfs"}) {
        TraversalVisualizer t;
        t.load("horizontal", "custom 1 0 0 1\n6 7\n0 1\n0 2\n1 3\n2 3\n3 4\n4 5\n2 5\n");
        t.load("setTraversal", traversalCmd(mode, 0, 5));

        TravRec initial = readTrav(t);
        CHECK(runTraversal(t) > 0);

        // UI の「戻る」と同じように、戻せなくなるまで戻す
        int guard = 0;
        while (t.getState(progressParams())["canStepBack"].as<bool>() && guard++ < 100000) {
            t.stepBack();
        }

        CHECK(readTrav(t) == initial);
        CHECK(!t.getState(progressParams())["canStepBack"].as<bool>());
    }
}

static void testStepBackRestoresEveryIntermediateState() {
    beginTest("stepBack が各時点の状態を正確に復元する");

    TraversalVisualizer t;
    t.load("horizontal", "custom 1 0 0 1\n5 5\n0 1\n1 2\n2 3\n3 4\n0 4\n");
    t.load("setTraversal", traversalCmd("bfs", 0, -1));

    // recs[i] = i 手進めたあとの状態
    std::vector<TravRec> recs;
    recs.push_back(readTrav(t));
    for (int i = 0; i < 100; i++) {
        bool alive = t.step();
        recs.push_back(readTrav(t));
        if (!alive) break;
    }
    CHECK((int)recs.size() > 3);

    for (int i = (int)recs.size() - 1; i >= 0; i--) {
        g_checks++;
        if (!(readTrav(t) == recs[i])) {
            reportFailure(std::to_string(i) + " 手目の状態が復元されていない");
            break;
        }
        if (i > 0) t.stepBack();
    }
}

static void testRunToEndMatchesRepeatedStep() {
    beginTest("runToEnd と step の繰り返しが一致する");

    for (const char* mode : {"bfs", "dfs"}) {
        TraversalVisualizer a, b;
        const char* text = "custom 1 0 0 1\n7 8\n0 1\n0 2\n1 3\n2 4\n3 5\n4 5\n5 6\n1 6\n";
        a.load("horizontal", text);
        b.load("horizontal", text);
        a.load("setTraversal", traversalCmd(mode, 0, 6));
        b.load("setTraversal", traversalCmd(mode, 0, 6));

        runTraversal(a);
        b.runToEnd();

        val sa = a.getState(progressParams()), sb = b.getState(progressParams());
        CHECK(valToVector(sa["visitOrder"]) == valToVector(sb["visitOrder"]));
        CHECK(valToVector(sa["path"]) == valToVector(sb["path"]));
        CHECK_EQ(sa["found"].as<bool>(), sb["found"].as<bool>());
    }
}

static void testTraversalColorsNodesAndEdges() {
    beginTest("探索の進行がノードと辺の色に反映される");

    TraversalVisualizer t;
    t.load("horizontal", "custom 1 0 0 1\n4 3\n0 1\n1 2\n2 3\n");
    t.load("setTraversal", traversalCmd("bfs", 0, 3));

    // 開始直後: 始点だけが処理中、他は未訪問
    val nodes = t.getState(progressParams())["nodes"];
    CHECK_EQ((int)nodes[3].as<float>(), (int)NODE_VISITING);
    CHECK_EQ((int)nodes[7].as<float>(), (int)NODE_DEFAULT);

    t.runToEnd();
    val done = t.getState(progressParams());
    CHECK(done["found"].as<bool>());

    // 経路上の頂点は NODE_PATH、経路の辺は EDGE_PATH
    val n2 = done["nodes"];
    val e2 = done["edges"];
    for (int v : valToVector(done["path"])) {
        CHECK_EQ((int)n2[v * 4 + 3].as<float>(), (int)NODE_PATH);
    }
    int pathEdges = 0;
    for (int i = 0; i < 3; i++) if ((int)e2[i * 4 + 3].as<float>() == (int)EDGE_PATH) pathEdges++;
    CHECK_EQ(pathEdges, 3);
}

static void testTraversalResetsWhenGraphChanges() {
    beginTest("グラフを作り直すと探索がやり直しになる");

    TraversalVisualizer t;
    t.load("horizontal", "custom 1 0 0 1\n5 4\n0 1\n1 2\n2 3\n3 4\n");
    t.load("setTraversal", traversalCmd("bfs", 0, 4));
    t.runToEnd();
    CHECK(t.getState(progressParams())["finished"].as<bool>());

    t.load("horizontal", "custom 1 0 0 1\n3 2\n0 1\n1 2\n");
    val s = t.getState(progressParams());
    CHECK(!s["finished"].as<bool>());
    CHECK_EQ(s["visitOrder"]["length"].as<int>(), 1); // 始点だけ
    CHECK_EQ(s["goalNode"].as<int>(), -1);            // 範囲外になった終点は外れる
}

static void testTraversalHandlesInvalidStart() {
    beginTest("始点が範囲外でも壊れない");

    TraversalVisualizer t;
    t.load("horizontal", "custom 1 0 0 1\n3 2\n0 1\n1 2\n");
    t.load("setTraversal", traversalCmd("bfs", 99, -1));

    // 範囲外の始点は 0 に丸められる
    CHECK_EQ(t.getState(progressParams())["startNode"].as<int>(), 0);
    t.runToEnd();
    CHECK_EQ(t.getState(progressParams())["visitOrder"]["length"].as<int>(), 3);
}

static void testStartEqualsGoal() {
    beginTest("始点と終点が同じなら即座に見つかる");

    TraversalVisualizer t;
    t.load("horizontal", "custom 1 0 0 1\n4 3\n0 1\n1 2\n2 3\n");
    t.load("setTraversal", traversalCmd("bfs", 2, 2));

    val s = t.getState(progressParams());
    CHECK(s["found"].as<bool>());
    CHECK(s["finished"].as<bool>());
    CHECK_EQ(s["path"]["length"].as<int>(), 1);
}


// ==========================================
// ダイクストラ法
// ==========================================

// 参照実装 (単純な O(V^2) のダイクストラ)
static std::vector<float> referenceDijkstra(int v,
                                            const std::vector<std::pair<int,int>>& es,
                                            const std::vector<float>& ws,
                                            bool directed, int src) {
    const float INF_F = std::numeric_limits<float>::infinity();
    std::vector<std::vector<std::pair<int,float>>> adj(v);
    for (size_t i = 0; i < es.size(); i++) {
        adj[es[i].first].push_back({es[i].second, ws[i]});
        if (!directed && es[i].first != es[i].second) {
            adj[es[i].second].push_back({es[i].first, ws[i]});
        }
    }

    std::vector<float> d(v, INF_F);
    std::vector<char> done(v, 0);
    if (src < 0 || src >= v) return d;
    d[src] = 0.0f;

    for (int it = 0; it < v; it++) {
        int u = -1;
        for (int i = 0; i < v; i++) if (!done[i] && d[i] < INF_F && (u < 0 || d[i] < d[u])) u = i;
        if (u < 0) break;
        done[u] = 1;
        for (auto& [to, w] : adj[u]) {
            if (d[u] + w < d[to]) d[to] = d[u] + w;
        }
    }
    return d;
}

static std::vector<float> valToFloats(val arr) {
    std::vector<float> out;
    int n = arr["length"].as<int>();
    for (int i = 0; i < n; i++) out.push_back(arr[i].as<float>());
    return out;
}

static void testDijkstraDistancesMatchReference() {
    beginTest("ダイクストラの距離が参照実装と一致する");

    struct Case {
        const char* text; int v;
        std::vector<std::pair<int,int>> es; std::vector<float> ws; bool directed;
    };
    const Case cases[] = {
        // 遠回りの方が軽い
        {"custom 1 0 0 1\n4 4\n0 1 10\n1 2 10\n2 3 10\n0 3 100\n",
         4, {{0,1},{1,2},{2,3},{0,3}}, {10,10,10,100}, false},
        // 近道の方が軽い
        {"custom 1 0 0 1\n4 4\n0 1 10\n1 2 10\n2 3 10\n0 3 5\n",
         4, {{0,1},{1,2},{2,3},{0,3}}, {10,10,10,5}, false},
        // 有向。向きを守らないと距離が変わる
        {"custom 1 1 0 1\n5 6\n0 1 2\n1 2 3\n0 2 10\n2 3 1\n3 4 4\n0 4 20\n",
         5, {{0,1},{1,2},{0,2},{2,3},{3,4},{0,4}}, {2,3,10,1,4,20}, true},
        // 非連結。届かない頂点は無限大のまま
        {"custom 1 0 0 1\n6 3\n0 1 5\n1 2 5\n4 5 5\n",
         6, {{0,1},{1,2},{4,5}}, {5,5,5}, false},
        // 重み 0 の辺と自己ループ
        {"custom 1 0 0 1\n4 4\n0 0 7\n0 1 0\n1 2 3\n2 3 3\n",
         4, {{0,0},{0,1},{1,2},{2,3}}, {7,0,3,3}, false},
        // 多重辺。軽い方が選ばれる
        {"custom 1 0 0 1\n3 3\n0 1 9\n0 1 2\n1 2 4\n",
         3, {{0,1},{0,1},{1,2}}, {9,2,4}, false},
        // 重みを省略 = すべて 1。幅優先探索と同じ距離になるはず
        {"custom 1 0 0 1\n5 4\n0 1\n1 2\n2 3\n3 4\n",
         5, {{0,1},{1,2},{2,3},{3,4}}, {1,1,1,1}, false},
    };

    for (const auto& c : cases) {
        std::vector<float> expected = referenceDijkstra(c.v, c.es, c.ws, c.directed, 0);

        TraversalVisualizer t;
        t.load("horizontal", c.text);
        t.load("setTraversal", traversalCmd("dijkstra", 0, -1));
        runTraversal(t);

        std::vector<float> got = valToFloats(t.getState(progressParams())["distances"]);

        g_checks++;
        if (got.size() != expected.size()) {
            reportFailure(std::string("距離の個数が違う: ") + c.text);
            continue;
        }
        for (size_t i = 0; i < got.size(); i++) {
            if (got[i] != expected[i]) {
                reportFailure("頂点 " + std::to_string(i) + " の距離が " +
                              std::to_string(got[i]) + " (期待 " +
                              std::to_string(expected[i]) + "): " + c.text);
                break;
            }
        }
    }
}

static void testDijkstraPrefersCheaperDetour() {
    beginTest("ダイクストラは辺の本数ではなく重みで選ぶ");

    // 0->3 は1本で 100、0->1->2->3 は3本で 30。BFS は前者、ダイクストラは後者。
    const char* text = "custom 1 0 0 1\n4 4\n0 1 10\n1 2 10\n2 3 10\n0 3 100\n";

    {
        TraversalVisualizer t;
        t.load("horizontal", text);
        t.load("setTraversal", traversalCmd("dijkstra", 0, 3));
        runTraversal(t);

        val s = t.getState(progressParams());
        CHECK(s["found"].as<bool>());
        CHECK_EQ((int)valToVector(s["path"]).size(), 4);
        CHECK_EQ(s["goalDistance"].as<float>(), 30.0f);
    }
    {
        // 同じグラフを BFS で解くと辺1本の経路になる
        TraversalVisualizer t;
        t.load("horizontal", text);
        t.load("setTraversal", traversalCmd("bfs", 0, 3));
        runTraversal(t);
        CHECK_EQ((int)valToVector(t.getState(progressParams())["path"]).size(), 2);
    }
}

static void testDijkstraReparentsOnRelaxation() {
    beginTest("より軽い経路が見つかったら親を張り替える");

    // 0->2 は直接 100。0->1->2 は 1+1=2。緩和で 2 の親が 0 から 1 に変わる。
    TraversalVisualizer t;
    t.load("horizontal", "custom 1 1 0 1\n3 3\n0 2 100\n0 1 1\n1 2 1\n");
    t.load("setTraversal", traversalCmd("dijkstra", 0, 2));
    runTraversal(t);

    val s = t.getState(progressParams());
    CHECK(s["found"].as<bool>());
    std::vector<int> path = valToVector(s["path"]);
    CHECK_EQ((int)path.size(), 3);
    if (path.size() == 3) {
        CHECK_EQ(path[0], 0);
        CHECK_EQ(path[1], 1);
        CHECK_EQ(path[2], 2);
    }
    CHECK_EQ(s["goalDistance"].as<float>(), 2.0f);
}

static void testDijkstraSettlesInDistanceOrder() {
    beginTest("確定の順序は距離の昇順になる");

    TraversalVisualizer t;
    t.load("horizontal", "custom 1 0 0 1\n5 5\n0 1 7\n0 2 2\n2 1 1\n1 3 3\n3 4 1\n");
    t.load("setTraversal", traversalCmd("dijkstra", 0, -1));
    runTraversal(t);

    val s = t.getState(progressParams());
    std::vector<int> order = valToVector(s["visitOrder"]);
    std::vector<float> d = valToFloats(s["distances"]);

    CHECK_EQ((int)order.size(), 5);
    bool ascending = true;
    for (size_t i = 0; i + 1 < order.size(); i++) {
        if (d[order[i]] > d[order[i + 1]]) ascending = false;
    }
    g_checks++;
    if (!ascending) reportFailure("確定順が距離の昇順になっていない");
}

static void testDijkstraUnreachableGoal() {
    beginTest("届かない終点は無限大のまま見つからない");

    TraversalVisualizer t;
    t.load("horizontal", "custom 1 0 0 1\n5 2\n0 1 3\n3 4 3\n");
    t.load("setTraversal", traversalCmd("dijkstra", 0, 4));
    runTraversal(t);

    val s = t.getState(progressParams());
    CHECK(!s["found"].as<bool>());
    CHECK(s["finished"].as<bool>());
    CHECK(!std::isfinite(valToFloats(s["distances"])[4]));
}

static void testDijkstraStepBackRestoresState() {
    beginTest("ダイクストラでも stepBack が状態を復元する");

    TraversalVisualizer t;
    t.load("horizontal", "custom 1 0 0 1\n6 8\n0 1 4\n0 2 1\n2 1 2\n1 3 5\n2 3 8\n3 4 3\n4 5 1\n2 5 20\n");
    t.load("setTraversal", traversalCmd("dijkstra", 0, 5));

    TravRec initial = readTrav(t);
    CHECK(runTraversal(t) > 0);

    int guard = 0;
    while (t.getState(progressParams())["canStepBack"].as<bool>() && guard++ < 100000) {
        t.stepBack();
    }
    CHECK(readTrav(t) == initial);

    // 距離も初期状態に戻っている
    std::vector<float> d = valToFloats(t.getState(progressParams())["distances"]);
    CHECK_EQ(d[0], 0.0f);
    for (size_t i = 1; i < d.size(); i++) CHECK(!std::isfinite(d[i]));
}

static void testDijkstraReportsNegativeEdges() {
    beginTest("負の重みが混ざっていることを知らせる");

    {
        TraversalVisualizer t;
        t.load("horizontal", "custom 1 0 0 1\n3 2\n0 1 5\n1 2 3\n");
        CHECK(!t.getState(progressParams())["hasNegativeEdge"].as<bool>());
    }
    {
        TraversalVisualizer t;
        t.load("horizontal", "custom 1 0 0 1\n3 2\n0 1 5\n1 2 -3\n");
        CHECK(t.getState(progressParams())["hasNegativeEdge"].as<bool>());
        // 前提を外れていても止まること (無限ループしない)
        t.load("setTraversal", traversalCmd("dijkstra", 0, -1));
        CHECK(runTraversal(t) > 0);
        CHECK(t.getState(progressParams())["finished"].as<bool>());
    }
}

// ==========================================
// 頂点の重み
// ==========================================

static void testNodeWeightsFromText() {
    beginTest("頂点の重みをテキストから読む");

    GraphVisualizer g;
    g.load("horizontal", "custom 1 0 1 1\n4 2\n5 10 15 20\n0 1 3\n1 2 4\n");

    val s = g.getState(progressParams());
    val nodes = s["nodes"];
    CHECK(s["hasNodeWeights"].as<bool>());
    // nodeData = [x, y, weight, colorId] * V
    CHECK_EQ(nodes[2].as<float>(), 5.0f);
    CHECK_EQ(nodes[6].as<float>(), 10.0f);
    CHECK_EQ(nodes[10].as<float>(), 15.0f);
    CHECK_EQ(nodes[14].as<float>(), 20.0f);
    CHECK_EQ(s["edgeCount"].as<int>(), 2);
}

static void testNodeWeightsOmittedIsZero() {
    beginTest("頂点の重みを使わない指定なら 0 のまま");

    GraphVisualizer g;
    g.load("horizontal", "custom 1 0 0 1\n3 2\n0 1\n1 2\n");

    val s = g.getState(progressParams());
    CHECK(!s["hasNodeWeights"].as<bool>());
    val nodes = s["nodes"];
    for (int i = 0; i < 3; i++) CHECK_EQ(nodes[i * 4 + 2].as<float>(), 0.0f);
}

static void testNodeWeightsRoundTripThroughText() {
    beginTest("頂点の重みがテキスト表現に往復する");

    GraphVisualizer g;
    g.load("horizontal", "custom 1 0 1 1\n3 1\n7 8 9\n0 1 2\n");

    val params = val::object();
    params.set("withText", true);
    std::string text = g.getState(params)["graphText"].as<std::string>();

    // "3 1\n7 8 9\n0 1 2\n" の形
    std::istringstream iss(text);
    int v, e;
    iss >> v >> e;
    CHECK_EQ(v, 3);
    CHECK_EQ(e, 1);
    float w0, w1, w2;
    iss >> w0 >> w1 >> w2;
    CHECK_EQ(w0, 7.0f);
    CHECK_EQ(w1, 8.0f);
    CHECK_EQ(w2, 9.0f);
}

static void testDijkstraDoesNotDestroyNodeWeights() {
    beginTest("ダイクストラ後もテキストには元の頂点の重みが残る");

    TraversalVisualizer t;
    t.load("horizontal", "custom 1 0 1 1\n3 2\n11 22 33\n0 1 4\n1 2 4\n");
    t.load("setTraversal", traversalCmd("dijkstra", 0, -1));
    t.runToEnd();

    // 画面表示は暫定距離に置き換わっている
    val nodes = t.getState(progressParams())["nodes"];
    CHECK_EQ(nodes[2].as<float>(), 0.0f);   // 始点の距離
    CHECK_EQ(nodes[6].as<float>(), 4.0f);
    CHECK_EQ(nodes[10].as<float>(), 8.0f);

    // テキストには入力した重みが残る
    val params = val::object();
    params.set("withText", true);
    std::istringstream iss(t.getState(params)["graphText"].as<std::string>());
    int v, e; float w0, w1, w2;
    iss >> v >> e >> w0 >> w1 >> w2;
    CHECK_EQ(w0, 11.0f);
    CHECK_EQ(w1, 22.0f);
    CHECK_EQ(w2, 33.0f);
}


// ==========================================
// 連結なグラフの生成
// ==========================================

// 頂点 0 からの到達可能集合 (向きを尊重する)
static std::vector<char> reachableFromZero(const ParsedGraph& pg, bool directed) {
    std::vector<std::vector<int>> adj(pg.v);
    for (auto& e : pg.edges) {
        adj[e.first].push_back(e.second);
        if (!directed && e.first != e.second) adj[e.second].push_back(e.first);
    }
    std::vector<char> seen(pg.v, 0);
    if (pg.v == 0) return seen;
    std::vector<int> stack{0};
    seen[0] = 1;
    while (!stack.empty()) {
        int u = stack.back(); stack.pop_back();
        for (int w : adj[u]) if (!seen[w]) { seen[w] = 1; stack.push_back(w); }
    }
    return seen;
}

static bool allReachable(const ParsedGraph& pg, bool directed) {
    std::vector<char> seen = reachableFromZero(pg, directed);
    for (int i = 0; i < pg.v; i++) if (!seen[i]) return false;
    return true;
}

static void testConnectedOptionReachesEveryVertex() {
    beginTest("連結指定なら頂点 0 から全頂点へ届く");

    // random V E skip selfLoop sameEdge dir connected
    struct Case { const char* cmd; bool directed; };
    const Case cases[] = {
        {"random 12 15 1 0 0 0 1", false},  // 無向
        {"random 12 15 1 0 0 1 1", true},   // 有向
        {"random 20 25 1 1 1 0 1", false},  // 自己ループ・多重辺あり
        {"random 20 25 1 1 1 1 1", true},
        {"random 30 40 1 0 0 1 1", true},
        {"random 2 1 1 0 0 0 1",  false},   // 最小の連結
    };

    for (const auto& c : cases) {
        for (int trial = 0; trial < 20; trial++) {
            GraphVisualizer g;
            g.load("horizontal", c.cmd);
            ParsedGraph pg = readGraph(g);
            g_checks++;
            if (!allReachable(pg, c.directed)) {
                reportFailure(std::string("届かない頂点がある: ") + c.cmd);
                break;
            }
        }
    }
}

static void testWithoutConnectedOptionItCanBeDisconnected() {
    beginTest("連結指定が無いと非連結になりうる");

    // 辺が少なければ必ずどこかで途切れるはず。何回か試して1回でも出れば良い。
    bool sawDisconnected = false;
    for (int trial = 0; trial < 60 && !sawDisconnected; trial++) {
        GraphVisualizer g;
        g.load("horizontal", "random 20 5 1 0 0 0 0");
        if (!allReachable(readGraph(g), false)) sawDisconnected = true;
    }
    CHECK(sawDisconnected);
}

static void testConnectedRaisesEdgeCountToSpanningTree() {
    beginTest("辺数が足りなければ全域木の分まで引き上げる");

    GraphVisualizer g;
    g.load("horizontal", "random 10 3 1 0 0 0 1"); // 10頂点なのに 3 辺の指定
    ParsedGraph pg = readGraph(g);

    CHECK_EQ(pg.v, 10);
    CHECK_EQ((int)pg.edges.size(), 9); // V-1
    CHECK(allReachable(pg, false));
}

static void testConnectedKeepsRequestedEdgeCount() {
    beginTest("辺数が足りていれば指定どおりの本数になる");

    for (int trial = 0; trial < 10; trial++) {
        GraphVisualizer g;
        g.load("horizontal", "random 8 14 1 0 0 0 1");
        ParsedGraph pg = readGraph(g);
        CHECK_EQ((int)pg.edges.size(), 14);
    }
}

static void testConnectedWithoutMultiEdgeHasNoDuplicates() {
    beginTest("連結指定と多重辺禁止を併用しても辺が重複しない");

    for (int trial = 0; trial < 20; trial++) {
        // 無向
        {
            GraphVisualizer g;
            g.load("horizontal", "random 10 20 1 0 0 0 1");
            std::set<std::pair<int, int>> seen;
            for (auto& e : readGraph(g).edges) {
                auto key = std::make_pair(std::min(e.first, e.second), std::max(e.first, e.second));
                if (!seen.insert(key).second) {
                    g_checks++;
                    reportFailure("無向で重複 " + std::to_string(key.first) + "-" + std::to_string(key.second));
                    return;
                }
            }
        }
        // 有向
        {
            GraphVisualizer g;
            g.load("horizontal", "random 10 25 1 0 0 1 1");
            std::set<std::pair<int, int>> seen;
            for (auto& e : readGraph(g).edges) {
                if (!seen.insert(e).second) {
                    g_checks++;
                    reportFailure("有向で重複 " + std::to_string(e.first) + "->" + std::to_string(e.second));
                    return;
                }
            }
        }
    }
    CHECK(true);
}

static void testConnectedWithTinyGraphs() {
    beginTest("頂点が 0 個 / 1 個でも壊れない");

    {
        GraphVisualizer g;
        g.load("horizontal", "random 0 5 1 0 0 0 1");
        CHECK_EQ(readGraph(g).v, 0);
        CHECK(g.prepare());
    }
    {
        GraphVisualizer g;
        g.load("horizontal", "random 1 5 1 0 0 0 1");
        ParsedGraph pg = readGraph(g);
        CHECK_EQ(pg.v, 1);
        CHECK_EQ((int)pg.edges.size(), 0); // 全域木の辺は不要
        CHECK(g.prepare());
    }
}

static void testConnectedGraphIsFullyTraversed() {
    beginTest("連結指定で生成したグラフは探索が全頂点を訪問する");

    for (const char* mode : {"bfs", "dfs", "dijkstra"}) {
        for (int trial = 0; trial < 10; trial++) {
            TraversalVisualizer t;
            t.load("horizontal", "random 15 20 1 0 0 1 1"); // 有向 + 連結
            t.load("setTraversal", traversalCmd(mode, 0, -1));
            runTraversal(t);

            int visited = t.getState(progressParams())["visitOrder"]["length"].as<int>();
            g_checks++;
            if (visited != 15) {
                reportFailure(std::string(mode) + " が " + std::to_string(visited) +
                              " 頂点しか訪問していない");
                break;
            }
        }
    }
}


// ==========================================
// 円形配置の並び順
// ==========================================

// 実際の座標から、円周上の並び順を復元する
static std::vector<int> ringOrderFromPositions(const ParsedGraph& pg) {
    float cx = 0, cy = 0;
    for (int i = 0; i < pg.v; i++) { cx += pg.xs[i]; cy += pg.ys[i]; }
    cx /= pg.v; cy /= pg.v;

    std::vector<std::pair<float, int>> byAngle;
    for (int i = 0; i < pg.v; i++) {
        byAngle.push_back({std::atan2(pg.ys[i] - cy, pg.xs[i] - cx), i});
    }
    std::sort(byAngle.begin(), byAngle.end());

    std::vector<int> order;
    for (auto& a : byAngle) order.push_back(a.second);
    return order;
}

// 中心からの距離がほぼ一定なら円形配置になっている
static bool looksCircular(const ParsedGraph& pg) {
    if (pg.v < 3) return false;
    float cx = 0, cy = 0;
    for (int i = 0; i < pg.v; i++) { cx += pg.xs[i]; cy += pg.ys[i]; }
    cx /= pg.v; cy /= pg.v;

    float minR = 1e30f, maxR = 0;
    for (int i = 0; i < pg.v; i++) {
        float dx = pg.xs[i] - cx, dy = pg.ys[i] - cy;
        float r = std::sqrt(dx * dx + dy * dy);
        minR = std::min(minR, r);
        maxR = std::max(maxR, r);
    }
    return maxR > 0 && (maxR - minR) / maxR < 0.05f;
}

// 辺の並びから custom コマンドを組み立てる
static std::string customCommand(int v, const std::vector<std::pair<int, int>>& edges) {
    std::ostringstream oss;
    oss << "custom 1 0 0 0\n" << v << " " << edges.size() << "\n";
    for (const auto& e : edges) oss << e.first << " " << e.second << "\n";
    return oss.str();
}

static bool laidOutAsCircle(int v, const std::vector<std::pair<int, int>>& edges) {
    GraphVisualizer g;
    g.load("horizontal", customCommand(v, edges));
    g.prepare();
    return looksCircular(readGraph(g));
}

static std::vector<std::pair<int, int>> starEdges(int n) {
    std::vector<std::pair<int, int>> e;
    for (int i = 1; i < n; i++) e.push_back({0, i});
    return e;
}

static std::vector<std::pair<int, int>> binaryTreeEdges(int n) {
    std::vector<std::pair<int, int>> e;
    for (int i = 1; i < n; i++) e.push_back({(i - 1) / 2, i});
    return e;
}

static std::vector<std::pair<int, int>> gridEdges(int w, int h) {
    std::vector<std::pair<int, int>> e;
    auto id = [&](int r, int c) { return r * w + c; };
    for (int r = 0; r < h; r++) {
        for (int c = 0; c < w; c++) {
            if (c + 1 < w) e.push_back({id(r, c), id(r, c + 1)});
            if (r + 1 < h) e.push_back({id(r, c), id(r + 1, c)});
        }
    }
    return e;
}

static std::vector<std::pair<int, int>> wheelEdges(int n) {
    std::vector<std::pair<int, int>> e;
    for (int i = 1; i < n; i++) e.push_back({0, i});
    for (int i = 1; i < n; i++) e.push_back({i, (i % (n - 1)) + 1});
    return e;
}

static std::vector<std::pair<int, int>> completeEdges(int n) {
    std::vector<std::pair<int, int>> e;
    for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) e.push_back({i, j});
    return e;
}

static void testSparseStructuresKeepForceLayout() {
    beginTest("力学モデルがきれいに描ける形は円形にしない");

    // どれも力学モデルが構造を見せられる形。円形にすると読めなくなる。
    // 特に星は、円周に並べるとハブが縁に来て弦が全部円を横切る。
    CHECK(!laidOutAsCircle(20, starEdges(20)));       // 平均次数 1.9
    CHECK(!laidOutAsCircle(31, binaryTreeEdges(31))); // 1.94
    CHECK(!laidOutAsCircle(25, gridEdges(5, 5)));     // 3.2
    CHECK(!laidOutAsCircle(36, gridEdges(6, 6)));     // 3.33
    CHECK(!laidOutAsCircle(20, wheelEdges(20)));      // 3.8
}

static void testDenseStructuresUseCircularLayout() {
    beginTest("どう置いても辺が交わる密度なら円形にする");

    CHECK(laidOutAsCircle(8, completeEdges(8)));   // 平均次数 7
    CHECK(laidOutAsCircle(12, completeEdges(12))); // 11
}

static void testCircularOnlyForNearCompleteGraphs() {
    beginTest("円形にするのは完全に近いときだけ");

    // 密度 D = 2E / V(V-1)。完全グラフなら 1。
    // 平均次数で切っていたときは、次数8 (密度 0.35) でも円形になっていた。
    auto ring = [](int n, int span) {
        std::vector<std::pair<int, int>> e;
        for (int i = 0; i < n; i++)
            for (int k = 1; k <= span; k++) e.push_back({i, (i + k) % n});
        return e;
    };
    CHECK(!laidOutAsCircle(24, ring(24, 4)));

    // 完全に近ければ、頂点数によらず円形にする
    for (int n : {12, 20}) {
        std::vector<std::pair<int, int>> nearComplete;
        int target = (int)(0.85f * n * (n - 1) / 2);
        for (int i = 0; i < n && (int)nearComplete.size() < target; i++)
            for (int j = i + 1; j < n && (int)nearComplete.size() < target; j++)
                nearComplete.push_back({i, j});
        CHECK(laidOutAsCircle(n, nearComplete));
    }
}

static void testCircularOrderPlacesEveryVertexOnce() {
    beginTest("円周の並び順に漏れも重複もない");

    const int V = 14;
    GraphVisualizer g;
    g.load("horizontal", customCommand(V, completeEdges(V)));
    g.prepare();

    ParsedGraph pg = readGraph(g);
    std::vector<int> order = ringOrderFromPositions(pg);
    std::set<int> unique(order.begin(), order.end());
    CHECK_EQ((int)order.size(), V);
    CHECK_EQ((int)unique.size(), V);

    // 同じ場所に2つ置かれていないか。並び順に重複があると、
    // 2頂点が円周上の同じ枠を取り合って重なる。
    float worst = 1e30f;
    for (int i = 0; i < pg.v; i++) {
        for (int j = i + 1; j < pg.v; j++) {
            float dx = pg.xs[i] - pg.xs[j], dy = pg.ys[i] - pg.ys[j];
            worst = std::min(worst, std::sqrt(dx * dx + dy * dy));
        }
    }
    CHECK(worst > 1.0f);
}

static void testCircularOrderHandlesEdgeCases() {
    beginTest("円形配置になる小さなグラフでも壊れない");

    // 完全グラフ。どう並べても交差は減らせないが、落ちないこと
    const char* cases[] = {
        "complete 3 1 0",
        "complete 5 1 0",
        "complete 12 1 0",
        "custom 1 0 0\n3 3\n0 1\n1 2\n2 0\n",   // 三角形
    };
    for (const char* cmd : cases) {
        GraphVisualizer g;
        g.load("horizontal", cmd);
        CHECK(g.prepare());

        ParsedGraph pg = readGraph(g);
        bool finite = true;
        for (int i = 0; i < pg.v; i++) {
            if (!std::isfinite(pg.xs[i]) || !std::isfinite(pg.ys[i])) finite = false;
        }
        g_checks++;
        if (!finite) reportFailure(std::string("座標が有限でない: ") + cmd);
    }
}

// ==========================================
// 重み付き / 重み無しの区別
// ==========================================

static std::string graphTextOf(GraphVisualizer& g) {
    val params = val::object();
    params.set("withText", true);
    return g.getState(params)["graphText"].as<std::string>();
}

// 辺の行の列数を数える (1行目の "V E" は除く)
static std::vector<int> edgeLineColumns(const std::string& text) {
    std::istringstream iss(text);
    std::string line;
    std::getline(iss, line); // "V E"

    std::vector<int> columns;
    while (std::getline(iss, line)) {
        if (line.empty()) continue;
        std::istringstream ls(line);
        int count = 0;
        float x;
        while (ls >> x) count++;
        columns.push_back(count);
    }
    return columns;
}

static void testUnweightedGraphHasNoWeightColumn() {
    beginTest("重み無しならテキストは2列で、書き戻しても2列のまま");

    GraphVisualizer g;
    g.load("horizontal", "random 8 12 1 0 0 0 1 0"); // 末尾 0 = 重み無し
    CHECK(!g.getState(val::object())["weighted"].as<bool>());

    std::string text = graphTextOf(g);
    for (int c : edgeLineColumns(text)) CHECK_EQ(c, 2);

    // 書き戻しても2列のまま。ここが崩れると「重み無しにしたのに重みが付いて返る」
    std::ostringstream cmd;
    cmd << "custom 1 0 0 0\n" << text;
    GraphVisualizer again;
    again.load("horizontal", cmd.str());
    for (int c : edgeLineColumns(graphTextOf(again))) CHECK_EQ(c, 2);

    // 重み付きなら3列
    GraphVisualizer w;
    w.load("horizontal", "random 8 12 1 0 0 0 1 1");
    CHECK(w.getState(val::object())["weighted"].as<bool>());
    for (int c : edgeLineColumns(graphTextOf(w))) CHECK_EQ(c, 3);
}

static void testCustomHeaderDoesNotEatTheBody() {
    beginTest("custom の引数を省略しても本文を食わない");

    // ヘッダを行またぎで読むと、省略した引数の代わりに本文の数値を吸い込んで
    // グラフが丸ごと別物になる。1行目だけから読むこと。
    GraphVisualizer g;
    g.load("horizontal", "custom 1\n4 3\n0 1\n1 2\n2 3\n"); // dir 以降を省略

    ParsedGraph pg = readGraph(g);
    CHECK_EQ(pg.v, 4);
    CHECK_EQ((int)pg.edges.size(), 3);
}

static void testNodeWeightLineDoesNotEatAnEdge() {
    beginTest("頂点の重み行が無いテキストでも辺が消えない");

    // 「頂点の重みを入力する」を指定しているのに重み行が無い。
    // 無条件に1行消費すると、最初の辺が食われて辺が1本消える。
    GraphVisualizer g;
    g.load("horizontal", "custom 1 0 1 0\n4 3\n0 1\n1 2\n2 3\n");

    ParsedGraph pg = readGraph(g);
    CHECK_EQ(pg.v, 4);
    CHECK_EQ((int)pg.edges.size(), 3);
    if (pg.edges.size() == 3) {
        CHECK(pg.edges[0] == std::make_pair(0, 1));
        CHECK(pg.edges[1] == std::make_pair(1, 2));
        CHECK(pg.edges[2] == std::make_pair(2, 3));
    }

    // 重み行があるときは今までどおり読める (行数の判定で取り違えないこと)
    GraphVisualizer h;
    h.load("horizontal", "custom 1 0 1 0\n4 3\n5 6 7 8\n0 1\n1 2\n2 3\n");
    ParsedGraph ph = readGraph(h);
    CHECK_EQ((int)ph.edges.size(), 3);
    val nodes = h.getState(val::object())["nodes"];
    CHECK_EQ(nodes[2].as<float>(), 5.0f);
}

static void testDijkstraOnUnweightedCountsEdges() {
    beginTest("重み無しのダイクストラの距離は辺の本数と一致する");

    // 0-1-2-3-4 の道。重み無しなら距離はそのままホップ数になる。
    TraversalVisualizer t;
    t.load("horizontal", "custom 1 0 0 0\n5 4\n0 1\n1 2\n2 3\n3 4\n");
    t.load("setTraversal", traversalCmd("dijkstra", 0, -1));
    runTraversal(t);

    val s = t.getState(progressParams());
    std::vector<float> d = valToFloats(s["distances"]);
    CHECK_EQ((int)d.size(), 5);
    for (int i = 0; i < (int)d.size(); i++) CHECK_EQ(d[i], (float)i);
}


// ==========================================
// DFA (決定性有限オートマトン)
// ==========================================

struct DfaEdge { int from, to; char sym; };

static std::vector<DfaEdge> readDfaEdges(AutomatonVisualizer& a, int* vOut = nullptr) {
    val params = val::object();
    params.set("withText", true);
    std::string text = a.getState(params)["graphText"].as<std::string>();

    std::istringstream iss(text);
    int v = 0, e = 0;
    iss >> v >> e;
    if (vOut) *vOut = v;

    std::vector<DfaEdge> out;
    int from, to; char sym;
    while ((int)out.size() < e && (iss >> from >> to >> sym)) out.push_back({from, to, sym});
    return out;
}

// 「a が偶数個なら受理」の DFA。状態 0 が偶数、状態 1 が奇数。
static const char* EVEN_A_BODY =
    "2 4\n0 1 a\n0 0 b\n1 0 a\n1 1 b\n";

static void loadDfa(AutomatonVisualizer& a, const std::string& body,
                    const std::string& start, const std::string& accepting) {
    a.load("horizontal", "custom 1 1 0 0\n" + body);
    a.load("setStartNode", start);
    a.load("setAccepting", accepting);
}

static bool acceptsDfa(AutomatonVisualizer& a, const std::string& input) {
    a.load("setInput", input);
    a.runToEnd();
    return a.getState(val::object())["accepted"].as<bool>();
}

static void testDfaAcceptsAndRejects() {
    beginTest("既知の DFA が受理すべき文字列だけを受理する");

    AutomatonVisualizer a;
    loadDfa(a, EVEN_A_BODY, "0", "0");

    // a が偶数個 (0 個も偶数)
    CHECK(acceptsDfa(a, ""));
    CHECK(acceptsDfa(a, "b"));
    CHECK(acceptsDfa(a, "aa"));
    CHECK(acceptsDfa(a, "aba"));
    CHECK(acceptsDfa(a, "bbaabb"));

    // a が奇数個
    CHECK(!acceptsDfa(a, "a"));
    CHECK(!acceptsDfa(a, "ab"));
    CHECK(!acceptsDfa(a, "aaa"));
    CHECK(!acceptsDfa(a, "bab"));
}

static void testDfaStepMatchesRunToEnd() {
    beginTest("step を繰り返した結果と runToEnd の結果が一致する");

    const char* inputs[] = {"", "a", "abab", "bbaabb", "aaaaa"};
    for (const char* in : inputs) {
        AutomatonVisualizer stepwise;
        loadDfa(stepwise, EVEN_A_BODY, "0", "0");
        stepwise.load("setInput", in);
        while (stepwise.step()) {}

        AutomatonVisualizer atOnce;
        loadDfa(atOnce, EVEN_A_BODY, "0", "0");
        atOnce.load("setInput", in);
        atOnce.runToEnd();

        val s = stepwise.getState(val::object());
        val o = atOnce.getState(val::object());
        CHECK_EQ(s["accepted"].as<bool>(), o["accepted"].as<bool>());
        CHECK_EQ(s["currentState"].as<int>(), o["currentState"].as<int>());
        CHECK_EQ(s["inputPos"].as<int>(), o["inputPos"].as<int>());
        CHECK_EQ(s["finished"].as<bool>(), o["finished"].as<bool>());
    }
}

static void testDfaStepBackReturnsToPreviousState() {
    beginTest("stepBack で1手前の状態に戻る");

    AutomatonVisualizer a;
    loadDfa(a, EVEN_A_BODY, "0", "0");
    a.load("setInput", "aba");

    // 1手進めるたびに (現在状態, 消費位置) を控えておく
    std::vector<std::pair<int, int>> seen;
    val s = a.getState(val::object());
    seen.push_back({s["currentState"].as<int>(), s["inputPos"].as<int>()});
    CHECK(!s["canStepBack"].as<bool>());

    while (a.step()) {
        val cur = a.getState(val::object());
        seen.push_back({cur["currentState"].as<int>(), cur["inputPos"].as<int>()});
    }

    // 「読み切って判定する」のも1手なので、最初の stepBack は判定の取り消しになる。
    // 受理 / 拒否の表示から1手戻れる方が、見ていて自然。
    a.stepBack();
    val undone = a.getState(val::object());
    CHECK(!undone["finished"].as<bool>());
    CHECK_EQ(undone["currentState"].as<int>(), seen.back().first);
    CHECK_EQ(undone["inputPos"].as<int>(), seen.back().second);

    // そこからは、控えた並びをそのまま逆順に辿り直す
    for (int i = (int)seen.size() - 1; i >= 1; i--) {
        a.stepBack();
        val cur = a.getState(val::object());
        CHECK_EQ(cur["currentState"].as<int>(), seen[i - 1].first);
        CHECK_EQ(cur["inputPos"].as<int>(), seen[i - 1].second);
    }
    CHECK(!a.getState(val::object())["canStepBack"].as<bool>());
}

static void testDfaStopsWhenTransitionIsMissing() {
    beginTest("遷移が無いところで stuck になって止まる");

    // 状態 1 から a の遷移が無い
    AutomatonVisualizer a;
    loadDfa(a, "2 3\n0 1 a\n0 0 b\n1 1 b\n", "0", "1");

    a.load("setInput", "aa");
    a.runToEnd();
    val s = a.getState(val::object());
    CHECK(s["stuck"].as<bool>());
    CHECK(s["finished"].as<bool>());
    CHECK(!s["accepted"].as<bool>());
    CHECK_EQ(s["inputPos"].as<int>(), 1); // a を1文字消費したところで止まる

    // アルファベットに無い記号でも同じ
    a.load("setInput", "c");
    a.runToEnd();
    CHECK(a.getState(val::object())["stuck"].as<bool>());

    // 遷移がある範囲なら止まらない
    a.load("setInput", "abb");
    a.runToEnd();
    val ok = a.getState(val::object());
    CHECK(!ok["stuck"].as<bool>());
    CHECK(ok["accepted"].as<bool>());
}

static void testDfaDetectsNondeterminism() {
    beginTest("同じ状態・同じ記号の遷移が2本あると非決定性を知らせる");

    AutomatonVisualizer nd;
    loadDfa(nd, "2 3\n0 1 a\n0 0 a\n1 1 b\n", "0", "1");
    CHECK(nd.getState(val::object())["hasNondeterminism"].as<bool>());

    AutomatonVisualizer d;
    loadDfa(d, EVEN_A_BODY, "0", "0");
    CHECK(!d.getState(val::object())["hasNondeterminism"].as<bool>());
}

static void testDfaTextRoundTrip() {
    beginTest("遷移規則のテキストが記号ごと書き戻せる");

    AutomatonVisualizer a;
    loadDfa(a, EVEN_A_BODY, "0", "0");

    int v = 0;
    std::vector<DfaEdge> edges = readDfaEdges(a, &v);
    CHECK_EQ(v, 2);
    CHECK_EQ((int)edges.size(), 4);
    if (edges.size() == 4) {
        CHECK_EQ(edges[0].sym, 'a');
        CHECK_EQ(edges[1].sym, 'b');
        CHECK_EQ(edges[0].to, 1);
        CHECK_EQ(edges[1].to, 0);
    }

    // 書き戻したテキストをもう一度読ませても同じ言語を受理する
    val params = val::object();
    params.set("withText", true);
    std::string text = a.getState(params)["graphText"].as<std::string>();

    AutomatonVisualizer again;
    loadDfa(again, text, "0", "0");
    CHECK(acceptsDfa(again, "abab"));  // a が2個
    CHECK(!acceptsDfa(again, "ab"));   // a が1個
}

static void testGeneratedDfaIsDeterministicAndPartial() {
    beginTest("ランダム生成した DFA は決定性で、遷移に空きがある");

    // "aab" は重複した指定。記号としては ab の2つにまとまる。
    // まとまっていないと、同じ状態から a の遷移が2本出て決定性が崩れる。
    const char* alphabets[] = { "abc", "aab" };
    for (int trial = 0; trial < 20; trial++) {
        AutomatonVisualizer a;
        a.load("genRandom", std::string("8 ") + alphabets[trial % 2]);

        int v = 0;
        std::vector<DfaEdge> edges = readDfaEdges(a, &v);
        CHECK_EQ(v, 8);

        // (状態, 記号) の組は高々1回。決定性は構成から保証される
        std::set<std::pair<int, char>> seen;
        for (const DfaEdge& e : edges) {
            CHECK(seen.insert({e.from, e.sym}).second);
            CHECK(e.to >= 0 && e.to < v);
        }

        // 完全ではない。状態数 x 記号数だけ辺を張ると図がすぐ絡まるうえ、
        // 「遷移が無くて拒否される」様子が一度も見られなくなる
        CHECK((int)edges.size() < 8 * 3);

        // 初期状態からすべての状態へ届く。届かない状態は入力をどう与えても
        // 光らないので、置いても読めない
        std::vector<std::vector<int>> next(v);
        for (const DfaEdge& e : edges) next[e.from].push_back(e.to);
        std::vector<char> visited(v, 0);
        std::vector<int> stack{0};
        visited[0] = 1;
        while (!stack.empty()) {
            int u = stack.back(); stack.pop_back();
            for (int w : next[u]) if (!visited[w]) { visited[w] = 1; stack.push_back(w); }
        }
        CHECK_EQ((int)std::count(visited.begin(), visited.end(), (char)1), v);
    }
}

static void testUndefinedTransitionIsARejection() {
    beginTest("遷移が無い記号を読んだら、その時点で拒否になる");

    // 状態 1 から a の遷移が無い。1 は受理状態だが、a を読んだ時点で拒否になる。
    AutomatonVisualizer a;
    loadDfa(a, "2 3\n0 1 a\n0 0 b\n1 1 b\n", "0", "1");

    a.load("setInput", "aa");
    a.runToEnd();
    val s = a.getState(val::object());
    CHECK(s["stuck"].as<bool>());
    CHECK(s["finished"].as<bool>());
    CHECK_EQ(s["currentState"].as<int>(), 1);
    CHECK(!s["accepted"].as<bool>());
}

static GraphData makeTree(int n, const std::vector<std::pair<int, int>>& edges) {
    GraphData g(n, (int)edges.size());
    for (int i = 0; i < n; i++) g.setNode(i, 0.0f, 0.0f, (float)i, 0);
    for (const auto& e : edges) g.addEdge((float)e.first, (float)e.second, 0.0f, 0);
    return g;
}

static void placeTree(GraphData& g, TreeLayout& layout) {
    std::vector<std::vector<int>> adj(g.nodeCount());
    layout.init(&g, adj);
    layout.finish(&g);
}

static float nodeX(const GraphData& g, int i) { return g.nodeData[i * GraphData::NODE_STRIDE]; }
static float nodeY(const GraphData& g, int i) { return g.nodeData[i * GraphData::NODE_STRIDE + 1]; }

static void testTreeDepthBecomesY() {
    beginTest("深さがそのまま y になる");

    //   0
    //  / \
    // 1   2
    //     |
    //     3
    GraphData g = makeTree(4, {{0, 1}, {0, 2}, {2, 3}});
    TreeLayout layout;
    placeTree(g, layout);

    CHECK_EQ(nodeY(g, 0), 0.0f);
    CHECK_EQ(nodeY(g, 1), TreeLayout::LEVEL_GAP);
    CHECK_EQ(nodeY(g, 2), TreeLayout::LEVEL_GAP);
    CHECK_EQ(nodeY(g, 3), TreeLayout::LEVEL_GAP * 2.0f);
}

static void testTreeParentIsCenteredOverChildren() {
    beginTest("親が子たちの中央に来る");

    GraphData g = makeTree(3, {{0, 1}, {0, 2}});
    TreeLayout layout;
    placeTree(g, layout);
    CHECK_NEAR(nodeX(g, 0), (nodeX(g, 1) + nodeX(g, 2)) / 2.0f, 0.01f);

    // 深い部分木を片側に持つ形でも、端の子2つの中央に来る
    //       0
    //     /   \
    //    1     2
    //   / \
    //  3   4
    GraphData h = makeTree(5, {{0, 1}, {0, 2}, {1, 3}, {1, 4}});
    TreeLayout layout2;
    placeTree(h, layout2);
    CHECK_NEAR(nodeX(h, 0), (nodeX(h, 1) + nodeX(h, 2)) / 2.0f, 0.01f);
    CHECK_NEAR(nodeX(h, 1), (nodeX(h, 3) + nodeX(h, 4)) / 2.0f, 0.01f);
}

static void testTreeNodesDoNotOverlap() {
    beginTest("同じ深さの節点が最小の間隔より近づかない");

    // 両側に部分木がぶら下がる形。輪郭を見ずに置くと、
    // 1 の右の子と 2 の左の子がぶつかる。
    //        0
    //     /     \
    //    1       2
    //   / \    / \
    //  3   4   5   6
    GraphData g = makeTree(7, {{0, 1}, {0, 2}, {1, 3}, {1, 4}, {2, 5}, {2, 6}});
    TreeLayout layout;
    placeTree(g, layout);

    // 深さごとにまとめて、隣り合う節点の間隔を見る。
    // SIBLING_GAP は縁どうしの間隔なので、既定の幅なら中心の間隔は
    // 半幅 x 2 + SIBLING_GAP になる。
    const float MIN_CENTER_GAP =
        GraphData::DEFAULT_HALF_WIDTH * 2.0f + TreeLayout::SIBLING_GAP;
    std::map<float, std::vector<float>> rows;
    for (int i = 0; i < g.nodeCount(); i++) rows[nodeY(g, i)].push_back(nodeX(g, i));
    for (auto& row : rows) {
        std::sort(row.second.begin(), row.second.end());
        for (std::size_t i = 1; i < row.second.size(); i++) {
            CHECK(row.second[i] - row.second[i - 1] >= MIN_CENTER_GAP - 0.01f);
        }
    }
}

static void testWideNodesDoNotOverlap() {
    beginTest("幅の広い節点どうしも重ならない");

    // 真ん中の子だけを広くする。幅を見ていないと、両隣にめり込む。
    //      0
    //   /  |      //  1   2   3     ← 2 だけ幅が広い
    GraphData g = makeTree(4, {{0, 1}, {0, 2}, {0, 3}});
    g.setHalfWidth(2, 90.0f);

    TreeLayout layout;
    placeTree(g, layout);

    // 縁どうしが SIBLING_GAP 以上あいているか
    for (int i = 1; i <= 3; i++) {
        for (int j = i + 1; j <= 3; j++) {
            if (nodeY(g, i) != nodeY(g, j)) continue;
            float gap = std::fabs(nodeX(g, i) - nodeX(g, j))
                      - g.halfWidthOf(i) - g.halfWidthOf(j);
            g_checks++;
            if (gap < TreeLayout::SIBLING_GAP - 0.01f) {
                reportFailure("節点 " + std::to_string(i) + " と " + std::to_string(j) +
                              " の縁が " + std::to_string(gap) + " しかあいていない");
            }
        }
    }

    // 親は端の子2つの中央のまま
    CHECK_NEAR(nodeX(g, 0), (nodeX(g, 1) + nodeX(g, 3)) / 2.0f, 0.01f);
}

static void testDefaultWidthKeepsOldLayout() {
    beginTest("幅を指定しなければ今までと同じ配置になる");

    // 幅を可変にした影響で、既存の木の見た目が変わっていないこと
    std::vector<std::pair<int, int>> edges = {{0, 1}, {0, 2}, {1, 3}, {1, 4}, {2, 5}, {2, 6}};

    GraphData plain = makeTree(7, edges);
    TreeLayout l1;
    placeTree(plain, l1);

    GraphData explicitWidth = makeTree(7, edges);
    for (int i = 0; i < 7; i++) explicitWidth.setHalfWidth(i, GraphData::DEFAULT_HALF_WIDTH);
    TreeLayout l2;
    placeTree(explicitWidth, l2);

    for (int i = 0; i < 7; i++) {
        CHECK_NEAR(nodeX(plain, i), nodeX(explicitWidth, i), 0.01f);
        CHECK_NEAR(nodeY(plain, i), nodeY(explicitWidth, i), 0.01f);
    }
}

static void testForestIsPlacedSideBySide() {
    beginTest("森は左右に分かれて重ならない");

    // 木が2つ (0-1-2 と 3-4)
    GraphData g = makeTree(5, {{0, 1}, {0, 2}, {3, 4}});
    TreeLayout layout;
    placeTree(g, layout);

    // 片方の木の右端より、もう片方の木の左端が右にある
    float leftMax = std::max({nodeX(g, 0), nodeX(g, 1), nodeX(g, 2)});
    float rightMin = std::min(nodeX(g, 3), nodeX(g, 4));
    CHECK(rightMin > leftMax);
}

static void testTreeLayoutHandlesEdgeCases() {
    beginTest("節点が0個・1個・閉路混じりでも落ちない");

    GraphData empty(0, 0);
    TreeLayout l0;
    placeTree(empty, l0);
    CHECK(l0.isStable());

    GraphData single = makeTree(1, {});
    TreeLayout l1;
    placeTree(single, l1);
    CHECK_EQ(nodeY(single, 0), 0.0f);

    // 閉路だけの入力。根が1つも無いので、無限再帰せずに置き切れること
    GraphData cyclic = makeTree(3, {{0, 1}, {1, 2}, {2, 0}});
    TreeLayout l2;
    placeTree(cyclic, l2);
    CHECK(l2.isStable());
    for (int i = 0; i < 3; i++) CHECK(std::isfinite(nodeX(cyclic, i)));
}

static void testTreeLayoutEasesToTarget() {
    beginTest("update を繰り返すと finish と同じ座標に落ち着く");

    std::vector<std::pair<int, int>> edges = {{0, 1}, {0, 2}, {1, 3}, {1, 4}};

    GraphData atOnce = makeTree(5, edges);
    TreeLayout la;
    placeTree(atOnce, la);

    GraphData eased = makeTree(5, edges);
    TreeLayout le;
    std::vector<std::vector<int>> adj(eased.nodeCount());
    le.init(&eased, adj);
    int frames = 0;
    while (!le.update(&eased) && frames < 500) frames++;

    CHECK(le.isStable());
    CHECK(frames < 500); // 収束せずに打ち切られていない
    for (int i = 0; i < 5; i++) {
        CHECK_NEAR(nodeX(eased, i), nodeX(atOnce, i), 0.01f);
        CHECK_NEAR(nodeY(eased, i), nodeY(atOnce, i), 0.01f);
    }
}


// ==========================================
// 二分探索木の構築
// ==========================================

struct ParsedTree {
    int root = -1;
    std::vector<float> values;
    std::vector<std::vector<int>> children; // 値の小さい順
};

static ParsedTree readTree(BstVisualizer& b) {
    val s = b.getState(val::object());
    ParsedTree t;
    t.root = s["startNodeIndex"].as<int>();

    val nodes = s["nodes"];
    int n = s["nodeCount"].as<int>();
    for (int i = 0; i < n; i++) {
        t.values.push_back(nodes[i * GraphData::NODE_STRIDE + 2].as<float>());
    }
    t.children.assign(n, {});

    val edges = s["edges"];
    int m = s["edgeCount"].as<int>();
    for (int i = 0; i < m; i++) {
        int from = (int)edges[i * GraphData::EDGE_STRIDE].as<float>();
        int to   = (int)edges[i * GraphData::EDGE_STRIDE + 1].as<float>();
        if (from >= 0 && from < n && to >= 0 && to < n) t.children[from].push_back(to);
    }
    for (int i = 0; i < n; i++) {
        std::sort(t.children[i].begin(), t.children[i].end(),
                  [&](int a, int c) { return t.values[a] < t.values[c]; });
    }
    return t;
}

// 中順走査。二分探索木なら昇順に並ぶ。
static void inorder(const ParsedTree& t, int u, std::vector<float>& out, int depth = 0) {
    if (u < 0 || u >= (int)t.values.size() || depth > 100) return;
    const std::vector<int>& kids = t.children[u];
    // 値の小さい子が左。子が1つのときは値の大小で左右が決まる
    for (int c : kids) if (t.values[c] < t.values[u]) inorder(t, c, out, depth + 1);
    out.push_back(t.values[u]);
    for (int c : kids) if (t.values[c] > t.values[u]) inorder(t, c, out, depth + 1);
}

static void buildBst(BstVisualizer& b, const std::string& values) {
    b.load("setValues", values);
    b.runToEnd();
}

static void testBstInorderIsSorted() {
    beginTest("挿入後の木を中順に辿ると昇順になる");

    const char* inputs[] = {
        "50 30 70 20 40 60 80",
        "1 2 3 4 5",          // 右に伸び続ける
        "5 4 3 2 1",          // 左に伸び続ける
        "42",
    };
    for (const char* in : inputs) {
        BstVisualizer b;
        buildBst(b, in);

        ParsedTree t = readTree(b);
        std::vector<float> order;
        inorder(t, t.root, order);

        // 入力の値がすべて現れ、しかも昇順
        std::vector<float> expected;
        std::istringstream iss(in);
        float v;
        while (iss >> v) expected.push_back(v);
        std::sort(expected.begin(), expected.end());

        CHECK_EQ((int)order.size(), (int)expected.size());
        CHECK(order == expected);
    }
}

static void testBstDrawsSmallerValuesOnTheLeft() {
    beginTest("小さい値が左に描かれる");

    // 挿入の順と左右の並びが食い違う形。辺の追加順のまま並べると
    // 70 が 30 の左に来てしまう。
    BstVisualizer b;
    buildBst(b, "50 70 30");

    val s = b.getState(val::object());
    CHECK_EQ(s["nodeCount"].as<int>(), 3);

    val nodes = s["nodes"];
    // 節点の値から x 座標を引く
    std::map<int, float> xOf;
    for (int i = 0; i < s["nodeCount"].as<int>(); i++) {
        int v = (int)nodes[i * GraphData::NODE_STRIDE + 2].as<float>();
        xOf[v] = nodes[i * GraphData::NODE_STRIDE].as<float>();
    }

    // レイアウトを確定させてから比べる
    for (int i = 0; i < 200; i++) b.prepare();
    val after = b.getState(val::object());
    val an = after["nodes"];
    for (int i = 0; i < after["nodeCount"].as<int>(); i++) {
        int v = (int)an[i * GraphData::NODE_STRIDE + 2].as<float>();
        xOf[v] = an[i * GraphData::NODE_STRIDE].as<float>();
    }

    CHECK(xOf[30] < xOf[50]);
    CHECK(xOf[50] < xOf[70]);
}

static void testBstIgnoresDuplicates() {
    beginTest("同じ値を2回入れても節点が増えない");

    BstVisualizer b;
    buildBst(b, "5 3 8 3 5 8");
    val s = b.getState(val::object());
    CHECK_EQ(s["nodeCount"].as<int>(), 3);
    CHECK_EQ(s["edgeCount"].as<int>(), 2);
}

static void testBstStepMatchesRunToEnd() {
    beginTest("step を繰り返した結果と runToEnd の結果が一致する");

    const char* inputs[] = {"50 30 70 20 40", "1 2 3", "9 9 9", ""};
    for (const char* in : inputs) {
        BstVisualizer stepwise;
        stepwise.load("setValues", in);
        int guard = 0;
        while (stepwise.step() && guard++ < 1000) {}

        BstVisualizer atOnce;
        buildBst(atOnce, in);

        val a = stepwise.getState(val::object());
        val o = atOnce.getState(val::object());
        CHECK_EQ(a["nodeCount"].as<int>(), o["nodeCount"].as<int>());
        CHECK_EQ(a["edgeCount"].as<int>(), o["edgeCount"].as<int>());
        CHECK_EQ(a["finished"].as<bool>(), o["finished"].as<bool>());

        std::vector<float> sa, so;
        ParsedTree ta = readTree(stepwise), to = readTree(atOnce);
        inorder(ta, ta.root, sa);
        inorder(to, to.root, so);
        CHECK(sa == so);
    }
}

static void testBstStepBackReturnsToPreviousState() {
    beginTest("stepBack で1手前の状態に戻る");

    BstVisualizer b;
    b.load("setValues", "50 30 70 20");

    // 1手ずつ進めて、そのつどの (節点数, 比較中, 挿入位置) を控える
    std::vector<std::array<int, 3>> seen;
    auto snapshot = [&]() {
        val s = b.getState(val::object());
        return std::array<int, 3>{ s["nodeCount"].as<int>(),
                                   s["cursor"].as<int>(),
                                   s["pending"].as<int>() };
    };
    seen.push_back(snapshot());
    CHECK(!b.getState(val::object())["canStepBack"].as<bool>());

    int guard = 0;
    while (b.step() && guard++ < 1000) seen.push_back(snapshot());

    // 逆順に戻ると、控えた並びをそのまま辿り直す
    for (int i = (int)seen.size() - 1; i >= 1; i--) {
        b.stepBack();
        CHECK(snapshot() == seen[i - 1]);
    }
    CHECK(!b.getState(val::object())["canStepBack"].as<bool>());
}

static void testBstHandlesEmptyInput() {
    beginTest("値が1つも無くても落ちない");

    BstVisualizer b;
    buildBst(b, "");
    val s = b.getState(val::object());
    CHECK_EQ(s["nodeCount"].as<int>(), 0);
    CHECK(s["finished"].as<bool>());
    CHECK(!s["canStepBack"].as<bool>());

    b.stepBack(); // 戻せないときに何も壊さない
    CHECK_EQ(b.getState(val::object())["nodeCount"].as<int>(), 0);
}

static void testGeneratedValuesHaveNoDuplicates() {
    beginTest("ランダム生成した値に重複が無い");

    BstVisualizer b;
    b.load("genRandom", "20");
    b.runToEnd();

    val s = b.getState(val::object());
    val vals = s["values"];
    int count = vals["length"].as<int>();
    CHECK_EQ(count, 20);

    std::set<int> unique;
    for (int i = 0; i < count; i++) unique.insert(vals[i].as<int>());
    CHECK_EQ((int)unique.size(), 20);

    // 重複が無いので、節点の数は値の数と一致する
    CHECK_EQ(s["nodeCount"].as<int>(), 20);
}


// ==========================================
// ヒープの構築
// ==========================================

struct ParsedHeap {
    int n = 0;
    std::vector<float> values;                 // 節点の添字ごとの値
    std::vector<std::pair<int, int>> edges;    // (親, 子)
    std::vector<float> xs, ys;
};

static ParsedHeap readHeap(HeapVisualizer& h) {
    val s = h.getState(val::object());
    ParsedHeap ph;
    ph.n = s["nodeCount"].as<int>();

    val nodes = s["nodes"];
    for (int i = 0; i < ph.n; i++) {
        ph.values.push_back(nodes[i * GraphData::NODE_STRIDE + 2].as<float>());
        ph.xs.push_back(nodes[i * GraphData::NODE_STRIDE].as<float>());
        ph.ys.push_back(nodes[i * GraphData::NODE_STRIDE + 1].as<float>());
    }

    val edges = s["edges"];
    int m = s["edgeCount"].as<int>();
    for (int i = 0; i < m; i++) {
        ph.edges.push_back({ (int)edges[i * GraphData::EDGE_STRIDE].as<float>(),
                             (int)edges[i * GraphData::EDGE_STRIDE + 1].as<float>() });
    }
    return ph;
}

static ParsedHeap buildHeap(const std::string& values, bool maxHeap = true) {
    HeapVisualizer h;
    if (!maxHeap) h.load("setMaxHeap", "0");
    h.load("setValues", values);
    h.runToEnd();
    return readHeap(h);
}

static void testHeapConditionHolds() {
    beginTest("挿入し終えた木がヒープ条件を満たす");

    const char* inputs[] = { "50 30 70 20 40 60 80", "1 2 3 4 5 6 7 8 9", "9 8 7 6 5", "42" };
    for (const char* in : inputs) {
        ParsedHeap ph = buildHeap(in);
        for (int i = 1; i < ph.n; i++) {
            g_checks++;
            if (ph.values[i] > ph.values[(i - 1) / 2]) {
                reportFailure(std::string(in) + ": 節点 " + std::to_string(i) +
                              " (" + std::to_string((int)ph.values[i]) + ") が親 (" +
                              std::to_string((int)ph.values[(i - 1) / 2]) + ") より大きい");
            }
        }
        // 値の集合は入れたものと一致する
        std::vector<float> expected;
        std::istringstream iss(in);
        float v;
        while (iss >> v) expected.push_back(v);
        std::vector<float> got = ph.values;
        std::sort(expected.begin(), expected.end());
        std::sort(got.begin(), got.end());
        CHECK(got == expected);
    }
}

static void testMinHeapReversesTheOrder() {
    beginTest("最小ヒープに切り替えると親が子以下になる");

    ParsedHeap ph = buildHeap("50 30 70 20 40 60 80", false);
    CHECK_EQ(ph.n, 7);
    for (int i = 1; i < ph.n; i++) {
        g_checks++;
        if (ph.values[i] < ph.values[(i - 1) / 2]) {
            reportFailure("節点 " + std::to_string(i) + " が親より小さい");
        }
    }
    if (ph.n > 0) CHECK_EQ(ph.values[0], 20.0f); // 根は最小値
}

static void testHeapShapeIsCompleteBinaryTree() {
    beginTest("形が完全二分木になっている");

    ParsedHeap ph = buildHeap("50 30 70 20 40 60 80 10 90");
    CHECK_EQ(ph.n, 9);
    CHECK_EQ((int)ph.edges.size(), 8); // 根以外はちょうど1本の親を持つ

    // 辺は必ず ((i-1)/2, i) の形
    std::set<int> hasParent;
    for (const auto& e : ph.edges) {
        CHECK_EQ(e.first, (e.second - 1) / 2);
        CHECK(hasParent.insert(e.second).second); // 親は1つだけ
    }
    for (int i = 1; i < ph.n; i++) CHECK(hasParent.count(i) == 1);
}

static void testSwapMovesNodesInsteadOfJumping() {
    beginTest("値の入れ替えは座標も入れ替えて動きで見せる");

    // 10 を置く / 根なので止まる / 20 を置く、まで進めてから配置を落ち着かせる
    HeapVisualizer h;
    h.load("setValues", "10 20");
    for (int i = 0; i < 3; i++) h.step();
    for (int i = 0; i < 500; i++) h.prepare();

    ParsedHeap before = readHeap(h);
    CHECK_EQ(before.n, 2);
    CHECK(before.ys[0] != before.ys[1]); // 根と子で高さが違う

    h.step(); // ここで 20 が親と入れ替わる
    ParsedHeap after = readHeap(h);

    // 値は入れ替わっている
    CHECK_EQ(after.values[0], 20.0f);
    CHECK_EQ(after.values[1], 10.0f);

    // 今いる座標も入れ替わっている。ここから目標へ戻る間に
    // 「値が上がっていった」ように見える。
    CHECK_NEAR(after.ys[0], before.ys[1], 0.01f);
    CHECK_NEAR(after.ys[1], before.ys[0], 0.01f);

    // 落ち着けば元の高さに戻る (目標の座標は動かしていない)
    for (int i = 0; i < 500; i++) h.prepare();
    ParsedHeap settled = readHeap(h);
    CHECK_NEAR(settled.ys[0], before.ys[0], 0.01f);
    CHECK_NEAR(settled.ys[1], before.ys[1], 0.01f);
}

static void testHeapStepMatchesRunToEnd() {
    beginTest("step を繰り返した結果と runToEnd の結果が一致する");

    const char* inputs[] = { "50 30 70 20 40", "1 2 3", "" };
    for (const char* in : inputs) {
        HeapVisualizer stepwise;
        stepwise.load("setValues", in);
        int guard = 0;
        while (stepwise.step() && guard++ < 2000) {}

        HeapVisualizer atOnce;
        atOnce.load("setValues", in);
        atOnce.runToEnd();

        ParsedHeap a = readHeap(stepwise), b = readHeap(atOnce);
        CHECK_EQ(a.n, b.n);
        CHECK(a.values == b.values);
        CHECK(a.edges == b.edges);
    }
}

static void testHeapStepBackReturnsToPreviousState() {
    beginTest("stepBack で1手前の状態に戻る");

    HeapVisualizer h;
    h.load("setValues", "50 30 70 20");

    auto snapshot = [&]() {
        val s = h.getState(val::object());
        ParsedHeap ph = readHeap(h);
        return std::make_pair(std::make_pair(s["nodeCount"].as<int>(), s["cursor"].as<int>()),
                              ph.values);
    };

    std::vector<decltype(snapshot())> seen;
    seen.push_back(snapshot());
    CHECK(!h.getState(val::object())["canStepBack"].as<bool>());

    int guard = 0;
    while (h.step() && guard++ < 2000) seen.push_back(snapshot());

    for (int i = (int)seen.size() - 1; i >= 1; i--) {
        h.stepBack();
        CHECK(snapshot() == seen[i - 1]);
    }
    CHECK(!h.getState(val::object())["canStepBack"].as<bool>());
}

static void testHeapHandlesEmptyInput() {
    beginTest("値が1つも無くても落ちない");

    HeapVisualizer h;
    h.load("setValues", "");
    h.runToEnd();
    val s = h.getState(val::object());
    CHECK_EQ(s["nodeCount"].as<int>(), 0);
    CHECK(s["finished"].as<bool>());
    CHECK(!s["canStepBack"].as<bool>());

    h.stepBack(); // 戻せないときに何も壊さない
    CHECK_EQ(h.getState(val::object())["nodeCount"].as<int>(), 0);
}


// ==========================================
// trie (接頭辞木) の構築
// ==========================================

struct ParsedTrie {
    int n = 0;
    std::vector<std::vector<std::pair<char, int>>> children; // 文字コード順
    std::set<int> terminals;
};

static ParsedTrie readTrie(TrieVisualizer& t) {
    val s = t.getState(val::object());
    ParsedTrie pt;
    pt.n = s["nodeCount"].as<int>();
    pt.children.assign(pt.n, {});

    val edges = s["edges"];
    int m = s["edgeCount"].as<int>();
    for (int i = 0; i < m; i++) {
        int from = (int)edges[i * GraphData::EDGE_STRIDE].as<float>();
        int to   = (int)edges[i * GraphData::EDGE_STRIDE + 1].as<float>();
        char c   = (char)(int)edges[i * GraphData::EDGE_STRIDE + 2].as<float>();
        if (from >= 0 && from < pt.n) pt.children[from].push_back({c, to});
    }

    val accepting = s["acceptingStates"];
    int k = accepting["length"].as<int>();
    for (int i = 0; i < k; i++) pt.terminals.insert(accepting[i].as<int>());
    return pt;
}

// 根から単語をたどれるか。たどり着けたら終端かどうかを返す
static int walk(const ParsedTrie& pt, const std::string& word) {
    int cur = 0;
    for (char c : word) {
        int next = -1;
        for (const auto& e : pt.children[cur]) if (e.first == c) next = e.second;
        if (next < 0) return -1;
        cur = next;
    }
    return cur;
}

static ParsedTrie buildTrie(const std::string& words) {
    TrieVisualizer t;
    t.load("setWords", words);
    t.runToEnd();
    return readTrie(t);
}

static void testTrieHoldsExactlyTheInsertedWords() {
    beginTest("入れた単語だけが終端として辿れる");

    ParsedTrie pt = buildTrie("to tea ten ted i in inn");

    // 入れた単語はすべて終端に届く
    for (const char* w : {"to", "tea", "ten", "ted", "i", "in", "inn"}) {
        int node = walk(pt, w);
        g_checks++;
        if (node < 0 || pt.terminals.count(node) == 0) {
            reportFailure(std::string(w) + " が終端として辿れない");
        }
    }

    // 接頭辞だけの並びは終端ではない
    for (const char* w : {"t", "te", "tea?"}) {
        int node = walk(pt, w);
        CHECK(node < 0 || pt.terminals.count(node) == 0);
    }
    // 入れていない単語は辿れない
    CHECK(walk(pt, "top") < 0);
    CHECK(walk(pt, "z") < 0);
}

static void testTrieSharesCommonPrefixes() {
    beginTest("共通の接頭辞は1本にまとまる");

    // to / tea / ten / ted は t を共有し、tea / ten / ted は te まで共有する。
    // 節点は 根 + t,o + e,a,n,d = 7 個で足りる。
    ParsedTrie pt = buildTrie("to tea ten ted");
    CHECK_EQ(pt.n, 7);

    int t = walk(pt, "t");
    CHECK(t > 0);
    CHECK_EQ(walk(pt, "te"), walk(pt, "te")); // 同じ節点に着く
    CHECK_EQ((int)pt.children[walk(pt, "te")].size(), 3); // a / n / d

    // 同じ単語を2回入れても節点は増えない
    ParsedTrie twice = buildTrie("to tea ten ted to tea");
    CHECK_EQ(twice.n, pt.n);
}

static void testTrieChildrenAreInAlphabeticalOrder() {
    beginTest("子は辞書順に並ぶ");

    // 辺の3列目は文字コード。TreeLayout がこの値で並べ替えるので、
    // 挿入した順ではなく辞書順に左から並ぶ。
    TrieVisualizer t;
    t.load("setWords", "tc ta tb");
    t.runToEnd();
    for (int i = 0; i < 400; i++) t.prepare();

    val s = t.getState(val::object());
    val nodes = s["nodes"];
    ParsedTrie pt = readTrie(t);

    int tn = walk(pt, "t");
    CHECK(tn > 0);
    std::vector<std::pair<char, float>> byChar;
    for (const auto& e : pt.children[tn]) {
        byChar.push_back({e.first, nodes[e.second * GraphData::NODE_STRIDE].as<float>()});
    }
    std::sort(byChar.begin(), byChar.end());
    CHECK_EQ((int)byChar.size(), 3);
    for (std::size_t i = 1; i < byChar.size(); i++) {
        g_checks++;
        if (!(byChar[i - 1].second < byChar[i].second)) {
            reportFailure(std::string(1, byChar[i - 1].first) + " が " +
                          std::string(1, byChar[i].first) + " より右に描かれている");
        }
    }
}

static void testTrieStepMatchesRunToEnd() {
    beginTest("step を繰り返した結果と runToEnd の結果が一致する");

    const char* inputs[] = { "to tea ten", "a", "aa ab", "" };
    for (const char* in : inputs) {
        TrieVisualizer stepwise;
        stepwise.load("setWords", in);
        int guard = 0;
        while (stepwise.step() && guard++ < 2000) {}

        TrieVisualizer atOnce;
        atOnce.load("setWords", in);
        atOnce.runToEnd();

        ParsedTrie a = readTrie(stepwise), b = readTrie(atOnce);
        CHECK_EQ(a.n, b.n);
        CHECK(a.children == b.children);
        CHECK(a.terminals == b.terminals);
    }
}

static void testTrieStepBackReturnsToPreviousState() {
    beginTest("stepBack で1手前の状態に戻る");

    TrieVisualizer t;
    t.load("setWords", "to tea");

    auto snapshot = [&]() {
        val s = t.getState(val::object());
        return std::make_tuple(s["nodeCount"].as<int>(), s["cursor"].as<int>(),
                               s["pending"].as<int>(), s["prefix"].as<std::string>());
    };

    std::vector<decltype(snapshot())> seen;
    seen.push_back(snapshot());
    CHECK(!t.getState(val::object())["canStepBack"].as<bool>());

    int guard = 0;
    while (t.step() && guard++ < 2000) seen.push_back(snapshot());

    for (int i = (int)seen.size() - 1; i >= 1; i--) {
        t.stepBack();
        CHECK(snapshot() == seen[i - 1]);
    }
    CHECK(!t.getState(val::object())["canStepBack"].as<bool>());
}

static void testTrieHandlesEmptyInput() {
    beginTest("単語が1つも無くても根だけが残る");

    TrieVisualizer t;
    t.load("setWords", "");
    t.runToEnd();
    val s = t.getState(val::object());
    CHECK_EQ(s["nodeCount"].as<int>(), 1); // 根だけ
    CHECK_EQ(s["edgeCount"].as<int>(), 0);
    CHECK(s["finished"].as<bool>());

    t.stepBack(); // 戻せないときに何も壊さない
    CHECK_EQ(t.getState(val::object())["nodeCount"].as<int>(), 1);
}


// ==========================================
// ハフマン木の構築
// ==========================================

struct ParsedHuffman {
    int n = 0;
    std::vector<float> weights;
    std::vector<std::string> labels;
    std::vector<std::vector<std::pair<char, int>>> children; // (0 or 1, 子)
    int root = -1;
};

static ParsedHuffman readHuffman(HuffmanVisualizer& h) {
    val s = h.getState(val::object());
    ParsedHuffman ph;
    ph.n = s["nodeCount"].as<int>();
    ph.root = s["startNodeIndex"].as<int>();

    val nodes = s["nodes"];
    for (int i = 0; i < ph.n; i++) {
        ph.weights.push_back(nodes[i * GraphData::NODE_STRIDE + 2].as<float>());
    }
    val ls = s["nodeLabels"];
    for (int i = 0; i < ph.n; i++) ph.labels.push_back(ls[i].as<std::string>());

    ph.children.assign(ph.n, {});
    val edges = s["edges"];
    int m = s["edgeCount"].as<int>();
    for (int i = 0; i < m; i++) {
        int from = (int)edges[i * GraphData::EDGE_STRIDE].as<float>();
        int to   = (int)edges[i * GraphData::EDGE_STRIDE + 1].as<float>();
        char bit = (char)(int)edges[i * GraphData::EDGE_STRIDE + 2].as<float>();
        if (from >= 0 && from < ph.n) ph.children[from].push_back({bit, to});
    }
    return ph;
}

static ParsedHuffman buildHuffman(const std::string& text) {
    HuffmanVisualizer h;
    h.load("setText", text);
    h.runToEnd();
    return readHuffman(h);
}

// 葉ごとの符号長を集める
static void collectDepths(const ParsedHuffman& ph, int node, int depth,
                          std::map<std::string, int>& out) {
    if (node < 0 || node >= ph.n || depth > 60) return;
    if (ph.children[node].empty()) { out[ph.labels[node]] = depth; return; }
    for (const auto& e : ph.children[node]) collectDepths(ph, e.second, depth + 1, out);
}

static void testHuffmanBuildsOneTreeFromTheForest() {
    beginTest("森が1本の木にまとまる");

    ParsedHuffman ph = buildHuffman("abracadabra");
    // a:5 b:2 r:2 c:1 d:1 の5種類。葉5 + 内部4 = 9 節点
    CHECK_EQ(ph.n, 9);
    CHECK(ph.root >= 0);

    // 根の重みは入力の文字数と一致する
    CHECK_EQ(ph.weights[ph.root], 11.0f);

    // 内部の節点はちょうど2つの子を持つ
    int leaves = 0;
    for (int i = 0; i < ph.n; i++) {
        if (ph.children[i].empty()) leaves++;
        else CHECK_EQ((int)ph.children[i].size(), 2);
    }
    CHECK_EQ(leaves, 5);
}

static void testHuffmanGivesShorterCodesToFrequentCharacters() {
    beginTest("出現回数が多い文字ほど符号が短い");

    ParsedHuffman ph = buildHuffman("abracadabra");
    std::map<std::string, int> depth;
    collectDepths(ph, ph.root, 0, depth);

    CHECK_EQ((int)depth.size(), 5);
    // a(5) は b(2) r(2) より短く、b r は c(1) d(1) より短い
    CHECK(depth["a"] < depth["b"]);
    CHECK(depth["a"] < depth["r"]);
    CHECK(depth["b"] <= depth["c"]);
    CHECK(depth["r"] <= depth["d"]);

    // 符号長 x 出現回数 の合計が、素朴な固定長より短い
    std::map<std::string, int> freq = {{"a", 5}, {"b", 2}, {"r", 2}, {"c", 1}, {"d", 1}};
    int huffmanBits = 0;
    for (const auto& d : depth) huffmanBits += d.second * freq[d.first];
    CHECK(huffmanBits < 11 * 3); // 5種類なら固定長で3ビット要る
}

static void testHuffmanNodesDoNotOverlap() {
    beginTest("節点どうしが重ならない");

    // 途中は森になり、木を横に並べる。並べ方が崩れると節点が重なる。
    HuffmanVisualizer h;
    h.load("setText", "abracadabra");
    h.runToEnd();
    for (int i = 0; i < 600; i++) h.prepare();

    val s = h.getState(val::object());
    val nodes = s["nodes"];
    int n = s["nodeCount"].as<int>();
    const float MIN_GAP = 40.0f; // 描画側の頂点の半径は 20
    for (int i = 0; i < n; i++) {
        for (int j = i + 1; j < n; j++) {
            float dx = nodes[i * GraphData::NODE_STRIDE].as<float>()
                     - nodes[j * GraphData::NODE_STRIDE].as<float>();
            float dy = nodes[i * GraphData::NODE_STRIDE + 1].as<float>()
                     - nodes[j * GraphData::NODE_STRIDE + 1].as<float>();
            float d = std::sqrt(dx * dx + dy * dy);
            g_checks++;
            if (d < MIN_GAP) {
                reportFailure("節点 " + std::to_string(i) + " と " + std::to_string(j) +
                              " が " + std::to_string(d) + " しか離れていない");
            }
        }
    }
}

static void testHuffmanEdgesCarryCodeBits() {
    beginTest("枝が 0 と 1 になっている");

    ParsedHuffman ph = buildHuffman("abracadabra");
    for (int i = 0; i < ph.n; i++) {
        if (ph.children[i].empty()) continue;
        std::set<char> bits;
        for (const auto& e : ph.children[i]) bits.insert(e.first);
        CHECK(bits == std::set<char>({'0', '1'}));
    }
}

static void testHuffmanStepMatchesRunToEnd() {
    beginTest("step を繰り返した結果と runToEnd の結果が一致する");

    const char* inputs[] = { "abracadabra", "aabbc", "xyz", "aaaa", "" };
    for (const char* in : inputs) {
        HuffmanVisualizer stepwise;
        stepwise.load("setText", in);
        int guard = 0;
        while (stepwise.step() && guard++ < 2000) {}

        HuffmanVisualizer atOnce;
        atOnce.load("setText", in);
        atOnce.runToEnd();

        ParsedHuffman a = readHuffman(stepwise), b = readHuffman(atOnce);
        CHECK_EQ(a.n, b.n);
        CHECK(a.weights == b.weights);
        CHECK(a.children == b.children);
    }
}

static void testHuffmanStepBackReturnsToPreviousState() {
    beginTest("stepBack で1手前の状態に戻る");

    HuffmanVisualizer h;
    h.load("setText", "aabbc");

    auto snapshot = [&]() {
        val s = h.getState(val::object());
        return std::make_tuple(s["nodeCount"].as<int>(), s["rootCount"].as<int>(),
                               s["selectedA"].as<int>(), s["selectedB"].as<int>());
    };

    std::vector<decltype(snapshot())> seen;
    seen.push_back(snapshot());
    CHECK(!h.getState(val::object())["canStepBack"].as<bool>());

    int guard = 0;
    while (h.step() && guard++ < 2000) seen.push_back(snapshot());

    for (int i = (int)seen.size() - 1; i >= 1; i--) {
        h.stepBack();
        CHECK(snapshot() == seen[i - 1]);
    }
    CHECK(!h.getState(val::object())["canStepBack"].as<bool>());
}

static void testHuffmanHandlesTinyInput() {
    beginTest("文字が1種類しかなくても、空でも落ちない");

    ParsedHuffman one = buildHuffman("aaaa");
    CHECK_EQ(one.n, 1); // 葉が1つだけ。繋ぐ相手がいない
    CHECK_EQ(one.weights[0], 4.0f);

    HuffmanVisualizer empty;
    empty.load("setText", "");
    empty.runToEnd();
    val s = empty.getState(val::object());
    CHECK_EQ(s["nodeCount"].as<int>(), 0);
    CHECK(s["finished"].as<bool>());

    empty.stepBack(); // 戻せないときに何も壊さない
    CHECK_EQ(empty.getState(val::object())["nodeCount"].as<int>(), 0);
}


// ==========================================
// AVL 木の構築
// ==========================================

struct ParsedAvl {
    int n = 0;
    int root = -1;
    std::vector<int> keys;
    std::vector<int> left, right; // 辺の3列目 (0 が左 / 1 が右) から復元する
};

static ParsedAvl readAvl(AvlVisualizer& a) {
    val s = a.getState(val::object());
    ParsedAvl pa;
    pa.n = s["nodeCount"].as<int>();
    pa.root = s["startNodeIndex"].as<int>();
    pa.left.assign(pa.n, -1);
    pa.right.assign(pa.n, -1);

    val ls = s["nodeLabels"];
    for (int i = 0; i < pa.n; i++) pa.keys.push_back(std::stoi(ls[i].as<std::string>()));

    val edges = s["edges"];
    int m = s["edgeCount"].as<int>();
    for (int i = 0; i < m; i++) {
        int from = (int)edges[i * GraphData::EDGE_STRIDE].as<float>();
        int to   = (int)edges[i * GraphData::EDGE_STRIDE + 1].as<float>();
        float side = edges[i * GraphData::EDGE_STRIDE + 2].as<float>();
        if (from < 0 || from >= pa.n) continue;
        if (side < 0.5f) pa.left[from] = to; else pa.right[from] = to;
    }
    return pa;
}

static int avlHeight(const ParsedAvl& pa, int node, int depth = 0) {
    if (node < 0 || depth > 60) return 0;
    return 1 + std::max(avlHeight(pa, pa.left[node], depth + 1),
                        avlHeight(pa, pa.right[node], depth + 1));
}

static void avlInorder(const ParsedAvl& pa, int node, std::vector<int>& out, int depth = 0) {
    if (node < 0 || depth > 60) return;
    avlInorder(pa, pa.left[node], out, depth + 1);
    out.push_back(pa.keys[node]);
    avlInorder(pa, pa.right[node], out, depth + 1);
}

// すべての節点で |左の高さ - 右の高さ| <= 1 か
static bool avlIsBalanced(const ParsedAvl& pa, int node, int depth = 0) {
    if (node < 0 || depth > 60) return true;
    int diff = avlHeight(pa, pa.left[node]) - avlHeight(pa, pa.right[node]);
    if (diff < -1 || diff > 1) return false;
    return avlIsBalanced(pa, pa.left[node], depth + 1) &&
           avlIsBalanced(pa, pa.right[node], depth + 1);
}

static ParsedAvl buildAvl(const std::string& values) {
    AvlVisualizer a;
    a.load("setValues", values);
    a.runToEnd();
    return readAvl(a);
}

static void testAvlStaysBalanced() {
    beginTest("挿入し終えた木がどの節点でも釣り合っている");

    const char* inputs[] = {
        "10 20 30 40 50 25",
        "1 2 3 4 5 6 7 8 9 10",   // 昇順。二分探索木なら一直線になる
        "10 9 8 7 6 5 4 3 2 1",   // 降順
        "50 30 70 20 40 60 80",
        "42",
    };
    for (const char* in : inputs) {
        ParsedAvl pa = buildAvl(in);
        g_checks++;
        if (!avlIsBalanced(pa, pa.root)) {
            reportFailure(std::string(in) + ": 釣り合っていない節点がある");
        }
        // 中順に辿ると昇順。回転しても二分探索木の性質は保たれる
        std::vector<int> order;
        avlInorder(pa, pa.root, order);
        std::vector<int> sorted = order;
        std::sort(sorted.begin(), sorted.end());
        CHECK(order == sorted);
    }
}

static void testAvlKeepsHeightLow() {
    beginTest("昇順に入れても高さが伸びきらない");

    // 二分探索木なら 10 段の一直線になるところ。AVL は 4 段に収まる。
    ParsedAvl pa = buildAvl("1 2 3 4 5 6 7 8 9 10");
    CHECK_EQ(pa.n, 10);
    int h = avlHeight(pa, pa.root);
    g_checks++;
    if (h > 4) reportFailure("高さが " + std::to_string(h) + " 段ある (4 段以下のはず)");
}

static void testAvlRotationCases() {
    beginTest("4通りの回転がどれも起きる");

    // それぞれの形を最小の3つで作る
    struct Case { const char* values; const char* name; int rootKey; };
    const Case cases[] = {
        {"30 20 10", "右回転 (左左)",   20},
        {"10 20 30", "左回転 (右右)",   20},
        {"30 10 20", "左右",           20},
        {"10 30 20", "右左",           20},
    };
    for (const Case& c : cases) {
        ParsedAvl pa = buildAvl(c.values);
        CHECK_EQ(pa.n, 3);
        g_checks++;
        if (pa.root < 0 || pa.keys[pa.root] != c.rootKey) {
            reportFailure(std::string(c.name) + ": 根が " +
                          (pa.root < 0 ? std::string("無い") : std::to_string(pa.keys[pa.root])) +
                          " になっている (" + std::to_string(c.rootKey) + " のはず)");
        }
        CHECK_EQ(avlHeight(pa, pa.root), 2);
    }
}

static void testAvlIgnoresDuplicates() {
    beginTest("同じ値を2回入れても節点が増えない");

    ParsedAvl pa = buildAvl("50 30 70 30 50 70");
    CHECK_EQ(pa.n, 3);
}

static void testAvlStepMatchesRunToEnd() {
    beginTest("step を繰り返した結果と runToEnd の結果が一致する");

    const char* inputs[] = { "10 20 30 40 50 25", "1 2 3", "9 9 9", "" };
    for (const char* in : inputs) {
        AvlVisualizer stepwise;
        stepwise.load("setValues", in);
        int guard = 0;
        while (stepwise.step() && guard++ < 3000) {}

        AvlVisualizer atOnce;
        atOnce.load("setValues", in);
        atOnce.runToEnd();

        ParsedAvl a = readAvl(stepwise), b = readAvl(atOnce);
        CHECK_EQ(a.n, b.n);
        CHECK_EQ(a.root, b.root);
        CHECK(a.keys == b.keys);
        CHECK(a.left == b.left);
        CHECK(a.right == b.right);
    }
}

static void testAvlStepBackReturnsToPreviousState() {
    beginTest("stepBack で1手前の状態に戻る");

    AvlVisualizer a;
    a.load("setValues", "10 20 30 40");

    auto snapshot = [&]() {
        val s = a.getState(val::object());
        ParsedAvl pa = readAvl(a);
        return std::make_tuple(s["nodeCount"].as<int>(), s["cursor"].as<int>(),
                               s["pending"].as<int>(), pa.left, pa.right);
    };

    std::vector<decltype(snapshot())> seen;
    seen.push_back(snapshot());
    CHECK(!a.getState(val::object())["canStepBack"].as<bool>());

    int guard = 0;
    while (a.step() && guard++ < 3000) seen.push_back(snapshot());

    for (int i = (int)seen.size() - 1; i >= 1; i--) {
        a.stepBack();
        CHECK(snapshot() == seen[i - 1]);
    }
    CHECK(!a.getState(val::object())["canStepBack"].as<bool>());
}

static void testAvlHandlesEmptyInput() {
    beginTest("値が1つも無くても落ちない");

    AvlVisualizer a;
    a.load("setValues", "");
    a.runToEnd();
    val s = a.getState(val::object());
    CHECK_EQ(s["nodeCount"].as<int>(), 0);
    CHECK(s["finished"].as<bool>());

    a.stepBack();
    CHECK_EQ(a.getState(val::object())["nodeCount"].as<int>(), 0);
}

// ==========================================
// B木の構築
// ==========================================

struct ParsedBTree {
    int n = 0;
    int root = -1;
    std::vector<std::vector<int>> keys;
    std::vector<std::vector<int>> children; // 辺の3列目の並び順どおり
};

static ParsedBTree readBTree(BTreeVisualizer& b) {
    val s = b.getState(val::object());
    ParsedBTree pb;
    pb.n = s["nodeCount"].as<int>();
    pb.root = s["startNodeIndex"].as<int>();
    pb.children.assign(pb.n, {});

    val ls = s["nodeLabels"];
    for (int i = 0; i < pb.n; i++) {
        std::istringstream iss(ls[i].as<std::string>());
        std::vector<int> ks;
        int v;
        while (iss >> v) ks.push_back(v);
        pb.keys.push_back(ks);
    }

    // 3列目が子の並び順。読んだあとに並べ替えて左からの順にする
    std::vector<std::vector<std::pair<float, int>>> ordered(pb.n);
    val edges = s["edges"];
    int m = s["edgeCount"].as<int>();
    for (int i = 0; i < m; i++) {
        int from = (int)edges[i * GraphData::EDGE_STRIDE].as<float>();
        int to   = (int)edges[i * GraphData::EDGE_STRIDE + 1].as<float>();
        float slot = edges[i * GraphData::EDGE_STRIDE + 2].as<float>();
        if (from < 0 || from >= pb.n) continue;
        ordered[from].push_back({slot, to});
    }
    for (int i = 0; i < pb.n; i++) {
        std::sort(ordered[i].begin(), ordered[i].end());
        for (const auto& e : ordered[i]) pb.children[i].push_back(e.second);
    }
    return pb;
}

static ParsedBTree buildBTree(int order, const std::string& values) {
    BTreeVisualizer b;
    b.load("setOrder", std::to_string(order));
    b.load("setValues", values);
    b.runToEnd();
    return readBTree(b);
}

// 葉の深さを集める。同時に、辿れた節点の数も数える。
static void btreeLeafDepths(const ParsedBTree& pb, int node, int depth,
                            std::vector<int>& out, int& seen) {
    if (node < 0 || node >= pb.n || depth > 60) return;
    seen++;
    if (pb.children[node].empty()) { out.push_back(depth); return; }
    for (int c : pb.children[node]) btreeLeafDepths(pb, c, depth + 1, out, seen);
}

static void btreeInorder(const ParsedBTree& pb, int node, std::vector<int>& out, int depth = 0) {
    if (node < 0 || node >= pb.n || depth > 60) return;
    const std::vector<int>& ks = pb.keys[node];
    if (pb.children[node].empty()) {
        for (int k : ks) out.push_back(k);
        return;
    }
    for (std::size_t i = 0; i < ks.size(); i++) {
        btreeInorder(pb, pb.children[node][i], out, depth + 1);
        out.push_back(ks[i]);
    }
    btreeInorder(pb, pb.children[node][ks.size()], out, depth + 1);
}

static void testBTreeLeavesAreAtTheSameDepth() {
    beginTest("どの葉も同じ深さにある");

    const char* inputs[] = {
        "10 20 30 40 50 60 70",
        "1 2 3 4 5 6 7 8 9 10 11 12 13 14 15", // 昇順。二分探索木なら一直線になる
        "15 14 13 12 11 10 9 8 7 6 5 4 3 2 1", // 降順
        "50 30 70 20 40 60 80 10 90 25",
        "42",
    };
    for (int order = BTreeVisualizer::MIN_ORDER; order <= BTreeVisualizer::MAX_ORDER; order++) {
        for (const char* in : inputs) {
            ParsedBTree pb = buildBTree(order, in);
            std::vector<int> depths;
            int seen = 0;
            btreeLeafDepths(pb, pb.root, 0, depths, seen);

            g_checks++;
            if (depths.empty()) {
                reportFailure("葉が1つも無い (次数 " + std::to_string(order) + ")");
                continue;
            }
            for (int d : depths) {
                g_checks++;
                if (d != depths[0]) {
                    reportFailure("次数 " + std::to_string(order) + " の \"" + in +
                                  "\" で葉の深さが揃っていない: " + std::to_string(depths[0]) +
                                  " と " + std::to_string(d));
                    break;
                }
            }
            // 割ってできた節点が根から切り離されていないか
            CHECK_EQ(seen, pb.n);
        }
    }
}

static void testBTreeNodeSizesAreInRange() {
    beginTest("節点が持つ値の数が上限と下限に収まる");

    for (int order = BTreeVisualizer::MIN_ORDER; order <= BTreeVisualizer::MAX_ORDER; order++) {
        ParsedBTree pb = buildBTree(order, "1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18");
        int maxKeys = order - 1;
        int minKeys = (order + 1) / 2 - 1; // ceil(m/2) - 1
        for (int i = 0; i < pb.n; i++) {
            int k = (int)pb.keys[i].size();
            g_checks++;
            if (k > maxKeys) {
                reportFailure("次数 " + std::to_string(order) + " の節点 " + std::to_string(i) +
                              " が値を " + std::to_string(k) + " 個持っている");
            }
            if (i == pb.root) continue; // 根だけは下限を割ってよい
            g_checks++;
            if (k < minKeys) {
                reportFailure("次数 " + std::to_string(order) + " の節点 " + std::to_string(i) +
                              " の値が " + std::to_string(k) + " 個しかない");
            }
        }
        // 子の数は値の数 + 1
        for (int i = 0; i < pb.n; i++) {
            if (pb.children[i].empty()) continue;
            CHECK_EQ((int)pb.children[i].size(), (int)pb.keys[i].size() + 1);
        }
    }
}

static void testBTreeInorderIsSorted() {
    beginTest("中順に辿ると昇順になる");

    for (int order = BTreeVisualizer::MIN_ORDER; order <= BTreeVisualizer::MAX_ORDER; order++) {
        ParsedBTree pb = buildBTree(order, "50 30 70 20 40 60 80 10 90 25 35 45 55 65");
        std::vector<int> seq;
        btreeInorder(pb, pb.root, seq);

        std::vector<int> expected = {10, 20, 25, 30, 35, 40, 45, 50, 55, 60, 65, 70, 80, 90};
        CHECK_EQ((int)seq.size(), (int)expected.size());
        for (std::size_t i = 0; i < seq.size() && i < expected.size(); i++) {
            CHECK_EQ(seq[i], expected[i]);
        }
    }
}

static void testBTreeKeepsHeightLow() {
    beginTest("昇順に 20 個入れても深くならない");

    // 二分探索木なら深さ 20 の一直線になる並び
    std::string values;
    for (int i = 1; i <= 20; i++) values += std::to_string(i) + " ";

    BTreeVisualizer b;
    b.load("setOrder", "4");
    b.load("setValues", values);
    b.runToEnd();
    CHECK(b.getState(val::object())["treeHeight"].as<int>() <= 4);
}

static void testBTreeOrderChangesTheShape() {
    beginTest("次数を変えると木の形が変わる");

    std::string values;
    for (int i = 1; i <= 20; i++) values += std::to_string(i) + " ";

    auto heightOf = [&](int order) {
        BTreeVisualizer b;
        b.load("setOrder", std::to_string(order));
        b.load("setValues", values);
        b.runToEnd();
        return b.getState(val::object())["treeHeight"].as<int>();
    };

    // 次数が大きいほど1つの節点に値が入るので、浅くなる
    CHECK(heightOf(3) > heightOf(5));

    // 範囲の外を指定しても、いちばん近い次数に丸められる
    BTreeVisualizer b;
    b.load("setOrder", "99");
    CHECK_EQ(b.getState(val::object())["order"].as<int>(), BTreeVisualizer::MAX_ORDER);
    b.load("setOrder", "1");
    CHECK_EQ(b.getState(val::object())["order"].as<int>(), BTreeVisualizer::MIN_ORDER);
}

static void testBTreeIgnoresDuplicates() {
    beginTest("同じ値を2回入れても増えない");

    ParsedBTree once = buildBTree(4, "10 20 30 40 50");
    ParsedBTree twice = buildBTree(4, "10 20 30 40 50 30 10 50");

    std::vector<int> a, c;
    btreeInorder(once, once.root, a);
    btreeInorder(twice, twice.root, c);
    CHECK_EQ((int)a.size(), (int)c.size());
    for (std::size_t i = 0; i < a.size() && i < c.size(); i++) CHECK_EQ(a[i], c[i]);
}

static void testBTreeWidensNodesThatHoldSeveralValues() {
    beginTest("値を複数持つ節点は幅が広がる");

    // 幅の広い節点が重ならないことは TreeLayout 側で見ている。
    // ここで見るのは「B木が値の数から幅を入れているか」だけ。
    BTreeVisualizer b;
    b.load("setOrder", "5");
    b.load("setValues", "10 20 30 40 50 60 70 80 90");
    b.runToEnd();

    val s = b.getState(val::object());
    int n = s["nodeCount"].as<int>();
    val widths = s["nodeHalfWidths"];
    val ls = s["nodeLabels"];

    bool sawWide = false;
    for (int i = 0; i < n; i++) {
        if (ls[i].as<std::string>().find(' ') == std::string::npos) continue;
        sawWide = true;
        g_checks++;
        if (widths[i].as<float>() <= GraphData::DEFAULT_HALF_WIDTH) {
            reportFailure("値が複数ある節点 " + std::to_string(i) + " の幅が広がっていない");
        }
    }
    CHECK(sawWide);
}

static void testBTreeReportsWhereTheRisingValueLanded() {
    beginTest("上がった値がどの節点のどのセルに入ったかを返す");

    // 描画側はこの3つを見て、値が元の節点から入った先のセルまで動く様子を
    // 描く。ずれると関係のない値が動いて見える。
    for (int order = BTreeVisualizer::MIN_ORDER; order <= BTreeVisualizer::MAX_ORDER; order++) {
        BTreeVisualizer b;
        b.load("setOrder", std::to_string(order));
        b.load("setValues", "50 30 70 20 40 60 80 10 90 25 35 45");

        int splits = 0;
        for (int i = 0; i < 500 && b.step(); i++) {
            val s = b.getState(val::object());
            if (!s["splitting"].as<bool>()) continue;
            splits++;

            int from = s["landedFrom"].as<int>();
            int node = s["landedNode"].as<int>();
            int slot = s["landedSlot"].as<int>();
            ParsedBTree pb = readBTree(b);

            CHECK(from >= 0 && from < pb.n);
            CHECK(node >= 0 && node < pb.n);
            if (from < 0 || node < 0 || from >= pb.n || node >= pb.n) continue;

            g_checks++;
            if (slot < 0 || slot >= (int)pb.keys[node].size()) {
                reportFailure("入った先のセル " + std::to_string(slot) +
                              " が節点 " + std::to_string(node) + " の値の数を外れている");
                continue;
            }

            // 上がったのは真ん中の値。割られて残った左半分はどれもそれより小さい
            int landed = pb.keys[node][slot];
            for (int k : pb.keys[from]) {
                g_checks++;
                if (k >= landed) {
                    reportFailure("上がった値 " + std::to_string(landed) +
                                  " より小さくない値 " + std::to_string(k) +
                                  " が元の節点に残っている");
                    break;
                }
            }
        }
        CHECK(splits > 0);
    }
}

static void testBTreeStepMatchesRunToEnd() {
    beginTest("1手ずつ進めた結果と一気に実行した結果が一致する");

    const char* inputs[] = {"10 20 30 40 50 60 70", "50 30 70 20 40 60 80 10 90 25"};
    for (int order = BTreeVisualizer::MIN_ORDER; order <= BTreeVisualizer::MAX_ORDER; order++) {
        for (const char* in : inputs) {
            BTreeVisualizer stepwise;
            stepwise.load("setOrder", std::to_string(order));
            stepwise.load("setValues", in);
            for (int i = 0; i < 500 && stepwise.step(); i++) {}

            BTreeVisualizer atOnce;
            atOnce.load("setOrder", std::to_string(order));
            atOnce.load("setValues", in);
            atOnce.runToEnd();

            ParsedBTree a = readBTree(stepwise), c = readBTree(atOnce);
            CHECK_EQ(a.n, c.n);
            CHECK_EQ(a.root, c.root);
            for (int i = 0; i < a.n && i < c.n; i++) {
                CHECK_EQ((int)a.keys[i].size(), (int)c.keys[i].size());
                for (std::size_t k = 0; k < a.keys[i].size() && k < c.keys[i].size(); k++) {
                    CHECK_EQ(a.keys[i][k], c.keys[i][k]);
                }
                CHECK_EQ((int)a.children[i].size(), (int)c.children[i].size());
                for (std::size_t k = 0; k < a.children[i].size() && k < c.children[i].size(); k++) {
                    CHECK_EQ(a.children[i][k], c.children[i][k]);
                }
            }
        }
    }
}

static void testBTreeStepBackReturnsToPreviousState() {
    beginTest("1手進めて戻すと元の状態になる");

    for (int stop = 1; stop <= 14; stop++) {
        BTreeVisualizer before;
        before.load("setValues", "10 20 30 40 50 60 70");
        for (int i = 0; i < stop; i++) before.step();

        BTreeVisualizer after;
        after.load("setValues", "10 20 30 40 50 60 70");
        for (int i = 0; i < stop + 1; i++) after.step();
        after.stepBack();

        val a = before.getState(val::object());
        val c = after.getState(val::object());
        CHECK_EQ(a["nodeCount"].as<int>(), c["nodeCount"].as<int>());
        CHECK_EQ(a["pending"].as<int>(), c["pending"].as<int>());
        CHECK_EQ(a["cursor"].as<int>(), c["cursor"].as<int>());

        ParsedBTree pa = readBTree(before), pc = readBTree(after);
        for (int i = 0; i < pa.n && i < pc.n; i++) {
            CHECK_EQ((int)pa.keys[i].size(), (int)pc.keys[i].size());
            for (std::size_t k = 0; k < pa.keys[i].size() && k < pc.keys[i].size(); k++) {
                CHECK_EQ(pa.keys[i][k], pc.keys[i][k]);
            }
        }
    }
}

static void testBTreeHandlesEmptyInput() {
    beginTest("値が1つも無くても落ちない");

    BTreeVisualizer b;
    b.load("setValues", "");
    b.runToEnd();
    val s = b.getState(val::object());
    CHECK_EQ(s["nodeCount"].as<int>(), 0);
    CHECK(s["finished"].as<bool>());

    b.stepBack();
    CHECK_EQ(b.getState(val::object())["nodeCount"].as<int>(), 0);
}


// ==========================================
// 配列を一列に並べる配置
// ==========================================

static void placeLine(GraphData& g, LineLayout& layout) {
    std::vector<std::vector<int>> adj(g.nodeCount());
    layout.init(&g, adj);
    layout.finish(&g);
}

static void testLineKeepsIndexOrder() {
    beginTest("節点が番号順に左から並ぶ");

    GraphData g = makeTree(6, {});
    LineLayout layout;
    placeLine(g, layout);

    for (int i = 1; i < 6; i++) {
        CHECK(nodeX(g, i) > nodeX(g, i - 1));
        CHECK_NEAR(nodeY(g, i), nodeY(g, 0), 0.01f); // 一列なので y は揃う
    }
}

static void testLineBoxesDoNotOverlap() {
    beginTest("隣り合う箱が重ならない");

    // 幅がまちまちでも縁どうしが CELL_GAP 以上あくか
    GraphData g = makeTree(5, {});
    g.setHalfWidth(1, 60.0f);
    g.setHalfWidth(3, 40.0f);

    LineLayout layout;
    placeLine(g, layout);

    for (int i = 1; i < 5; i++) {
        float gap = nodeX(g, i) - nodeX(g, i - 1) - g.halfWidthOf(i) - g.halfWidthOf(i - 1);
        g_checks++;
        if (gap < LineLayout::CELL_GAP - 0.01f) {
            reportFailure("節点 " + std::to_string(i - 1) + " と " + std::to_string(i) +
                          " の縁が " + std::to_string(gap) + " しかあいていない");
        }
    }
}

// ==========================================
// バブルソート
// ==========================================

static std::vector<int> readArray(ArrayVisualizer& b) {
    val s = b.getState(val::object());
    val vs = s["values"];
    int n = vs["length"].as<int>();
    std::vector<int> out;
    for (int i = 0; i < n; i++) out.push_back(vs[i].as<int>());
    return out;
}

static std::vector<int> sortWith(ArrayVisualizer& b, const std::string& values) {
    b.load("setValues", values);
    b.runToEnd();
    return readArray(b);
}

// ソートは4つとも「並べ終えたら昇順」「値が変わらない」を満たす。
// 中身は違うので、同じ検査を4つに当てられるよう作る側だけ差し替える。
using MakeSort = std::function<std::unique_ptr<ArrayVisualizer>()>;

static std::vector<std::pair<const char*, MakeSort>> allSorts() {
    return {
        {"バブル",     [] { return std::unique_ptr<ArrayVisualizer>(new BubbleSortVisualizer()); }},
        {"選択",       [] { return std::unique_ptr<ArrayVisualizer>(new SelectionSortVisualizer()); }},
        {"挿入",       [] { return std::unique_ptr<ArrayVisualizer>(new InsertionSortVisualizer()); }},
        {"シェーカー", [] { return std::unique_ptr<ArrayVisualizer>(new ShakerSortVisualizer()); }},
        {"クイック",   [] { return std::unique_ptr<ArrayVisualizer>(new QuickSortVisualizer()); }},
        {"マージ",     [] { return std::unique_ptr<ArrayVisualizer>(new MergeSortVisualizer()); }},
        {"バケット",   [] { return std::unique_ptr<ArrayVisualizer>(new BucketSortVisualizer()); }},
        {"基数",       [] { return std::unique_ptr<ArrayVisualizer>(new RadixSortVisualizer()); }},
    };
}

static void testSortsAscending() {
    beginTest("並べ終えた結果が昇順になる");

    const char* inputs[] = {
        "5 2 9 1 7 3 8 4",
        "1 2 3 4 5 6 7 8",   // 既に並んでいる
        "8 7 6 5 4 3 2 1",   // 逆順
        "4 4 2 2 9 9",       // 同じ値が混ざる
        "2 3 4 5 6 7 8 1",   // 小さい値が右端にある (シェーカーが得意な形)
        "42",
    };
    for (const auto& kind : allSorts()) {
        for (const char* in : inputs) {
            auto b = kind.second();
            std::vector<int> out = sortWith(*b, in);
            CHECK(b->getState(val::object())["finished"].as<bool>());
            for (std::size_t i = 1; i < out.size(); i++) {
                g_checks++;
                if (out[i - 1] > out[i]) {
                    reportFailure(std::string(kind.first) + "ソートの \"" + in +
                                  "\" が昇順になっていない: " + std::to_string(out[i - 1]) +
                                  " の後に " + std::to_string(out[i]));
                    break;
                }
            }
        }
    }
}

static void testSortsSettleEveryPosition() {
    beginTest("並べ終えたときに全部の位置が確定した色になる");

    // 比べている2つの色が残ると「まだ何かしている」ように見える
    for (const auto& kind : allSorts()) {
        auto b = kind.second();
        b->load("setValues", "5 2 9 1 7 3 8 4");
        b->runToEnd();
        val s = b->getState(val::object());
        CHECK_EQ(s["settledCount"].as<int>(), 8);

        val nodes = s["nodes"];
        for (int i = 0; i < 8; i++) {
            g_checks++;
            int color = (int)nodes[i * GraphData::NODE_STRIDE + 3].as<float>();
            if (color != NODE_VISITED) {
                reportFailure(std::string(kind.first) + "ソートの位置 " + std::to_string(i) +
                              " が確定した色になっていない (colorId " +
                              std::to_string(color) + ")");
            }
        }
    }
}

static void testSortsKeepTheSameValues() {
    beginTest("値が消えたり増えたりしない");

    // 入れ替えの向きを間違えると、片方の値が上書きされて消える
    const char* in = "5 2 9 1 7 3 8 4 4 2";
    std::vector<int> expected;
    std::istringstream iss(in);
    int v;
    while (iss >> v) expected.push_back(v);
    std::sort(expected.begin(), expected.end());

    for (const auto& kind : allSorts()) {
        auto b = kind.second();
        std::vector<int> out = sortWith(*b, in);
        CHECK_EQ((int)out.size(), (int)expected.size());
        for (std::size_t i = 0; i < out.size() && i < expected.size(); i++) {
            CHECK_EQ(out[i], expected[i]);
        }
    }
}

static void testScanSortsDoNotStopEarly() {
    beginTest("走査するソートは毎回、端から端まで見る");

    // 速さの工夫を入れていない。入れ替えが起きなくなっても打ち切らず、
    // 確定した範囲も走査から外さないので、手数は並びによらず (n-1)^2 になる。
    auto steps = [](ArrayVisualizer& b, const char* in) {
        b.load("setValues", in);
        int n = 0;
        while (n < 2000 && b.step()) n++;
        return n;
    };
    const int EXPECTED = 7 * 7; // 8個の入力

    BubbleSortVisualizer bubbleSorted, bubbleReversed;
    CHECK_EQ(steps(bubbleSorted, "1 2 3 4 5 6 7 8"), EXPECTED);
    CHECK_EQ(steps(bubbleReversed, "8 7 6 5 4 3 2 1"), EXPECTED);

    ShakerSortVisualizer shakerSorted, shakerReversed;
    CHECK_EQ(steps(shakerSorted, "1 2 3 4 5 6 7 8"), EXPECTED);
    CHECK_EQ(steps(shakerReversed, "8 7 6 5 4 3 2 1"), EXPECTED);
}

static void testSortsStepMatchesRunToEnd() {
    beginTest("1手ずつ進めた結果と一気に実行した結果が一致する");

    const char* inputs[] = {"5 2 9 1 7 3 8 4", "8 7 6 5 4 3 2 1"};
    for (const auto& kind : allSorts()) {
        for (const char* in : inputs) {
            auto stepwise = kind.second();
            stepwise->load("setValues", in);
            for (int i = 0; i < 2000 && stepwise->step(); i++) {}

            auto atOnce = kind.second();
            std::vector<int> b2 = sortWith(*atOnce, in);
            std::vector<int> b1 = readArray(*stepwise);

            CHECK_EQ((int)b1.size(), (int)b2.size());
            for (std::size_t i = 0; i < b1.size() && i < b2.size(); i++) CHECK_EQ(b1[i], b2[i]);
        }
    }
}

static void testSortsStepBackReturnsToPreviousState() {
    beginTest("1手進めて戻すと元の状態になる");

    for (const auto& kind : allSorts()) {
        for (int stop = 1; stop <= 12; stop++) {
            auto before = kind.second();
            before->load("setValues", "5 2 9 1 7 3 8 4");
            for (int i = 0; i < stop; i++) before->step();

            auto after = kind.second();
            after->load("setValues", "5 2 9 1 7 3 8 4");
            for (int i = 0; i < stop + 1; i++) after->step();
            after->stepBack();

            std::vector<int> a = readArray(*before), c = readArray(*after);
            CHECK_EQ((int)a.size(), (int)c.size());
            for (std::size_t i = 0; i < a.size() && i < c.size(); i++) CHECK_EQ(a[i], c[i]);

            val sa = before->getState(val::object());
            val sc = after->getState(val::object());
            CHECK_EQ(sa["focusA"].as<int>(), sc["focusA"].as<int>());
            CHECK_EQ(sa["settledCount"].as<int>(), sc["settledCount"].as<int>());
        }
    }
}

static void testSortsHandleTinyInput() {
    beginTest("値が無くても1つでも落ちない");

    const std::pair<const char*, int> inputs[] = {{"", 0}, {"7", 1}};
    for (const auto& kind : allSorts()) {
        for (const auto& in : inputs) {
            auto b = kind.second();
            b->load("setValues", in.first);
            b->runToEnd();
            val s = b->getState(val::object());
            CHECK(s["finished"].as<bool>());
            CHECK_EQ((int)readArray(*b).size(), in.second);

            b->stepBack(); // 戻せるところまで戻しても壊れない
            CHECK_EQ((int)readArray(*b).size(), in.second);
        }
    }
}

static void testSelectionSwapsOncePerRound() {
    beginTest("選択ソートは1周に1回だけ入れ替える");

    // 入れ替えの少なさがこのソートの見どころ。同じ手にまとめると見えなくなる。
    // 最小が既に先頭にある周も、残りが1つの最後の周も飛ばさないので、
    // 入れ替えの数は位置の数と同じになる。
    SelectionSortVisualizer b;
    b.load("setValues", "8 7 6 5 4 3 2 1");
    int swaps = 0, steps = 0;
    while (steps < 2000 && b.step()) {
        steps++;
        if (b.getState(val::object())["swapped"].as<bool>()) swaps++;
    }
    CHECK_EQ(swaps, 8);   // 8個ぶんの周
    CHECK_EQ(steps, 36);  // 探す手 28 + 入れ替えの手 8
}

static void testEveryPositionTakesTheSameSteps() {
    beginTest("端の位置も決め打ちにせず同じ手順で決める");

    // 挿入ソートは先頭の1つも取り出して差し込む
    InsertionSortVisualizer ins;
    ins.load("setValues", "5 2 9 1");
    ins.step();
    val a = ins.getState(val::object());
    CHECK_EQ(a["heldValue"].as<int>(), 5);
    CHECK_EQ(a["holeIndex"].as<int>(), 0);
    CHECK_EQ(a["settledCount"].as<int>(), 0); // まだ何も決まっていない

    // 選択ソートは残りが1つになった最後の周も踏む
    SelectionSortVisualizer sel;
    sel.load("setValues", "1 2 3");
    int settledBeforeLast = -1;
    for (int i = 0; i < 100 && sel.step(); i++) {
        val s = sel.getState(val::object());
        if (s["finished"].as<bool>()) break;
        settledBeforeLast = s["settledCount"].as<int>();
    }
    // 最後の周に入る手前で、まだ1つ残っている
    CHECK_EQ(settledBeforeLast, 2);
}

static void testQuickSplitsAroundThePivot() {
    beginTest("基準を置いた位置で範囲が左右に分かれる");

    // ここがクイックソートの肝。分け方が崩れると、後で並べ直す範囲が
    // 間違ったまま確定してしまう。
    QuickSortVisualizer b;
    b.load("setValues", "5 2 9 1 7 3 8 4"); // 値は全部違う
    int placements = 0;

    for (int step = 0; step < 500; step++) {
        val s = b.getState(val::object());
        bool placing = s["placingPivot"].as<bool>();
        int lo = s["rangeLo"].as<int>(), hi = s["rangeHi"].as<int>();
        int pivotAt = s["pivotIndex"].as<int>();
        int pivotValue = (placing && pivotAt >= 0) ? readArray(b)[pivotAt] : -1;

        if (!b.step()) break;
        if (!placing || lo < 0 || pivotValue < 0) continue;

        placements++;
        std::vector<int> a = readArray(b);
        int at = -1;
        for (int i = lo; i <= hi; i++) if (a[i] == pivotValue) at = i;
        g_checks++;
        if (at < 0) { reportFailure("置いた基準が範囲の中に無い"); continue; }

        for (int i = lo; i < at; i++) {
            g_checks++;
            if (a[i] >= pivotValue) {
                reportFailure("基準 " + std::to_string(pivotValue) + " の左に " +
                              std::to_string(a[i]) + " が残っている");
                break;
            }
        }
        for (int i = at + 1; i <= hi; i++) {
            g_checks++;
            if (a[i] <= pivotValue) {
                reportFailure("基準 " + std::to_string(pivotValue) + " の右に " +
                              std::to_string(a[i]) + " が来ている");
                break;
            }
        }
    }
    CHECK(placements >= 3);
}

static void testQuickTakesEmptyRangesToo() {
    beginTest("空や1つだけの範囲も取り出す手を踏む");

    // 既に並んでいる入力だと基準が毎回いちばん大きい値になり、右側が必ず空になる。
    // 積まずに飛ばしていると、その手が現れない。
    QuickSortVisualizer b;
    b.load("setValues", "1 2 3 4 5 6 7 8");
    int skipped = 0;
    for (int i = 0; i < 500 && b.step(); i++) {
        if (b.getState(val::object())["skippedRange"].as<bool>()) skipped++;
    }
    CHECK_EQ(skipped, 8); // 空が7つと、いちばん左の1つだけの範囲
}

static void testMergeProducesSortedRuns() {
    beginTest("併合した組は並んでいる");

    // 併合が正しく働いていれば、書き戻した範囲はその中で昇順になっている。
    // 再帰の内側の節点の数だけ併合が起きる (8個なら7回)。
    MergeSortVisualizer b;
    b.load("setValues", "5 2 9 1 7 3 8 4");
    int merges = 0;

    for (int i = 0; i < 500; i++) {
        val s = b.getState(val::object());
        bool copying = s["copyingBack"].as<bool>();
        int lo = s["rangeLo"].as<int>(), hi = s["rangeHi"].as<int>();

        if (!b.step()) break;
        if (!copying || lo < 0) continue;

        merges++;
        std::vector<int> a = readArray(b);
        for (int k = lo + 1; k < hi && k < (int)a.size(); k++) {
            g_checks++;
            if (a[k - 1] > a[k]) {
                reportFailure("併合した [" + std::to_string(lo) + ", " + std::to_string(hi) +
                              ") が並んでいない: " + std::to_string(a[k - 1]) + " の後に " +
                              std::to_string(a[k]));
                break;
            }
        }
    }
    CHECK_EQ(merges, 7); // 長さ1が4組、長さ2が2組、長さ4が1組
}

static void testMergeUsesTheWorkRow() {
    beginTest("下の段を作業用に使い、書き戻すと空になる");

    // 別の場所が要るのがマージソートの特徴。その場で入れ替えていると
    // 下の段がずっと空のままになる。
    MergeSortVisualizer b;
    b.load("setValues", "5 2 9 1 7 3 8 4");

    val first = b.getState(val::object());
    CHECK_EQ(first["nodeCount"].as<int>(), 16); // 上下2段
    CHECK_EQ(first["rowSize"].as<int>(), 8);
    CHECK_EQ((int)readArray(b).size(), 8);      // 配列そのものは8個

    bool sawFilled = false;
    int leaves = 0;

    for (int i = 0; i < 500 && b.step(); i++) {
        val s = b.getState(val::object());
        if (s["leafRange"].as<bool>()) leaves++;

        val empties = s["emptySlots"];
        std::set<int> empty;
        int n = empties["length"].as<int>();
        for (int k = 0; k < n; k++) empty.insert(empties[k].as<int>());

        int filled = 0;
        for (int k = 8; k < 16; k++) if (!empty.count(k)) filled++;
        if (filled > 0) sawFilled = true;

        // 組を持っていないときは、下の段に何も残っていない
        if (s["rangeLo"].as<int>() < 0) {
            g_checks++;
            if (filled != 0) {
                reportFailure("組を持っていないのに下の段に " + std::to_string(filled) +
                              " 個残っている");
            }
        }
    }
    CHECK(sawFilled);
    // 1つ以下まで分けきってから戻る。葉は値の数だけ
    CHECK_EQ(leaves, 8);
}

static void testInsertionHoldsTheValueInTheHole() {
    beginTest("挿入ソートは取り出した値を空いたマスに残す");

    // 描画側は「空いたマス」を空に見せ、取り出した値を配列の外に描く。
    // 中身が入力の並べ替えでなくなると、値が消えたり増えたりして見える。
    InsertionSortVisualizer b;
    const char* in = "5 2 9 1 7 3 8 4";
    b.load("setValues", in);

    std::vector<int> expected;
    std::istringstream iss(in);
    int v;
    while (iss >> v) expected.push_back(v);
    std::sort(expected.begin(), expected.end());

    for (int i = 0; i < 500 && b.step(); i++) {
        val s = b.getState(val::object());
        int held = s["heldValue"].as<int>();
        int hole = s["holeIndex"].as<int>();

        // 持ち上げているかどうかは、空いたマスがあるかどうかと一致する
        CHECK_EQ(held >= 0, hole >= 0);

        std::vector<int> now = readArray(b);
        if (hole >= 0 && hole < (int)now.size()) {
            CHECK_EQ(now[hole], held); // 空いたマスには取り出した値が残っている
        }

        // 途中でも中身は入力の並べ替えのまま
        std::vector<int> sorted = now;
        std::sort(sorted.begin(), sorted.end());
        CHECK_EQ((int)sorted.size(), (int)expected.size());
        for (std::size_t k = 0; k < sorted.size() && k < expected.size(); k++) {
            CHECK_EQ(sorted[k], expected[k]);
        }

        // 差し込んだ手では、もう持ち上げていない
        if (s["droppedAt"].as<int>() >= 0) CHECK_EQ(held, -1);
    }
}

static void testShakerCarriesASmallValueLeftInOneScan() {
    beginTest("シェーカーは右端の小さい値を1回の左向き走査で左端まで運ぶ");

    // ここがバブルソートとの違い。バブルは1周で1つしか左へ動かせない。
    // 打ち切りをやめたので手数では差が出ない。運ばれ方そのものを見る。
    const char* in = "2 3 4 5 6 7 8 1";

    auto runUntilSettled = [](ArrayVisualizer& b, int count) {
        for (int i = 0; i < 2000; i++) {
            if (b.getState(val::object())["settledCount"].as<int>() >= count) return;
            if (!b.step()) return;
        }
    };
    auto indexOf = [](ArrayVisualizer& b, int value) {
        std::vector<int> a = readArray(b);
        for (std::size_t i = 0; i < a.size(); i++) if (a[i] == value) return (int)i;
        return -1;
    };

    // 右向きと左向きを1回ずつ終えた時点 (両端が1つずつ確定した時点)
    ShakerSortVisualizer shaker;
    shaker.load("setValues", in);
    runUntilSettled(shaker, 2);
    CHECK_EQ(indexOf(shaker, 1), 0);

    // バブルは同じだけ確定させても、1 は1つずつしか左へ来ない
    BubbleSortVisualizer bubble;
    bubble.load("setValues", in);
    runUntilSettled(bubble, 2);
    CHECK(indexOf(bubble, 1) > 0);
}



// ==========================================
// 探索
// ==========================================

// 探し終えるまで進めて、見つけた位置を返す。見つからなければ -1
static int searchFor(SearchVisualizer& b, const std::string& values, int target,
                     int* stepsOut = nullptr) {
    b.load("setValues", values);
    b.load("setTarget", std::to_string(target));
    int steps = 0;
    while (steps < 500 && b.step()) steps++;
    if (stepsOut) *stepsOut = steps;
    return b.getState(val::object())["foundAt"].as<int>();
}

static void testSearchesFindWhatIsThere() {
    beginTest("在る値を見つけ、無い値は見つからないと分かる");

    // 線形探索は並んでいなくてよい。二分探索は並んでいる入力で見る
    const char* unsorted = "5 2 9 1 7 3 8 4";
    const char* sorted   = "1 2 3 4 5 7 8 9";

    LinearSearchVisualizer lin;
    CHECK_EQ(searchFor(lin, unsorted, 5), 0); // 左端
    LinearSearchVisualizer lin2;
    CHECK_EQ(searchFor(lin2, unsorted, 4), 7); // 右端
    LinearSearchVisualizer lin3;
    CHECK_EQ(searchFor(lin3, unsorted, 7), 4);
    LinearSearchVisualizer lin4;
    CHECK_EQ(searchFor(lin4, unsorted, 99), -1); // 無い

    BinarySearchVisualizer bin;
    CHECK_EQ(searchFor(bin, sorted, 1), 0);
    BinarySearchVisualizer bin2;
    CHECK_EQ(searchFor(bin2, sorted, 9), 7);
    BinarySearchVisualizer bin3;
    CHECK_EQ(searchFor(bin3, sorted, 7), 5);
    BinarySearchVisualizer bin4;
    CHECK_EQ(searchFor(bin4, sorted, 6), -1); // 並びの中に無い
}

static void testLinearLooksAtEveryPlaceUntilItFinds() {
    beginTest("線形探索は見つけるまで左から1つずつ見る");

    // 見終わった数が、見つけた位置と一致する (見つけた場所は見終わり扱いにしない)
    LinearSearchVisualizer b;
    int steps = 0;
    CHECK_EQ(searchFor(b, "5 2 9 1 7 3 8 4", 7, &steps), 4);
    CHECK_EQ(steps, 5); // 0,1,2,3 を見て違い、4 で見つける

    // 途中でも、見終わった数と見た回数が一致する
    LinearSearchVisualizer partial;
    partial.load("setValues", "5 2 9 1 7 3 8 4");
    partial.load("setTarget", "7");
    for (int i = 1; i <= 3; i++) {
        partial.step();
        CHECK_EQ(partial.getState(val::object())["settledCount"].as<int>(), i);
    }

    // 無い値は端まで見る
    LinearSearchVisualizer missing;
    CHECK_EQ(searchFor(missing, "5 2 9 1 7 3 8 4", 99, &steps), -1);
    CHECK_EQ(steps, 8);
    CHECK_EQ(missing.getState(val::object())["settledCount"].as<int>(), 8);
}

static void testBinaryHalvesTheRange() {
    beginTest("二分探索は毎回、見る場所を半分に減らす");

    BinarySearchVisualizer b;
    b.load("setValues", "1 2 3 4 5 7 8 9");
    b.load("setTarget", "9");

    int before = b.getState(val::object())["rangeSize"].as<int>();
    CHECK_EQ(before, 8);

    while (b.step()) {
        val s = b.getState(val::object());
        if (s["foundAt"].as<int>() >= 0) break;
        int now = s["rangeSize"].as<int>();
        g_checks++;
        // 半分より多く残っていたら、捨て方が足りない
        if (now > before / 2) {
            reportFailure("見る場所が " + std::to_string(before) + " から " +
                          std::to_string(now) + " にしか減っていない");
            break;
        }
        before = now;
    }
}

static void testBinaryLooksAtFewerPlacesThanLinear() {
    beginTest("二分探索の方が線形探索より見る回数が少ない");

    // 並んでいる16個から右寄りの値を探す。線形は端まで、二分は数回で済む
    std::string values;
    for (int i = 1; i <= 16; i++) values += std::to_string(i) + " ";

    int linSteps = 0, binSteps = 0;
    LinearSearchVisualizer lin;
    CHECK_EQ(searchFor(lin, values, 15, &linSteps), 14);
    BinarySearchVisualizer bin;
    CHECK_EQ(searchFor(bin, values, 15, &binSteps), 14);
    CHECK(binSteps < linSteps);
}

static void testBinaryRunsOnUnsortedInput() {
    beginTest("並んでいない入力でも二分探索が落ちない");

    // 勝手に並べ替えない。在るのに見つからないことがあるのをそのまま見せる
    BinarySearchVisualizer b;
    b.load("setValues", "5 2 9 1 7 3 8 4");
    CHECK(!b.getState(val::object())["sorted"].as<bool>());

    int steps = 0;
    while (steps < 500 && b.step()) steps++;
    CHECK(b.getState(val::object())["finished"].as<bool>());

    // 並んでいる入力なら並んでいると分かる
    BinarySearchVisualizer ok;
    ok.load("setValues", "1 2 3 4 5 7 8 9");
    CHECK(ok.getState(val::object())["sorted"].as<bool>());
}

static void testSearchesStepBackAndHandleTinyInput() {
    beginTest("1手戻せる。値が無くても落ちない");

    for (int kind = 0; kind < 2; kind++) {
        std::unique_ptr<SearchVisualizer> a(
            kind == 0 ? (SearchVisualizer*)new LinearSearchVisualizer()
                      : (SearchVisualizer*)new BinarySearchVisualizer());
        std::unique_ptr<SearchVisualizer> c(
            kind == 0 ? (SearchVisualizer*)new LinearSearchVisualizer()
                      : (SearchVisualizer*)new BinarySearchVisualizer());

        a->load("setValues", "1 2 3 4 5 7 8 9");
        a->load("setTarget", "9");
        c->load("setValues", "1 2 3 4 5 7 8 9");
        c->load("setTarget", "9");

        a->step();
        c->step();
        c->step();
        c->stepBack();
        val sa = a->getState(val::object()), sc = c->getState(val::object());
        CHECK_EQ(sa["settledCount"].as<int>(), sc["settledCount"].as<int>());
        CHECK_EQ(sa["foundAt"].as<int>(), sc["foundAt"].as<int>());

        // 値が1つも無いとき
        std::unique_ptr<SearchVisualizer> empty(
            kind == 0 ? (SearchVisualizer*)new LinearSearchVisualizer()
                      : (SearchVisualizer*)new BinarySearchVisualizer());
        empty->load("setValues", "");
        empty->runToEnd();
        val se = empty->getState(val::object());
        CHECK(se["finished"].as<bool>());
        CHECK_EQ(se["foundAt"].as<int>(), -1);
        empty->stepBack(); // 戻せないときに何も壊さない
    }
}

// ==========================================
// スタック / キュー / デック
// ==========================================

// 出てきた値を出た順に集める。取り出した値は画面に残らないので、
// 1手ずつ進めながら「その手で出た値」を読む
static std::vector<int> runOps(DequeVisualizer& b, const std::string& ops) {
    b.load("setValues", ops);
    std::vector<int> out;
    for (int i = 0; i < 200 && b.step(); i++) {
        int v = b.getState(val::object())["poppedValue"].as<int>();
        if (v >= 0) out.push_back(v);
    }
    return out;
}

// 入れ物の中身を左から読む
static std::vector<int> readHeld(DequeVisualizer& b) {
    val held = b.getState(val::object())["held"];
    std::vector<int> out;
    for (int i = 0; i < held["length"].as<int>(); i++) {
        out.push_back(held[i].as<int>());
    }
    return out;
}

static void checkOrder(const char* name, const std::vector<int>& got,
                       const std::vector<int>& want) {
    CHECK_EQ((int)got.size(), (int)want.size());
    for (std::size_t i = 0; i < got.size() && i < want.size(); i++) {
        g_checks++;
        if (got[i] != want[i]) {
            reportFailure(std::string(name) + " の " + std::to_string(i) +
                          " 番目に出たのが " + std::to_string(got[i]) + " (期待は " +
                          std::to_string(want[i]) + ")");
            return;
        }
    }
}

static void testSameOpsGiveDifferentOrder() {
    beginTest("同じ操作の並びでも、取り出す端が違えば出る順が変わる");

    // ここがこのページの見どころ。出る順を見れば LIFO と FIFO の違いが分かる
    const char* ops = "push 5 push 2 pop push 9 pop pop";

    DequeVisualizer stack(DequeVisualizer::Stack);
    checkOrder("スタック", runOps(stack, ops), {2, 9, 5}); // 後に入れたものが先に出る

    DequeVisualizer queue(DequeVisualizer::Queue);
    checkOrder("キュー", runOps(queue, ops), {5, 2, 9}); // 先に入れたものが先に出る
}

static void testDequeUsesBothEnds() {
    beginTest("デックは左右どちらの端からも出し入れできる");

    DequeVisualizer d(DequeVisualizer::Deque);
    // 入れ終わった時点で中身は [2, 5, 9]
    checkOrder("デック", runOps(d, "pushR 5 pushL 2 pushR 9 popL popR popL"), {2, 9, 5});

    // 右だけ使えばスタックと同じ、右で入れて左で出せばキューと同じ
    DequeVisualizer asStack(DequeVisualizer::Deque);
    checkOrder("右だけ", runOps(asStack, "pushR 1 pushR 2 pushR 3 popR popR popR"),
               {3, 2, 1});
    DequeVisualizer asQueue(DequeVisualizer::Deque);
    checkOrder("右で入れて左で出す",
               runOps(asQueue, "pushR 1 pushR 2 pushR 3 popL popL popL"), {1, 2, 3});
}

static void testHeldValuesStayPackedToTheLeft() {
    beginTest("入れ物の中身が左から詰まっている");

    // 左端から出したあと、残りが左へ詰まる。詰め忘れると空きが挟まる
    DequeVisualizer q(DequeVisualizer::Queue);
    q.load("setValues", "push 5 push 2 push 9 pop pop");
    for (int i = 0; i < 4; i++) q.step();
    checkOrder("左から出したあと", readHeld(q), {2, 9});

    // 左から入れると、入っていたものが右へずれる
    DequeVisualizer d(DequeVisualizer::Deque);
    d.load("setValues", "pushR 5 pushR 2 pushL 9");
    for (int i = 0; i < 3; i++) d.step();
    checkOrder("左から入れたあと", readHeld(d), {9, 5, 2});
}

// 節点が今いる x。入れ替えは今いる座標も入れ替えるので、
// 動く前にどこに居たかがここに残る
static float stateX(const val& s, int i) {
    return s["nodes"][(std::size_t)i * GraphData::NODE_STRIDE].as<float>();
}

// そのマスが描かれているか
static bool isDrawn(DequeVisualizer& b, int node) {
    val hidden = b.getState(val::object())["hiddenSlots"];
    for (int i = 0; i < hidden["length"].as<int>(); i++) {
        if (hidden[i].as<int>() == node) return false;
    }
    return true;
}

// 描かれているマスの番号
static std::vector<int> drawnCells(const val& s) {
    val hidden = s["hiddenSlots"];
    std::vector<int> out;
    for (int i = 0; i < s["rowSize"].as<int>(); i++) {
        bool skip = false;
        for (int k = 0; k < hidden["length"].as<int>(); k++) {
            if (hidden[k].as<int>() == i) skip = true;
        }
        if (!skip) out.push_back(i);
    }
    return out;
}

static void testOnlyTheHeldCellsAreDrawn() {
    beginTest("並んでいるマスの数が、入っている数と一致する");

    // 空のマスを先に並べると、入れ物の大きさが決まっているように見える
    DequeVisualizer q(DequeVisualizer::Queue);
    q.load("setValues", "push 5 push 2 push 9 pop");
    CHECK_EQ((int)drawnCells(q.getState(val::object())).size(), 0); // 最初は空

    for (int i = 1; i <= 3; i++) {
        q.step();
        CHECK_EQ((int)drawnCells(q.getState(val::object())).size(), i);
    }

    q.step(); // 取り出す。出たマスがその手だけ外に見えるので、2 + 1
    val s = q.getState(val::object());
    CHECK_EQ(s["heldCount"].as<int>(), 2);
    CHECK_EQ((int)drawnCells(s).size(), 3);
}

static void testCellsEnterAndLeaveFromOutside() {
    beginTest("マスは入れ物の外から入り、外へ出ていく");

    // 中に湧いて消えるのではなく、外から出入りする。ここが見どころ
    DequeVisualizer q(DequeVisualizer::Queue);
    q.load("setValues", "push 5 pop");
    val s0 = q.getState(val::object());
    int rowSize = s0["rowSize"].as<int>();
    int hL = 0, hR = rowSize - 1;
    float outsideRight = stateX(s0, hR);
    float insideFirst = stateX(s0, 1); // 入れ物の左端

    q.step(); // 右の外から入る
    CHECK_NEAR(stateX(q.getState(val::object()), 1), outsideRight, 0.01f);

    // 配置を収束させて入れ物へ収める。step だけでは動いた先へ寄らない
    for (int i = 0; i < 300 && !q.prepare(); i++) {}
    CHECK_NEAR(stateX(q.getState(val::object()), 1), insideFirst, 0.01f);

    q.step(); // 左の外へ出る
    val out = q.getState(val::object());
    CHECK_NEAR(stateX(out, hL), insideFirst, 0.01f); // 入れ物の位置から動き出す
    for (int i = 0; i < 300 && !q.prepare(); i++) {}
    // 落ち着く先は入れ物の外。左端より左にある
    g_checks++;
    val settled = q.getState(val::object());
    if (!(stateX(settled, hL) < insideFirst - 1.0f)) {
        reportFailure("出たマスが入れ物の外へ動いていない");
    }
}

// 2つ入れたところまで進めて、配置を落ち着かせる
static void settleTwoPushes(DequeVisualizer& b, const std::string& ops) {
    b.load("setValues", ops);
    b.step();
    b.step();
    for (int i = 0; i < 300 && !b.prepare(); i++) {}
}

static void testOutsideSitsJustBeyondTheHeldCells() {
    beginTest("入れ物の外は、使っているマスのすぐ外にある");

    // 使っていないマスを畳まないと、外が入れ物の上限のぶんだけ遠くなる。
    // 遠いと、入ってくるマスがどこから来たのか読めない
    DequeVisualizer wide(DequeVisualizer::Stack), tight(DequeVisualizer::Stack);
    settleTwoPushes(wide,  "push 1 push 2 push 3 push 4 pop pop pop"); // 上限4
    settleTwoPushes(tight, "push 1 push 2 pop pop");                   // 上限2

    val w = wide.getState(val::object()), t = tight.getState(val::object());
    float wideGap  = stateX(w, w["rowSize"].as<int>() - 1) - stateX(w, 2);
    float tightGap = stateX(t, t["rowSize"].as<int>() - 1) - stateX(t, 2);
    CHECK_NEAR(wideGap, tightGap, 0.01f);

    // 外は、隣り合うマスより離れている。同じ間隔だと入れ物の一部に見える
    float cellStep = stateX(t, 2) - stateX(t, 1);
    g_checks++;
    if (!(tightGap > cellStep + 1.0f)) {
        reportFailure("外のマスが入れ物と同じ間隔で並んでいる (" +
                      std::to_string(tightGap) + " と " +
                      std::to_string(cellStep) + ")");
    }
}

static void testViewKeepsTheHeldCellsCentered() {
    beginTest("画面に収める範囲の真ん中に、入れ物が来る");

    // 中心が動かないと、マスが増えたぶんだけ端が画面からはみ出す。
    // 幅の狭い画面では、入れたばかりのマスが見切れていた
    DequeVisualizer b(DequeVisualizer::Deque);
    b.load("setValues", "pushR 5 pushL 2 pushR 9 popL popR popL");

    for (int n = 0; n < 6; n++) {
        b.step();
        for (int i = 0; i < 300 && !b.prepare(); i++) {}

        val s = b.getState(val::object());
        std::vector<int> shown = drawnCells(s);
        if (shown.empty()) continue;

        float cellLo = stateX(s, shown.front()), cellHi = cellLo;
        for (int node : shown) {
            cellLo = std::min(cellLo, stateX(s, node));
            cellHi = std::max(cellHi, stateX(s, node));
        }
        val box = s["viewBounds"];
        float boxMid = (box[0].as<float>() + box[2].as<float>()) / 2.0f;
        CHECK_NEAR(boxMid, (cellLo + cellHi) / 2.0f, 0.01f);
    }
}

static void testViewSizeHoldsForSmallContainers() {
    beginTest("5個までは、画面に収める幅が変わらない");

    // 1手ごとに拡大率が変わると、マスの大きさが毎回変わって読みづらい。
    // はじめから5個ぶんの広さを取っておき、超えたときだけ広げる
    DequeVisualizer b(DequeVisualizer::Stack);
    b.load("setValues", "push 1 push 2 push 3 push 4 push 5 push 6 push 7");

    float first = 0.0f;
    for (int n = 1; n <= 7; n++) {
        b.step();
        val box = b.getState(val::object())["viewBounds"];
        float width = box[2].as<float>() - box[0].as<float>();
        if (n == 1) first = width;

        if (n <= 5) {
            CHECK_NEAR(width, first, 0.01f);
        } else {
            g_checks++;
            if (width <= first + 1.0f) {
                reportFailure(std::to_string(n) +
                              " 個入っても幅が広がらない (入り切らない)");
            }
        }
    }
}

static void testPoppedCellLeavesTheScreen() {
    beginTest("取り出したマスは、出ていく動きを見せてから消える");

    // 次の手まで残すと、同じ端から入ってくる値と見分けがつかない。
    // スタックの "pop push 1" で、出たマスが戻ってきたように見えていた
    DequeVisualizer b(DequeVisualizer::Stack);
    b.load("setValues", "push 5 pop push 1 pop");
    int hR = b.getState(val::object())["rowSize"].as<int>() - 1;

    // 入れる / 取り出す を2回。2回目も同じように消えないと、
    // 数え直しを忘れていることになる
    for (int round = 0; round < 2; round++) {
        b.step(); // 入れる
        // 入れた値を落ち着かせてから出す。動く前の位置が合っていないと、
        // 出ていく距離が測れない (画面では1手ごとに落ち着く)
        for (int i = 0; i < 300 && !b.prepare(); i++) {}

        b.step(); // 右の外へ出す
        val popped = b.getState(val::object());
        CHECK_EQ(popped["poppedValue"].as<int>(), round == 0 ? 5 : 1);
        g_checks++;
        if (!isDrawn(b, hR)) {
            reportFailure("出たその手なのに、外のマスが描かれていない");
        }

        // 消えるまでのフレーム数。**次の手が来る前に消えていないといけない。**
        // 既定の再生間隔は 300ms で、60fps なら 18 フレームにあたる
        int frames = 0;
        while (frames < 300 && isDrawn(b, hR)) {
            b.prepare();
            frames++;
        }
        g_checks++;
        if (frames < 5) {
            reportFailure("出ていく動きが " + std::to_string(frames) + " フレームしかない");
        }
        g_checks++;
        if (frames > 14) {
            reportFailure("消えるまで " + std::to_string(frames) +
                          " フレームかかる (再生の間隔 18 フレームに間に合わない)");
        }
    }

    CHECK_EQ(b.getState(val::object())["poppedCount"].as<int>(), 2);
}

static void testEmptyPopDoesNothing() {
    beginTest("空なのに取り出そうとしても何も起きない");

    DequeVisualizer b(DequeVisualizer::Stack);
    b.load("setValues", "pop push 5 pop pop");

    b.step(); // 1手目は空のまま取り出そうとする
    val s = b.getState(val::object());
    CHECK(s["emptyPop"].as<bool>());
    CHECK_EQ(s["poppedCount"].as<int>(), 0);
    CHECK_EQ(s["heldCount"].as<int>(), 0);

    checkOrder("空の取り出しを含む並び", runOps(b, "pop push 5 pop pop"), {5});
}

static void testNodesFitTheOperations() {
    beginTest("節点の数が、同時に入る最大の数に足りている");

    // 節点は消せないので要りうるぶんだけ作る。使わないものは畳んで見せない
    DequeVisualizer b(DequeVisualizer::Queue);
    b.load("setValues", "push 1 pop push 2 pop push 3 pop"); // 同時には1個まで
    CHECK_EQ(b.getState(val::object())["nodeCount"].as<int>(), 3); // 入れ物1つと外2つ

    DequeVisualizer deep(DequeVisualizer::Stack);
    deep.load("setValues", "push 1 push 2 push 3 push 4 pop"); // 同時に4個
    CHECK_EQ(deep.getState(val::object())["nodeCount"].as<int>(), 6);
}

static void testDequeStepMatchesRunToEndAndStepsBack() {
    beginTest("1手ずつ進めた結果が一気に実行と一致し、1手戻せる");

    const char* ops = "push 5 push 2 pop push 9 pop pop";
    for (int kind = 0; kind < 3; kind++) {
        DequeVisualizer::Kind k = kind == 0 ? DequeVisualizer::Stack
                                 : kind == 1 ? DequeVisualizer::Queue
                                             : DequeVisualizer::Deque;
        DequeVisualizer stepwise(k), atOnce(k);
        stepwise.load("setValues", ops);
        for (int i = 0; i < 200 && stepwise.step(); i++) {}
        atOnce.load("setValues", ops);
        atOnce.runToEnd();
        val a = stepwise.getState(val::object()), c = atOnce.getState(val::object());
        CHECK_EQ(a["opIndex"].as<int>(), c["opIndex"].as<int>());
        CHECK_EQ(a["poppedCount"].as<int>(), c["poppedCount"].as<int>());
        checkOrder("1手ずつ", readHeld(stepwise), readHeld(atOnce));

        // 1手進めて戻すと元に戻る
        DequeVisualizer before(k), after(k);
        before.load("setValues", ops);
        after.load("setValues", ops);
        for (int i = 0; i < 3; i++) before.step();
        for (int i = 0; i < 4; i++) after.step();
        after.stepBack();
        val sb = before.getState(val::object()), sa = after.getState(val::object());
        CHECK_EQ(sb["opIndex"].as<int>(), sa["opIndex"].as<int>());
        CHECK_EQ(sb["heldCount"].as<int>(), sa["heldCount"].as<int>());
        checkOrder("戻したあと", readHeld(before), readHeld(after));
    }
}

static void testDequeHandlesEmptyInput() {
    beginTest("操作が1つも無くても落ちない");

    DequeVisualizer b(DequeVisualizer::Deque);
    b.load("setValues", "");
    b.runToEnd();
    val s = b.getState(val::object());
    CHECK(s["finished"].as<bool>());
    CHECK_EQ(s["poppedCount"].as<int>(), 0);
    CHECK_EQ(s["heldCount"].as<int>(), 0);

    b.stepBack(); // 戻せないときに何も壊さない
    CHECK(b.getState(val::object())["finished"].as<bool>());
}


// ==========================================
// バケットソート
// ==========================================

// 頻度配列を読む。2段目の先頭から RANGE 個。1段の幅は配列の数と RANGE の大きい方
static int bucketWidth(const val& s) {
    return std::max(s["rowSize"].as<int>(), BucketSortVisualizer::RANGE);
}

// 頻度配列の先頭の節点。配列の下の真ん中に来るよう、余りを左にも置いてある
static int bucketCountStart(const val& s) {
    int width = bucketWidth(s);
    return width + (width - BucketSortVisualizer::RANGE) / 2;
}

static std::vector<int> readCounts(BucketSortVisualizer& b) {
    val s = b.getState(val::object());
    val nodes = s["nodes"];
    int start = bucketCountStart(s);
    std::vector<int> out;
    for (int v = 0; v < BucketSortVisualizer::RANGE; v++) {
        out.push_back((int)nodes[(std::size_t)(start + v) * GraphData::NODE_STRIDE + 2]
                          .as<float>());
    }
    return out;
}

static void testBucketCountsMoreValuesThanTheRange() {
    beginTest("配列の数が値の範囲より多くても、全部数える");

    // 配列の数と値の範囲は無関係。1段の幅を範囲に固定すると、範囲より長い配列の
    // 後半に頻度配列が重なり、後半が数えられない
    BucketSortVisualizer b;
    std::string values;
    for (int i = 0; i < 20; i++) values += std::to_string((i * 7) % 10) + " "; // 各値が2つ
    b.load("setValues", values);
    // 2段ぶんの節点がある (幅を範囲に固定すると、2段目が無くなる)
    val s0 = b.getState(val::object());
    CHECK_EQ(s0["nodeCount"].as<int>(), 2 * bucketWidth(s0));
    if (s0["nodeCount"].as<int>() != 2 * bucketWidth(s0)) return;
    for (int i = 0; i < 20; i++) b.step(); // 数える

    std::vector<int> counts = readCounts(b);
    int total = 0;
    for (int c : counts) total += c;
    CHECK_EQ(total, 20);
    checkOrder("頻度", counts, {2, 2, 2, 2, 2, 2, 2, 2, 2, 2});

    b.runToEnd();
    checkOrder("配列", readArray(b), {0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9});

    // 頻度配列は配列の下の真ん中に来る (左に寄らない)
    val s = b.getState(val::object());
    float arrayMid = (stateX(s, 0) + stateX(s, 19)) / 2.0f;
    int start = bucketCountStart(s);
    float countMid = (stateX(s, start) + stateX(s, start + 9)) / 2.0f;
    CHECK_NEAR(countMid, arrayMid, 0.01f);
}

static void testBucketCountsEveryValue() {
    beginTest("数え終えると、頻度配列が値ごとの個数になる");

    BucketSortVisualizer b;
    b.load("setValues", "7 3 9 7 0 2 3 5 7 1");
    for (int i = 0; i < 10; i++) {
        b.step();
        val s = b.getState(val::object());
        CHECK_EQ(s["countedTotal"].as<int>(), i + 1);
        CHECK_EQ(s["emptySlots"]["length"].as<int>(), i + 1); // 数えたマスは空く
    }
    std::vector<int> counts = readCounts(b);
    std::vector<int> want(BucketSortVisualizer::RANGE, 0);
    want[7] = 3; want[3] = 2; want[9] = 1; want[0] = 1; want[2] = 1; want[5] = 1; want[1] = 1;
    checkOrder("頻度", counts, want);
    CHECK_EQ(std::string(b.getState(val::object())["phase"].as<std::string>()),
             std::string("count"));
}

static void testBucketExpandsVisitingEveryIndex() {
    beginTest("展開は頻度配列を左から1つずつ見て、頻度 0 の添字も1手かける");

    // 見た添字を飛ばすと、走査していることが分からない
    BucketSortVisualizer b;
    b.load("setValues", "7 3 7");
    for (int i = 0; i < 3; i++) b.step(); // 数える

    int zeros = 0, writes = 0, lastAt = -1;
    std::vector<int> outOrder;
    while (b.step()) {
        val s = b.getState(val::object());
        int at = s["expandAt"].as<int>();
        g_checks++;
        if (at >= 0 && at < lastAt) reportFailure("添字が戻った");
        if (at >= 0) lastAt = at;
        if (s["sawZero"].as<bool>()) zeros++;
        if (s["written"].as<int>() >= 0) { writes++; outOrder.push_back(s["written"].as<int>()); }
    }
    CHECK_EQ(writes, 3);
    CHECK_EQ(zeros, BucketSortVisualizer::RANGE - 2); // 3 と 7 以外の 8 個
    checkOrder("書き出した順", outOrder, {3, 7, 7});
    checkOrder("配列", readArray(b), {3, 7, 7});
}

static void testBucketNeverCompares() {
    beginTest("比べる手が1つも無い");

    // 入れ替えが起きたら、それは比較で並べている
    BucketSortVisualizer b;
    b.load("setValues", "9 3 1 7 5 1 9 5 5 5");
    int steps = 0;
    while (steps < 500 && b.step()) {
        steps++;
        val s = b.getState(val::object());
        g_checks++;
        if (s["swapped"].as<bool>() && (s["counted"].as<int>() < 0 && s["written"].as<int>() < 0)) {
            reportFailure("値を入れ替えている");
            break;
        }
    }
    // 手数は 数える n + 展開で見る添字 RANGE + 書き出し n - 頻度 0 でない添字の数
    // = 10 + 10 + 10 - 5 = 25 (違う値は 1 3 5 7 9 の 5 種類)
    CHECK_EQ(steps, 25);
}

static void testBucketSettlesAsItWrites() {
    beginTest("書き出した範囲が左から確定していく");

    BucketSortVisualizer b;
    b.load("setValues", "2 0 2 1");
    for (int i = 0; i < 4; i++) b.step();
    int settledBefore = b.getState(val::object())["settledCount"].as<int>();
    CHECK_EQ(settledBefore, 0);

    int written = 0;
    while (b.step()) {
        val s = b.getState(val::object());
        if (s["written"].as<int>() >= 0) written++;
        CHECK_EQ(s["settledCount"].as<int>(), written);
    }
    CHECK_EQ(written, 4);
}

static void testBucketClampsOutOfRange() {
    beginTest("範囲の外の値は端に寄せる");

    // 頻度配列に置き場が無いので、そのままでは数えられない
    BucketSortVisualizer b;
    checkOrder("端に寄せる", sortWith(b, "42 -5 3 100"), {0, 3, 9, 9});
}

static void testBucketLabelsAreTheIndices() {
    beginTest("頻度配列の上に、添字 0〜9 の見出しが出る");

    BucketSortVisualizer b;
    val s = b.getState(val::object());
    val labels = s["labels"];
    CHECK_EQ(labels["length"].as<int>(), BucketSortVisualizer::RANGE);
    CHECK_EQ(std::string(labels[0]["text"].as<std::string>()), std::string("0"));
    CHECK_EQ(std::string(labels[9]["text"].as<std::string>()), std::string("9"));
    // 見出しの x は、その添字のマスの x と揃う
    int slot = bucketCountStart(s) + 5;
    CHECK_NEAR(labels[5]["x"].as<float>(),
               s["nodes"][(std::size_t)slot * GraphData::NODE_STRIDE].as<float>(), 0.01f);
}

static void testBucketRandomAllowsDuplicates() {
    beginTest("ランダム生成は同じ値が混ざる");

    // 20 個を 0〜9 から選ぶ。重複しない生成では作れない数
    BucketSortVisualizer b;
    bool duplicated = false;
    for (int trial = 0; trial < 20 && !duplicated; trial++) {
        b.load("genRandom", "20");
        std::vector<int> vs = readArray(b);
        std::sort(vs.begin(), vs.end());
        duplicated = std::adjacent_find(vs.begin(), vs.end()) != vs.end();
    }
    CHECK(duplicated);
}


// ==========================================
// 基数ソート
// ==========================================

// 別配列 (下の段) を読む
static std::vector<int> readWork(RadixSortVisualizer& b, int count) {
    val s = b.getState(val::object());
    int n = s["rowSize"].as<int>();
    val nodes = s["nodes"];
    std::vector<int> out;
    for (int i = 0; i < count; i++) {
        out.push_back((int)nodes[(std::size_t)(n + i) * GraphData::NODE_STRIDE + 2].as<float>());
    }
    return out;
}

// 1ビットぶん (0 を移す → 1 を移す → まとめて戻す) 進める。
// 戻す手でビットが進むので、pass が変わった手 (= 戻した手) で止める
static void runOnePass(RadixSortVisualizer& b) {
    int startPass = b.getState(val::object())["pass"].as<int>();
    for (int i = 0; i < 500 && b.step(); i++) {
        val s = b.getState(val::object());
        if (s["finished"].as<bool>() || s["pass"].as<int>() != startPass) return;
    }
}

static void testRadixMovesZerosThenOnesStably() {
    beginTest("0 は見つけたそばから別配列の左へ、残った 1 はその後ろへ、入力の順のまま移す");

    // 安定でなければ 12 10 が 10 12 になりうる。ここが基数ソートの要
    RadixSortVisualizer b;
    b.load("setValues", "5 12 3 10 7 1 14 6 9 2");
    int moved = 0, kept = 0;
    for (int i = 0; i < 10; i++) {
        b.step();
        val s = b.getState(val::object());
        if (s["placed"].as<bool>()) moved++;
        if (s["looked"].as<bool>()) kept++;
    }
    CHECK_EQ(moved, 5); // 0 はその場で移る
    CHECK_EQ(kept, 5);  // 1 は残る
    CHECK_EQ(b.getState(val::object())["zeros"].as<int>(), 5);
    checkOrder("0 を移したあとの別配列", readWork(b, 5), {12, 10, 14, 6, 2});

    for (int i = 0; i < 5; i++) b.step(); // 残った 1 を移す
    checkOrder("別配列", readWork(b, 10), {12, 10, 14, 6, 2, 5, 3, 7, 1, 9});

    b.step(); // まとめて戻す (1手)
    CHECK(b.getState(val::object())["copied"].as<bool>());
    checkOrder("元の配列", readArray(b), {12, 10, 14, 6, 2, 5, 3, 7, 1, 9});
}

static void testRadixLaterPassKeepsEarlierOrder() {
    beginTest("上のビットでまわしても、同じビットの中で下のビットの順が崩れない");

    RadixSortVisualizer b;
    b.load("setValues", "11 9 15 13");
    b.runToEnd();
    checkOrder("最終", readArray(b), {9, 11, 13, 15});

    // 4 つとも下から 4 ビット目が 1。最後の回は全部「残った 1」として、
    // それまでの順のまま置かれる
    RadixSortVisualizer c;
    c.load("setValues", "11 9 15 13");
    for (int i = 0; i < 3; i++) runOnePass(c);
    for (int i = 0; i < 8; i++) c.step(); // 見て残す 4 + 1 を移す 4
    checkOrder("別配列", readWork(c, 4), {9, 11, 13, 15});
}

static void testRadixRunsEveryBitEvenWhenAllValuesShareIt() {
    beginTest("全部の値が同じビットでも 4 回まわる");

    // 1回で並んでも、ビットの数だけまわす。飛ばすと「ビットごとにまわす」ことが見えない
    RadixSortVisualizer b;
    b.load("setValues", "1 0 1 0");
    int steps = 0;
    int lastPass = -1;
    while (steps < 500 && b.step()) {
        steps++;
        lastPass = std::max(lastPass, b.getState(val::object())["pass"].as<int>());
    }
    CHECK_EQ(lastPass, RadixSortVisualizer::DIGITS - 1);
    // 1回の手数 = 見る n + 残った 1 を移す数 + まとめて戻す 1。
    // 1ビット目は 1 が2つ: 4 + 2 + 1 = 7。残りの3回は全部 0: 4 + 0 + 1 = 5
    CHECK_EQ(steps, 7 + 5 * 3);
}

static void testRadixNeverCompares() {
    beginTest("比べる手が1つも無い");

    // 2つの値を見る手が無い。焦点は常に1つ
    RadixSortVisualizer b;
    b.load("setValues", "5 12 3 10 7 1");
    while (b.step()) {
        val s = b.getState(val::object());
        g_checks++;
        if (s["focusB"].as<int>() >= 0) { reportFailure("2つの値を見ている"); break; }
    }
}

static void testRadixSettlesOnlyWhenTheLastPassCopiesBack() {
    beginTest("確定 (灰) は最後のビットをまとめて戻す1手で全部つく");

    RadixSortVisualizer b;
    b.load("setValues", "5 12 3");
    for (int i = 0; i < RadixSortVisualizer::DIGITS - 1; i++) runOnePass(b);
    CHECK_EQ(b.getState(val::object())["settledCount"].as<int>(), 0);

    // 最後の回。戻す手の直前まで 0 で、戻した手で 3
    int before = 0;
    while (b.step()) {
        val s = b.getState(val::object());
        if (s["copied"].as<bool>()) {
            CHECK_EQ(before, 0);
            CHECK_EQ(s["settledCount"].as<int>(), 3);
            CHECK(s["finished"].as<bool>());
            break;
        }
        before = s["settledCount"].as<int>();
    }
}

static void testRadixDigitFocusFollowsThePass() {
    beginTest("下線を引くビットが 0 → 1 → 2 → 3 → 無し と移り、2進で書く");

    RadixSortVisualizer b;
    b.load("setValues", "5 12");
    val s0 = b.getState(val::object());
    CHECK_EQ(s0["digitBase"].as<int>(), 2);
    CHECK_EQ(s0["digitCount"].as<int>(), RadixSortVisualizer::DIGITS);
    CHECK_EQ(s0["digitFocus"].as<int>(), 0);
    for (int bit = 1; bit < RadixSortVisualizer::DIGITS; bit++) {
        runOnePass(b); // 戻した手で次のビットに移る
        CHECK_EQ(b.getState(val::object())["digitFocus"].as<int>(), bit);
    }
    b.runToEnd();
    CHECK_EQ(b.getState(val::object())["digitFocus"].as<int>(), -1);
}

static void testRadixMovesOnlyTheValue() {
    beginTest("配置するとき、動くのは値だけで空いたマスは動かない");

    // 座標まで入れ替えると、空の箱が別配列の位置から戻ってくるように見える
    RadixSortVisualizer b;
    b.load("setValues", "12 5");
    val before = b.getState(val::object());
    float cellX = stateX(before, 0);
    float cellY = before["nodes"][1].as<float>();

    b.step(); // 12 (ビット 0) をその場で別配列へ
    val after = b.getState(val::object());
    CHECK(after["placed"].as<bool>());
    CHECK_NEAR(stateX(after, 0), cellX, 0.01f);
    CHECK_NEAR(after["nodes"][1].as<float>(), cellY, 0.01f);
}

static void testRadixHandlesTwentyValues() {
    beginTest("20 個でも全部並ぶ");

    RadixSortVisualizer b;
    std::string values;
    for (int i = 0; i < 20; i++) values += std::to_string((i * 7) % 16) + " ";
    std::vector<int> out = sortWith(b, values);
    CHECK_EQ((int)out.size(), 20);
    for (std::size_t i = 1; i < out.size(); i++) {
        g_checks++;
        if (out[i - 1] > out[i]) { reportFailure("並んでいない"); break; }
    }
}

static void testRadixClampsOutOfRange() {
    beginTest("範囲の外の値は 0〜15 に寄せる");

    RadixSortVisualizer b;
    checkOrder("端に寄せる", sortWith(b, "150 -5 4"), {0, 4, 15});
}

static void testRadixRandomAllowsDuplicates() {
    beginTest("ランダム生成は同じ値が混ざる");

    // 20 個を 0〜15 から選ぶので、重複しない生成では作れない
    RadixSortVisualizer b;
    b.load("genRandom", "20");
    std::vector<int> vs = readArray(b);
    CHECK_EQ((int)vs.size(), 20);
    std::sort(vs.begin(), vs.end());
    CHECK(std::adjacent_find(vs.begin(), vs.end()) != vs.end());
}

// ==========================================
// クラスカル法
// ==========================================

// 5 頂点 7 辺。最小全域木は 0-1(1) 1-2(2) 2-3(3) 3-4(4) = 10。
// 同じ重み 4 の辺が 2 本 (番号 3 と 4) あり、番号順に見る
static const char* KRUSKAL_GRAPH =
    "custom 1 0 0 1\n5 7\n0 1 1\n1 2 2\n2 3 3\n3 4 4\n0 4 4\n0 2 5\n1 3 6\n";

static std::vector<int> edgeStatusOf(KruskalVisualizer& k) {
    return valToVector(k.getState(progressParams())["edgeStatus"]);
}

static void testKruskalLooksAtEdgesInWeightOrder() {
    beginTest("辺は重みの昇順に見る。同じ重みは番号順");

    KruskalVisualizer k;
    k.load("horizontal", KRUSKAL_GRAPH);
    checkOrder("並び", valToVector(k.getState(progressParams())["edgeOrder"]), {0, 1, 2, 3, 4, 5, 6});

    // 番号を入れ替えても重みの順になる
    KruskalVisualizer r;
    r.load("horizontal", "custom 1 0 0 1\n3 3\n0 1 9\n1 2 1\n0 2 5\n");
    checkOrder("並び", valToVector(r.getState(progressParams())["edgeOrder"]), {1, 2, 0});
    r.step();
    CHECK_EQ(r.getState(val::object())["current"].as<int>(), 1);
}

static void testKruskalTakesTwoStepsPerEdge() {
    beginTest("1本の辺は「見る」「決める」の2手");

    KruskalVisualizer k;
    k.load("horizontal", KRUSKAL_GRAPH);
    CHECK(k.step());
    val s = k.getState(progressParams());
    CHECK_EQ(s["looking"].as<bool>(), true);
    CHECK_EQ(s["current"].as<int>(), 0);
    CHECK_EQ((int)s["edges"][0 * GraphData::EDGE_STRIDE + 3].as<float>(), (int)EDGE_ACTIVE);
    CHECK_EQ(edgeStatusOf(k)[0], 0);

    CHECK(k.step());
    s = k.getState(progressParams());
    CHECK_EQ(s["looking"].as<bool>(), false);
    CHECK_EQ(s["decision"].as<std::string>(), std::string("accept"));
    CHECK_EQ((int)s["edges"][0 * GraphData::EDGE_STRIDE + 3].as<float>(), (int)EDGE_TREE);
    CHECK_EQ(s["treeEdges"].as<int>(), 1);
}

static void testKruskalRejectsEdgesThatCloseACycle() {
    beginTest("両端が別の木なら採用、同じ木なら却下");

    KruskalVisualizer k;
    k.load("horizontal", KRUSKAL_GRAPH);
    // 0-1, 1-2, 2-3, 3-4 まで採用 (8 手)。次の 0-4 (番号 4) は閉路
    for (int i = 0; i < 8; i++) k.step();
    CHECK_EQ(k.getState(val::object())["treeEdges"].as<int>(), 4);
    k.step();
    k.step();
    val s = k.getState(progressParams());
    CHECK_EQ(s["decision"].as<std::string>(), std::string("reject"));
    CHECK_EQ(s["current"].as<int>(), 4);
    CHECK_EQ(edgeStatusOf(k)[4], 2);
    CHECK_EQ((int)s["edges"][4 * GraphData::EDGE_STRIDE + 3].as<float>(), (int)EDGE_VISITED);
    CHECK_EQ(s["treeEdges"].as<int>(), 4);
}

static void testKruskalFindsMinimumSpanningTree() {
    beginTest("合計が最小全域木と一致し、採用は V-1 本");

    KruskalVisualizer k;
    k.load("horizontal", KRUSKAL_GRAPH);
    k.runToEnd();
    val s = k.getState(progressParams());
    CHECK_EQ(s["treeEdges"].as<int>(), 4);
    CHECK_NEAR(s["treeWeight"].as<float>(), 10.0f, 1e-6f);
    CHECK_EQ(s["setCount"].as<int>(), 1);
    checkOrder("辺の状態", edgeStatusOf(k), {1, 1, 1, 1, 2, 2, 2});
}

static void testKruskalLooksAtEveryEdge() {
    beginTest("V-1 本そろった後も残りの辺を全部見て却下する");

    KruskalVisualizer k;
    k.load("horizontal", KRUSKAL_GRAPH);
    int steps = 0;
    while (k.step()) steps++;
    CHECK_EQ(steps, 14); // 7 辺 × 2 手
    CHECK(k.getState(val::object())["finished"].as<bool>());
    std::vector<int> status = edgeStatusOf(k);
    CHECK(std::none_of(status.begin(), status.end(), [](int x) { return x == 0; }));
}

static void testKruskalOnDisconnectedGraphMakesAForest() {
    beginTest("非連結なら採用は V − 成分数 本");

    KruskalVisualizer k;
    k.load("horizontal", "custom 1 0 0 1\n6 4\n0 1 1\n1 2 1\n0 2 1\n3 4 2\n");
    k.runToEnd();
    val s = k.getState(val::object());
    CHECK_EQ(s["treeEdges"].as<int>(), 3); // 成分は {0,1,2} {3,4} {5}
    CHECK_EQ(s["setCount"].as<int>(), 3);
    CHECK_NEAR(s["treeWeight"].as<float>(), 4.0f, 1e-6f);
}

static void testKruskalStepMatchesRunToEndAndStepsBack() {
    beginTest("1手ずつ進めた結果が一気に実行と一致し、1手戻せる");

    KruskalVisualizer stepwise, atOnce;
    stepwise.load("horizontal", KRUSKAL_GRAPH);
    atOnce.load("horizontal", KRUSKAL_GRAPH);
    while (stepwise.step()) {}
    atOnce.runToEnd();
    checkOrder("辺の状態", edgeStatusOf(stepwise), edgeStatusOf(atOnce));

    KruskalVisualizer before, after;
    before.load("horizontal", KRUSKAL_GRAPH);
    after.load("horizontal", KRUSKAL_GRAPH);
    for (int i = 0; i < 9; i++) before.step();
    for (int i = 0; i < 10; i++) after.step();
    after.stepBack();
    checkOrder("戻したあと", edgeStatusOf(before), edgeStatusOf(after));
    CHECK_EQ(before.getState(val::object())["looking"].as<bool>(),
             after.getState(val::object())["looking"].as<bool>());
    CHECK_EQ(before.getState(val::object())["current"].as<int>(),
             after.getState(val::object())["current"].as<int>());

    KruskalVisualizer empty;
    empty.load("horizontal", "custom 1 0 0 1\n3 0\n");
    CHECK(empty.getState(val::object())["finished"].as<bool>());
    CHECK(!empty.step());
    empty.stepBack();
}

static void testKruskalRestartsWhenGraphChanges() {
    beginTest("グラフを作り直すと最初から");

    KruskalVisualizer k;
    k.load("horizontal", KRUSKAL_GRAPH);
    for (int i = 0; i < 6; i++) k.step();
    k.load("horizontal", "random 8 10 1 0 0 0 1 1");
    val s = k.getState(progressParams());
    CHECK_EQ(s["treeEdges"].as<int>(), 0);
    CHECK_EQ(s["current"].as<int>(), -1);
    CHECK_EQ(s["canStepBack"].as<bool>(), false);
    CHECK_EQ(s["edgeOrder"]["length"].as<int>(), 10);

    // resetRun でも最初から
    for (int i = 0; i < 6; i++) k.step();
    k.load("resetRun", "");
    CHECK_EQ(k.getState(val::object())["treeEdges"].as<int>(), 0);
}


// ==========================================
// プリム法
// ==========================================

static int edgeColorOf(val s, int e) {
    return (int)s["edges"][e * GraphData::EDGE_STRIDE + 3].as<float>();
}

static void testPrimSettlesByCheapestEdgeAndBuildsMst() {
    beginTest("暫定値最小の順に確定し、合計が最小全域木になる");

    TraversalVisualizer t;
    t.load("horizontal", KRUSKAL_GRAPH);
    t.load("setTraversal", traversalCmd("prim", 0, -1));
    runTraversal(t);

    val s = t.getState(progressParams());
    CHECK(s["finished"].as<bool>());
    checkOrder("確定順", valToVector(s["visitOrder"]), {0, 1, 2, 3, 4});
    CHECK_NEAR(s["treeWeight"].as<float>(), 10.0f, 1e-6f);
    // 木の辺は 0-1, 1-2, 2-3 と、重み 4 の 2 本 (3-4 / 0-4) のどちらか 1 本。
    // 4 に先に届いた 0-4 が残る (同じ重みでは張り替えない)
    for (int e = 0; e < 3; e++) CHECK_EQ(edgeColorOf(s, e), (int)EDGE_TREE);
    CHECK_EQ(edgeColorOf(s, 4), (int)EDGE_TREE);
    CHECK(edgeColorOf(s, 3) != (int)EDGE_TREE);
    CHECK(edgeColorOf(s, 5) != (int)EDGE_TREE);
    CHECK(edgeColorOf(s, 6) != (int)EDGE_TREE);
}

static void testPrimKeyIsEdgeWeightNotPathLength() {
    beginTest("暫定値は木へつなぐ辺の重みで、始点からの距離ではない");

    // 0 確定後: dist[2] = 5 (辺 0-2)。1 確定後: 辺 1-2 (2) で 2 に張り替わる。
    // 距離の和なら 1 + 2 = 3 になるはず
    TraversalVisualizer t;
    t.load("horizontal", KRUSKAL_GRAPH);
    t.load("setTraversal", traversalCmd("prim", 0, -1));

    // 0 を確定 (1手) → 0 の辺 0-1, 0-4, 0-2 を見る (3手) → 0 を外す (1手)
    for (int i = 0; i < 5; i++) t.step();
    std::vector<float> d = valToFloats(t.getState(progressParams())["distances"]);
    CHECK_NEAR(d[2], 5.0f, 1e-6f);
    CHECK_EQ(edgeColorOf(t.getState(val::object()), 5), (int)EDGE_TREE); // 0-2 が仮の親辺
    // 合計に入るのは確定した頂点の親辺だけ (まだ 0 しか確定していない)
    CHECK_NEAR(t.getState(val::object())["treeWeight"].as<float>(), 0.0f, 1e-6f);

    // 1 を確定 (1手) → 1 の辺 0-1, 1-2, 1-3 を見る (3手)
    for (int i = 0; i < 4; i++) t.step();
    val s = t.getState(progressParams());
    d = valToFloats(s["distances"]);
    CHECK_NEAR(d[2], 2.0f, 1e-6f);
    CHECK_EQ(edgeColorOf(s, 1), (int)EDGE_TREE);  // 1-2 に張り替わった
    CHECK(edgeColorOf(s, 5) != (int)EDGE_TREE);   // 0-2 は外れた
}

static void testPrimOnDisconnectedGraphStopsAtComponent() {
    beginTest("非連結なら始点の成分だけ確定して終わる");

    TraversalVisualizer t;
    t.load("horizontal", "custom 1 0 0 1\n5 3\n0 1 3\n1 2 1\n3 4 2\n");
    t.load("setTraversal", traversalCmd("prim", 0, -1));
    runTraversal(t);
    val s = t.getState(progressParams());
    CHECK(s["finished"].as<bool>());
    CHECK_EQ(s["visitOrder"]["length"].as<int>(), 3);
    CHECK_NEAR(s["treeWeight"].as<float>(), 4.0f, 1e-6f);
}

static void testPrimStepMatchesRunToEndAndStepsBack() {
    beginTest("1手ずつ進めた結果が一気に実行と一致し、1手戻せる");

    TraversalVisualizer a, b;
    a.load("horizontal", KRUSKAL_GRAPH);
    b.load("horizontal", KRUSKAL_GRAPH);
    a.load("setTraversal", traversalCmd("prim", 0, -1));
    b.load("setTraversal", traversalCmd("prim", 0, -1));
    runTraversal(a);
    b.runToEnd();
    checkOrder("確定順", valToVector(a.getState(progressParams())["visitOrder"]),
               valToVector(b.getState(progressParams())["visitOrder"]));

    TraversalVisualizer before, after;
    before.load("horizontal", KRUSKAL_GRAPH);
    after.load("horizontal", KRUSKAL_GRAPH);
    before.load("setTraversal", traversalCmd("prim", 0, -1));
    after.load("setTraversal", traversalCmd("prim", 0, -1));
    for (int i = 0; i < 6; i++) before.step();
    for (int i = 0; i < 7; i++) after.step();
    after.stepBack();
    std::vector<float> db = valToFloats(before.getState(progressParams())["distances"]);
    std::vector<float> da = valToFloats(after.getState(progressParams())["distances"]);
    CHECK_EQ((int)db.size(), (int)da.size());
    for (std::size_t i = 0; i < db.size() && i < da.size(); i++) CHECK_EQ(db[i], da[i]);
}


// ==========================================
// ヒープソート
// ==========================================

static std::vector<int> heapSortValues(HeapSortVisualizer& h) {
    val s = h.getState(val::object());
    int n = s["nodeCount"].as<int>();
    std::vector<int> out;
    for (int i = 0; i < n; i++) out.push_back((int)s["nodes"][i * GraphData::NODE_STRIDE + 2].as<float>());
    return out;
}

static bool isMaxHeap(const std::vector<int>& a, int size) {
    for (int i = 1; i < size; i++) if (a[(i - 1) / 2] < a[i]) return false;
    return true;
}

static const char* HEAPSORT_INPUT = "20 40 30 80 50 70 60";

static void testHeapSortBuildStartsFromLastInternalNodeAndMakesAHeap() {
    beginTest("構築は n/2-1 から下ろし、終わるとヒープになっている");

    HeapSortVisualizer h;
    h.load("setValues", HEAPSORT_INPUT);
    // 最初は入力の並びのまま全部置かれている
    checkOrder("最初", heapSortValues(h), {20, 40, 30, 80, 50, 70, 60});
    CHECK_EQ(h.getState(val::object())["heapSize"].as<int>(), 7);

    h.step();
    CHECK_EQ(h.getState(val::object())["cursor"].as<int>(), 2); // 7/2-1

    // 構築が終わった瞬間 (extract に切り替わる手の直前) の並びを見る。
    // 切り替わる手で最初の取り出しが起きるので、その前を取る
    std::vector<int> a;
    while (h.getState(val::object())["phase"].as<std::string>() == "build") {
        a = heapSortValues(h);
        h.step();
    }
    CHECK(isMaxHeap(a, 7));
    CHECK_EQ(a[0], 80);
}

static void testHeapSortSiftsDownOneComparisonPerStep() {
    beginTest("1手は1回の比較。子が大きければ入れ替えて1つ降りる");

    HeapSortVisualizer h;
    h.load("setValues", HEAPSORT_INPUT);
    h.step(); // 2 を下ろし始める (30 と 子 70, 60)
    h.step(); // 70 と比べて入れ替え
    val s = h.getState(val::object());
    CHECK_EQ(s["compared"].as<int>(), 5);
    CHECK_EQ(s["lastSwap"].as<int>(), 2);
    CHECK_EQ(s["cursor"].as<int>(), 5);
    std::vector<int> a = heapSortValues(h);
    CHECK_EQ(a[2], 70);
    CHECK_EQ(a[5], 30);

    h.step(); // 5 には子が無いので終わり
    s = h.getState(val::object());
    CHECK_EQ(s["cursor"].as<int>(), -1);
    CHECK_EQ(s["lastSwap"].as<int>(), -1);

    // 次は 1 を下ろす: 40 と 子 80, 50 → 80 と入れ替え
    h.step();
    CHECK_EQ(h.getState(val::object())["cursor"].as<int>(), 1);
    h.step();
    s = h.getState(val::object());
    CHECK_EQ(s["compared"].as<int>(), 3);
    CHECK_EQ(heapSortValues(h)[1], 80);
}

static void testHeapSortExtractSwapsRootWithLastAndSettlesIt() {
    beginTest("取り出しは根と末尾を入れ替えて末尾を確定する");

    HeapSortVisualizer h;
    h.load("setValues", HEAPSORT_INPUT);
    while (h.getState(val::object())["phase"].as<std::string>() == "build") h.step();
    // build → extract に切り替わった手で最初の取り出しが起きている
    val s = h.getState(val::object());
    CHECK_EQ(s["heapSize"].as<int>(), 6);
    CHECK_EQ(s["lastSwap"].as<int>(), 6);
    CHECK_EQ(s["cursor"].as<int>(), 0);
    std::vector<int> a = heapSortValues(h);
    CHECK_EQ(a[6], 80);
    // 確定した値は以後変わらない
    h.runToEnd();
    CHECK_EQ(heapSortValues(h)[6], 80);
}

static void testHeapSortEndsSortedAscending() {
    beginTest("終わると添字順が昇順で、値の集合は変わらない");

    HeapSortVisualizer h;
    h.load("setValues", HEAPSORT_INPUT);
    h.runToEnd();
    val s = h.getState(val::object());
    CHECK(s["finished"].as<bool>());
    CHECK_EQ(s["heapSize"].as<int>(), 0);
    checkOrder("並び", heapSortValues(h), {20, 30, 40, 50, 60, 70, 80});

    HeapSortVisualizer r;
    r.load("genRandom", "20");
    std::vector<int> before = heapSortValues(r);
    std::sort(before.begin(), before.end());
    r.runToEnd();
    checkOrder("ランダム", heapSortValues(r), before);
}

static void testHeapSortStepMatchesRunToEndAndStepsBack() {
    beginTest("1手ずつ進めた結果が一気に実行と一致し、1手戻せる");

    HeapSortVisualizer stepwise, atOnce;
    stepwise.load("setValues", HEAPSORT_INPUT);
    atOnce.load("setValues", HEAPSORT_INPUT);
    int steps = 0;
    while (stepwise.step()) steps++;
    atOnce.runToEnd();
    checkOrder("並び", heapSortValues(stepwise), heapSortValues(atOnce));
    CHECK(steps > 7);

    HeapSortVisualizer before, after;
    before.load("setValues", HEAPSORT_INPUT);
    after.load("setValues", HEAPSORT_INPUT);
    for (int i = 0; i < 9; i++) before.step();
    for (int i = 0; i < 10; i++) after.step();
    after.stepBack();
    checkOrder("戻したあと", heapSortValues(before), heapSortValues(after));
    CHECK_EQ(before.getState(val::object())["cursor"].as<int>(),
             after.getState(val::object())["cursor"].as<int>());
    CHECK_EQ(before.getState(val::object())["heapSize"].as<int>(),
             after.getState(val::object())["heapSize"].as<int>());

    HeapSortVisualizer empty;
    empty.load("setValues", "");
    CHECK(empty.getState(val::object())["finished"].as<bool>());
    empty.runToEnd();
    empty.stepBack();

    HeapSortVisualizer one;
    one.load("setValues", "5");
    one.runToEnd();
    CHECK(one.getState(val::object())["finished"].as<bool>());
    checkOrder("1個", heapSortValues(one), {5});
}


// ==========================================
// 二部グラフ判定
// ==========================================

static const char* EVEN_CYCLE = "custom 1 0 0 0\n4 4\n0 1\n1 2\n2 3\n3 0\n";
static const char* ODD_CYCLE  = "custom 1 0 0 0\n5 5\n0 1\n1 2\n2 3\n3 4\n4 0\n";

static std::vector<int> sidesOf(BipartiteVisualizer& b) {
    return valToVector(b.getState(progressParams())["sides"]);
}

// 全部の頂点が塗られていて、全部の辺で両端の色が違うか
static bool sidesSplitEveryEdge(BipartiteVisualizer& b) {
    std::vector<int> side = sidesOf(b);
    if (std::any_of(side.begin(), side.end(), [](int s) { return s < 0; })) return false;
    for (auto& e : readGraph(b).edges) {
        if (side[e.first] == side[e.second]) return false;
    }
    return true;
}

static void testBipartiteEvenCycleSplitsEveryEdge() {
    beginTest("偶数長の閉路は二部グラフ。全部の辺で両端の色が違う");

    BipartiteVisualizer b;
    b.load("horizontal", EVEN_CYCLE);
    b.runToEnd();
    val s = b.getState(val::object());
    CHECK(s["finished"].as<bool>());
    CHECK(s["bipartite"].as<bool>());
    CHECK_EQ(s["conflictEdge"].as<int>(), -1);
    CHECK_EQ(s["coloredCount"].as<int>(), 4);
    CHECK(sidesSplitEveryEdge(b));
}

static void testBipartiteOddCycleStopsAtTheConflict() {
    beginTest("奇数長の閉路は二部グラフでない。両端が同じ色の辺を見た手で終わる");

    // 0 から BFS: 1 と 4 が橙、2 と 3 が青。2 の隣を見て 2-3 (番号 2) で矛盾
    BipartiteVisualizer b;
    b.load("horizontal", ODD_CYCLE);
    b.runToEnd();
    val s = b.getState(val::object());
    CHECK(s["finished"].as<bool>());
    CHECK(!s["bipartite"].as<bool>());
    CHECK_EQ(s["conflictEdge"].as<int>(), 2);
    CHECK_EQ(s["lookingEdge"].as<int>(), 2);
    CHECK_EQ(s["current"].as<int>(), -1);
    std::vector<int> side = sidesOf(b);
    CHECK_EQ(side[2], side[3]);
    CHECK_EQ((int)s["edges"][2 * GraphData::EDGE_STRIDE + 3].as<float>(), (int)EDGE_ACTIVE);
    // 終わったあとは進まない
    CHECK(!b.step());
    CHECK_EQ(b.getState(val::object())["conflictEdge"].as<int>(), 2);
}

static void testBipartiteStartsEachComponentFromSmallestUncolored() {
    beginTest("非連結なら成分ごとに、塗られていない最小の番号から始める");

    // 成分は {0,1} {2,3} {4}
    BipartiteVisualizer b;
    b.load("horizontal", "custom 1 0 0 0\n5 2\n0 1\n2 3\n");
    std::vector<int> starts;
    int seen = 0;
    while (b.step()) {
        val s = b.getState(val::object());
        int count = s["componentCount"].as<int>();
        if (count > seen) {
            seen = count;
            starts.push_back(s["current"].as<int>());
            CHECK_EQ(sidesOf(b)[s["current"].as<int>()], 0);
        }
    }
    checkOrder("成分を始めた頂点", starts, {0, 2, 4});
    CHECK(b.getState(val::object())["bipartite"].as<bool>());
    CHECK(sidesSplitEveryEdge(b));
}

static void testBipartiteSelfLoopIsAConflict() {
    beginTest("自己ループがあれば二部グラフでない");

    BipartiteVisualizer b;
    b.load("horizontal", "custom 1 0 0 0\n2 2\n0 1\n1 1\n");
    b.runToEnd();
    val s = b.getState(val::object());
    CHECK(!s["bipartite"].as<bool>());
    CHECK_EQ(s["conflictEdge"].as<int>(), 1);
}

static void testBipartiteLooksAtOneEdgePerStep() {
    beginTest("1手で見る辺は1本まで");

    // 二部グラフなら手数は ちょうど 成分の数 + 2E (両端から1回ずつ) + V (見終える)
    BipartiteVisualizer b;
    b.load("horizontal", EVEN_CYCLE);
    CHECK(b.step()); // 成分を始める
    CHECK_EQ(b.getState(val::object())["lookingEdge"].as<int>(), -1);
    CHECK(b.step()); // 0 の最初の辺 0-1
    CHECK_EQ(b.getState(val::object())["lookingEdge"].as<int>(), 0);
    int steps = 2;
    while (b.step()) steps++;
    CHECK_EQ(steps, 1 + 2 * 4 + 4);

    BipartiteVisualizer d;
    d.load("horizontal", "custom 1 0 0 0\n5 2\n0 1\n2 3\n");
    steps = 0;
    while (d.step()) steps++;
    CHECK_EQ(steps, 3 + 2 * 2 + 5);
}

static void testBipartiteReportsWhatEachStepDid() {
    beginTest("その手で何をしたか (始めた / 塗った / 問題なし / 見終えた) を返す");

    // 0 の隣は 1, 3 (どちらも未着色)。1 の隣は 0 (既に違う色), 2 (未着色)
    BipartiteVisualizer b;
    b.load("horizontal", EVEN_CYCLE);
    std::vector<std::string> actions;
    std::vector<int> vertices;
    for (int i = 0; i < 6; i++) {
        b.step();
        val s = b.getState(val::object());
        actions.push_back(s["action"].as<std::string>());
        vertices.push_back(s["actionVertex"].as<int>());
    }
    std::vector<std::string> expected = {"start", "paint", "paint", "done", "fine", "paint"};
    for (int i = 0; i < 6; i++) CHECK_EQ(actions[i], expected[i]);
    checkOrder("扱った頂点", vertices, {0, 0, 0, 0, 1, 1});

    BipartiteVisualizer odd;
    odd.load("horizontal", ODD_CYCLE);
    odd.runToEnd();
    CHECK_EQ(odd.getState(val::object())["action"].as<std::string>(), std::string("clash"));
    CHECK_EQ(odd.getState(val::object())["actionVertex"].as<int>(), 2);
}

static void testBipartiteStepMatchesRunToEndAndStepsBack() {
    beginTest("1手ずつ進めた結果が一気に実行と一致し、1手戻せる");

    for (const char* g : {EVEN_CYCLE, ODD_CYCLE}) {
        BipartiteVisualizer stepwise, atOnce;
        stepwise.load("horizontal", g);
        atOnce.load("horizontal", g);
        while (stepwise.step()) {}
        atOnce.runToEnd();
        checkOrder("色", sidesOf(stepwise), sidesOf(atOnce));
        CHECK_EQ(stepwise.getState(val::object())["bipartite"].as<bool>(),
                 atOnce.getState(val::object())["bipartite"].as<bool>());

        BipartiteVisualizer before, after;
        before.load("horizontal", g);
        after.load("horizontal", g);
        for (int i = 0; i < 5; i++) before.step();
        for (int i = 0; i < 6; i++) after.step();
        after.stepBack();
        checkOrder("戻したあと", sidesOf(before), sidesOf(after));
        CHECK_EQ(before.getState(val::object())["lookingEdge"].as<int>(),
                 after.getState(val::object())["lookingEdge"].as<int>());
        CHECK_EQ(before.getState(val::object())["current"].as<int>(),
                 after.getState(val::object())["current"].as<int>());
    }

    BipartiteVisualizer empty;
    empty.load("horizontal", "custom 1 0 0 0\n0 0\n");
    CHECK(empty.getState(val::object())["finished"].as<bool>());
    CHECK(empty.getState(val::object())["bipartite"].as<bool>());
    CHECK(!empty.step());
    empty.stepBack();
}

static void testBipartiteGeneratorAlwaysMakesBipartiteGraphs() {
    beginTest("「二部グラフになるように作る」なら、指定によらず必ず二部グラフ");

    // random V E skip selfLoop sameEdge dir conn wt bip
    for (int v : {1, 2, 5, 12, 30}) {
        for (int e : {0, 6, 40, 300}) {
            for (int conn : {0, 1}) {
                for (int loops : {0, 1}) {
                    for (int same : {0, 1}) {
                        BipartiteVisualizer b;
                        b.load("horizontal", "random " + std::to_string(v) + " " + std::to_string(e) +
                               " 1 " + std::to_string(loops) + " " + std::to_string(same) +
                               " 0 " + std::to_string(conn) + " 0 1");
                        b.runToEnd();
                        val s = b.getState(val::object());
                        if (!s["bipartite"].as<bool>() || (conn && s["componentCount"].as<int>() != 1)) {
                            g_checks++;
                            reportFailure("V=" + std::to_string(v) + " E=" + std::to_string(e) +
                                          " conn=" + std::to_string(conn) + " loops=" + std::to_string(loops) +
                                          " same=" + std::to_string(same));
                            return;
                        }
                    }
                }
            }
        }
    }
    // 辺が実際に張られている (候補を全部捨てていない)
    BipartiteVisualizer dense;
    dense.load("horizontal", "random 12 30 1 0 0 0 0 0 1");
    CHECK(dense.getState(val::object())["edgeCount"].as<int>() >= 20);
}


// ==========================================
// Union-Find
// ==========================================

static std::vector<int> readParents(UnionFindVisualizer& u) {
    val ps = u.getState(val::object())["parent"];
    std::vector<int> out;
    for (int i = 0; i < ps["length"].as<int>(); i++) out.push_back(ps[i].as<int>());
    return out;
}

// from → child の辺があるか
static bool hasEdgeInto(UnionFindVisualizer& u, int from, int child) {
    val s = u.getState(val::object());
    val edges = s["edges"];
    int n = edges["length"].as<int>() / GraphData::EDGE_STRIDE;
    for (int i = 0; i < n; i++) {
        if ((int)edges[i * GraphData::EDGE_STRIDE].as<float>() == from &&
            (int)edges[i * GraphData::EDGE_STRIDE + 1].as<float>() == child) return true;
    }
    return false;
}

// 深さ 3 の鎖 0 <- 4 <- 6 <- 7 を作る。union by size だと同じ大きさどうしを
// 順に付けて 2 段、それをまた付けて 3 段にする
static const char* CHAIN_OPS = "union 0 1 union 2 3 union 0 2 union 4 5 union 6 7 union 4 6 union 0 4";

static void testUnionFindClimbsOneEdgePerStep() {
    beginTest("find は1手で1つしか上がらない");

    UnionFindVisualizer v;
    v.load("setValues", CHAIN_OPS);
    v.runToEnd();
    std::vector<int> ps = readParents(v);
    CHECK_EQ(ps[7], 6);
    CHECK_EQ(ps[6], 4);
    CHECK_EQ(ps[4], 0);

    // find 7 だけを1手ずつ。7 → 6 → 4 → 0 で 3 回上がる
    UnionFindVisualizer w;
    w.load("setValues", (std::string(CHAIN_OPS) + " find 7").c_str());
    while (w.getState(val::object())["opIndex"].as<int>() < 7) w.step();
    int climbs = 0;
    for (int i = 0; i < 10; i++) {
        w.step();
        val s = w.getState(val::object());
        if (s["climbedTo"].as<int>() >= 0) climbs++;
        if (s["foundRoot"].as<int>() >= 0) break;
    }
    CHECK_EQ(climbs, 3);
    CHECK_EQ(w.getState(val::object())["foundRoot"].as<int>(), 0);
}

static void testUnionFindCompressesPathOneNodePerStep() {
    beginTest("根に着いたあと、通った節点が1手ずつ根の直下に付け替わる");

    UnionFindVisualizer w;
    w.load("setValues", (std::string(CHAIN_OPS) + " find 7").c_str());
    while (w.getState(val::object())["opIndex"].as<int>() < 7) w.step();
    while (w.getState(val::object())["foundRoot"].as<int>() < 0) w.step();

    // 通ったのは 7, 6, 4。4 は既に根の直下なので、付け替えるのは 7 と 6 の 2 手
    std::vector<int> compressedOrder;
    for (int i = 0; i < 5; i++) {
        if (!w.step()) break;
        val s = w.getState(val::object());
        int c = s["compressed"].as<int>();
        if (c >= 0) compressedOrder.push_back(c);
        if (s["opIndex"].as<int>() == 8) break;
    }
    checkOrder("付け替えた順", compressedOrder, {7, 6});
    std::vector<int> ps = readParents(w);
    CHECK_EQ(ps[7], 0);
    CHECK_EQ(ps[6], 0);
    CHECK(hasEdgeInto(w, 0, 7)); // 辺も付け替わっている
    CHECK(!hasEdgeInto(w, 6, 7));
}

static void testUnionLinksSmallerUnderLarger() {
    beginTest("union は小さい木を大きい木の下に付ける");

    // 0-1-2 (3 個) と 3 (1 個)。3 が 0 の下に来る
    UnionFindVisualizer u;
    u.load("setValues", "union 0 1 union 0 2 union 3 0");
    u.runToEnd();
    std::vector<int> ps = readParents(u);
    CHECK_EQ(ps[3], 0);
    CHECK_EQ(ps[0], 0);

    // 同じ大きさなら a の根の下に b の根
    UnionFindVisualizer v;
    v.load("setValues", "union 1 0");
    v.runToEnd();
    CHECK_EQ(readParents(v)[0], 1);

    // 大きさは根に集約されている
    val s = u.getState(val::object());
    CHECK_EQ(s["size"][0].as<int>(), 4);
    CHECK_EQ(s["setCount"].as<int>(), 1);
}

static void testUnionOfSameSetChangesNothing() {
    beginTest("根が同じ union は何も変えず 1 手で終わる");

    UnionFindVisualizer u;
    u.load("setValues", "union 0 1 union 0 1");
    // 1つ目の union: find 0 (根: 1手) + find 1 (根: 1手) + link (1手) = 3手
    for (int i = 0; i < 3; i++) u.step();
    std::vector<int> before = readParents(u);
    // 2つ目: find 0 は 0→1 (1手) 根 (1手)、find 1 は根 (1手)、link で「同じ」(1手)
    int sameAt = -1;
    for (int i = 1; i <= 6; i++) {
        u.step();
        if (u.getState(val::object())["sameSet"].as<bool>()) { sameAt = i; break; }
    }
    CHECK_EQ(sameAt, 4);
    checkOrder("親", readParents(u), before);
    CHECK_EQ(u.getState(val::object())["setCount"].as<int>(), 1);
}

static void testUnionFindEdgesMatchParents() {
    beginTest("辺は常に n − 集合の数 本で、parent と一致する");

    UnionFindVisualizer u;
    u.load("setValues", "union 0 1 union 2 3 union 1 3 find 0 union 4 5 union 3 5 find 4");
    while (u.step()) {
        val s = u.getState(val::object());
        int n = s["elements"].as<int>();
        int edges = s["edges"]["length"].as<int>() / GraphData::EDGE_STRIDE;
        CHECK_EQ(edges, n - s["setCount"].as<int>());
        std::vector<int> ps = readParents(u);
        for (int i = 0; i < n; i++) {
            if (ps[i] != i) CHECK(hasEdgeInto(u, ps[i], i));
        }
    }
}

static void testUnionFindElementCountFollowsTheOps() {
    beginTest("要素の数は操作に出る最大の番号 + 1");

    UnionFindVisualizer u;
    u.load("setValues", "union 2 5 find 3");
    CHECK_EQ(u.getState(val::object())["elements"].as<int>(), 6);
    CHECK_EQ(u.getState(val::object())["nodeCount"].as<int>(), 6);
}

static void testUnionFindStepMatchesRunToEndAndStepsBack() {
    beginTest("1手ずつ進めた結果が一気に実行と一致し、1手戻せる");

    const char* ops = "union 0 1 union 2 3 union 1 3 find 0 union 4 5 union 3 5 find 4";
    UnionFindVisualizer stepwise, atOnce;
    stepwise.load("setValues", ops);
    for (int i = 0; i < 300 && stepwise.step(); i++) {}
    atOnce.load("setValues", ops);
    atOnce.runToEnd();
    checkOrder("親", readParents(stepwise), readParents(atOnce));

    UnionFindVisualizer before, after;
    before.load("setValues", ops);
    after.load("setValues", ops);
    for (int i = 0; i < 5; i++) before.step();
    for (int i = 0; i < 6; i++) after.step();
    after.stepBack();
    checkOrder("戻したあと", readParents(before), readParents(after));
    CHECK_EQ(before.getState(val::object())["opIndex"].as<int>(),
             after.getState(val::object())["opIndex"].as<int>());

    UnionFindVisualizer empty;
    empty.load("setValues", "");
    empty.runToEnd();
    CHECK(empty.getState(val::object())["finished"].as<bool>());
    empty.stepBack();
}

static void testUnionFindOptionsCanBeSwitchedOff() {
    beginTest("工夫を外すと find は上がるだけ、union は a の根を b の根の下");

    // 両方外す: union 1 2 で 1 の木 (2 個) が 2 (1 個) の下に付き、鎖 0→1→2→3 になる
    UnionFindVisualizer naive;
    naive.load("setValues", "union 0 1 union 1 2 union 2 3 find 0");
    naive.load("setOptions", "");
    while (naive.getState(val::object())["opIndex"].as<int>() < 3) naive.step();
    std::vector<int> chain = readParents(naive);
    checkOrder("鎖", chain, {1, 2, 3, 3});

    // find 0 は 3 回上がって根。圧縮の手は無く、親も変わらない
    int climbs = 0, compressions = 0;
    while (naive.step() && naive.getState(val::object())["opIndex"].as<int>() < 4) {
        val s = naive.getState(val::object());
        if (s["climbedTo"].as<int>() >= 0) climbs++;
        if (s["compressed"].as<int>() >= 0) compressions++;
    }
    CHECK_EQ(climbs, 3);
    CHECK_EQ(compressions, 0);
    checkOrder("find 後の親", readParents(naive), chain);

    // 途中で切り替えると最初から流し直す
    naive.load("setOptions", "compress");
    CHECK_EQ(naive.getState(val::object())["opIndex"].as<int>(), 0);

    // 経路圧縮だけ: 鎖はできるが find で平たくなる
    UnionFindVisualizer compressOnly;
    compressOnly.load("setValues", "union 0 1 union 1 2 union 2 3 find 0");
    compressOnly.load("setOptions", "compress");
    compressOnly.runToEnd();
    checkOrder("圧縮後", readParents(compressOnly), {3, 3, 3, 3});

    // union by size だけ: 鎖にならない
    UnionFindVisualizer bySizeOnly;
    bySizeOnly.load("setValues", "union 0 1 union 1 2 union 2 3");
    bySizeOnly.load("setOptions", "bysize");
    bySizeOnly.runToEnd();
    checkOrder("大きい方が根", readParents(bySizeOnly), {0, 0, 0, 0});

    // 戻すと元どおり
    bySizeOnly.load("setOptions", "compress bysize");
    bySizeOnly.load("setValues", "union 0 1 union 1 2 union 2 3 find 0");
    bySizeOnly.load("setOptions", "");
    bySizeOnly.runToEnd();
    checkOrder("外し直し", readParents(bySizeOnly), {1, 2, 3, 3});
}

static void testUnionFindRandomOpsStayInRange() {
    beginTest("ランダム生成の番号が範囲内");

    UnionFindVisualizer u;
    u.load("genRandom", "12");
    val s = u.getState(val::object());
    CHECK_EQ(s["elements"].as<int>(), 8);
    CHECK_EQ(s["ops"]["length"].as<int>(), 13); // 12 + 最後の find
    u.runToEnd();
    CHECK(u.getState(val::object())["finished"].as<bool>());
}

// ==========================================
// セグメント木
// ==========================================

struct SegRec {
    std::vector<int> l, r, left, right, value;
    std::vector<bool> computed;
};

static SegRec readSeg(SegmentTreeVisualizer& t) {
    val s = t.getState(val::object());
    SegRec rec;
    rec.l = valToVector(s["segL"]);
    rec.r = valToVector(s["segR"]);
    rec.left = valToVector(s["segLeft"]);
    rec.right = valToVector(s["segRight"]);
    val v = s["segValue"];
    for (int i = 0; i < (int)rec.l.size(); i++) {
        bool known = !v[i].isNull();
        rec.computed.push_back(known);
        rec.value.push_back(known ? v[i].as<int>() : 0);
    }
    return rec;
}

static int segCombine(const std::string& monoid, int a, int b) {
    return monoid == "sum" ? a + b : monoid == "min" ? std::min(a, b) : std::max(a, b);
}

// 全部の内部の節点が子の ⊕ になっているか
static bool segConsistent(const SegRec& rec, const std::string& monoid) {
    for (int u = 0; u < (int)rec.l.size(); u++) {
        if (!rec.computed[u]) return false;
        if (rec.left[u] < 0) continue;
        if (rec.value[u] != segCombine(monoid, rec.value[rec.left[u]], rec.value[rec.right[u]])) return false;
    }
    return true;
}

static std::vector<int> segValues(int n) {
    std::vector<int> v;
    for (int i = 0; i < n; i++) v.push_back((i * 7) % 10 - 3);
    return v;
}

static std::string joinInts(const std::vector<int>& v) {
    std::string s;
    for (int x : v) s += std::to_string(x) + " ";
    return s;
}

static void segLoad(SegmentTreeVisualizer& t, const std::string& monoid,
                    const std::vector<int>& values, const std::string& ops) {
    t.load("setMonoid", monoid);
    t.load("setValues", joinInts(values));
    t.load("setOps", ops);
}

// 根からの深さ
static int segDepth(const SegRec& rec, int target) {
    std::vector<int> parent(rec.l.size(), -1);
    for (int u = 0; u < (int)rec.l.size(); u++) {
        if (rec.left[u] >= 0) { parent[rec.left[u]] = u; parent[rec.right[u]] = u; }
    }
    int d = 0;
    for (int u = target; parent[u] >= 0; u = parent[u]) d++;
    return d;
}

static void testSegtreeBuildsOneNodePerStep() {
    beginTest("組み立ては内部の節点を1手に1つ、子を計算してから親を計算する");

    for (int n : {1, 5, 8, 16}) {
        SegmentTreeVisualizer t;
        segLoad(t, "sum", segValues(n), "");
        SegRec before = readSeg(t);
        CHECK_EQ((int)before.l.size(), 2 * n - 1);
        for (int u = 0; u < (int)before.l.size(); u++) {
            CHECK_EQ((bool)before.computed[u], before.left[u] < 0); // 最初は葉だけ
        }

        int steps = 0;
        while (t.step()) {
            steps++;
            int u = t.getState(val::object())["lastNode"].as<int>();
            SegRec rec = readSeg(t);
            CHECK(rec.left[u] >= 0);
            CHECK(rec.computed[rec.left[u]] && rec.computed[rec.right[u]]);
        }
        CHECK_EQ(steps, n - 1);

        SegRec after = readSeg(t);
        CHECK(segConsistent(after, "sum"));
        int total = 0;
        for (int x : segValues(n)) total += x;
        CHECK_EQ(after.value[0], total);
    }
}

static void testSegtreeQueryMatchesBruteForce() {
    beginTest("query の答えが愚直な計算と一致し、使った節点が [l, r) をちょうど覆う");

    for (const char* monoid : {"sum", "min", "max"}) {
        for (int n : {1, 5, 8, 13}) {
            std::vector<int> v = segValues(n);
            for (int l = 0; l <= n; l++) {
                for (int r = l + 1; r <= n; r++) {
                    SegmentTreeVisualizer t;
                    segLoad(t, monoid, v, "query " + std::to_string(l) + " " + std::to_string(r));
                    t.runToEnd();
                    val s = t.getState(val::object());

                    int expected = v[l];
                    for (int i = l + 1; i < r; i++) expected = segCombine(monoid, expected, v[i]);
                    CHECK_EQ(s["answer"].as<int>(), expected);

                    // 左から順に取るので、受け持ちが隙間なく並ぶ
                    SegRec rec = readSeg(t);
                    int at = l;
                    for (int u : valToVector(s["takenNodes"])) {
                        CHECK_EQ(rec.l[u], at);
                        at = rec.r[u];
                    }
                    CHECK_EQ(at, r);
                }
            }
        }
    }
}

static void testSegtreeQueryLooksAtOneNodePerStep() {
    beginTest("query は1手に節点を1つ見て、全部入る節点では降りない");

    SegmentTreeVisualizer t;
    segLoad(t, "sum", {5, 3, 8, 1, 6, 2, 7, 4}, "query 1 6");
    for (int i = 0; i < 7; i++) t.step(); // 組み立て

    std::vector<std::string> kinds, ranges;
    while (t.step()) {
        val s = t.getState(val::object());
        int u = s["lastNode"].as<int>();
        SegRec rec = readSeg(t);
        kinds.push_back(s["lastKind"].as<std::string>());
        ranges.push_back(std::to_string(rec.l[u]) + "-" + std::to_string(rec.r[u]));
    }
    std::vector<std::string> expectedKinds = {
        "partial", "partial", "partial", "out", "in", "in", "partial", "in", "out"};
    std::vector<std::string> expectedRanges = {
        "0-8", "0-4", "0-2", "0-1", "1-2", "2-4", "4-8", "4-6", "6-8"};
    CHECK(kinds == expectedKinds);
    CHECK(ranges == expectedRanges);
    CHECK_EQ(t.getState(val::object())["answer"].as<int>(), 20);
}

static void testSegtreeEmptyAndOutOfRangeQueries() {
    beginTest("空の区間は根だけ見て単位元、範囲外の番号は端に寄せる");

    std::vector<int> v = {5, 3, 8, 1, 6};
    for (const char* q : {"query 3 3", "query 4 2"}) {
        for (const char* monoid : {"sum", "min", "max"}) {
            SegmentTreeVisualizer t;
            segLoad(t, monoid, v, q);
            for (int i = 0; i < 4; i++) t.step();
            int steps = 0;
            while (t.step()) steps++;
            CHECK_EQ(steps, 1);
            val s = t.getState(val::object());
            CHECK_EQ(s["takenNodes"]["length"].as<int>(), 0);
            if (std::string(monoid) == "sum") CHECK_EQ(s["answer"].as<int>(), 0);
            else CHECK(s["answer"].isNull());
        }
    }

    SegmentTreeVisualizer wide;
    segLoad(wide, "sum", v, "query -5 100");
    wide.runToEnd();
    val s = wide.getState(val::object());
    CHECK_EQ(s["answer"].as<int>(), 23);
    CHECK_EQ(s["queryL"].as<int>(), 0);
    CHECK_EQ(s["queryR"].as<int>(), 5);
}

static void testSegtreeUpdateClimbsToTheRoot() {
    beginTest("update は葉を書き換えてから、1手に1つ親へ上がって根まで計算し直す");

    for (int n : {1, 5, 8}) {
        for (int i = 0; i < n; i++) {
            for (const char* monoid : {"sum", "min"}) {
                SegmentTreeVisualizer t;
                segLoad(t, monoid, segValues(n), "update " + std::to_string(i) + " 42");
                for (int k = 0; k < n - 1; k++) t.step();

                std::vector<int> visited;
                std::vector<std::string> kinds;
                while (t.step()) {
                    val s = t.getState(val::object());
                    visited.push_back(s["lastNode"].as<int>());
                    kinds.push_back(s["lastKind"].as<std::string>());
                }
                SegRec rec = readSeg(t);
                int leaf = visited.front();
                CHECK_EQ(rec.l[leaf], i);
                CHECK_EQ(rec.r[leaf], i + 1);
                CHECK_EQ(rec.value[leaf], 42);
                CHECK_EQ((int)visited.size(), 1 + segDepth(rec, leaf));
                CHECK_EQ(visited.back(), 0);
                CHECK_EQ(kinds.front(), std::string("leaf"));
                for (int k = 1; k < (int)kinds.size(); k++) CHECK_EQ(kinds[k], std::string("recompute"));
                CHECK(segConsistent(rec, monoid));
            }
        }
    }

    SegmentTreeVisualizer clamped;
    segLoad(clamped, "sum", {1, 2, 3}, "update 99 7");
    clamped.runToEnd();
    CHECK_EQ(readSeg(clamped).value[0], 1 + 2 + 7);
}

static std::string segSnapshot(SegmentTreeVisualizer& t) {
    val s = t.getState(val::object());
    SegRec rec = readSeg(t);
    std::string out = joinInts(rec.value) + "|" + joinInts(valToVector(s["takenNodes"])) + "|" +
                      std::to_string(s["lastNode"].as<int>()) + s["lastKind"].as<std::string>() +
                      std::to_string(s["opIndex"].as<int>()) + s["phase"].as<std::string>();
    for (bool c : rec.computed) out += c ? "1" : "0";
    return out;
}

static void testSegtreeStepMatchesRunToEndAndStepsBack() {
    beginTest("1手ずつ進めた結果が一気に実行と一致し、1手戻せる");

    const std::string ops = "query 1 6 update 3 9 query 2 8 update 0 -4 query 0 5";
    std::vector<int> v = {5, 3, 8, 1, 6, 2, 7, 4};

    SegmentTreeVisualizer stepwise, atOnce;
    segLoad(stepwise, "max", v, ops);
    segLoad(atOnce, "max", v, ops);
    int total = 0;
    while (stepwise.step()) total++;
    atOnce.runToEnd();
    CHECK(readSeg(stepwise).value == readSeg(atOnce).value);
    CHECK_EQ(stepwise.getState(val::object())["answer"].as<int>(),
             atOnce.getState(val::object())["answer"].as<int>());

    for (int k = 0; k < total; k++) {
        SegmentTreeVisualizer before, after;
        segLoad(before, "max", v, ops);
        segLoad(after, "max", v, ops);
        for (int i = 0; i < k; i++) before.step();
        for (int i = 0; i <= k; i++) after.step();
        after.stepBack();
        CHECK_EQ(segSnapshot(after), segSnapshot(before));
    }
}

static void testSegtreeRandomStaysInRange() {
    beginTest("ランダム生成は指定の個数で、操作の番号が範囲内");

    for (int count : {1, 6, 16}) {
        SegmentTreeVisualizer t;
        t.load("genRandom", std::to_string(count));
        val s = t.getState(val::object());
        std::vector<int> v = valToVector(s["values"]);
        CHECK_EQ((int)v.size(), count);
        for (int x : v) CHECK(1 <= x && x <= 9);
        CHECK_EQ(s["ops"]["length"].as<int>(), 5);
        t.runToEnd();
        CHECK(t.getState(val::object())["finished"].as<bool>());
        CHECK(segConsistent(readSeg(t), "sum"));
    }

    SegmentTreeVisualizer empty;
    empty.load("setValues", "");
    CHECK(empty.getState(val::object())["finished"].as<bool>());
    CHECK(!empty.step());
}

// ==========================================
// Fenwick 木
// ==========================================

static int fenLow(int i) { return i & -i; }

static void fenLoad(FenwickVisualizer& t, const std::vector<int>& values, const std::string& ops) {
    t.load("setValues", joinInts(values));
    t.load("setOps", ops);
}

// どの ft[i] も a[i - lowbit + 1 .. i] の和か (どちらも 0 始まりの配列で渡ってくる)
static bool fenConsistent(FenwickVisualizer& t) {
    val s = t.getState(val::object());
    std::vector<int> a = valToVector(s["fenA"]), ft = valToVector(s["fenTree"]);
    for (int i = 1; i <= (int)a.size(); i++) {
        int sum = 0;
        for (int j = i - fenLow(i) + 1; j <= i; j++) sum += a[j - 1];
        if (ft[i - 1] != sum) return false;
    }
    return true;
}

static int fenBuildSteps(int n) {
    int steps = 0;
    for (int i = 1; i <= n; i++) if (i + fenLow(i) <= n) steps++;
    return steps;
}

static void testFenwickBuildAddsUpward() {
    beginTest("組み立ては1手に1回、ft[i] を ft[i + lowbit(i)] に足す");

    for (int n : {1, 5, 8, 13, 16}) {
        FenwickVisualizer t;
        fenLoad(t, segValues(n), "");
        int steps = 0;
        while (t.step()) {
            steps++;
            val s = t.getState(val::object());
            int from = s["lastFrom"].as<int>();
            CHECK_EQ(s["lastIndex"].as<int>(), from + fenLow(from));
        }
        CHECK_EQ(steps, fenBuildSteps(n));
        CHECK(fenConsistent(t));
    }
}

static void testFenwickSumJumpsLeft() {
    beginTest("sum i は ft を右から左へ足し、答えが a[1..i] の和になる");

    for (int n : {1, 5, 8, 13}) {
        std::vector<int> v = segValues(n);
        for (int i = 1; i <= n; i++) {
            FenwickVisualizer t;
            fenLoad(t, v, "sum " + std::to_string(i));
            for (int k = 0; k < fenBuildSteps(n); k++) t.step();

            int steps = 0;
            while (t.step()) steps++;
            CHECK_EQ(steps, __builtin_popcount(i));

            val s = t.getState(val::object());
            int expected = 0;
            for (int j = 0; j < i; j++) expected += v[j];
            CHECK_EQ(s["answer"].as<int>(), expected);

            // 足した箱の受け持ちが右から隙間なく並び、1 で終わる
            int at = i;
            for (int k : valToVector(s["taken"])) {
                CHECK_EQ(k, at);
                at = k - fenLow(k);
            }
            CHECK_EQ(at, 0);
        }
    }
}

static void testFenwickAddClimbsRight() {
    beginTest("add i x は1手に箱を1つ書き換え、i += lowbit(i) と登る");

    for (int n : {1, 5, 8, 13}) {
        std::vector<int> v = segValues(n);
        for (int i = 1; i <= n; i++) {
            FenwickVisualizer t;
            fenLoad(t, v, "add " + std::to_string(i) + " 7");
            for (int k = 0; k < fenBuildSteps(n); k++) t.step();

            std::vector<int> visited;
            while (t.step()) visited.push_back(t.getState(val::object())["lastIndex"].as<int>());
            int at = i;
            for (int k : visited) {
                CHECK_EQ(k, at);
                at = k + fenLow(k);
            }
            CHECK(at > n);
            CHECK(!visited.empty());

            CHECK_EQ(valToVector(t.getState(val::object())["fenA"])[i - 1], v[i - 1] + 7);
            CHECK(fenConsistent(t));
        }
    }
}

static void testFenwickClampsIndices() {
    beginTest("範囲外の番号は端に寄せ、sum 0 は1手で 0");

    std::vector<int> v = {5, 3, 8, 1, 6};
    FenwickVisualizer wide;
    fenLoad(wide, v, "sum 99");
    wide.runToEnd();
    CHECK_EQ(wide.getState(val::object())["answer"].as<int>(), 23);

    for (const char* q : {"sum 0", "sum -3"}) {
        FenwickVisualizer t;
        fenLoad(t, v, q);
        for (int k = 0; k < fenBuildSteps(5); k++) t.step();
        int steps = 0;
        while (t.step()) steps++;
        CHECK_EQ(steps, 1);
        val s = t.getState(val::object());
        CHECK_EQ(s["answer"].as<int>(), 0);
        CHECK_EQ(s["taken"]["length"].as<int>(), 0);
    }

    FenwickVisualizer low;
    fenLoad(low, v, "add 0 4");
    low.runToEnd();
    CHECK_EQ(valToVector(low.getState(val::object())["fenA"])[0], 9);
    CHECK(fenConsistent(low));
}

static void testFenwickBoxesSpanTheirRange() {
    beginTest("ft[i] の箱は a[i - lowbit + 1] から a[i] までにまたがり、lowbit が大きいほど上。a は配列の箱で、木から離れている");

    const int n = 13;
    FenwickVisualizer t;
    fenLoad(t, segValues(n), "");
    val s = t.getState(val::object());
    val nodes = s["nodes"];
    val widths = s["nodeHalfWidths"];
    auto x = [&](int u) { return nodes[u * GraphData::NODE_STRIDE].as<float>(); };
    auto y = [&](int u) { return nodes[u * GraphData::NODE_STRIDE + 1].as<float>(); };
    auto hw = [&](int u) { return widths[u].as<float>(); };

    for (int i = 1; i <= n; i++) {
        int box = n + i - 1;
        int first = i - fenLow(i) + 1;
        const float r = GraphData::DEFAULT_HALF_WIDTH;
        CHECK(std::abs((x(box) - hw(box)) - (x(first - 1) - r)) < 0.01f);
        CHECK(std::abs((x(box) + hw(box)) - (x(i - 1) + r)) < 0.01f);
        // a と木の間は、木の段どうしより空ける
        CHECK(y(i - 1) - y(box) > FenwickLayout::ROW);
        CHECK(hw(i - 1) > r); // a は円ではなく配列の箱
        for (int k = 1; k <= n; k++) {
            if (fenLow(k) > fenLow(i)) CHECK(y(n + k - 1) < y(box));
        }
    }
}

static std::string fenSnapshot(FenwickVisualizer& t) {
    val s = t.getState(val::object());
    return joinInts(valToVector(s["fenA"])) + "|" + joinInts(valToVector(s["fenTree"])) + "|" +
           joinInts(valToVector(s["taken"])) + "|" + std::to_string(s["lastIndex"].as<int>()) +
           s["lastKind"].as<std::string>() + std::to_string(s["opIndex"].as<int>()) +
           s["phase"].as<std::string>() + std::to_string(s["answer"].as<int>());
}

static void testFenwickStepMatchesRunToEndAndStepsBack() {
    beginTest("Fenwick 木: 1手ずつ進めた結果が一気に実行と一致し、1手戻せる");

    const std::string ops = "sum 7 add 3 2 sum 6 add 8 -5 sum 8 sum 0";
    std::vector<int> v = {5, 3, 8, 1, 6, 2, 7, 4};

    FenwickVisualizer stepwise, atOnce;
    fenLoad(stepwise, v, ops);
    fenLoad(atOnce, v, ops);
    int total = 0;
    while (stepwise.step()) total++;
    atOnce.runToEnd();
    CHECK_EQ(fenSnapshot(stepwise), fenSnapshot(atOnce));

    for (int k = 0; k < total; k++) {
        FenwickVisualizer before, after;
        fenLoad(before, v, ops);
        fenLoad(after, v, ops);
        for (int i = 0; i < k; i++) before.step();
        for (int i = 0; i <= k; i++) after.step();
        after.stepBack();
        CHECK_EQ(fenSnapshot(after), fenSnapshot(before));
    }
}

static void testFenwickRandomStaysConsistent() {
    beginTest("Fenwick 木: ランダム生成は指定の個数で、流し終えても ft が崩れない");

    for (int count : {1, 6, 16}) {
        FenwickVisualizer t;
        t.load("genRandom", std::to_string(count));
        val s = t.getState(val::object());
        std::vector<int> v = valToVector(s["values"]);
        CHECK_EQ((int)v.size(), count);
        for (int x : v) CHECK(1 <= x && x <= 9);
        CHECK_EQ(s["ops"]["length"].as<int>(), 5);
        t.runToEnd();
        CHECK(t.getState(val::object())["finished"].as<bool>());
        CHECK(fenConsistent(t));
    }

    FenwickVisualizer empty;
    empty.load("setValues", "");
    CHECK(empty.getState(val::object())["finished"].as<bool>());
    CHECK(!empty.step());
}

// ==========================================

int main(int argc, char** argv) {
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--verbose" || a == "-v") g_verbose = true;
    }

    testStepRunToEndEquivalence();
    testHelloWorld();
    testJumpTable();
    testEofIsMinusOne();
    testCellWrapAround();
    testOutOfRangeLeft();
    testOutOfRangeRight();
    testStepBackRoundTrip();
    testStepBackOnEmptyHistory();
    testStepBackAfterRunToEnd();
    testRunToEndTerminatesOnInfiniteLoop();
    testInterruptedClearsOnStep();
    testRunToEndNotInterruptedNormally();
    testOutputLimitStopsRunaway();
    testStepAfterOutputLimitStaysBounded();
    testStepBackRestoresInputAndOutput();
    testLoadResetsState();
    testLoadSkipsToFirstCommand();
    testUnclosedStopsBeforeRunning();
    testGetStateWindow();

    beginSection("Graph");
    testNoSelfLoopWhenDisallowed();
    testSelfLoopAppearsWhenAllowed();
    testNoMultiEdgeWhenDisallowed();
    testEdgeCountNeverExceedsRequest();
    testCompleteGraphEdgeCount();
    testNodeCountIsClamped();
    testCustomGraphParsing();
    testCustomGraphOptionalWeight();
    testCustomGraphRejectsOutOfRangeVertices();
    testCustomGraphIgnoresJunkLines();
    testLayoutProducesFiniteCoordinates();
    testLayoutDoesNotCollapseNodes();
    testPrepareIsIdempotentOnceStable();
    testGraphHasNoAlgorithmStep();
    testGraphTextOnlyWhenRequested();
    testColorChannelReachesTheView();
    testResetColors();
    testColorSettersIgnoreOutOfRange();
    testGenerationChangesOnRebuild();
    testAutomatonIsAlwaysDirected();
    testAutomatonStartAndAcceptingStates();
    testAutomatonDropsStaleStatesOnRegenerate();

    beginSection("BFS / DFS");
    testTraversalVisitsExactlyTheReachableSet();
    testTraversalVisitsEachVertexOnce();
    testBfsFindsShortestPath();
    testPathIsActuallyWalkable();
    testNoPathWhenUnreachable();
    testDfsGoesDeepBeforeWide();
    testStepCountIsBounded();
    testStepBackReturnsToInitialState();
    testStepBackRestoresEveryIntermediateState();
    testRunToEndMatchesRepeatedStep();
    testTraversalColorsNodesAndEdges();
    testTraversalResetsWhenGraphChanges();
    testTraversalHandlesInvalidStart();
    testStartEqualsGoal();

    beginSection("Dijkstra");
    testDijkstraDistancesMatchReference();
    testDijkstraPrefersCheaperDetour();
    testDijkstraReparentsOnRelaxation();
    testDijkstraSettlesInDistanceOrder();
    testDijkstraUnreachableGoal();
    testDijkstraStepBackRestoresState();
    testDijkstraReportsNegativeEdges();

    beginSection("頂点の重み");
    testNodeWeightsFromText();
    testNodeWeightsOmittedIsZero();
    testNodeWeightsRoundTripThroughText();
    testDijkstraDoesNotDestroyNodeWeights();

    beginSection("連結なグラフの生成");
    testConnectedOptionReachesEveryVertex();
    testWithoutConnectedOptionItCanBeDisconnected();
    testConnectedRaisesEdgeCountToSpanningTree();
    testConnectedKeepsRequestedEdgeCount();
    testConnectedWithoutMultiEdgeHasNoDuplicates();
    testConnectedWithTinyGraphs();
    testConnectedGraphIsFullyTraversed();

    beginSection("円形配置の並び順");
    testCircularOrderPlacesEveryVertexOnce();
    testCircularOrderHandlesEdgeCases();
    testSparseStructuresKeepForceLayout();
    testDenseStructuresUseCircularLayout();
    testCircularOnlyForNearCompleteGraphs();

    beginSection("重み付き / 重み無し");
    testUnweightedGraphHasNoWeightColumn();
    testCustomHeaderDoesNotEatTheBody();
    testNodeWeightLineDoesNotEatAnEdge();
    testDijkstraOnUnweightedCountsEdges();

    beginSection("DFA");
    testDfaAcceptsAndRejects();
    testDfaStepMatchesRunToEnd();
    testDfaStepBackReturnsToPreviousState();
    testDfaStopsWhenTransitionIsMissing();
    testDfaDetectsNondeterminism();
    testDfaTextRoundTrip();
    testGeneratedDfaIsDeterministicAndPartial();
    testUndefinedTransitionIsARejection();

    beginSection("木の配置");
    testTreeDepthBecomesY();
    testTreeParentIsCenteredOverChildren();
    testTreeNodesDoNotOverlap();
    testWideNodesDoNotOverlap();
    testDefaultWidthKeepsOldLayout();
    testForestIsPlacedSideBySide();
    testTreeLayoutHandlesEdgeCases();
    testTreeLayoutEasesToTarget();

    beginSection("二分探索木");
    testBstInorderIsSorted();
    testBstDrawsSmallerValuesOnTheLeft();
    testBstIgnoresDuplicates();
    testBstStepMatchesRunToEnd();
    testBstStepBackReturnsToPreviousState();
    testBstHandlesEmptyInput();
    testGeneratedValuesHaveNoDuplicates();

    beginSection("ヒープの構築");
    testHeapConditionHolds();
    testMinHeapReversesTheOrder();
    testHeapShapeIsCompleteBinaryTree();
    testSwapMovesNodesInsteadOfJumping();
    testHeapStepMatchesRunToEnd();
    testHeapStepBackReturnsToPreviousState();
    testHeapHandlesEmptyInput();

    beginSection("trie の構築");
    testTrieHoldsExactlyTheInsertedWords();
    testTrieSharesCommonPrefixes();
    testTrieChildrenAreInAlphabeticalOrder();
    testTrieStepMatchesRunToEnd();
    testTrieStepBackReturnsToPreviousState();
    testTrieHandlesEmptyInput();

    beginSection("ハフマン木の構築");
    testHuffmanBuildsOneTreeFromTheForest();
    testHuffmanGivesShorterCodesToFrequentCharacters();
    testHuffmanNodesDoNotOverlap();
    testHuffmanEdgesCarryCodeBits();
    testHuffmanStepMatchesRunToEnd();
    testHuffmanStepBackReturnsToPreviousState();
    testHuffmanHandlesTinyInput();

    beginSection("AVL 木の構築");
    testAvlStaysBalanced();
    testAvlKeepsHeightLow();
    testAvlRotationCases();
    testAvlIgnoresDuplicates();
    testAvlStepMatchesRunToEnd();
    testAvlStepBackReturnsToPreviousState();
    testAvlHandlesEmptyInput();

    beginSection("B木の構築");
    testBTreeLeavesAreAtTheSameDepth();
    testBTreeNodeSizesAreInRange();
    testBTreeInorderIsSorted();
    testBTreeKeepsHeightLow();
    testBTreeOrderChangesTheShape();
    testBTreeIgnoresDuplicates();
    testBTreeWidensNodesThatHoldSeveralValues();
    testBTreeReportsWhereTheRisingValueLanded();
    testBTreeStepMatchesRunToEnd();
    testBTreeStepBackReturnsToPreviousState();
    testBTreeHandlesEmptyInput();

    beginSection("配列を一列に並べる配置");
    testLineKeepsIndexOrder();
    testLineBoxesDoNotOverlap();

    beginSection("探索");
    testSearchesFindWhatIsThere();
    testLinearLooksAtEveryPlaceUntilItFinds();
    testBinaryHalvesTheRange();
    testBinaryLooksAtFewerPlacesThanLinear();
    testBinaryRunsOnUnsortedInput();
    testSearchesStepBackAndHandleTinyInput();
    beginSection("クラスカル法");
    testKruskalLooksAtEdgesInWeightOrder();
    testKruskalTakesTwoStepsPerEdge();
    testKruskalRejectsEdgesThatCloseACycle();
    testKruskalFindsMinimumSpanningTree();
    testKruskalLooksAtEveryEdge();
    testKruskalOnDisconnectedGraphMakesAForest();
    testKruskalStepMatchesRunToEndAndStepsBack();
    testKruskalRestartsWhenGraphChanges();

    beginSection("プリム法");
    testPrimSettlesByCheapestEdgeAndBuildsMst();
    testPrimKeyIsEdgeWeightNotPathLength();
    testPrimOnDisconnectedGraphStopsAtComponent();
    testPrimStepMatchesRunToEndAndStepsBack();

    beginSection("ヒープソート");
    testHeapSortBuildStartsFromLastInternalNodeAndMakesAHeap();
    testHeapSortSiftsDownOneComparisonPerStep();
    testHeapSortExtractSwapsRootWithLastAndSettlesIt();
    testHeapSortEndsSortedAscending();
    testHeapSortStepMatchesRunToEndAndStepsBack();

    beginSection("二部グラフ判定");
    testBipartiteEvenCycleSplitsEveryEdge();
    testBipartiteOddCycleStopsAtTheConflict();
    testBipartiteStartsEachComponentFromSmallestUncolored();
    testBipartiteSelfLoopIsAConflict();
    testBipartiteLooksAtOneEdgePerStep();
    testBipartiteReportsWhatEachStepDid();
    testBipartiteStepMatchesRunToEndAndStepsBack();
    testBipartiteGeneratorAlwaysMakesBipartiteGraphs();

    beginSection("Union-Find");
    testUnionFindClimbsOneEdgePerStep();
    testUnionFindCompressesPathOneNodePerStep();
    testUnionLinksSmallerUnderLarger();
    testUnionOfSameSetChangesNothing();
    testUnionFindEdgesMatchParents();
    testUnionFindElementCountFollowsTheOps();
    testUnionFindStepMatchesRunToEndAndStepsBack();
    testUnionFindOptionsCanBeSwitchedOff();
    testUnionFindRandomOpsStayInRange();

    beginSection("セグメント木");
    testSegtreeBuildsOneNodePerStep();
    testSegtreeQueryMatchesBruteForce();
    testSegtreeQueryLooksAtOneNodePerStep();
    testSegtreeEmptyAndOutOfRangeQueries();
    testSegtreeUpdateClimbsToTheRoot();
    testSegtreeStepMatchesRunToEndAndStepsBack();
    testSegtreeRandomStaysInRange();

    beginSection("Fenwick 木");
    testFenwickBuildAddsUpward();
    testFenwickSumJumpsLeft();
    testFenwickAddClimbsRight();
    testFenwickClampsIndices();
    testFenwickBoxesSpanTheirRange();
    testFenwickStepMatchesRunToEndAndStepsBack();
    testFenwickRandomStaysConsistent();

    beginSection("スタック / キュー / デック");
    testSameOpsGiveDifferentOrder();
    testDequeUsesBothEnds();
    testHeldValuesStayPackedToTheLeft();
    testOnlyTheHeldCellsAreDrawn();
    testCellsEnterAndLeaveFromOutside();
    testOutsideSitsJustBeyondTheHeldCells();
    testViewKeepsTheHeldCellsCentered();
    testViewSizeHoldsForSmallContainers();
    testPoppedCellLeavesTheScreen();
    testEmptyPopDoesNothing();
    testNodesFitTheOperations();
    testDequeStepMatchesRunToEndAndStepsBack();
    testDequeHandlesEmptyInput();

    beginSection("ソート");
    testSortsAscending();
    testSortsSettleEveryPosition();
    testSortsKeepTheSameValues();
    testScanSortsDoNotStopEarly();
    testSortsStepMatchesRunToEnd();
    testSortsStepBackReturnsToPreviousState();
    testSortsHandleTinyInput();
    testSelectionSwapsOncePerRound();
    testEveryPositionTakesTheSameSteps();
    testQuickSplitsAroundThePivot();
    testQuickTakesEmptyRangesToo();
    testMergeProducesSortedRuns();
    testBucketCountsEveryValue();
    testBucketCountsMoreValuesThanTheRange();
    testBucketExpandsVisitingEveryIndex();
    testBucketNeverCompares();
    testBucketSettlesAsItWrites();
    testBucketClampsOutOfRange();
    testBucketLabelsAreTheIndices();
    testBucketRandomAllowsDuplicates();
    testRadixMovesZerosThenOnesStably();
    testRadixLaterPassKeepsEarlierOrder();
    testRadixRunsEveryBitEvenWhenAllValuesShareIt();
    testRadixNeverCompares();
    testRadixSettlesOnlyWhenTheLastPassCopiesBack();
    testRadixDigitFocusFollowsThePass();
    testRadixMovesOnlyTheValue();
    testRadixHandlesTwentyValues();
    testRadixClampsOutOfRange();
    testRadixRandomAllowsDuplicates();
    testMergeUsesTheWorkRow();
    testInsertionHoldsTheValueInTheHole();
    testShakerCarriesASmallValueLeftInOneScan();

    if (g_failures == 0) {
        std::cout << "core: OK (" << g_checks << " checks)" << std::endl;
        return 0;
    }
    std::cerr << std::endl << "core: FAILED " << g_failures << " / "
              << g_checks << " checks" << std::endl;
    return 1;
}
