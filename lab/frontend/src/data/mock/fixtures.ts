import { columnGap, rowGap } from '../layout'
import type { Bus, CatalogItem, Device, Frame, Profile, Template } from '../source'

export const templates: Template[] = [
  {
    kind: 'controller',
    title: 'Controller',
    description: 'CAN controller / master with application logic.',
    field: 'Update rate (Hz)',
    initial: 100,
  },
  {
    kind: 'imu',
    title: 'IMU',
    description: 'Inertial measurement unit (accel, gyro, mag).',
    field: 'Sample rate (Hz)',
    initial: 200,
  },
  {
    kind: 'motor',
    title: 'Motor bank',
    description: 'Group of motors with CAN driver interface.',
    field: 'Motor count',
    initial: 6,
  },
  {
    kind: 'power',
    title: 'Power hub',
    description: 'Power distribution and system monitoring.',
    field: 'Rail count',
    initial: 4,
  },
  {
    kind: 'light',
    title: 'Lighting',
    description: 'Lighting controller (LED, PWM, groups).',
    field: 'Channel count',
    initial: 3,
  },
  {
    kind: 'generic',
    title: 'Generic node',
    description: 'Configurable CAN node for custom devices.',
    field: 'Device count',
    initial: 1,
  },
]
export const catalog: CatalogItem[] = [
  { title: 'System heartbeat', group: 'Lifecycle', kind: 'controller', fields: { uptime_s: 120 } },
  { title: 'Node status', group: 'Lifecycle', kind: 'controller', fields: { device_count: 6 } },
  { title: 'Motor command', group: 'Motion', kind: 'motor', motion: true, fields: {} },
  {
    title: 'Motor feedback',
    group: 'Motion',
    kind: 'motor',
    fields: { device_id: 1, position_rad: 1.572, velocity_rad_s: -0.034 },
  },
  { title: 'Linear acceleration', group: 'Sensors', kind: 'imu', fields: { x: 0.12, y: 0.01, z: 9.81 } },
  { title: 'Angular velocity', group: 'Sensors', kind: 'imu', fields: { x: 0.032, y: 0.005, z: 0.004 } },
  {
    title: 'Battery state',
    group: 'Power',
    kind: 'power',
    fields: { voltage_v: 24.6, current_a: 2.16 },
  },
  { title: 'Rail observation', group: 'Power', kind: 'power', fields: { rail_id: 1, voltage_v: 12 } },
]
const armJoints = ['Shoulder yaw', 'Shoulder pitch', 'Elbow', 'Wrist yaw', 'Wrist pitch', 'Gripper']
export const motors = [0.7854, -0.5236, 1.0472, 0.1745, -0.3491, 0.02].map((position, i) => ({
  id: i + 1,
  position,
  velocity: [0.5, 0.4, 0.6, 0.3, 0.3, 0.2][i],
}))
export const position = (i: number) => ({
  x: (Math.floor(i / 6) * 3 + (i % 3)) * columnGap,
  y: Math.floor((i % 6) / 3) * rowGap,
})
export const stamp = (n = Date.now()) => new Date(n).toISOString().slice(11, 23)
let serial = 0
const memberTypes: Partial<Record<Profile, string>> = {
  motor: 'Motor',
  power: 'Rail',
  light: 'Channel',
  generic: 'Device',
}

export function members(kind: Profile, count: number, labels: string[] = []): Device['subdevices'] {
  const type = memberTypes[kind]
  if (!type) return []
  return Array.from({ length: count }, (_, index) => ({
    id: index + 1,
    type,
    name: labels[index] ?? type + ' ' + (index + 1),
  }))
}

export function device(
  kind: Profile,
  id: number,
  name: string,
  index: number,
  labels: string[] = [],
): Device {
  const amount = labels.length || templates.find((t) => t.kind === kind)!.initial
  return {
    amount,
    subdevices: members(kind, amount, labels),
    kind,
    id,
    name,
    uid: 'c61ac89d-7fb3-46a9-98a7-' + String(++serial).padStart(12, '0'),
    position: position(index),
    state: 'Operational',
  }
}
const traffic: Record<Profile, [string, number, Record<string, string>][]> = {
  controller: [
    ['Motor command (joint 1)', 32, { position: '0.7854 rad', velocity: '0.500 rad/s' }],
    ['Heartbeat', 8, { uptime: '120 s', health: 'Nominal' }],
  ],
  imu: [
    [
      'IMU (accel, gyro, temp)',
      48,
      { accel_z: '9.81 m/s²', gyro_y: '0.013 rad/s', temperature: '24.2 °C' },
    ],
    ['IMU (orientation)', 48, { x: '0.012', y: '0.501', z: '0.033', w: '0.865' }],
  ],
  motor: [
    ['Motor feedback', 64, { position: '1.572 rad', velocity: '−0.034 rad/s', current: '2.16 A' }],
  ],
  power: [
    ['Battery state (pack)', 24, { voltage: '24.6 V', current: '2.16 A', charge: '87%' }],
    ['Bus power (12 V rail)', 16, { voltage: '12 V', current: '0.42 A' }],
  ],
  light: [['Lighting state', 16, { channel: '3', brightness: '60%' }]],
  generic: [['Heartbeat', 8, { uptime: '35 s' }]],
}
export function frame(bus: Bus, time: string): Frame | undefined {
  const active = bus.nodes.filter((d) => d.state === 'Operational')
  if (!active.length) return
  const i = bus.total++
  const n = active[[1, 2, 0, 4, 1, 2, 0, 4, 0, 3, 2, 1, 5, 2, 0, 3][i % 16] % active.length]
  const options = traffic[n.kind]
  const [label, len, fields] = options[Math.floor(i / 4) % options.length]
  const subject =
    n.kind === 'motor' ? label + ' (joint ' + ((Math.floor(i / 4) % n.amount) + 1) + ')' : label
  const hex = Array.from({ length: len }, (_, j) =>
    ((i * 41 + j * 33 + 29) % 256).toString(16).padStart(2, '0').toUpperCase(),
  )
  return {
    key: i,
    time,
    id: '0x18FF' + n.id.toString(16).toUpperCase().padStart(2, '0') + '0' + ((i % 4) + 1),
    source: n.id,
    profile: n.kind,
    name: n.name,
    kind: label === 'Heartbeat' ? 'Heartbeat' : 'Message',
    subject,
    hex,
    fields,
  }
}
export function createBus(name: string, virtual: boolean, sample = false): Bus {
  const nodes =
    sample || !virtual
      ? [
          device('controller', 0, 'Controller', 0),
          device('imu', 12, 'Sense / IMU', 1),
          device('motor', 21, 'Arm', 2, armJoints),
          device('motor', 22, 'Drive', 3, ['Left drive', 'Right drive']),
          device('power', 31, 'Power hub', 4),
          device('light', 42, 'Lighting', 5),
        ]
      : []
  if (!virtual) nodes.splice(3)
  const now = Date.now()
  const b: Bus = {
    name,
    virtual,
    nodes,
    frames: [],
    history: [],
    live: true,
    total: 0,
    metrics: { rx: 0, tx: 0, load: 0, errors: 0, trend: [], throughput: [] },
    events: nodes
      .map((d, i) => ({
        time: stamp(now - 120 * i),
        text: '#' + d.id + ' ' + d.name + ' — Operational',
      }))
      .concat([{ time: stamp(now - 1100), text: name + ' — Connected' }]),
  }
  for (let i = 0; i < 20 && nodes.length; i++) b.frames.push(frame(b, stamp(now - 200 + i * 9))!)
  refresh(b)
  return b
}
export function refresh(b: Bus) {
  const count = b.nodes.filter((n) => n.state === 'Operational').length
  const rx = count * 64,
    tx = count * 43,
    load = count * 3
  const series = (base: number, scale: number) =>
    Array.from({ length: 96 }, (_, i) =>
      base
        ? base + scale * (Math.sin((i + b.total) * 3.76) + Math.cos(i * 0.52) + Math.sin(i * 1.89))
        : 0,
    )
  b.metrics = { rx, tx, load, errors: 0, trend: series(load, 0.65), throughput: series(rx + tx, 24) }
}
