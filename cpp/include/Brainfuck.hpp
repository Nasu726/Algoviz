#pragma once
#include "IVisualizer.hpp"
#include <vector>
#include <string>
#include <unordered_map>
#include <cstdint> // uint8_t

class Brainfuck : public IVisualizer {
private:
    std::vector<uint8_t> tape;       // メモリ
    std::string code;                // ソースコード
    std::size_t ptr = 0;             // データポインタ
    std::size_t pc = 0;              // プログラムカウンタ
    
    std::string inputBuffer;             // 入力 (load で受け取ったものを丸ごと持つ)
    std::size_t inputPos = 0;            // 入力をどこまで読んだか
    std::string outputBuffer;            // 出力バッファ
    // 変数名バッファ
    std::unordered_map<std::size_t, std::string> nameBuffer;
    std::string errorMessage;            // エラーメッセージ

    long long int stepCount = 0;     // 実行ステップ数カウント
    int modi = 256;                  // セルの値の範囲を決定
    bool error = false;              // エラーフラグ
    bool interrupted = false;        // runToEnd がステップ上限で打ち切られた

    // runToEnd の1回あたりのステップ上限。
    // WASM はメインスレッドで同期実行されるため、停止しないプログラム
    // (例: "+[]" や EOF=-1 での ",[.,]") を無制限に回すとタブごと固まる。
    static constexpr long long RUN_STEP_LIMIT = 50000000;

    // 保持するスナップショットの数。1つあたりテープ 30000 バイトを複製する。
    static constexpr std::size_t HISTORY_LIMIT = 1000;

    // 出力の上限 (バイト)。出力し続けるプログラム (例: "+[.]") を一気に実行すると
    // 出力が際限なく伸び、画面への受け渡しも含めてメモリを食い潰す。超えたらエラーで止める。
    static constexpr std::size_t OUTPUT_LIMIT = 1 << 20;

    // 出力は末尾に足すだけ、入力は先頭から読むだけなので、履歴には文字列そのものではなく
    // 「その時点の出力の長さ」と「入力の読み位置」だけを持てば戻せる。
    // 文字列を丸ごと持つと、1ステップごとに出力全体を複製してメモリが溢れる。
    struct Snapshot {
        std::vector<uint8_t> tape;       // メモリ
        std::size_t ptr = 0;             // データポインタ
        std::size_t pc = 0;              // プログラムカウンタ
        
        std::size_t inputPos = 0;        // 入力の読み位置
        std::size_t outputLength = 0;    // 出力の長さ
        // 変数名バッファ
        std::unordered_map<std::size_t, std::string> nameBuffer;
        long long int stepCount = 0;               // 実行ステップ数カウント 
    };

    std::vector<Snapshot> history;

    std::unordered_map<std::size_t, std::size_t> jumpTable; // ジャンプ先
    
    // 前処理。[ と ] を対応付ける。
    // 戻り値は、対応する相手がいなくて動かせない文字の位置。無ければ code.length()
    std::size_t analyzeJump();

    // 相手のいない [ ] ! を、「2行目の5文字目の」のように位置を付けて説明する
    std::string describeUnclosed(std::size_t pos) const;

    bool isValidCommand(char c) const;

    void pushHistory(); // 現在の状態をスナップショットとして積む

    // 1命令だけ実行する。step() と runToEnd() の共通の中身。
    // record が true のときだけ実行前の状態を履歴に積む。
    bool execOne(bool record);

public:
    Brainfuck();
    ~Brainfuck() override = default;

    void load(const std::string& source, const std::string& input) override;
    bool step() override;
    void runToEnd() override;
    void stepBack() override;
    emscripten::val getState(emscripten::val params) override;
    std::string getOutput() override;

    void setBrainfuckModint(const bool mod256);
};