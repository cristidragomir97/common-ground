import { useState } from 'react'
import {
  ChevronDown,
  Plus,
  Trash2,
  Play,
  Square,
  Clock,
  CheckCircle2,
  Info,
  Layers,
  Activity,
  Network,
  Zap,
} from 'lucide-react'
import { SearchBox, Interface, Select } from '../components/ui'
import type { Source, Payload, Motor } from '../data/source'

function Preview({ message }: { message: Payload }) {
  const { motors, values, ...details } = message
  return (
    <div className="payload">
      <dl>
        {Object.entries({ ...details, ...values }).map(([field, value]) => (
          <div key={field}>
            <dt>{field.replaceAll('_', ' ')}</dt>
            <dd>{value ?? '—'}</dd>
          </div>
        ))}
      </dl>
      {motors && (
        <table>
          <thead>
            <tr>
              <th>Device</th>
              <th>Position (rad)</th>
              <th>Velocity (rad/s)</th>
            </tr>
          </thead>
          <tbody>
            {motors.map((m, i) => (
              <tr key={i}>
                <td>{m.id}</td>
                <td>{Number.isFinite(m.position) ? m.position : '—'}</td>
                <td>{Number.isFinite(m.velocity) ? m.velocity : '—'}</td>
              </tr>
            ))}
          </tbody>
        </table>
      )}
    </div>
  )
}
export function Composer({ s }: { s: Source }) {
  const b = s.current
  const [item, choose] = useState(s.catalog.find((x) => x.motion)!),
    [search, query] = useState('')
  const [src, source] = useState(b.nodes[0]?.id),
    [target, destination] = useState(b.nodes.find((n) => n.kind === 'motor')?.id)
  const [rows, setRows] = useState(() =>
      s.motors.slice(0, b.nodes.find((n) => n.kind === 'motor')?.amount),
    ),
    [mode, setMode] = useState('Position'),
    [values, setValues] = useState<Record<string, number>>({})
  const [periodic, setPeriodic] = useState(false),
    [rate, setRate] = useState(10),
    [raw, display] = useState(false)
  const sender = b.nodes.find((n) => n.id === src) ?? b.nodes[0]
  const motors = b.nodes.filter((n) => n.kind === 'motor'),
    dest = motors.find((n) => n.id === target) ?? motors[0]
  const msg: Payload = {
    subject: item.title,
    interface: b.name,
    source: sender?.id,
    ...(item.motion ? { target: dest?.id, mode, motors: rows } : { values }),
  }
  const groups = [...new Set(s.catalog.map((c) => c.group))]
  const update = (i: number, patch: Partial<Motor>) =>
    setRows(rows.map((row, j) => (i === j ? { ...row, ...patch } : row)))
  const ids = Array.from(
    { length: dest ? Math.min(255, Math.max(16, dest.amount)) : 0 },
    (_, i) => i + 1,
  )
  const next = rows.length < 16 && ids.find((id) => !rows.some((r) => r.id === id))
  const error = !sender
    ? 'Add a source node in Topology.'
    : item.motion && (!dest || !rows.length)
      ? 'Choose a motor bank and add a device.'
      : item.motion && rows.some((r) => !ids.includes(r.id))
        ? 'Choose a device ID.'
        : item.motion && new Set(rows.map((r) => r.id)).size !== rows.length
          ? 'Choose unique device IDs.'
          : ''
  const load = (id: number) => {
    destination(id)
    const n = motors.find((m) => m.id === id)!
    setRows(
      Array.from(
        { length: Math.min(n.amount, 16) },
        (_, i) => s.motors[i] ?? { id: i + 1, position: 0, velocity: 0 },
      ),
    )
  }
  return (
    <div className="composer" data-profile={item.kind}>
      <div className="page-title">
        <div>
          <h1>Message composer</h1>
        </div>
      </div>
      <div className="compose-layout">
        <aside className="panel catalog">
          <h2>Message types</h2>
          <SearchBox value={search} onChange={query} placeholder="Search message types…" />
          {groups.map((g, i) => {
            const items = s.catalog.filter(
              (t) => t.group === g && t.title.toLowerCase().includes(search.toLowerCase()),
            )
            const Glyph = [Layers, Network, Activity, Zap][i]
            return items.length ? (
              <details key={g} data-profile={items[0].kind} open>
                <summary>
                  <ChevronDown />
                  <Glyph />
                  {g} <span>({items.length})</span>
                </summary>
                {items.map((t) => (
                  <button
                    key={t.title}
                    disabled={s.periodic}
                    className={item === t ? 'picked' : ''}
                    onClick={() => {
                      choose(t)
                      setValues(t.fields)
                      display(false)
                    }}
                  >
                    {item === t && <Play />}
                    {t.title}
                  </button>
                ))}
              </details>
            ) : null
          })}
        </aside>
        <form
          className="panel editor"
          onSubmit={(e) => {
            e.preventDefault()
            if (!error && !s.periodic) s.send(msg, periodic ? rate : 0)
          }}
        >
          <div className="editor-title">
            <div>
              <h2>{item.title}</h2>
            </div>
          </div>
          <fieldset disabled={s.periodic} className="edit-body">
            <div className="form-grid">
              <label>
                Interface
                <Interface s={s} />
              </label>
              <label>
                Source (node)
                <Select value={sender?.id ?? ''} onChange={(e) => source(+e.target.value)}>
                  {b.nodes.map((n) => (
                    <option value={n.id} key={n.uid}>
                      {n.id} · {n.name}
                    </option>
                  ))}
                </Select>
              </label>
              {item.motion && (
                <label>
                  Application target
                  <Select value={dest?.id ?? ''} onChange={(e) => load(+e.target.value)}>
                    {motors.map((n) => (
                      <option value={n.id} key={n.uid}>
                        {n.id} · {n.name}
                      </option>
                    ))}
                  </Select>
                </label>
              )}
            </div>
            {item.motion ? (
              <>
                <div className="mode-row">
                  <label>
                    Mode
                    <Select value={mode} onChange={(e) => setMode(e.target.value)}>
                      <option>Position</option>
                      <option>Velocity</option>
                    </Select>
                  </label>
                  <p>
                    <Info />
                    Illustrative {mode.toLowerCase()} targets with position and velocity fields.
                  </p>
                </div>
                <div className="boxed">
                  <table>
                    <thead>
                      <tr>
                        <th>#</th>
                        <th>Device</th>
                        <th>Position (rad)</th>
                        <th>Velocity (rad/s)</th>
                        <th />
                      </tr>
                    </thead>
                    <tbody>
                      {rows.map((r, i) => (
                        <tr key={i}>
                          <td>{i + 1}</td>
                          <td>
                            <Select
                              aria-label={'Device ' + (i + 1)}
                              value={r.id}
                              onChange={(e) => update(i, { id: +e.target.value })}
                            >
                              {ids.map((id) => (
                                <option key={id} value={id}>
                                  M{id} ·{' '}
                                  {dest?.subdevices.find((d) => d.id === id)?.name ?? 'Unassigned'}
                                </option>
                              ))}
                            </Select>
                          </td>
                          {(['position', 'velocity'] as const).map((f) => (
                            <td key={f}>
                              <input
                                aria-label={f + ' ' + (i + 1)}
                                type="number"
                                step="any"
                                required
                                value={Number.isNaN(r[f]) ? '' : r[f]}
                                onChange={(e) => update(i, { [f]: e.target.valueAsNumber })}
                              />
                            </td>
                          ))}
                          <td>
                            <button
                              type="button"
                              className="plain"
                              title="Remove device"
                              onClick={() => setRows(rows.filter((_, j) => i !== j))}
                            >
                              <Trash2 />
                            </button>
                          </td>
                        </tr>
                      ))}
                    </tbody>
                  </table>
                </div>
                <button
                  type="button"
                  className="add"
                  disabled={!next}
                  onClick={() => next && setRows([...rows, { id: next, position: 0, velocity: 0 }])}
                >
                  <Plus />
                  Add device
                </button>
                {dest && rows.some((r) => r.id > dest.amount) && (
                  <p className="notice">Includes IDs beyond this mock bank’s {dest.amount} devices.</p>
                )}
              </>
            ) : (
              <div className="form-grid">
                {Object.keys(item.fields).map((k) => (
                  <label key={k}>
                    {k}
                    <input
                      type="number"
                      step="any"
                      required
                      value={Number.isNaN(values[k]) ? '' : values[k]}
                      onChange={(e) => setValues({ ...values, [k]: e.target.valueAsNumber })}
                    />
                  </label>
                ))}
              </div>
            )}
            {error && <p role="alert">{error}</p>}
          </fieldset>
          <div className="transmit">
            <h3>Transmission</h3>
            <div className="inline">
              <div className="segment">
                {['Single shot', 'Periodic'].map((t, i) => (
                  <button
                    type="button"
                    disabled={s.periodic}
                    className={periodic === !!i ? 'primary' : ''}
                    key={t}
                    onClick={() => setPeriodic(!!i)}
                  >
                    {t}
                  </button>
                ))}
              </div>
              {periodic && (
                <label>
                  Rate{' '}
                  <input
                    type="number"
                    required
                    min={1}
                    max={100}
                    disabled={s.periodic}
                    value={rate || ''}
                    onChange={(e) => setRate(+e.target.value)}
                  />{' '}
                  Hz
                </label>
              )}
              {s.periodic ? (
                <button
                  type="button"
                  key="stop"
                  data-action="Stop"
                  onClick={(e) => {
                    e.preventDefault()
                    s.stop()
                  }}
                >
                  <Square />
                  Stop
                </button>
              ) : (
                <button className="primary" type="submit" disabled={!!error}>
                  <Play />
                  Send message
                </button>
              )}
            </div>
          </div>
        </form>
        <aside className="panel preview">
          <h2>Message preview</h2>
          <div className="tabs">
            <button className={!raw ? 'active' : ''} onClick={() => display(false)}>
              Decoded
            </button>
            <button className={raw ? 'active' : ''} onClick={() => display(true)}>
              Raw frames
            </button>
          </div>
          {raw ? (
            <div className="empty">Raw frames unavailable · Mock mode does not encode messages.</div>
          ) : (
            <Preview message={msg} />
          )}
          <section className="history">
            <div className="row">
              <h3>
                <Clock /> Transmission history
              </h3>
              <button className="link" onClick={s.clearHistory}>
                Clear
              </button>
            </div>
            {!b.history.length && <p>No mock transmissions yet.</p>}
            {b.history.map((h, i) => (
              <div
                className="record"
                data-profile={s.catalog.find((t) => t.title === h.message.subject)?.kind}
                key={i}
              >
                <CheckCircle2 />
                <code>{h.time}</code>
                <div>
                  {h.message.subject}
                  <small>
                    {b.name}　#{h.message.source} → {h.message.target ?? 'Bus'}
                  </small>
                </div>
                <b>{h.rate ? h.rate + ' Hz' : 'Single'}</b>
              </div>
            ))}
          </section>
        </aside>
      </div>
    </div>
  )
}
