import { useEffect, useReducer, useState } from 'react'
import { createRoot } from 'react-dom/client'
import { Interface } from './components/ui'
import { liveSource } from './data/live'
import { Topology } from './views/Topology'
import { Analyzer } from './views/Analyzer'
import { Composer } from './views/Composer'
import '@fontsource/inter/latin-300.css'
import '@fontsource/inter/latin-400.css'
import '@fontsource/inter/latin-500.css'
import '@fontsource/inter/latin-600.css'
import '@fontsource/inter/latin-700.css'
import '@fontsource/jetbrains-mono/latin-400.css'
import '@xyflow/react/dist/style.css'
import '@xterm/xterm/css/xterm.css'
import logo from './assets/logo.png'
import './theme.css'
const s = liveSource()
function App() {
  const [tab, setTab] = useState(0)
  const [, refresh] = useReducer((x) => x + 1, 0)
  useEffect(() => s.subscribe(refresh), [])
  return (
    <>
      <header>
        <div className="brand">
          <img src={logo} alt="" />
          Bento Lab
        </div>
        <nav>
          {['Topology', 'Bus analyzer', 'Message composer'].map((name, i) => (
            <button className={tab === i ? 'active' : ''} key={i} onClick={() => setTab(i)}>
              {name}
              {i === 2 && s.periodic && <i />}
            </button>
          ))}
        </nav>
        <div className="right">
          <Interface s={s} />
          <div className="connection">
            <i />
            {s.connected ? s.current.mode : 'Offline'}
          </div>
        </div>
      </header>
      {s.error && (
        <div role="alert" className="lab-alert">
          {s.error}
        </div>
      )}
      <main key={s.current.name}>
        {[Topology, Analyzer, Composer].map((View, i) => (
          <div className="page" hidden={tab !== i} key={i}>
            <View s={s} />
          </div>
        ))}
      </main>
    </>
  )
}
createRoot(document.getElementById('root')!).render(<App />)
