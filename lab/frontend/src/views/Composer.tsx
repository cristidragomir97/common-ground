import { useState, useEffect } from 'react'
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
import { SearchBox, Interface, Select, StatusLight } from '../components/ui'
import type { Source, Payload, Motor, Device } from '../data/source'

function Preview({ message }: { message: Payload }) {
  const { motors, values, ...details } = message
  const sweep = message.mode === 'Sweep'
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
              <th>{sweep ? 'Min (rad)' : 'Position (rad)'}</th>
              <th>{sweep ? 'Max (rad)' : 'Velocity (rad/s)'}</th>
            </tr>
          </thead>
          <tbody>
            {motors.map((m, i) => (
              <tr key={i}>
                <td>{m.id}</td>
                <td>
                  {sweep
                    ? m.minimum
                    : message.mode === 'Position' && Number.isFinite(m.position)
                      ? m.position
                      : '—'}
                </td>
                <td>
                  {sweep
                    ? m.maximum
                    : message.mode === 'Velocity' && Number.isFinite(m.velocity)
                      ? m.velocity
                      : '—'}
                </td>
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
  const motors = b.nodes.filter((n) => n.kind === 'motor')
  const [selected, select] = useState<string>()
  const current = motors.find((n) => n.uid === selected) ?? motors[0]
  return (
    <div className="composer" data-profile="motor">
      <div className="page-title">
        <h1>Message composer</h1>
        <div className="sender-tabs" aria-label="Motor senders">
          {motors.map((n) => (
            <button
              key={n.uid}
              type="button"
              aria-pressed={current === n}
              onClick={() => select(n.uid)}
            >
              #{n.id} {n.name}
              {b.periodic.includes(n.id) && <span>Sending</span>}
            </button>
          ))}
        </div>
      </div>
      {/* Key each draft by instance so CAN ID changes cannot swap banks' settings. */}
      {motors.length ? (
        motors.map((n) => (
          <Sender
            key={n.uid}
            s={s}
            dest={n}
            motors={motors}
            visible={current === n}
            select={select}
          />
        ))
      ) : (
        <Sender s={s} motors={motors} visible select={select} />
      )}
    </div>
  )
}

function Sender({
  s,
  dest,
  motors,
  visible,
  select,
}: {
  s: Source
  dest?: Device
  motors: Device[]
  visible: boolean
  select: (uid: string) => void
}) {
  const b = s.current
  const running = dest !== undefined && b.periodic.includes(dest.id)
  const [item, choose] = useState(s.catalog.find((x) => x.motion)!),
    [search, query] = useState('')
  const [rows, setRows] = useState<Motor[]>([]),
    [mode, setMode] = useState('Position'),
    [values, setValues] = useState<Record<string, number>>({})
  const sweep = mode === 'Sweep'
  const [frequency, setFrequency] = useState(0.25)
  const [repeat, setPeriodic] = useState(false),
    [rate, setRate] = useState(10),
    [raw, display] = useState(false)
  const periodic = sweep || repeat
  const sender = b.nodes.find((n) => n.role === 'lab' && n.id === 0)
  const ids = dest?.subdevices.map((d) => d.id) ?? []
  useEffect(() => {
    if (ids.length)
      setRows(ids.map((id) => ({ id, position: 0, velocity: 0, minimum: -0.5, maximum: 0.5 })))
  }, [ids.join(',')])
  if (!visible) return null
  const msg: Payload = {
    subject: item.title,
    interface: b.name,
    source: 0,
    ...(sweep ? { frequency_hz: frequency } : {}),
    generation: dest?.owned ? String(dest.telemetry['node.status']?.generation ?? '') : undefined,
    ...(item.motion ? { target: dest?.id, mode, motors: rows } : { values }),
  }
  const groups = [...new Set(s.catalog.map((c) => c.group))]
  const update = (i: number, patch: Partial<Motor>) =>
    setRows(rows.map((row, j) => (i === j ? { ...row, ...patch } : row)))
  const captured = b.frames.filter((f) => f.subject === 'motor.command' && f.source === 0)
  const end = captured
    .map((f) => f.fields.motors !== undefined && Number(f.fields.destination_node_id) === dest?.id)
    .lastIndexOf(true)
  const last =
    end < 0
      ? []
      : captured
          .slice(0, end + 1)
          .reverse()
          .filter(
            (f) =>
              f.fields.transfer_id === captured[end].fields.transfer_id &&
              f.key > captured[end].key - 3,
          )
          .reverse()
  const next = rows.length < 16 && ids.find((id) => !rows.some((r) => r.id === id))
  const error = !sender
    ? 'Enable the Lab controller first.'
    : sweep && rows.some((r) => r.minimum >= r.maximum)
      ? 'Minimum must be below maximum.'
      : sweep && rate < 10 * frequency
        ? 'Use at least 10 updates per sweep cycle.'
        : dest && (!dest.owned || dest.lifecycle !== 'ACTIVE')
          ? 'Acquire and activate the motor bank in Topology.'
          : dest?.subdevices.some((d) => !(d.caps & (mode === 'Velocity' ? 2 : 1)))
            ? 'Unsupported control mode.'
            : item.motion && (!dest || !rows.length)
              ? 'Choose a motor bank and add a device.'
              : item.motion && rows.some((r) => !ids.includes(r.id))
                ? 'Choose a device ID.'
                : item.motion && new Set(rows.map((r) => r.id)).size !== rows.length
                  ? 'Choose unique device IDs.'
                  : ''
  return (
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
                  disabled={running}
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
          if (!error && !running) s.send(msg, periodic ? rate : 0)
        }}
      >
        <div className="editor-title">
          <div>
            <h2>{item.title}</h2>
          </div>
        </div>
        <fieldset className="edit-body">
          <div className="form-grid">
            <label>
              Interface
              <Interface s={s} />
            </label>
            <label>
              Source (node)
              <Select disabled value={sender?.id ?? ''}>
                {b.nodes
                  .filter((n) => n.role === 'lab' && n.id === 0)
                  .map((n) => (
                    <option value={n.id} key={n.uid}>
                      {n.id} · {n.name}
                    </option>
                  ))}
              </Select>
            </label>
            {item.motion && (
              <label>
                Application target
                <Select value={dest?.uid ?? ''} onChange={(e) => select(e.target.value)}>
                  {motors.map((n) => (
                    <option value={n.uid} key={n.uid}>
                      {n.id} · {n.name}
                    </option>
                  ))}
                </Select>
              </label>
            )}
          </div>
          {item.motion ? (
            <>
              <p className="notice">
                Authority · {dest ? <StatusLight node={dest} /> : 'No bank selected'}
              </p>
              <div className="mode-row">
                <label>
                  Mode
                  <Select disabled={running} value={mode} onChange={(e) => setMode(e.target.value)}>
                    <option disabled={dest?.subdevices.some((d) => !(d.caps & 1))}>Position</option>
                    <option disabled={dest?.subdevices.some((d) => !(d.caps & 2))}>Velocity</option>
                    <option disabled={dest?.subdevices.some((d) => !(d.caps & 1))}>Sweep</option>
                  </Select>
                </label>
                <p>
                  <Info />
                  {sweep
                    ? 'Sinusoidal position, starting at the midpoint.'
                    : 'Only ' + mode.toLowerCase() + ' is sent.'}{' '}
                  Omitted motors are disabled.
                </p>
              </div>
              {sweep && (
                <div className="mode-row">
                  <label>
                    Cycle frequency (Hz)
                    <input
                      type="number"
                      step="any"
                      min={0.01}
                      max={10}
                      required
                      value={Number.isNaN(frequency) ? '' : frequency}
                      disabled={running}
                      onChange={(e) => setFrequency(e.target.valueAsNumber)}
                    />
                  </label>
                  <p>{frequency > 0 ? (1 / frequency).toFixed(2) + ' s per cycle' : ''}</p>
                </div>
              )}
              <div className="boxed">
                <table>
                  <thead>
                    <tr>
                      <th>#</th>
                      <th>Device</th>
                      <th>{sweep ? 'Min (rad)' : 'Position (rad)'}</th>
                      <th>{sweep ? 'Max (rad)' : 'Velocity (rad/s)'}</th>
                      <th />
                    </tr>
                  </thead>
                  <tbody>
                    {rows.map((r, i) => (
                      <tr key={i}>
                        <td>{i + 1}</td>
                        <td>
                          <Select
                            disabled={running}
                            aria-label={'Device ' + (i + 1)}
                            value={r.id}
                            onChange={(e) => update(i, { id: +e.target.value })}
                          >
                            {ids.map((id) => (
                              <option key={id} value={id}>
                                #{id} ·{' '}
                                {dest?.subdevices.find((d) => d.id === id)?.name ?? 'Unassigned'}
                              </option>
                            ))}
                          </Select>
                        </td>
                        {(sweep
                          ? (['minimum', 'maximum'] as const)
                          : (['position', 'velocity'] as const)
                        ).map((f) => (
                          <td key={f}>
                            <input
                              disabled={running || (!sweep && mode.toLowerCase() !== f)}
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
                            disabled={running}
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
                disabled={running || !next}
                onClick={() =>
                  next &&
                  setRows([
                    ...rows,
                    { id: next, position: 0, velocity: 0, minimum: -0.5, maximum: 0.5 },
                  ])
                }
              >
                <Plus />
                Add device
              </button>
              {dest && rows.some((r) => r.id > dest.amount) && (
                <p className="notice">Check the selected device IDs.</p>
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
                  disabled={running || sweep}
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
                  disabled={running}
                  value={rate || ''}
                  onChange={(e) => setRate(+e.target.value)}
                />{' '}
                Hz
              </label>
            )}
            {running ? (
              <button
                type="button"
                key="stop"
                data-action="Stop"
                onClick={(e) => {
                  e.preventDefault()
                  if (dest) s.stop(dest.id)
                }}
              >
                <Square />
                Stop
              </button>
            ) : (
              <button className="primary" type="submit" disabled={!!error}>
                <Play />
                {sweep ? 'Start sweep' : 'Send message'}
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
          <div className="empty">
            Last captured motor command
            <pre style={{ whiteSpace: 'pre-wrap' }}>
              {last.map((f) => f.hex.join(' ')).join('\n') || 'No frames yet'}
            </pre>
          </div>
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
          {!b.history.length && <p>No transmissions yet.</p>}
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
  )
}
