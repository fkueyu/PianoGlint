export const firstNote = 21
export const lastNote = 108
export const maxSegments = 16
export const pixelOrders = ['GRB', 'RGB', 'RBG', 'GBR', 'BRG', 'BGR'] as const

export type PixelOrder = typeof pixelOrders[number]
export type Segment = [threshold: number, offset: number]

export interface Mapping {
  count: number
  start: number
  density: number
  note_min: number
  note_max: number
  reverse: boolean
  pixel_order: PixelOrder
  offsets: Segment[]
  note_map: Record<string, number>
}

export const notes = Array.from({ length: lastNote - firstNote + 1 }, (_, index) => firstNote + index)
const pitches = ['C', 'C♯', 'D', 'D♯', 'E', 'F', 'F♯', 'G', 'G♯', 'A', 'A♯', 'B']

export function noteName(note: number) {
  return pitches[note % 12] + (Math.floor(note / 12) - 1)
}

export function copyMapping(config: Mapping): Mapping {
  return {
    count: config.count,
    start: config.start,
    density: config.density,
    note_min: config.note_min,
    note_max: config.note_max,
    reverse: config.reverse,
    pixel_order: config.pixel_order,
    offsets: config.offsets.map(([threshold, offset]) => [threshold, offset]),
    note_map: { ...config.note_map },
  }
}

function segmentOffset(mapping: Mapping, note: number) {
  return mapping.offsets.reduce((sum, [threshold, amount]) => note > threshold ? sum + amount : sum, 0)
}

// Automatic positioning ignores per-key overrides. The lowest configured key
// sits on `start`; density stretches the keys above it and segment corrections
// move runs of keys relative to the lowest key. Truncation and reversal must
// match PianoLights::position on the S3.
export function automaticPixel(mapping: Mapping, note: number) {
  if (note < mapping.note_min || note > mapping.note_max) return -1
  const base = (value: number) => Math.trunc((mapping.density * (value - 20)) / 72)
  const stretch = base(note) - base(mapping.note_min)
  const offset = segmentOffset(mapping, note) - segmentOffset(mapping, mapping.note_min)
  return mapping.reverse ? mapping.start - stretch + offset : mapping.start + stretch - offset
}

export function pixelFor(mapping: Mapping, note: number) {
  if (note < mapping.note_min || note > mapping.note_max) return -1
  if (Object.hasOwn(mapping.note_map, String(note))) return mapping.note_map[note]
  return automaticPixel(mapping, note)
}

export function layoutMap(mapping: Mapping) {
  const pixels = Array.from({ length: mapping.count }, (): number[] => [])
  const missing: number[] = []
  for (const note of notes) {
    if (note < mapping.note_min || note > mapping.note_max) continue
    const pixel = pixelFor(mapping, note)
    if (pixels[pixel]) pixels[pixel].push(note)
    else missing.push(note)
  }

  const segmentStarts = new Map<number, number[]>()
  for (const [threshold, offset] of mapping.offsets) {
    const note = Math.max(mapping.note_min, threshold + 1)
    const pixel = pixelFor(mapping, note)
    if (!offset || !pixels[pixel]) continue
    const starts = segmentStarts.get(pixel) ?? []
    if (!starts.includes(note)) segmentStarts.set(pixel, [...starts, note])
  }

  return { pixels, missing, shared: pixels.filter(keys => keys.length > 1).flat(), segmentStarts }
}

export function effectiveOverrides(mapping: Mapping) {
  return Object.entries(mapping.note_map)
    .filter(([key, index]) => index !== automaticPixel(mapping, Number(key)))
    .map(([key, index]) => [Number(key), index] as const)
}

export function pruneAutomaticOverrides(mapping: Mapping) {
  const redundant = Object.keys(mapping.note_map).length - effectiveOverrides(mapping).length
  for (const [note, index] of Object.entries(mapping.note_map)) {
    if (index === automaticPixel(mapping, Number(note))) delete mapping.note_map[note]
  }
  return redundant
}

export function validPixel(mapping: Mapping, note: number) {
  const pixel = pixelFor(mapping, note)
  return pixel >= 0 && pixel < mapping.count
}

export function hasSameMapping(first: Mapping, second: Mapping) {
  return JSON.stringify(copyMapping(first)) === JSON.stringify(copyMapping(second))
}

export function mappingError(mapping: Mapping): string | undefined {
  const inRange = (value: number, low: number, high: number) => Number.isInteger(value) && value >= low && value <= high
  if (!inRange(mapping.count, 1, 512) || !inRange(mapping.density, 30, 300) || !inRange(mapping.start, 0, 511)) {
    return '请检查灯珠数量、每米灯珠数和起始灯珠。'
  }
  if (!inRange(mapping.note_min, firstNote, lastNote) || !inRange(mapping.note_max, mapping.note_min, lastNote)) {
    return '最低琴键必须小于或等于最高琴键。'
  }
  if (mapping.offsets.length > maxSegments || mapping.offsets.some(([threshold, offset]) =>
    !inRange(threshold, firstNote - 1, lastNote) || !inRange(offset, -512, 512))) {
    return '请检查分段修正的起始键和灯珠数。'
  }
  if (Object.values(mapping.note_map).some(index => !inRange(index, -1, mapping.count - 1))) {
    return '有逐键校准超出了灯带范围。请先恢复对应琴键的自动灯位。'
  }
}
