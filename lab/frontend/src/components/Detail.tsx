import { useEffect, useRef, useState } from 'react'
import { Terminal } from '@xterm/xterm'
import { FitAddon } from '@xterm/addon-fit'
import { Settings, Terminal as Prompt, X } from 'lucide-react'
import type { Source, Device } from '../data/source'
import { Icon, Select } from './ui'

function Console({ s, uid }: { s: Source; uid: string }) {
  const ref = useRef<HTMLDivElement>(null)
  useEffect(() => {
    const el = ref.current!,
      session = s.terminal(uid)
    const term = new Terminal({
      fontSize: 12,
      fontFamily: 'JetBrains Mono,monospace',
      cursorBlink: true,
      theme: { background: '#111111', foreground: '#eeeeee', cursor: '#cccccc' },
      scrollback: 250,
    })
    const fit = new FitAddon()
    term.loadAddon(fit)
    term.open(el)
    const observer = new ResizeObserver(() => {
      if (el.clientHeight && el.clientWidth) fit.fit()
    })
    observer.observe(el)
    const prompt = '> '
    term.write(prompt + 'info\r\n' + session.welcome + '\r\n' + prompt)
    let line = ''
    term.onData((data) => {
      if (data.startsWith('\x1b')) return
      for (const c of data) {
        if (c === '\r') {
          if (line === 'clear') {
            term.clear()
            term.write('\r\x1b[2K' + prompt)
          } else term.write('\r\n' + (line ? session.execute(line) + '\r\n' : '') + prompt)
          line = ''
        } else if (c === '\x7f' && line) {
          line = line.slice(0, -1)
          term.write('\b \b')
        } else if (c >= ' ' && c <= '~' && line.length < 256) {
          line += c
          term.write(c)
        }
      }
    })
    return () => {
      observer.disconnect()
      term.dispose()
    }
  }, [s, uid])
  return <div className="console" ref={ref} />
}
export function Detail({ s, node, close }: { s: Source; node: Device; close: () => void }) {
  const [edit, setEdit] = useState(true),
    [d, set] = useState({ ...node }),
    [error, fail] = useState('')
  const v = s.current.virtual
  const toggle = node.state === 'Operational' || node.state === 'Restarting' ? 'Stop' : 'Start'
  useEffect(() => {
    set((previous) => ({ ...previous, state: node.state }))
  }, [node.state])
  return (
    <aside className="panel detail" aria-label="Node details">
      <div className="detail-title" data-profile={node.kind}>
        <Icon kind={node.kind === 'motor' && node.name === 'Arm' ? 'arm' : node.kind} size={23} />
        <h3>
          {node.name} · Node {node.id}
        </h3>
        <button className="plain" aria-label="Close node details" onClick={close}>
          <X />
        </button>
      </div>
      <div className="meta">
        <span data-state={node.state}>{node.state}</span> · Mock{' '}
        {v ? 'virtual stdin/stdout' : 'USB serial'}
      </div>
      <div className="tabs">
        <button className={edit ? 'active' : ''} onClick={() => setEdit(true)}>
          <Settings />
          Settings
        </button>
        <button className={!edit ? 'active' : ''} onClick={() => setEdit(false)}>
          <Prompt />
          Terminal
        </button>
      </div>
      {edit ? (
        <form
          onSubmit={(e) => {
            e.preventDefault()
            try {
              s.save(d)
              fail('')
              set({ ...node })
            } catch (err) {
              fail((err as Error).message)
            }
          }}
        >
          <fieldset disabled={!v || node.state === 'Restarting'}>
            <label>
              Friendly name
              <input
                required
                maxLength={32}
                value={d.name}
                onChange={(e) => set({ ...d, name: e.target.value })}
              />
            </label>
            <label>
              Node ID
              <input
                type="number"
                min={0}
                max={127}
                required
                value={Number.isNaN(d.id) ? '' : d.id}
                onChange={(e) => set({ ...d, id: e.target.valueAsNumber })}
              />
            </label>
            <label>
              {s.templates.find((t) => t.kind === node.kind)!.field}
              <input
                required
                type="number"
                value={Number.isNaN(d.amount) ? '' : d.amount}
                onChange={(e) => set({ ...d, amount: e.target.valueAsNumber })}
              />
            </label>
            <label>
              Lifecycle / configuration
              <Select
                value={d.state}
                onChange={(e) => set({ ...d, state: e.target.value as Device['state'] })}
              >
                {['Operational', 'Maintenance', 'Stopped'].map((t) => (
                  <option key={t}>{t}</option>
                ))}
              </Select>
            </label>
          </fieldset>
          <div className="identity">
            <span>Identity (UUID)</span>
            {node.uid}
          </div>
          {error && <div role="alert">{error}</div>}
          {v ? (
            <div className="actions">
              <button
                type="button"
                data-action={toggle}
                onClick={() => {
                  s.act(node.uid, toggle)
                  set({ ...node })
                }}
              >
                {toggle}
              </button>
              <button
                type="button"
                data-action="Restart"
                onClick={() => {
                  s.act(node.uid, 'Restart')
                  set({ ...node })
                }}
              >
                Restart
              </button>
              <button
                data-action="Save"
                disabled={
                  node.state === 'Restarting' ||
                  (d.name === node.name &&
                    d.id === node.id &&
                    d.amount === node.amount &&
                    d.state === node.state)
                }
              >
                Save changes
              </button>
            </div>
          ) : (
            <p>Discovered node · Read-only</p>
          )}
        </form>
      ) : (
        <Console s={s} uid={node.uid} />
      )}
    </aside>
  )
}
