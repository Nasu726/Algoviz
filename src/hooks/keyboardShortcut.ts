import { useEffect } from 'react';

interface ShortcutHandlers {
  // Esc は VisualizerShell が「戻る」ボタンと同じ経路で処理する。
  // 既存ページの呼び出しを単純に保つため互換用に残している。
  onEsc?: () => void;
  onSave?: () => void;      // Ctrl+S (Load/Reset)
  onSaveFile?: () => void;      // Ctrl+Alt+S (Save code as a File)
  onFocus?: () => void;      // Ctrl+F (Focus)
  onPlayPause?: () => void; // Space or Ctrl+Enter
  onStepNext?: () => void;  // Ctrl+Right
  onStepBack?: () => void;  // Ctrl+Left
  onSpeedUp?: () => void;  // Ctrl+Up
  onSpeedDown?: () => void;  // Ctrl+Down
  onHelp?: () => void;      // Ctrl+H
}

/** 文字を打つ場所か。ここではカーソル移動などのキー操作を横取りしない */
export const isEditableTarget = (target: EventTarget | null): boolean => {
  if (!(target instanceof HTMLElement)) return false;
  if (target.isContentEditable) return true;
  if (target instanceof HTMLTextAreaElement || target instanceof HTMLSelectElement) return true;
  if (target instanceof HTMLInputElement) {
    // チェックボックスやボタンは文字を打たない
    return !['checkbox', 'radio', 'button', 'submit', 'reset', 'range', 'color', 'file', 'image'].includes(target.type);
  }
  return false;
};

export const useKeyboardShortcuts = (handlers: ShortcutHandlers) => {
  useEffect(() => {
    // ブラウザの既定動作は、そのページに処理があるときだけ止める。
    // 処理の無いページで Ctrl+F (ページ内検索) などを潰さないため。
    const fire = (e: KeyboardEvent, handler?: () => void) => {
      if (!handler) return;
      e.preventDefault();
      handler();
    };

    const handleKeyDown = (e: KeyboardEvent) => {
      // 日本語入力の変換中のキーは、変換のためのもの
      if (e.isComposing || e.keyCode === 229) return;

      // Ctrl (Command) キーが押されているか
      const isCtrl = e.ctrlKey || e.metaKey;
      if (!isCtrl) return;

      // 入力欄の中では、Ctrl+矢印は単語・行頭への移動、Ctrl+F は検索として残す。
      // 実行 (Ctrl+Enter)・読み込み (Ctrl+S)・保存・ヘルプは入力欄からでも使えるようにする
      const editing = isEditableTarget(e.target);

      // Ctrl + H: ヘルプ
      if (e.key === 'h') fire(e, handlers.onHelp);

      // Ctrl + S: 読み込み / リセット
      if (e.key === 's' && !e.altKey) fire(e, handlers.onSave);

      // Ctrl + Alt + S: コードをファイルとして保存
      if (e.key === 's' && e.altKey) fire(e, handlers.onSaveFile);

      // Ctrl + Enter: 実行/停止
      if (e.key === 'Enter') fire(e, handlers.onPlayPause);

      if (editing) return;

      // Ctrl + F: 追従切り替え
      if (e.key === 'f') fire(e, handlers.onFocus);

      // Ctrl + →: 進む
      if (e.key === 'ArrowRight') fire(e, handlers.onStepNext);

      // Ctrl + ←: 戻る
      if (e.key === 'ArrowLeft') fire(e, handlers.onStepBack);

      // Ctrl + ↑: スピードアップ
      if (e.key === 'ArrowUp') fire(e, handlers.onSpeedUp);

      // Ctrl + ↓: スピードダウン
      if (e.key === 'ArrowDown') fire(e, handlers.onSpeedDown);
    };

    window.addEventListener('keydown', handleKeyDown);
    return () => window.removeEventListener('keydown', handleKeyDown);
  }, [handlers]); // ハンドラが変わったら再登録
};
