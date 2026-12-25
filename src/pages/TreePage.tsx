import React, { useEffect, useRef, useState } from 'react';
import { GraphRenderer } from '../components/visualizers/GraphRenderer';
import { VisualizerShell } from '../components/ui/VisualizerShell';
import { SidebarLayout } from '../components/ui/SidebarLayout';
import { TreeSetupPanel } from '../components/tree/TreeSetupPanel';
import { TreePanel } from '../components/tree/TreePanel';
import { SegTreePanel } from '../components/tree/SegTreePanel';
import { FenwickPanel } from '../components/tree/FenwickPanel';
import { TreeHelp } from '../components/tree/TreeHelp';
import { useKeyboardShortcuts } from '../hooks/keyboardShortcut';
import { useLayoutTier } from '../hooks/useLayoutTier';
import { usePlayback } from '../hooks/usePlayback';
import { parseValues, parseOps } from '../utils/parseInput';
import { TREE_TITLE, treeAlgorithm, defaultValues, defaultOps, usesWords, usesText, usesOps, opTable } from '../components/tree/types';
import type { TreeVariant, Monoid } from '../components/tree/types';
import type { VisualizerEngine, GraphState } from '../types/engine';

interface Props {
    engine: VisualizerEngine;
    onBack: () => void;
    /** このページが見せるものを1つに固定する */
    variant: TreeVariant;
}

// 木のビジュアライザのページ。GraphPage とは決めることが重ならないので分けている。
// 枠 / 並べ替え / 再生は共通の部品をそのまま使う。
//
// variant ごとの違いはパネルの中に閉じ込め、ここは題とコマンド名だけを変える。
export const TreePage: React.FC<Props> = ({ engine, onBack, variant }) => {
    const tier = useLayoutTier();

    const [valueText, setValueText] = useState(defaultValues[variant]);
    const [maxHeap, setMaxHeap] = useState(true);
    const [order, setOrder] = useState(4);
    const [opsText, setOpsText] = useState(defaultOps[variant] ?? '');
    const [monoid, setMonoid] = useState<Monoid>('sum');
    const [inputError, setInputError] = useState('');
    const [count, setCount] = useState('10');
    const [state, setState] = useState<GraphState | null>(null);
    const [isLoaded, setIsLoaded] = useState(false);
    const [isHelpOpen, setIsHelpOpen] = useState(false);

    // 入力欄の最新値をコマンド組み立て時に読む。依存配列に並べると
    // 入力するたびに木が作り直されてしまう。
    const latest = useRef({ valueText, count, opsText, monoid });
    latest.current = { valueText, count, opsText, monoid };

    const readState = () => setState(engine.getState<GraphState>({}));

    // 何を入れるかは variant で決まる
    const loadCommand = usesText(variant) ? 'setText'
        : usesWords(variant) ? 'setWords'
        : 'setValues';

    const { isPlaying, setIsPlaying, delay, setDelay, toggle, onSpeedUp, onSpeedDown } =
        usePlayback(() => {
            if (!engine.step()) setIsPlaying(false);
            readState();
        });

    // 値を入れ直す。操作の並びも入れるものは、続けて操作も入れる。
    // 読めないものがあれば、どちらも入れずに知らせる
    const loadInputs = () => {
        const { valueText, opsText } = latest.current;
        const table = opTable[variant];
        // 単語と文章は、どんな文字でも C++ 側が読める
        const values = loadCommand === 'setValues'
            ? parseValues(valueText, usesOps(variant)) : { text: valueText, error: '' };
        const ops = table ? parseOps(opsText, table) : { text: '', error: '' };
        const error = values.error || ops.error;
        setInputError(error);
        if (error) return;
        engine.load(loadCommand, values.text);
        if (table) engine.load('setOps', ops.text);
    };

    const applyValues = () => {
        setIsPlaying(false);
        loadInputs();
        readState();
    };

    const generateRandom = () => {
        setIsPlaying(false);
        engine.load('genRandom', latest.current.count);
        setInputError('');
        // 生成された値を入力欄にも反映する
        const s = engine.getState<GraphState>({});
        setState(s);
        setValueText((s.values ?? []).join(' '));
        // 操作は1つずつ行に分ける
        if (usesOps(variant)) setOpsText((s.ops ?? []).join('\n'));
    };

    useEffect(() => {
        if (!engine) return;
        setIsPlaying(false);
        engine.setAlgorithm(treeAlgorithm(variant));
        if (variant === 'segtree') engine.load('setMonoid', latest.current.monoid);
        loadInputs();
        readState();
        setIsLoaded(true);
        // eslint-disable-next-line react-hooks/exhaustive-deps
    }, [engine, variant]);

    // 次数が変われば出来上がる木も変わるので、C++ 側で作り直す
    const changeOrder = (v: number) => {
        setIsPlaying(false);
        setOrder(v);
        engine.load('setOrder', String(v));
        loadInputs();
        readState();
    };

    // 向きが変われば出来上がる木も変わるので、C++ 側で作り直す
    const changeMaxHeap = (v: boolean) => {
        setIsPlaying(false);
        setMaxHeap(v);
        engine.load('setMaxHeap', v ? '1' : '0');
        loadInputs();
        readState();
    };

    // 集約が変われば木の値も変わるので、C++ 側で作り直す
    const changeMonoid = (v: Monoid) => {
        setIsPlaying(false);
        setMonoid(v);
        engine.load('setMonoid', v);
        loadInputs();
        readState();
    };

    const handleReset = () => { setIsPlaying(false); engine.load('resetRun', ''); readState(); };
    const handleStep = () => { setIsPlaying(false); engine.step(); readState(); };
    const handleStepBack = () => { setIsPlaying(false); engine.stepBack(); readState(); };
    const handleRunToEnd = () => { setIsPlaying(false); engine.runToEnd(); readState(); };

    useKeyboardShortcuts({
        onEsc: !isHelpOpen ? onBack : undefined,
        onHelp: () => setIsHelpOpen(!isHelpOpen),
        onSave: !isHelpOpen ? applyValues : undefined,
        onPlayPause: !isHelpOpen ? toggle : undefined,
        onStepNext: !isHelpOpen ? handleStep : undefined,
        onStepBack: !isHelpOpen ? handleStepBack : undefined,
        onSpeedUp: () => { if (!isHelpOpen) onSpeedUp(); },
        onSpeedDown: () => { if (!isHelpOpen) onSpeedDown(); },
    });

    const compact = tier === 'narrow';
    const maxValues = usesText(variant) ? (state?.maxLeaves ?? 25)
        : usesWords(variant) ? (state?.maxWords ?? 12)
        : (state?.maxValues ?? 50);

    return (
        <VisualizerShell
            title={TREE_TITLE[variant]}
            compact={compact}
            onBack={onBack}
            isHelpOpen={isHelpOpen}
            setIsHelpOpen={setIsHelpOpen}
            help={<TreeHelp variant={variant} maxValues={maxValues} />}
        >
            <SidebarLayout
                tier={tier}
                setupPanel={
                    <TreeSetupPanel
                        variant={variant}
                        maxHeap={maxHeap}
                        setMaxHeap={changeMaxHeap}
                        order={order}
                        setOrder={changeOrder}
                        opsText={opsText}
                        setOpsText={setOpsText}
                        monoid={monoid}
                        setMonoid={changeMonoid}
                        valueText={valueText}
                        setValueText={setValueText}
                        count={count}
                        setCount={setCount}
                        maxValues={maxValues}
                        onApply={applyValues}
                        inputError={inputError}
                        onGenerateRandom={generateRandom}
                        compact={compact}
                    />
                }
                canvas={isLoaded ? <GraphRenderer engine={engine} showWeights={usesText(variant) || variant === 'avl'} /> : null}
                controlPanel={variant === 'fenwick' ? (
                    <FenwickPanel
                        state={state}
                        isPlaying={isPlaying}
                        delay={delay}
                        setDelay={setDelay}
                        onReset={handleReset}
                        onPlayPause={toggle}
                        onStepBack={handleStepBack}
                        onStepNext={handleStep}
                        onRunToEnd={handleRunToEnd}
                        horizontal={tier !== 'wide'}
                        compact={compact}
                    />
                ) : variant === 'segtree' ? (
                    <SegTreePanel
                        state={state}
                        isPlaying={isPlaying}
                        delay={delay}
                        setDelay={setDelay}
                        onReset={handleReset}
                        onPlayPause={toggle}
                        onStepBack={handleStepBack}
                        onStepNext={handleStep}
                        onRunToEnd={handleRunToEnd}
                        horizontal={tier !== 'wide'}
                        compact={compact}
                    />
                ) : (
                    <TreePanel
                        variant={variant}
                        state={state}
                        isPlaying={isPlaying}
                        delay={delay}
                        setDelay={setDelay}
                        onReset={handleReset}
                        onPlayPause={toggle}
                        onStepBack={handleStepBack}
                        onStepNext={handleStep}
                        onRunToEnd={handleRunToEnd}
                        horizontal={tier !== 'wide'}
                        compact={compact}
                    />
                )}
            />
        </VisualizerShell>
    );
};
