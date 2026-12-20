import { StatusLight } from '../components/ui'
import { Reading } from '../components/Telemetry'
import {
  cardWidth,
  cardHeight,
  rowGap,
  busY,
  graphWidth,
  memberHeight,
  visibleMembers,
} from '../data/layout'
import { useState, useRef, useEffect } from 'react'
import {
  ReactFlow,
  ReactFlowProvider,
  useReactFlow,
  ViewportPortal,
  type NodeProps,
  type Node,
} from '@xyflow/react'
import {
  ChevronDown,
  Plus,
  X,
  Info,
  ArrowUpRight,
  Play,
  Square,
  Maximize,
  Minus,
  Trash2,
} from 'lucide-react'
import { Icon, SearchBox, Chart, Select, Modal } from '../components/ui'
import { Detail } from '../components/Detail'
import type { Device, Source, Profile, Point, Action } from '../data/source'

type Props = { s: Source }
type CardData = {
  n: Device
  folded: boolean
  fold: () => void
  chosen: boolean
  virtual: boolean
  act: (action: Action) => void
  details: () => void
}
function Card({
  data: { n, chosen, virtual, act, details, folded, fold },
}: NodeProps<Node<CardData>>) {
  const running = n.state === 'Operational' || n.state === 'Restarting'
  const toggle = running ? 'Stop' : 'Start'
  return (
    <>
      <div data-profile={n.kind} className={'node-card ' + (chosen ? 'chosen' : '')}>
        <Icon size={30} kind={n.kind === 'motor' && n.name === 'Arm' ? 'arm' : n.kind} />
        <div>
          <strong>
            {n.id < 0 ? 'LAB' : '#' + n.id}
            {n.subdevices.length > 0 && (
              <button
                type="button"
                className="member-count nodrag nopan"
                aria-label={(folded ? 'Show' : 'Hide') + ' subdevices for ' + n.name}
                aria-expanded={!folded}
                onClick={(e) => {
                  e.stopPropagation()
                  fold()
                }}
              >
                {n.subdevices.length} {n.subdevices[0].type.toLowerCase()}
                {n.subdevices.length !== 1 ? 's' : ''}
                <ChevronDown />
              </button>
            )}
          </strong>
          <div className="node-name" title={n.name}>
            {n.name}
          </div>
          <StatusLight node={n} />
        </div>
        <div className="node-actions nodrag nopan" onClick={(e) => e.stopPropagation()}>
          {virtual && (
            <>
              <button
                type="button"
                data-action="Delete"
                title="Delete"
                aria-label={'Delete ' + n.name}
                onClick={() => act('Delete')}
              >
                <Trash2 />
              </button>
              <button
                type="button"
                data-action={toggle}
                title={toggle}
                aria-label={toggle + ' ' + n.name}
                onClick={() => act(toggle)}
              >
                {running ? <Square /> : <Play />}
              </button>
            </>
          )}
          <button
            type="button"
            title="Details"
            aria-label={'Details for ' + n.name}
            onClick={details}
          >
            <Info />
          </button>
        </div>
      </div>
      {!folded && n.subdevices.length > 0 && (
        <ul
          className="card-members nowheel"
          aria-label={n.name + ' subdevices'}
          data-profile={n.kind}
        >
          {n.subdevices.map((child) => (
            <li key={child.id}>
              <span>#{child.id}</span>
              {child.name}
              <Reading node={n} id={child.id} />
            </li>
          ))}
        </ul>
      )}
    </>
  )
}
const nodeTypes = { card: Card }
const bitrates = [0.125, 0.25, 0.5, 1, 2, 4, 5, 8]

function Overview({ s }: Props) {
  const [all, show] = useState(false)
  const b = s.current,
    m = b.metrics
  const preference = 'bento.lab.capacity.' + b.name
  const [mbps, setMbps] = useState(() => {
    const saved = Number(localStorage.getItem(preference))
    return bitrates.includes(saved) ? saved : 1
  })
  // Capture reports demand relative to 1 Mbps. Rescale past samples too.
  const trend = m.trend.map((value) => value / mbps)
  const load = m.load / mbps
  const scale = Math.max(100, Math.ceil(Math.max(...trend) / 100) * 100)
  const events = b.events.map((e, i) => (
    <div className="event" key={i}>
      <i className={e.warning ? 'warn' : ''} />
      <time>{e.time}</time>
      <span>{e.text}</span>
    </div>
  ))
  return (
    <aside className="overview">
      <section className="panel stats">
        <h2>Bus overview</h2>
        <div className="stat">
          <div>
            Traffic <strong>{m.rx + m.tx} frames/s</strong>
          </div>
          <small>
            Received<code>{m.rx} frames/s</code>
          </small>
          <small>
            Sent<code>{m.tx} frames/s</code>
          </small>
        </div>
        <div className="stat">
          <div>
            Estimated load<b className={load > 100 ? 'over-capacity' : ''}>{load.toFixed(2)}%</b>
          </div>
          <label className="capacity">
            Max bitrate
            <Select
              value={mbps}
              onChange={(e) => {
                const next = Number(e.target.value)
                setMbps(next)
                localStorage.setItem(preference, String(next))
              }}
            >
              {bitrates.map((rate) => (
                <option key={rate} value={rate}>
                  {rate < 1 ? rate * 1000 + ' kbps' : rate + ' Mbps'}
                </option>
              ))}
            </Select>
          </label>
          <p>
            {load > 100
              ? 'Demand exceeds selected capacity'
              : 'Estimated traffic · ' + (m.load / 100).toFixed(3) + ' Mbps'}
          </p>
          <div className="plot">
            <div>
              {[100, 75, 50, 25, 0].map((t) => (
                <span key={t}>{(t * scale) / 100}%</span>
              ))}
            </div>
            <Chart series={trend} max={scale} />
          </div>
          <div className="scale">
            <span>−60 s</span>
            <span>−45 s</span>
            <span>−30 s</span>
            <span>−15 s</span>
            <span>now</span>
          </div>
        </div>
        <div className="stat">
          <div>
            Errors<strong>{m.errors}</strong>
          </div>
        </div>
        <div className="stat">
          <div>
            Interface type<code>{b.virtual ? 'Virtual' : 'Physical'}</code>
          </div>
        </div>
      </section>
      <section className="panel events">
        <div className="row">
          <h2>Recent events</h2>
          <button className="link" onClick={() => show(true)}>
            All events{' '}
          </button>
        </div>
        {events.slice(0, 8)}
      </section>
      {all && (
        <Modal title={'Events · ' + b.name} close={() => show(false)}>
          {events}
        </Modal>
      )}
    </aside>
  )
}
function Interfaces({ s, close }: { s: Source; close: () => void }) {
  const [name, set] = useState(''),
    [available, setAvailable] = useState<{ name: string; virtual: boolean; attached: boolean }[]>(
      [],
    ),
    [err, fail] = useState('')
  useEffect(() => {
    fetch('/api/interfaces')
      .then((r) => r.json())
      .then(setAvailable)
      .catch(() => fail('Cannot list interfaces'))
  }, [])
  return (
    <Modal title="CAN interfaces" close={close}>
      {s.buses.map((b) => (
        <div className="row interface" key={b.name}>
          <span>
            {b.name} · {b.virtual ? 'Virtual' : 'Physical'}
            {b === s.current ? ' · Active' : ''}
          </span>
          {b !== s.current ? (
            <button onClick={() => s.select(b.name)}>Select</button>
          ) : (
            <button
              data-action="Delete"
              disabled={s.buses.length === 1}
              onClick={() => {
                s.removeBus()
                close()
              }}
            >
              <Trash2 />
              Remove
            </button>
          )}
        </div>
      ))}
      <form
        onSubmit={(e) => {
          e.preventDefault()
          try {
            s.addBus(name.trim())
            close()
          } catch (err) {
            fail((err as Error).message)
          }
        }}
      >
        <label>
          Available interfaces
          <Select value={name} onChange={(e) => set(e.target.value)} required>
            <option value="">Select a CAN interface</option>
            {available
              .filter((x) => !x.attached)
              .map((x) => (
                <option key={x.name} value={x.name}>
                  {x.name} · {x.virtual ? 'Virtual' : 'Monitor only'}
                </option>
              ))}
          </Select>
        </label>
        {!available.some((x) => !x.attached) && <small>No other active CAN interfaces.</small>}
        {err && <div role="alert">{err}</div>}
        <button className="primary">
          <Plus />
          Add interface
        </button>
      </form>
    </Modal>
  )
}
function Gallery({
  s,
  spawn,
  close,
}: Props & { spawn: (kind: Profile) => void; close: () => void }) {
  const [search, query] = useState('')
  const templates = s.templates.filter((t) =>
    t.title.toLowerCase().includes(search.trim().toLowerCase()),
  )
  return (
    <section className="panel gallery" id="node-gallery" aria-label="Node gallery">
      <div className="row">
        <h2>Node gallery</h2>
        <button className="plain" aria-label="Dismiss gallery" onClick={close}>
          <X />
        </button>
      </div>
      <SearchBox autoFocus value={search} onChange={query} placeholder="Find a node…" />
      <div className="templates">
        {templates.map((t) => (
          <button
            type="button"
            className="template"
            data-profile={t.kind}
            title={t.description}
            draggable
            key={t.kind}
            disabled={s.current.nodes.length >= 128}
            onDragStart={(e) => e.dataTransfer.setData('application/lab', t.kind)}
            onClick={() => spawn(t.kind)}
            aria-label={'Add ' + t.title}
          >
            <Icon kind={t.kind} size={29} />
            <span>{t.title}</span>
          </button>
        ))}
      </div>
      <small>
        {templates.length ? 'Click to add or drag onto the canvas.' : 'No matching nodes.'}
      </small>
    </section>
  )
}

function Workspace({ s }: Props) {
  const b = s.current
  const [gallery, toggle] = useState(false),
    [manage, show] = useState(false)
  const [selected, select] = useState<string>()
  const [context, menu] = useState<{ uid: string; x: number; y: number }>()
  const flow = useReactFlow(),
    ref = useRef<HTMLDivElement>(null)
  const layout = useRef('')
  const [folded, setFolded] = useState<Set<string>>(new Set())
  // Keep the edge facing the trunk fixed as the list expands outwards.
  const listHeight = (n: Device) =>
    folded.has(n.uid) ? 0 : Math.min(visibleMembers, n.subdevices.length) * memberHeight
  // Interpolate between attachment rows so dragging across the bus stays continuous.
  const cardY = (n: Device) =>
    n.position.y - listHeight(n) * Math.max(0, Math.min(1, 1 - n.position.y / rowGap))
  const anchorY = (n: Device, y: number) => {
    const extra = listHeight(n)
    if (y <= -extra) return y + extra
    if (y >= rowGap) return y
    return ((y + extra) * rowGap) / (rowGap + extra)
  }
  const heights = b.nodes.map(listHeight).join(',')
  const current = b.nodes.find((n) => n.uid === selected)
  const fit = (focus?: Device) => {
    const el = ref.current
    if (!el || !el.clientWidth) return
    const p = b.nodes.map((n) => n.position)
    const left = Math.min(0, ...p.map((x) => x.x)),
      right = Math.max(graphWidth, ...p.map((x) => x.x + cardWidth))
    const top = Math.min(0, ...b.nodes.map(cardY)),
      bottom = Math.max(
        rowGap + cardHeight,
        ...b.nodes.map((n) => cardY(n) + cardHeight + listHeight(n)),
      )
    const h = el.clientHeight
    const z = Math.max(
      focus ? 0.9 : 0.15,
      Math.min(1.35, (el.clientWidth - 64) / (right - left), (h - 90) / (bottom - top)),
    )
    // When the inspector reduces the canvas, keep the selected card in view.
    const offset = (space: number, min: number, max: number, center: number) => {
      if (!focus || (max - min) * z <= space - 48) return (space - (min + max) * z) / 2
      return Math.max(space - 24 - max * z, Math.min(24 - min * z, space / 2 - center * z))
    }
    flow.setViewport({
      x: offset(el.clientWidth, left, right, (focus?.position.x ?? 0) + cardWidth / 2),
      y: offset(
        h - 50,
        top,
        bottom,
        focus ? cardY(focus) + cardHeight / 2 + listHeight(focus) / 2 : 0,
      ),
      zoom: z,
    })
  }
  useEffect(() => {
    const o = new ResizeObserver(() => {
      const el = ref.current
      if (!el?.clientWidth) return
      const size = [el.clientWidth, el.clientHeight, !!current, heights].join('/')
      if (layout.current !== size) {
        layout.current = size
        fit(current)
      }
    })
    o.observe(ref.current!)
    const escape = (e: KeyboardEvent) => {
      if (e.key === 'Escape' && ref.current?.clientWidth) {
        if (context) menu(undefined)
        else if (manage) show(false)
        else if (gallery) toggle(false)
        else select(undefined)
      }
    }
    window.addEventListener('keydown', escape)
    return () => {
      o.disconnect()
      window.removeEventListener('keydown', escape)
    }
  }, [current?.uid, manage, gallery, context, heights])
  const open = (uid: string) => {
    toggle(false)
    select(uid)
    menu(undefined)
  }
  const spawn = (kind: Profile, p?: Point) => {
    if (b.virtual && b.nodes.length < 128)
      void s.spawn(kind, p).then((uid) => {
        if (uid) open(uid)
      })
  }
  const nodes: Node<CardData>[] = b.nodes.map((n) => ({
    id: n.uid,
    type: 'card',
    draggable: n.role !== 'remote',
    position: { x: n.position.x, y: cardY(n) },
    width: cardWidth,
    height: cardHeight + listHeight(n),
    measured: { width: cardWidth, height: cardHeight + listHeight(n) },
    data: {
      n,
      folded: folded.has(n.uid),
      fold: () =>
        setFolded((previous) => {
          const next = new Set(previous)
          if (next.has(n.uid)) next.delete(n.uid)
          else next.add(n.uid)
          return next
        }),
      chosen: n === current,
      virtual: n.role === 'managed',
      act: (action) => s.act(n.uid, action),
      details: () => open(n.uid),
    },
  }))
  const xs = b.nodes.map((n) => n.position.x + cardWidth / 2),
    left = Math.min(-10, ...xs.map((x) => x - 36)),
    right = Math.max(graphWidth + 10, ...xs.map((x) => x + 36))
  return (
    <div
      className={current ? 'topology inspecting' : 'topology'}
      style={
        {
          '--card-height': cardHeight + 'px',
          '--member-height': memberHeight + 'px',
          '--list-height': visibleMembers * memberHeight + 'px',
        } as React.CSSProperties
      }
      onPointerDown={(e) => {
        if (gallery && !(e.target as Element).closest('.gallery, .fab')) toggle(false)
        if (context && !(e.target as Element).closest('.context')) menu(undefined)
      }}
    >
      <Overview s={s} />
      <section className="panel workspace">
        <div className="workspace-title">
          <div>
            <div className="inline">
              <h2>Network topology</h2>
              <span className="muted">
                {nodes.length} nodes · {s.buses.length} interfaces
              </span>
            </div>
            <p>
              <Info />
              {b.virtual
                ? 'Physical arbitration unavailable on vcan'
                : 'Discovered nodes · Read-only'}
            </p>
          </div>
          <div className="inline">
            <button title="Manage interfaces" onClick={() => show(true)}>
              <Plus />
              Add interface
            </button>
          </div>
        </div>
        <div
          className="canvas"
          ref={ref}
          onDragOver={(e) => e.preventDefault()}
          onDrop={(e) => {
            e.preventDefault()
            const kind = e.dataTransfer.getData('application/lab') as Profile
            if (s.templates.some((t) => t.kind === kind)) {
              const p = flow.screenToFlowPosition({ x: e.clientX, y: e.clientY })
              spawn(kind, { x: p.x - cardWidth / 2, y: p.y - cardHeight / 2 })
            }
          }}
        >
          <ReactFlow
            nodes={nodes}
            nodeTypes={nodeTypes}
            nodesDraggable={b.virtual}
            nodesConnectable={false}
            elementsSelectable={false}
            minZoom={0.15}
            maxZoom={2.5}
            onInit={() => fit()}
            onNodesChange={(changes) => {
              for (const c of changes)
                if (c.type === 'position' && c.position) {
                  const n = b.nodes.find((n) => n.uid === c.id)
                  if (!n || n.role === 'remote') continue
                  const y = c.position.y
                  s.move(c.id, { x: c.position.x, y: anchorY(n, y) })
                }
            }}
            onNodeClick={(_, n) => open(n.id)}
            onPaneClick={() => {
              menu(undefined)
              select(undefined)
            }}
            onNodeContextMenu={(e, n) => {
              e.preventDefault()
              if (b.nodes.find((x) => x.uid === n.id)?.role === 'managed')
                menu({ uid: n.id, x: e.clientX, y: e.clientY })
            }}
          >
            <ViewportPortal>
              <svg
                className="wires"
                width="1"
                height="1"
                overflow="visible"
                fill="#777"
                stroke="#777"
              >
                <path d={'M ' + left + ' ' + busY + ' H ' + right} strokeWidth="1.5" />
                <circle cx={left} cy={busY} r={2.5} />
                <circle cx={right} cy={busY} r={2.5} />
                {b.nodes.map(({ uid, position: { x, y }, state }) => (
                  <g key={uid} stroke={state === 'Operational' ? '#686868' : '#383838'}>
                    <path
                      d={
                        'M ' +
                        (x + cardWidth / 2) +
                        ' ' +
                        (y + cardHeight / 2 < busY ? y + cardHeight : y) +
                        ' V ' +
                        busY
                      }
                      strokeWidth={1.25}
                    />
                    <circle cx={x + cardWidth / 2} cy={busY} r="3" strokeWidth="1.25" fill="#111" />
                  </g>
                ))}
              </svg>
              <div className="trunk" style={{ left: graphWidth / 2, top: busY }}>
                {b.name} · {b.virtual ? 'Virtual ' : ''}CAN FD
              </div>
            </ViewportPortal>
          </ReactFlow>
          <div className="zoom">
            <button title="Zoom out" onClick={() => flow.zoomOut()}>
              <Minus />
            </button>
            <button title="Zoom in" onClick={() => flow.zoomIn()}>
              <Plus />
            </button>
            <button title="Fit to view" onClick={() => fit()}>
              <Maximize />
            </button>
          </div>
          {b.virtual && (
            <>
              {gallery && <Gallery s={s} spawn={spawn} close={() => toggle(false)} />}
              <button
                type="button"
                className="fab"
                aria-expanded={gallery}
                aria-controls="node-gallery"
                aria-label={gallery ? 'Close node gallery' : 'Open node gallery'}
                title={gallery ? 'Close node gallery' : 'Add node'}
                onClick={() => toggle(!gallery)}
              >
                <Plus />
              </button>
            </>
          )}
        </div>
      </section>
      {current && <Detail key={current.uid} s={s} node={current} close={() => select(undefined)} />}
      {context && (
        <div
          className="panel context"
          style={{
            left: Math.min(innerWidth - 150, context.x),
            top: Math.min(innerHeight - 170, context.y),
          }}
        >
          {(['Start', 'Stop', 'Restart', 'Delete'] as Action[]).map((a) => (
            <button
              key={a}
              data-action={a}
              onClick={() => {
                s.act(context.uid, a)
                menu(undefined)
              }}
            >
              {a}
            </button>
          ))}
        </div>
      )}
      {manage && <Interfaces s={s} close={() => show(false)} />}
    </div>
  )
}
export function Topology(p: Props) {
  return (
    <ReactFlowProvider>
      <Workspace {...p} />
    </ReactFlowProvider>
  )
}
