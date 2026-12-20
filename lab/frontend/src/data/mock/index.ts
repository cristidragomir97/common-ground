import { cardWidth, cardHeight } from '../layout'
import type { Source, EventItem, Bus } from '../source'
import {
  templates,
  catalog,
  members,
  motors,
  createBus,
  stamp,
  device,
  frame,
  refresh,
  position,
} from './fixtures'

export function mockSource(): Source {
  const listeners = new Set<() => void>()
  const update = () => listeners.forEach((f) => f())
  // Keep fixture labels tied to identity across renames and count changes.
  const labels = new WeakMap<Bus['nodes'][number], string[]>()
  const buses = [createBus('vcan0', true, true), createBus('can0', false)]
  let timer: number | undefined, tick: number | undefined
  function log(b: Bus, text: string, warning = false) {
    const event: EventItem = { time: stamp(), text, warning }
    b.events = [event, ...b.events].slice(0, 100)
    refresh(b)
    update()
  }
  const source: Source = {
    templates,
    catalog,
    motors,
    buses,
    current: buses[0],
    periodic: false,
    subscribe(f) {
      listeners.add(f)
      tick ??= window.setInterval(() => {
        for (const b of buses)
          if (b.live) {
            const row = frame(b, stamp())
            if (row) b.frames = [...b.frames.slice(-299), row]
            refresh(b)
          }
        update()
      }, 1200)
      return () => {
        listeners.delete(f)
        if (!listeners.size) {
          clearInterval(tick)
          tick = undefined
          source.stop()
        }
      }
    },
    select(name) {
      source.stop()
      source.current = buses.find((b) => b.name === name)!
      update()
    },
    addBus(name, virtual) {
      if (!/^[a-zA-Z0-9_-]{1,15}$/.test(name))
        throw Error('Use 1–15 letters, digits, underscores or dashes.')
      if (buses.some((b) => b.name === name)) throw Error('Interface name already exists.')
      buses.push(createBus(name, virtual))
      source.select(name)
    },
    removeBus() {
      if (buses.length > 1) {
        buses.splice(buses.indexOf(source.current), 1)
        source.select(buses[0].name)
      }
    },
    spawn(kind, at) {
      const b = source.current
      if (!b.virtual || b.nodes.length >= 128) throw Error('Cannot add a node on this interface.')
      let id = kind === 'controller' ? 0 : 1
      while (b.nodes.some((n) => n.id === id)) id = (id + 1) % 128
      const n = device(kind, id, templates.find((t) => t.kind === kind)!.title, b.nodes.length)
      let i = 0
      while (
        b.nodes.some(
          (x) =>
            Math.abs(x.position.x - position(i).x) < cardWidth &&
            Math.abs(x.position.y - position(i).y) < cardHeight,
        )
      )
        i++
      n.position = at ?? position(i)
      b.nodes.push(n)
      log(b, '#' + id + ' ' + n.name + ' added')
      return n
    },
    move(uid, p) {
      const n = source.current.nodes.find((n) => n.uid === uid)
      if (n) {
        n.position = p
        update()
      }
    },
    save(d) {
      const b = source.current
      if (!b.virtual) return
      if (!d.name.trim() || !Number.isInteger(d.id) || d.id < 0 || d.id > 127)
        throw Error('Provide a name and a node ID from 0 to 127.')
      if (b.nodes.some((n) => n.uid !== d.uid && n.id === d.id))
        throw Error('Node ID already in use on ' + b.name + '.')
      if (!Number.isInteger(d.amount) || d.amount < 1 || d.amount > 1000)
        throw Error('Use a whole number between 1 and 1000.')
      const n = b.nodes.find((n) => n.uid === d.uid)!
      if (!labels.has(n))
        labels.set(
          n,
          n.subdevices.map((d) => d.name),
        )
      n.subdevices = members(n.kind, d.amount, labels.get(n))
      Object.assign(n, { id: d.id, name: d.name.trim(), amount: d.amount, state: d.state })
      log(b, '#' + d.id + ' ' + n.name + ' settings saved')
    },
    act(uid, a) {
      const b = source.current,
        n = b.nodes.find((n) => n.uid === uid)
      if (!n || !b.virtual) return
      if (a === 'Delete') b.nodes = b.nodes.filter((x) => x !== n)
      else n.state = a === 'Stop' ? 'Stopped' : a === 'Restart' ? 'Restarting' : 'Operational'
      log(b, '#' + n.id + ' ' + n.name + ' — ' + (a === 'Delete' ? 'Deleted' : n.state), a !== 'Start')
      if (a === 'Restart')
        window.setTimeout(() => {
          if (b.nodes.includes(n) && n.state === 'Restarting') {
            n.state = 'Operational'
            log(b, '#' + n.id + ' ' + n.name + ' — Operational')
          }
        }, 850)
    },
    terminal(uid) {
      const b = source.current,
        d = b.nodes.find((n) => n.uid === uid)!
      const info = () =>
        [
          'ID: ' + d.id + ' (0x' + d.id.toString(16) + ')',
          'NAME: ' + d.name,
          templates.find((t) => t.kind === d.kind)!.field.toUpperCase() + ': ' + d.amount,
          'INTERFACE: ' + b.name,
          'STATUS: ' + d.state,
        ].join('\r\n')
      return {
        welcome: info() + '\r\nType help for mock commands.',
        execute(line) {
          switch (line.trim().toLowerCase()) {
            case 'help':
              return 'Mock commands: info, status, clear, help'
            case 'info':
              return info()
            case 'status':
              return d.state
            default:
              return 'Echo: ' + line
          }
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
      source.stop()
      if (!Number.isInteger(rate) || rate < 0 || rate > 100) return
      const b = source.current
      const transmit = () => {
        b.history = [{ time: stamp(), message, rate }, ...b.history].slice(0, 80)
        update()
      }
      transmit()
      if (rate) {
        source.periodic = true
        timer = window.setInterval(transmit, 1000 / rate)
      }
      log(b, 'Mock TX · ' + message.subject + (rate ? ' · ' + rate + ' Hz' : ''))
    },
    stop() {
      if (timer !== undefined) {
        clearInterval(timer)
        timer = undefined
        source.periodic = false
        log(source.current, 'Periodic transmission stopped')
      }
    },
    clearHistory() {
      source.current.history = []
      update()
    },
  }
  return source
}
