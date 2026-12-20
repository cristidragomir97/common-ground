export type Profile = 'controller' | 'imu' | 'motor' | 'power' | 'light' | 'generic'
export type Point = { x: number; y: number }
export type Template = {
  kind: Profile
  title: string
  description: string
}
export type Subdevice = { id: number; name: string; type: string; caps: number }
export type Device = {
  role: 'lab' | 'managed' | 'remote'
  lifecycle: string
  rate: number
  controller?: boolean
  heartbeat?: number
  owner?: number
  owned?: boolean
  deactivated?: boolean
  telemetry: Record<string, any>
  preview: Record<string, any>
  subdevices: Subdevice[]
  uid: string
  id: number
  name: string
  kind: Profile
  amount: number
  position: Point
  state: 'Operational' | 'Stopped' | 'Maintenance' | 'Restarting'
}
export type Frame = {
  profile: Profile
  key: number
  time: string
  id: string
  source: number
  name: string
  kind: string
  subject: string
  hex: string[]
  fields: Record<string, string>
}
export type CatalogItem = {
  title: string
  group: string
  kind: Profile
  fields: Record<string, number>
  motion?: boolean
}
export type Motor = {
  id: number
  position: number
  velocity: number
  minimum: number
  maximum: number
}
export type Payload = {
  subject: string
  interface: string
  source: number
  generation?: string
  target?: number
  frequency_hz?: number
  mode?: string
  motors?: Motor[]
  values?: Record<string, number>
}
export type EventItem = { time: string; text: string; warning?: boolean }
export type Bus = {
  name: string
  mode: string
  periodic: number[]
  virtual: boolean
  nodes: Device[]
  events: EventItem[]
  frames: Frame[]
  live: boolean
  total: number
  metrics: {
    rx: number
    tx: number
    errors: number
    load: number
    trend: number[]
    throughput: number[]
  }
  history: { time: string; message: Payload; rate: number }[]
}
export type Action = 'Start' | 'Stop' | 'Restart' | 'Delete'
export type Session = { welcome: string; execute: (line: string) => string }
export interface Source {
  connected: boolean
  error: string
  listen: (uid: string, fn: (line: string) => void) => () => void
  templates: Template[]
  catalog: CatalogItem[]
  buses: Bus[]
  current: Bus
  periodic: boolean
  subscribe: (listener: () => void) => () => void
  select: (name: string) => void
  addBus: (name: string) => void
  removeBus: () => void
  spawn: (kind: Profile, at?: Point) => Promise<string>
  move: (uid: string, p: Point) => void
  save: (d: Device) => Promise<string>
  act: (uid: string, a: Action) => void
  terminal: (uid: string) => Session
  capture: (live: boolean) => void
  clear: () => void
  send: (payload: Payload, rate: number) => void
  stop: (peer: number) => void
  clearHistory: () => void
}
