import { endpoints } from '../../shared/endpoints.ts'
import type { DeviceConfig, Lighting } from './lighting.ts'
import type { Mapping } from './mapping.ts'

export interface ConfigSnapshot {
  config: DeviceConfig
  dirty: boolean
}

export interface DeviceStatus {
  piano_ready: boolean
  piano_name?: string
  led_ready: boolean
  busy: boolean
  layout_preview: boolean
  palette_preview?: boolean
}


export interface PianoKeys {
  sequence: number
  note: number
  held: number[]
}

export interface SettingsSnapshot {
  settings: ConfigSnapshot
  status: DeviceStatus
}

type ReadRequests = {
  [endpoints.config]: ConfigSnapshot
  [endpoints.status]: DeviceStatus
  [endpoints.pianoKey]: PianoKeys
  [endpoints.session]: { token: string }
}
type WriteRequests = {
  [endpoints.preview]: ConfigSnapshot
  [endpoints.save]: ConfigSnapshot
  [endpoints.revert]: ConfigSnapshot
  [endpoints.test]: { layout_preview?: boolean; palette_preview?: boolean }
}

export type LightTest =
  | { layout: boolean }
  | { standby: true }
  | { note: number; keyboard: true }
  | { note: number; channels: true }
  | { palette: boolean }

export function createDeviceApi() {
  let token = ''

  async function request<T>(path: string, body?: object): Promise<T> {
    const controller = new AbortController()
    const timeout = window.setTimeout(() => controller.abort(), 5000)
    try {
      const response = await fetch(path, {
        signal: controller.signal,
        credentials: 'same-origin',
        cache: 'no-store',
        ...(body === undefined ? {} : {
          method: 'POST',
          headers: { 'Content-Type': 'application/json', 'X-PGL-Token': token },
          body: JSON.stringify(body),
        }),
      })
      const result = await response.json()
      if (!response.ok) {
        if (response.status === 403) token = ''
        throw Error(typeof result.error === 'string' ? result.error : '设备没有完成操作。')
      }
      return result as T
    } catch (error) {
      if (error instanceof DOMException && error.name === 'AbortError') throw Error('设备响应超时，请重试。')
      if (error instanceof TypeError || error instanceof SyntaxError) throw Error('无法读取设备响应，请检查 Wi-Fi。')
      throw error
    } finally {
      window.clearTimeout(timeout)
    }
  }

  function get<Path extends keyof ReadRequests>(path: Path) {
    return request<ReadRequests[Path]>(path)
  }

  async function post<Path extends keyof WriteRequests>(path: Path, body: object) {
    if (!token) token = (await get(endpoints.session)).token
    return request<WriteRequests[Path]>(path, body)
  }

  return {
    get,
    async readSettings(): Promise<SettingsSnapshot> {
      const [settings, status] = await Promise.all([get(endpoints.config), get(endpoints.status)])
      return { settings, status }
    },
    preview: (changes: Partial<Mapping & Lighting>) => post(endpoints.preview, changes),
    save: () => post(endpoints.save, {}),
    revert: () => post(endpoints.revert, {}),
    test: (body: LightTest) => post(endpoints.test, body),
  }
}
