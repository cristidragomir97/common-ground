import { useState } from 'react'
import { Pause, Play, Trash2, Download, Info } from 'lucide-react'
import { Chart, SearchBox, Select } from '../components/ui'
import type { Source, Frame } from '../data/source'

function exportRows(rows: Frame[]) {
  const csv = [
    ['Time', 'CAN ID', 'Source', 'Kind', 'Subject', 'Length', 'Raw fixture'],
    ...rows.map((r) => [r.time, r.id, r.source, r.kind, r.subject, r.hex.length, r.hex.join(' ')]),
  ]
  const url = URL.createObjectURL(
    new Blob([csv.map((cols) => cols.map((x) => JSON.stringify(x)).join(',')).join('\n')], {
      type: 'text/csv',
    }),
  )
  const a = document.createElement('a')
  a.href = url
  a.download = 'lab-mock-frames.csv'
  a.click()
  URL.revokeObjectURL(url)
}
function Inspector({ r, raw }: { r: Frame; raw: boolean }) {
  return (
    <aside className="panel inspector" data-profile={r.profile}>
      <h2>Frame details</h2>
      <div className="attributes">
        <div>
          Time<code>{r.time}</code>
        </div>
        <div>
          CAN ID<code>{r.id}</code>
        </div>
        <div>
          Transfer kind<code>{r.kind}</code>
        </div>
      </div>
      {!raw && (
        <section>
          <h3>{r.subject}</h3>
          <p>
            Illustrative decoded transfer · #{r.source} {r.name}
          </p>
          <div className="boxed">
            <table>
              <thead>
                <tr>
                  <th>Field</th>
                  <th>Type</th>
                  <th>Value</th>
                </tr>
              </thead>
              <tbody>
                {Object.entries(r.fields).map(([field, value]) => (
                  <tr key={field}>
                    <td>{field}</td>
                    <td>{/^[-−\d]/.test(value) ? 'float32' : 'string'}</td>
                    <td>{value}</td>
                  </tr>
                ))}
              </tbody>
            </table>
          </div>
        </section>
      )}
      <section>
        <h3>Raw data ({r.hex.length} bytes)</h3>
        <pre>
          {Array.from(
            { length: Math.ceil(r.hex.length / 8) },
            (_, i) =>
              (i * 8).toString(16).padStart(4, '0') + ':  ' + r.hex.slice(i * 8, i * 8 + 8).join(' '),
          ).join('\n')}
        </pre>
      </section>
      <section>
        <h3>Raw frame</h3>
        <pre>
          {'Format    : CAN FD (extended)\nLength    : ' +
            r.hex.length +
            ' bytes\nSource    : #' +
            r.source +
            ' ' +
            r.name +
            '\nTimestamp : ' +
            r.time}
        </pre>
        <p>Mock bytes and decoded values are separate examples. No frame decoding or reassembly.</p>
      </section>
    </aside>
  )
}
export function Analyzer({ s }: { s: Source }) {
  const b = s.current,
    m = b.metrics
  const [search, query] = useState(''),
    [node, filter] = useState(''),
    [raw, display] = useState(false),
    [selected, select] = useState(1)
  const rows = b.frames.filter(
    (r) =>
      (node === '' || String(r.source) === node) &&
      [r.name, r.id, r.subject, r.kind, '#' + r.source]
        .join(' ')
        .toLowerCase()
        .includes(search.toLowerCase()),
  )
  const r = rows.find((x) => x.key === selected) ?? rows[0]
  const live = (
    <span className="inline">
      <i className={b.live ? '' : 'warn'} />
      {b.live ? 'Live capture' : 'Paused'}
    </span>
  )
  return (
    <div className="analyzer">
      <div className="page-title">
        <h1>Bus analyzer</h1>
        {live}
        <button data-action={b.live ? 'Pause' : 'Start'} onClick={() => s.capture(!b.live)}>
          {b.live ? <Pause /> : <Play />}
          {b.live ? 'Pause' : 'Resume'}
        </button>
        <button onClick={() => s.clear()}>
          <Trash2 />
          Clear
        </button>
        <button disabled={!rows.length} onClick={() => exportRows(rows)}>
          <Download />
          Export CSV
        </button>
      </div>
      <div className="panel throughput">
        <div>
          <b>Throughput (frames/s)</b>
          <div className="mini">
            <span>
              {Math.max(800, m.rx + m.tx + 100)}
              <br />0
            </span>
            <Chart series={m.throughput} max={Math.max(800, m.rx + m.tx + 100)} />
          </div>
        </div>
        <strong>{m.rx + m.tx} frames/s</strong>
        <div>
          RX<strong>{m.rx}/s</strong>
        </div>
        <div>
          Errors<strong>{m.errors}</strong>
        </div>
        <code>
          {b.name} · {b.virtual ? 'Virtual' : 'Physical'}
        </code>
      </div>
      <div className="split">
        <section className="panel traffic">
          <div className="filters">
            <SearchBox
              value={search}
              onChange={query}
              placeholder="Filter by subject, source or CAN ID"
            />
            <Select
              aria-label="Presentation"
              value={raw ? 'Raw' : 'Decoded'}
              onChange={(e) => display(e.target.value === 'Raw')}
            >
              <option>Decoded</option>
              <option>Raw</option>
            </Select>
            <Select aria-label="Filter nodes" value={node} onChange={(e) => filter(e.target.value)}>
              <option value="">All nodes</option>
              {b.nodes.map((n) => (
                <option key={n.uid} value={n.id}>
                  #{n.id} {n.name}
                </option>
              ))}
            </Select>
          </div>
          <div className="scroll">
            <table>
              <thead>
                <tr>
                  {[
                    'Time',
                    'CAN ID',
                    'Source',
                    'Transfer',
                    raw ? 'Raw hex · fixture' : 'Subject / type',
                    'Len',
                  ].map((t) => (
                    <th key={t}>{t}</th>
                  ))}
                </tr>
              </thead>
              <tbody>
                {rows.map((x) => (
                  <tr
                    key={x.key}
                    data-profile={x.profile}
                    tabIndex={0}
                    aria-selected={r === x}
                    onClick={() => select(x.key)}
                    onKeyDown={(e) => e.key === 'Enter' && select(x.key)}
                  >
                    <td>{x.time}</td>
                    <td>{x.id}</td>
                    <td className="source-node">
                      #{x.source} {x.name}
                    </td>
                    <td className="tag">{x.kind}</td>
                    <td title={x.subject}>{raw ? x.hex.join(' ') : x.subject}</td>
                    <td>{x.hex.length}</td>
                  </tr>
                ))}
              </tbody>
            </table>
            {!rows.length && (
              <div className="empty">
                {b.frames.length
                  ? 'No matching frames'
                  : 'Capture empty · Resume to collect mock frames'}
              </div>
            )}
          </div>
        </section>
        {r ? (
          <Inspector r={r} raw={raw} />
        ) : (
          <aside className="panel empty">Select a frame to inspect</aside>
        )}
      </div>
      <footer>
        <Info />
        Captured: {b.total.toLocaleString()} frames <span>RX: {m.rx} frames/s</span>
        <span>Errors: {m.errors}</span>
        {live}
      </footer>
    </div>
  )
}
