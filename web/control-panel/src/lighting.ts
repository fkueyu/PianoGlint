import { firstNote, lastNote, type Mapping } from './mapping.ts'

export type RGB = [red: number, green: number, blue: number]
export type GradientStop = [note: number, color: RGB]
export const maxGradientStops = 6

export interface FollowLighting {
  inherit: boolean
  brightness: number
  color_a: RGB
  color_b: RGB
  color_wrong: RGB
}

export interface InheritedPalette {
  inherit: boolean
  color: RGB
}

export interface RainbowFlow {
  enabled: boolean
  speed: number
}

export interface NoteDensityPalette {
  low: RGB
  high: RGB
}

export interface Lighting {
  freeplay: boolean
  brightness: number
  color_a: RGB
  hand_left_color: RGB
  hand_right_color: RGB
  background: RGB
  background_level: number
  background_enabled: boolean
  color_mode: 'single' | 'gradient' | 'zones' | 'rainbow' | 'velocity_rainbow' | 'scale' | 'note_density'
  palette_low: RGB
  palette_high: RGB
  velocity_curve: number
  gradient_stops?: GradientStop[]
  rainbow_flow?: RainbowFlow
  rainbow_palette: typeof rainbowPalettes[number]['value']
  rainbow_scale: number
  rainbow_offset: number
  note_density_palette?: NoteDensityPalette
  scale_key: number
  zone_limits: [number, number]
  zone_colors: [RGB, RGB, RGB]
  light_mode: 'custom' | 'normal' | 'fading' | 'velocity' | 'pedal' | 'pulse' | 'disabled'
  velocity: boolean
  fade_ms: number
  mode_ms: number
  pulse_radius: number
  pulse_flicker: number
  adjacent: number
  adjacent_level: number
  adjacent_palette?: InheritedPalette
  standby_mode: typeof standbyModes[number]['value']
  standby_seconds: number
  standby_speed?: number
  standby_brightness?: number
  standby_palette?: InheritedPalette
  follow: FollowLighting | null
}

export type DeviceConfig = Mapping & Lighting & Pick<FollowLighting, 'color_b' | 'color_wrong'>

const lightingKeys = [
  'freeplay', 'brightness', 'color_a', 'background', 'background_level', 'background_enabled', 'color_mode', 'palette_low',
  'palette_high', 'velocity_curve', 'gradient_stops', 'scale_key', 'zone_limits', 'zone_colors', 'light_mode',
  'velocity', 'fade_ms', 'mode_ms', 'pulse_radius', 'pulse_flicker', 'adjacent', 'adjacent_level',
  'hand_left_color', 'hand_right_color', 'standby_mode', 'standby_seconds', 'follow',
  'standby_palette', 'standby_speed', 'standby_brightness', 'rainbow_flow', 'rainbow_palette', 'rainbow_scale', 'rainbow_offset',
  'adjacent_palette', 'note_density_palette',
] as const satisfies ReadonlyArray<keyof Lighting>

export const lightModes = [
  { value: 'custom', label: '自定义组合', detail: '可组合力度亮度、松键淡出和邻灯。' },
  { value: 'normal', label: '普通', detail: '按键即亮，松键即灭。' },
  { value: 'fading', label: '渐隐', detail: '按住时保持亮度，松键后渐灭。' },
  { value: 'velocity', label: '力度', detail: '轻弹暗，重弹亮。按下后开始衰减。' },
  { value: 'pedal', label: '踏板', detail: '踩住延音踏板时松键可留光，抬踏板后清除。' },
  { value: 'pulse', label: '脉冲', detail: '灯光从琴键位置向两侧扩散。' },
  { value: 'disabled', label: '关闭演奏灯光', detail: '仍可测试灯光，也可单独设置跟弹灯光。' },
] as const

export const colorModes = [
  { value: 'single', label: '单色' },
  { value: 'gradient', label: '音域渐变' },
  { value: 'zones', label: '分音区多色' },
  { value: 'rainbow', label: '按键彩虹' },
  { value: 'velocity_rainbow', label: '力度彩虹' },
  { value: 'scale', label: '音阶配色' },
  { value: 'note_density', label: '演奏密度' },
] as const

export const rainbowPalettes = [
  { value: 'spectrum', label: '光谱' },
  { value: 'warm', label: '暖色' },
  { value: 'cool', label: '冷色' },
  { value: 'pastel', label: '柔和' },
  { value: 'neon', label: '霓虹' },
  { value: 'forest', label: '森林' },
  { value: 'sunset', label: '日落' },
  { value: 'ice', label: '冰川' },
] as const

export const standbyModes = [
  { value: 'disabled', label: '保持当前灯光' },
  { value: 'off', label: '自动熄灯' },
  { value: 'breathe', label: '柔光呼吸' },
  { value: 'scan', label: '往返扫描' },
  { value: 'dual_scan', label: '双向扫描' },
  { value: 'aurora', label: '低亮度极光' },
  { value: 'wave', label: '流动波纹' },
  { value: 'lava_lamp', label: '熔岩微光' },
  { value: 'color_ripple', label: '涟漪扩散' },
  { value: 'stardust', label: '星尘闪烁' },
  { value: 'fireworks', label: '烟花绽放' },
  { value: 'rainbow_cycle', label: '彩虹流转' },
] as const

export function copyLighting(config: Lighting): Lighting {
  return JSON.parse(JSON.stringify(Object.fromEntries(lightingKeys.map(key => [key, config[key]]))))
}

export function lightingChanges(draft: Lighting, applied: Lighting): Partial<Lighting> {
  const changes = lightingKeys.filter(key => JSON.stringify(draft[key]) !== JSON.stringify(applied[key]))
  return Object.fromEntries(changes.map(key => [key, draft[key]]))
}

export function defaultFollow(config: DeviceConfig): FollowLighting {
  // Older settings use these top-level colors until an independent follow profile is saved.
  return {
    inherit: false,
    brightness: config.light_mode === 'disabled' ? 0 : config.brightness,
    color_a: [...config.color_a],
    color_b: [...config.color_b],
    color_wrong: [...config.color_wrong],
  }
}

export function lightingError(value: Lighting) {
  const [low, middle] = value.zone_limits
  if (low < 21 || middle > 107 || low >= middle) return '低音区末键必须低于中音区末键。'
  if (value.standby_seconds < 5 || value.standby_seconds > 3600) return '待机时间应为 5–3600 秒。'
  const standbySpeed = value.standby_speed ?? 100
  if (!Number.isInteger(standbySpeed) || standbySpeed < 50 || standbySpeed > 200) return '待机速度应为 50%–200%。'
  const standbyBrightness = value.standby_brightness ?? 100
  if (!Number.isInteger(standbyBrightness) || standbyBrightness < 5 || standbyBrightness > 100) return '待机亮度应为 5%–100%。'
  const rainbowSpeed = value.rainbow_flow?.speed ?? 100
  if (!Number.isInteger(rainbowSpeed) || rainbowSpeed < 25 || rainbowSpeed > 200) return '彩虹流动速度应为 25%–200%。'
  if (!rainbowPalettes.some(palette => palette.value === value.rainbow_palette)) return '请选择有效的彩虹调色板。'
  const rainbowScale = value.rainbow_scale ?? 100
  if (!Number.isInteger(rainbowScale) || rainbowScale < 25 || rainbowScale > 200) return '彩虹色相跨度应为 25%–200%。'
  const rainbowOffset = value.rainbow_offset ?? 0
  if (!Number.isInteger(rainbowOffset) || rainbowOffset < 0 || rainbowOffset > 359) return '彩虹起始色相应为 0–359°。'
  const curve = value.velocity_curve ?? 0
  if (!Number.isInteger(curve) || curve < 0 || curve > 100) return '力度曲线应为 0–100 的整数。'
  const stops = value.gradient_stops ?? []
  if (stops.length > maxGradientStops || stops.some(([note, color], index) =>
    !Number.isInteger(note) || note < firstNote || note > lastNote || (index > 0 && note <= stops[index - 1][0]) ||
    color.length !== 3 || color.some(channel => !Number.isInteger(channel) || channel < 0 || channel > 255))) {
    return '请为不同琴键设置渐变颜色，并按音高排列。'
  }
}

export function toHex(rgb: RGB) {
  return '#' + rgb.map(channel => channel.toString(16).padStart(2, '0')).join('').toUpperCase()
}

export function fromHex(value: string): RGB | undefined {
  if (!/^#[0-9a-f]{6}$/i.test(value)) return
  return [1, 3, 5].map(start => Number.parseInt(value.slice(start, start + 2), 16)) as RGB
}
