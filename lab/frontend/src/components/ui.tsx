import { Box, Cpu, Crosshair, Lightbulb, Zap, Search, X, ChevronDown } from 'lucide-react'
import type { Device, Profile, Source } from '../data/source'
import type { ReactNode, SelectHTMLAttributes } from 'react'
export function Icon({ kind, size = 26 }: { kind: Profile | 'arm'; size?: number }) {
  if (kind === 'arm' || kind === 'motor')
    return (
      <svg
        width={size}
        height={size}
        viewBox="0 0 32 32"
        fill="none"
        stroke="currentColor"
        strokeLinejoin="round"
        strokeWidth="1.7"
      >
        {kind === 'motor' ? (
          <path d="M7 8h16l4 4v8l-4 4H7l-4-4v-8z M7 8v16M23 8v16M10 21h10M27 14h4v4h-4M3 13H1v6h2" />
        ) : (
          <>
            <circle cx="8" cy="18" r="3.3" />
            <circle cx="18" cy="6" r="3" />
            <path d="m6 15 9-10m-4 14 8-10m2-4 8 6-3 3-7-5M6 21l-2 6h9l-3-7M2 28h14v2H2z" />
          </>
        )}
      </svg>
    )
  const Glyph = { controller: Cpu, imu: Crosshair, light: Lightbulb, power: Zap, generic: Box }[
    kind
  ]
  return <Glyph size={size} strokeWidth={1.5} />
}
export function SearchBox({
  autoFocus,
  value,
  onChange,
  placeholder,
}: {
  value: string
  onChange: (s: string) => void
  autoFocus?: boolean
  placeholder: string
}) {
  return (
    <label className="search">
      <Search />
      <input
        autoFocus={autoFocus}
        type="search"
        aria-label={placeholder}
        placeholder={placeholder}
        value={value}
        onChange={(e) => onChange(e.target.value)}
      />
    </label>
  )
}
export function Select(props: SelectHTMLAttributes<HTMLSelectElement>) {
  return (
    <span className="select">
      <select {...props} />
      <ChevronDown size={16} />
    </span>
  )
}
export function Interface({ s }: { s: Source }) {
  return (
    <Select
      aria-label="Active interface"
      value={s.current.name}
      onChange={(e) => s.select(e.target.value)}
    >
      {s.buses.map((b) => (
        <option key={b.name}>{b.name}</option>
      ))}
    </Select>
  )
}
export function Chart({ series, max }: { series: number[]; max: number }) {
  const line = series
    .map((y, i) => (i * 600) / (series.length - 1) + ',' + (100 - (y * 100) / max))
    .join(' ')
  return (
    <svg
      className="chart"
      viewBox="0 0 600 100"
      preserveAspectRatio="none"
      aria-label="Traffic trend"
    >
      <polygon points={'0,100 ' + line + ' 600,100'} fill="#ffffff08" />
      <polyline
        points={line}
        stroke="#aaa"
        strokeWidth="1.5"
        fill="none"
        vectorEffect="non-scaling-stroke"
      />
    </svg>
  )
}
export function Modal({
  title,
  close,
  children,
}: {
  title: string
  close: () => void
  children: ReactNode
}) {
  return (
    <div className="shade" onMouseDown={close}>
      <section
        role="dialog"
        aria-label={title}
        className="panel modal"
        onMouseDown={(e) => e.stopPropagation()}
      >
        <div className="row">
          <h2>{title}</h2>
          <button className="plain" aria-label="Close" onClick={close}>
            <X />
          </button>
        </div>
        {children}
      </section>
    </div>
  )
}

export function StatusLight({ node }: { node: Device }) {
  const ready = node.kind === 'motor' && node.lifecycle === 'READY'
  const state = ready
    ? node.owner === 255
      ? 'Released'
      : node.deactivated
        ? 'Deactivated'
        : 'Acquired'
    : node.lifecycle === 'ACTIVE'
      ? 'Active'
      : node.lifecycle
  return (
    <span className="pill" data-state={state} title={node.lifecycle}>
      <i aria-hidden="true" />
      {state}
      {node.role === 'lab' && node.id === 0
        ? ' · ' + (node.preview.owned?.length ?? 0) + ' owned'
        : ''}
    </span>
  )
}
