import { io } from 'socket.io-client'
import type { Source, Bus, Point, Profile } from './source'

function empty(): Bus {
  return {
    name: 'No interface',
    mode: 'Disconnected',
    virtual: false,
    periodic: [],
    nodes: [],
    events: [],
    frames: [],
    live: true,
    total: 0,
    history: [],
    metrics: { rx: 0, tx: 0, errors: 0, load: 0, trend: [0, 0], throughput: [0, 0] },
  }
}

export function liveSource(): Source {
  const socket = io({ transports: ['websocket'] })
  const listeners = new Set<() => void>()
  const terminals = new Map<string, (line: string) => void>()
  const dragging = new Map<string, number>()
  const update = () => listeners.forEach((fn) => fn())
  let timer: number
  function fail(message: string) {
    source.error = message
    clearTimeout(timer)
    timer = window.setTimeout(() => {
      source.error = ''
      update()
    }, 4500)
    update()
  }
  async function operation(
    op: string,
    fields: object = {},
    name = source.current.name,
  ): Promise<string> {
    if (!socket.connected) {
      fail('Backend offline')
      return ''
    }
    try {
      const answer = await socket
        .timeout(3000)
        .emitWithAck('operation', { ...fields, interface: name, op })
      if (answer.error) {
        fail(answer.error)
        return ''
      }
      return answer.uid || 'ok'
    } catch {
      fail('No acknowledgement from Lab')
      return ''
    }
  }
  let wanted = ''
  const source: Source = {
    connected: false,
    error: '',
    templates: [],
    catalog: [{ title: 'motor.command', group: 'Motor', kind: 'motor', fields: {}, motion: true }],
    buses: [],
    current: empty(),
    get periodic() {
      return !!source.current.periodic.length
    },
    subscribe(fn) {
      listeners.add(fn)
      return () => listeners.delete(fn)
    },
    select(name) {
      source.current = source.buses.find((b) => b.name === name) ?? empty()
      update()
    },
    addBus(name) {
      wanted = name
      void operation('attach', {}, name)
    },
    removeBus() {
      void operation('detach')
    },
    spawn(kind: Profile, position?: Point) {
      return operation('spawn', { kind, position })
    },
    move(uid, position) {
      const b = source.current,
        key = b.name + uid
      const n = b.nodes.find((n) => n.uid === uid)
      if (!n) return
      n.position = position
      clearTimeout(dragging.get(key))
      dragging.set(
        key,
        window.setTimeout(async () => {
          await operation('move', { uid, position }, b.name)
          dragging.delete(key)
        }, 180),
      )
      update()
    },
    save({ uid, id, name, amount, rate, controller, heartbeat }) {
      return operation('save', { uid, id, name, amount, rate, controller, heartbeat })
    },
    act(uid, action) {
      void operation('process', { uid, action })
    },
    listen(uid, fn) {
      const key = source.current.name + uid
      terminals.set(key, fn)
      return () => {
        terminals.delete(key)
      }
    },
    terminal(uid) {
      const name = source.current.name
      return {
        welcome: 'Local session · type help',
        execute(line) {
          void operation('terminal', { uid, line }, name)
          return ''
        },
      }
    },
    capture(live) {
      source.current.live = live
      update()
    },
    clear() {
      Object.assign(source.current, { live: false, frames: [], total: 0 })
      update()
    },
    send(message, rate) {
      void operation('send', { message, rate })
    },
    stop(peer) {
      void operation('stop', { peer })
    },
    clearHistory() {
      void operation('clear')
    },
  }
  socket.on('connect', () => {
    source.connected = true
    fetch('/api/gallery')
      .then((r) => r.json())
      .then((data) => {
        source.templates = Object.keys(data).map((kind) => ({
          ...data[kind],
          kind,
          title: data[kind].name,
        }))
        update()
      })
      .catch(() => fail('Cannot load gallery'))
    update()
  })
  socket.on('disconnect', () => {
    source.connected = false
    source.current = empty()
    source.buses = []
    update()
  })
  const pulse = window.setInterval(() => {
    if (socket.connected) socket.volatile.emit('lease')
  }, 500)
  import.meta.hot?.dispose(() => {
    clearInterval(pulse)
    socket.disconnect()
  })
  window.addEventListener('pagehide', () => socket.disconnect())
  window.addEventListener('pageshow', () => socket.connect())
  socket.on('workspace', (incoming: (Bus & { output: { uid: string; line: string }[] })[]) => {
    source.buses = incoming.map((b) => {
      const prev = source.buses.find((x) => x.name === b.name)
      b.live = prev?.live ?? true
      for (const row of b.output) terminals.get(b.name + row.uid)?.(row.line)
      for (const node of b.nodes) {
        const prior = prev?.nodes.find((n) => n.uid === node.uid)
        if (prior && dragging.has(b.name + node.uid)) node.position = prior.position
      }
      for (const frame of b.frames)
        frame.name = b.nodes.find((n) => n.id === frame.source)?.name ?? frame.name
      b.frames = [...(prev?.frames ?? []), ...(b.live ? b.frames : [])].slice(-300)
      if (!b.live) b.total = prev?.total ?? 0
      return b
    })
    const focus = source.buses.find((b) => b.name === wanted)
    if (focus) wanted = ''
    source.current =
      focus ??
      source.buses.find((b) => b.name === source.current.name) ??
      source.buses[0] ??
      empty()
    update()
  })
  return source
}
