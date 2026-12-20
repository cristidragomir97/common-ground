import { Inertial } from './Telemetry'
import { useEffect, useRef, useState } from 'react'
import { Terminal } from '@xterm/xterm'
import { FitAddon } from '@xterm/addon-fit'
import { X } from 'lucide-react'
import type { Source, Device } from '../data/source'
import { Icon, Select, StatusLight } from './ui'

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
    const unsubscribe = s.listen(uid, (text) =>
      term.write('\r\x1b[2K' + text + '\r\n' + prompt + line),
    )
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
      unsubscribe()
      observer.disconnect()
      term.dispose()
    }
  }, [s, uid])
  return <div className="console" ref={ref} />
}
function Monitor({ s, node: n }: { s: Source; node: Device }) {
  const [device, setDevice] = useState(1)
  const [angle, setAngle] = useState(0)
  const send = s.terminal(n.uid).execute
  const simulated =
    n.role === 'managed' && n.state === 'Operational' && n.lifecycle !== 'Maintenance'
  const shaft = n.preview.motors?.find((x: any) => x.device_id === device)
  return (
    <section className="monitor">
      {n.role === 'lab' && (
        <>
          <h3>Network</h3>
          {s.current.nodes.slice(1).map((d) => (
            <div key={d.uid} className="row">
              #{d.id} {d.name}
              <code>{d.owned ? 'Owned' : d.lifecycle}</code>
            </div>
          ))}
          <p>Active streams · {s.current.periodic.join(', ') || 'None'}</p>
          <p>Decode errors · {s.current.metrics.errors}</p>
        </>
      )}
      {simulated && n.kind === 'motor' && (
        <div className="inline">
          <Select
            aria-label="Simulated motor"
            value={device}
            onChange={(e) => setDevice(+e.target.value)}
          >
            {n.subdevices.map((d) => (
              <option key={d.id} value={d.id}>
                {d.name}
              </option>
            ))}
          </Select>
          <button
            disabled={!shaft}
            onClick={() => send('stall ' + device + (shaft.stalled ? ' off' : ' on'))}
          >
            {shaft?.stalled ? 'Unlock' : 'Stall'}
          </button>
        </div>
      )}
      {simulated && n.kind === 'imu' && (
        <>
          <label>
            Motion
            <Select value={n.preview.mode ?? ''} onChange={(e) => send('mode ' + e.target.value)}>
              {['stationary', 'oscillating', 'rotation', 'manual'].map((m) => (
                <option key={m}>{m}</option>
              ))}
            </Select>
          </label>
          <label>
            Yaw · {angle}°
            <input
              type="range"
              min={-180}
              max={180}
              value={angle}
              onChange={(e) => {
                setAngle(+e.target.value)
                send('orient 0 0 ' + (+e.target.value * Math.PI) / 180)
              }}
            />
          </label>
          <label>
            Noise
            <input
              type="number"
              step="0.01"
              min={0}
              defaultValue={n.preview.noise}
              onBlur={(e) => send('noise ' + e.target.value)}
            />
          </label>
        </>
      )}
      {!Object.keys(n.telemetry).length && <p>No fresh telemetry</p>}
      {Object.entries(n.telemetry)
        .sort(
          ([a], [b]) =>
            Number(b.endsWith('.state')) - Number(a.endsWith('.state')) || a.localeCompare(b),
        )
        .map(([topic, data]) => (
          <div key={topic}>
            <h3>{topic}</h3>
            {data.sensors?.[0] ? (
              <Inertial sample={data.sensors[0]} />
            ) : data.motors ? (
              data.motors.map((m: any) => (
                <div key={m.device_id} className="row">
                  <b>#{m.device_id}</b>
                  <code>{m.position_rad?.toFixed(2) ?? '—'} rad</code>
                  <code>{m.velocity_rad_s?.toFixed(2) ?? '—'} rad/s</code>
                  <code>{m.current_a?.toFixed(2) ?? '—'} A</code>
                </div>
              ))
            ) : (
              <pre>{JSON.stringify(data, null, 2)}</pre>
            )}
          </div>
        ))}
    </section>
  )
}

export function Detail({ s, node, close }: { s: Source; node: Device; close: () => void }) {
  const [tab, select] = useState('Settings'),
    [d, set] = useState({ ...node })
  const lab = node.role === 'lab',
    managed = node.role === 'managed',
    running = node.state !== 'Stopped'
  const toggle = running ? 'Stop' : 'Start'
  useEffect(() => {
    set({ ...node })
  }, [
    node.role,
    node.id,
    node.name,
    node.rate,
    node.controller,
    node.heartbeat,
    node.role === 'lab' ? 0 : node.amount,
  ])
  const command = s.terminal('lab').execute
  const bus = s.current
  return (
    <aside className="panel detail" aria-label="Node details">
      <div className="detail-title" data-profile={node.kind}>
        <Icon kind={node.kind} size={23} />
        <h3>
          {node.name} {node.id >= 0 && '· #' + node.id}
        </h3>
        <button className="plain" aria-label="Close node details" onClick={close}>
          <X />
        </button>
      </div>
      <div className="meta">
        <StatusLight node={node} /> · {lab ? bus.name : managed ? 'Local process' : 'Discovered'}{' '}
        {node.kind === 'motor' && ' · Owner ' + (node.owner === 255 ? 'none' : '#' + node.owner)}
      </div>
      <div className="tabs">
        {['Settings', 'Terminal', 'Monitor'].map((t) => (
          <button
            key={t}
            disabled={
              t === 'Terminal' && (!running || node.role === 'remote' || (lab && node.id < 0))
            }
            className={tab === t ? 'active' : ''}
            onClick={() => select(t)}
          >
            {t}
          </button>
        ))}
      </div>
      {tab === 'Terminal' ? (
        <Console s={s} uid={node.uid} />
      ) : tab === 'Monitor' ? (
        <Monitor s={s} node={node} />
      ) : (
        <form
          onSubmit={(e) => {
            e.preventDefault()
            void s.save(d)
          }}
        >
          {node.kind === 'motor' && bus.mode === 'Controller' && running && (
            <div className="authority">
              {['Acquire', 'Activate', 'Deactivate', 'Release'].map((a, i) => (
                <button
                  type="button"
                  key={a}
                  data-action={a}
                  disabled={
                    ![
                      node.owner === 255 &&
                        node.lifecycle === 'READY' &&
                        node.subdevices.length > 0,
                      node.owned && node.lifecycle === 'READY',
                      node.owned && node.lifecycle === 'ACTIVE',
                      node.owned,
                    ][i]
                  }
                  onClick={() => command(a.toLowerCase() + ' ' + node.id)}
                >
                  {a}
                </button>
              ))}
            </div>
          )}
          {node.role === 'remote' ? (
            <p>Discovered node · Local settings unavailable</p>
          ) : (
            <>
              <fieldset>
                <label>
                  Friendly name
                  <input
                    required
                    maxLength={32}
                    value={d.name}
                    onChange={(e) => set({ ...d, name: e.target.value })}
                  />
                </label>
                {lab && (
                  <label>
                    Bus role
                    <Select
                      disabled={!bus.virtual}
                      value={d.controller ? 'Controller' : 'Monitor'}
                      onChange={(e) => set({ ...d, controller: e.target.value === 'Controller' })}
                    >
                      <option>Monitor</option>
                      <option>Controller</option>
                    </Select>
                  </label>
                )}
                <label>
                  Node ID
                  <input
                    type="number"
                    required
                    disabled={lab}
                    min={lab ? 0 : 1}
                    max={127}
                    value={lab ? 0 : d.id || ''}
                    onChange={(e) => set({ ...d, id: +e.target.value })}
                  />
                </label>
                {node.kind === 'motor' && (
                  <label>
                    Motor count
                    <input
                      type="number"
                      required
                      min={1}
                      max={16}
                      value={d.amount || ''}
                      onChange={(e) => set({ ...d, amount: +e.target.value })}
                    />
                  </label>
                )}
                <label>
                  {lab ? 'Command' : 'Publication'} rate (Hz)
                  <input
                    type="number"
                    required
                    min={lab ? 5 : 1}
                    max={250}
                    value={d.rate || ''}
                    onChange={(e) => set({ ...d, rate: +e.target.value })}
                  />
                </label>
                {lab && (
                  <label>
                    Heartbeat (Hz)
                    <input
                      type="number"
                      required
                      min={1}
                      max={5}
                      value={d.heartbeat || ''}
                      onChange={(e) => set({ ...d, heartbeat: +e.target.value })}
                    />
                  </label>
                )}
              </fieldset>
              {managed && running && <small>Saving settings restarts this process.</small>}
              <div className="actions">
                {managed && (
                  <>
                    <button
                      type="button"
                      data-action={toggle}
                      onClick={() => s.act(node.uid, toggle)}
                    >
                      {toggle}
                    </button>
                    <button
                      type="button"
                      data-action="Restart"
                      onClick={() => s.act(node.uid, 'Restart')}
                    >
                      Restart
                    </button>
                  </>
                )}
                <button
                  data-action="Save"
                  disabled={
                    d.name === node.name &&
                    d.id === node.id &&
                    d.rate === node.rate &&
                    d.controller === node.controller &&
                    d.heartbeat === node.heartbeat &&
                    (lab || d.amount === node.amount)
                  }
                >
                  Save changes
                </button>
              </div>
            </>
          )}
        </form>
      )}
    </aside>
  )
}
