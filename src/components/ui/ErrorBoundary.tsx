import { Component } from 'react';
import type { ErrorInfo, ReactNode } from 'react';

interface Props {
  children: ReactNode;
}

interface State {
  error: Error | null;
}

const box: React.CSSProperties = {
  padding: 20, fontFamily: 'sans-serif', color: '#000', backgroundColor: '#fff',
};

/**
 * 描画中やエンジン呼び出しで例外が出たときの受け皿。
 * これが無いと React はページ全体を外し、真っ白な画面だけが残る。
 */
export class ErrorBoundary extends Component<Props, State> {
  state: State = { error: null };

  static getDerivedStateFromError(error: unknown): State {
    return { error: error instanceof Error ? error : new Error(String(error)) };
  }

  componentDidCatch(error: unknown, info: ErrorInfo) {
    console.error(error, info.componentStack);
    // ブラウザの「戻る」は URL を変えるだけで、この画面は残る。移った先で読み込み直す
    window.addEventListener('popstate', () => window.location.reload(), { once: true });
  }

  render() {
    const { error } = this.state;
    if (!error) return this.props.children;

    return (
      <div style={box}>
        <h2 style={{ color: '#b71c1c' }}>エラーが起きたため表示を止めました</h2>
        {/* WASM が abort すると、同じページのエンジンは使い続けられないので読み込み直す */}
        <p>ページを読み込み直すと、最初の状態から使えます。</p>
        <p style={{ display: 'flex', gap: 8 }}>
          <button onClick={() => window.location.reload()} style={{ cursor: 'pointer' }}>
            読み込み直す
          </button>
          <button onClick={() => window.location.assign('/')} style={{ cursor: 'pointer' }}>
            一覧へ戻る
          </button>
        </p>
        {import.meta.env.DEV && <pre style={{ whiteSpace: 'pre-wrap' }}>{error.stack ?? error.message}</pre>}
      </div>
    );
  }
}
