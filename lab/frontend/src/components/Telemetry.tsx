import { useEffect, useState } from 'react'
import type { Device } from '../data/source'

type Sample = {
  acceleration_m_s2: number[]
  angular_velocity_rad_s: number[]
  orientation_xyzw: number[]
}

function heading(sample: Sample) {
  const [x, y, z, w] = sample.orientation_xyzw
  return Math.atan2(2 * (w * z + x * y), 1 - 2 * (y * y + z * z))
}

export function Reading({ node, id }: { node: Device; id: number }) {
  const imu = node.telemetry['imu.state']?.sensors[0]
  const motor = node.telemetry['motor.state']?.motors.find(
    (m: { device_id: number }) => m.device_id === id,
  )
  const angle = imu ? heading(imu) : motor?.position_rad
  const stalled = node.preview.motors?.find(
    (m: { device_id: number }) => m.device_id === id,
  )?.stalled
  if (!Number.isFinite(angle)) return <code className="reading">—</code>
  return (
    <code className="reading" title={imu ? 'Yaw' : 'Shaft position in radians'}>
      {stalled ? 'Stall' : imu ? Math.round((angle * 180) / Math.PI) + '°' : angle.toFixed(2)}
      <svg
        aria-hidden="true"
        width="17"
        height="17"
        viewBox="0 0 20 20"
        fill="none"
        stroke="currentColor"
      >
        <circle cx="10" cy="10" r="8" opacity=".5" />
        <path
          d="M10 10L10 2"
          strokeWidth="2"
          transform={'rotate(' + (-angle * 180) / Math.PI + ' 10 10)'}
        />
      </svg>
    </code>
  )
}

function Trace({ title, values }: { title: string; values: number[] }) {
  const [history, set] = useState<number[][]>([])
  useEffect(() => {
    set((previous) => [...previous.slice(-99), values])
  }, [values])
  const scale = Math.max(0.1, ...history.flat().map(Math.abs))
  return (
    <div className="trace">
      <h3>{title}</h3>
      <svg viewBox="0 0 300 88" aria-label={title}>
        <path d="M0 44H300" stroke="#424242" />
        {values.map((_, axis) => (
          <polyline
            key={axis}
            stroke={['#9dcced', '#8bc9aa', '#eead82'][axis]}
            fill="none"
            points={history
              .map((v, i) =>
                [300 - (history.length - i - 1) * 3, 44 - (v[axis] / scale) * 40].join(','),
              )
              .join(' ')}
          />
        ))}
      </svg>
      <div className="row">
        {values.map((v, i) => (
          <code key={i}>
            {'XYZ'[i]} {v?.toFixed(2) ?? '—'}
          </code>
        ))}
      </div>
    </div>
  )
}

export function Inertial({ sample }: { sample: Sample }) {
  return (
    <>
      <Trace title="Acceleration · m/s²" values={sample.acceleration_m_s2} />
      <Trace title="Angular velocity · rad/s" values={sample.angular_velocity_rad_s} />
      <p>Orientation · XYZW</p>
      <code>{sample.orientation_xyzw.map((x) => x?.toFixed(3) ?? '—').join(' ')}</code>
    </>
  )
}
