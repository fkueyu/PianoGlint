import assert from 'node:assert/strict'
import test from 'node:test'
import { copyLighting, defaultFollow, fromHex, lightingChanges, lightingError, standbyModes, toHex, type DeviceConfig, type Lighting } from '../src/lighting.ts'

const legacyColors = { color_a: [0, 128, 255], color_b: [255, 96, 0], color_wrong: [255, 0, 0] } as const

const makeLighting = (): Lighting => ({
  freeplay: false, brightness: 32, color_a: [...legacyColors.color_a],
  hand_left_color: [37, 174, 242], hand_right_color: [245, 166, 35],
  background: [255, 255, 255], background_level: 25, background_enabled: false, color_mode: 'single',
  palette_low: [0, 128, 255], palette_high: [255, 32, 128], velocity_curve: 0,
  rainbow_palette: 'spectrum', rainbow_scale: 100, rainbow_offset: 0,
  scale_key: 0, zone_limits: [59, 83], zone_colors: [[0, 128, 255], [0, 255, 128], [255, 96, 32]],
  light_mode: 'custom', velocity: false, fade_ms: 0, mode_ms: 1000, pulse_radius: 10, pulse_flicker: 0,
  adjacent: 0, adjacent_level: 25, standby_mode: 'disabled', standby_seconds: 300,
  standby_brightness: 100, follow: null,
})

test('previews only edited light settings and leaves legacy follow settings intact', () => {
  const applied = { ...makeLighting(), count: 179, note_map: { 60: 78 } }
  const draft = copyLighting(applied)
  draft.zone_colors[1][1] = 160
  draft.brightness = 50

  assert.equal(applied.zone_colors[1][1], 255)
  assert.deepEqual(lightingChanges(draft, applied), {
    brightness: 50, zone_colors: [[0, 128, 255], [0, 160, 128], [255, 96, 32]],
  })
})

test('derives independent follow values from a pre-follow configuration', () => {
  const value: DeviceConfig = {
    ...makeLighting(), light_mode: 'disabled', color_b: [...legacyColors.color_b], color_wrong: [...legacyColors.color_wrong],
    count: 176, start: 2, density: 144, note_min: 21, note_max: 108, reverse: false, pixel_order: 'GRB',
    offsets: [], note_map: {},
  }
  assert.deepEqual(defaultFollow(value), { inherit: false, brightness: 0, ...legacyColors })
  assert.deepEqual(fromHex('#0080ff'), legacyColors.color_a)
  assert.equal(toHex([...legacyColors.color_a]), '#0080FF')
})

test('keeps standby color out of free play and preserves it while inheriting', () => {
  const applied = makeLighting()
  const draft = copyLighting(applied)
  draft.standby_palette = { inherit: false, color: [255, 100, 0] }
  assert.deepEqual(lightingChanges(draft, applied), { standby_palette: draft.standby_palette })
  const inherited = copyLighting(draft)
  inherited.standby_palette!.inherit = true
  assert.deepEqual(inherited.standby_palette, { inherit: true, color: [255, 100, 0] })
  assert.equal(draft.standby_palette.inherit, false)
})

test('applies standby speed independently and accepts old settings', () => {
  const old = makeLighting()
  assert.equal(lightingError(old), undefined)
  const changed = { ...old, standby_speed: 75 }
  assert.deepEqual(lightingChanges(changed, old), { standby_speed: 75 })
  assert.equal(lightingError(changed), undefined)
  assert(lightingError({ ...old, standby_speed: 0 }))
})

test('applies standby brightness independently and rejects out-of-range values', () => {
  const old = makeLighting()
  const changed = { ...old, standby_brightness: 50 }
  assert.deepEqual(lightingChanges(changed, old), { standby_brightness: 50 })
  assert.equal(lightingError(changed), undefined)
  assert(lightingError({ ...old, standby_brightness: 4 }))
  assert(lightingError({ ...old, standby_brightness: 101 }))
  assert.equal(lightingError({ ...old, standby_brightness: undefined }), undefined)
})

test('offers low-brightness aurora and sends it with the chosen standby speed and color', () => {
  const applied = makeLighting()
  const draft = copyLighting(applied)
  const mode = standbyModes.find(option => option.value === 'aurora')
  assert(mode)
  draft.standby_mode = mode.value
  draft.standby_speed = 75
  draft.standby_palette = { inherit: false, color: [0, 255, 128] }
  assert.equal(lightingError(draft), undefined)
  assert.deepEqual(lightingChanges(draft, applied), {
    standby_mode: 'aurora', standby_speed: 75, standby_palette: { inherit: false, color: [0, 255, 128] },
  })
})

test('previews gradient points without changing endpoints or the applied palette', () => {
  const applied: Lighting = { ...makeLighting(), color_mode: 'gradient', gradient_stops: [[60, [0, 220, 160]]] }
  const draft = copyLighting(applied)
  draft.gradient_stops![0][1][1] = 100
  assert.equal(applied.gradient_stops![0][1][1], 220)
  assert.deepEqual(lightingChanges(draft, applied), { gradient_stops: [[60, [0, 100, 160]]] })
  assert.equal(lightingError(draft), undefined)
  assert(lightingError({ ...draft, gradient_stops: [[60, [0, 0, 0]], [60, [255, 255, 255]]] }))
})

test('previews edits to rainbow flow, neighbor color, and density colors', () => {
  const applied: Lighting = {
    ...makeLighting(),
    rainbow_flow: { enabled: false, speed: 100 },
    adjacent_palette: { inherit: false, color: [24, 48, 72] },
    note_density_palette: { low: [0, 128, 255], high: [255, 72, 32] },
  }
  const draft = copyLighting(applied)

  assert.deepEqual(lightingChanges(draft, applied), {})
  assert.deepEqual(draft.rainbow_flow, { enabled: false, speed: 100 })
  draft.rainbow_flow!.enabled = true
  draft.rainbow_flow!.speed = 125
  draft.adjacent_palette!.inherit = true
  draft.color_mode = 'note_density'
  draft.note_density_palette!.high[2] = 64

  assert.deepEqual(lightingChanges(draft, applied), {
    color_mode: 'note_density',
    rainbow_flow: { enabled: true, speed: 125 },
    adjacent_palette: { inherit: true, color: [24, 48, 72] },
    note_density_palette: { low: [0, 128, 255], high: [255, 72, 64] },
  })
})

test('previews rainbow palette, span, and offset with bounds', () => {
  const applied = makeLighting()
  const draft = copyLighting(applied)
  draft.color_mode = 'rainbow'
  draft.rainbow_palette = 'warm'
  draft.rainbow_scale = 150
  draft.rainbow_offset = 30
  assert.deepEqual(lightingChanges(draft, applied), {
    color_mode: 'rainbow', rainbow_palette: 'warm', rainbow_scale: 150, rainbow_offset: 30,
  })
  assert.equal(lightingError(draft), undefined)
  assert(lightingError({ ...draft, rainbow_scale: 24 }))
  assert(lightingError({ ...draft, rainbow_scale: 201 }))
  assert(lightingError({ ...draft, rainbow_offset: 360 }))
  assert(lightingError({ ...draft, rainbow_offset: -1 }))
})

test('previews hand marker colours and pulse flicker', () => {
  const applied = makeLighting()
  const draft = copyLighting(applied)
  draft.hand_left_color = [0, 255, 0]
  draft.hand_right_color = [255, 0, 255]
  draft.pulse_flicker = 40
  assert.deepEqual(lightingChanges(draft, applied), {
    hand_left_color: [0, 255, 0], hand_right_color: [255, 0, 255], pulse_flicker: 40,
  })
  assert.equal(lightingError(draft), undefined)
})

test('previews the velocity curve and bounds it to whole percentages from 0 to 100', () => {
  const applied = makeLighting()
  const draft = copyLighting(applied)
  draft.color_mode = 'velocity_rainbow'
  draft.velocity_curve = 60
  assert.deepEqual(lightingChanges(draft, applied), { color_mode: 'velocity_rainbow', velocity_curve: 60 })
  assert.equal(lightingError(draft), undefined)
  for (const curve of [-1, 101, 20.5]) assert(lightingError({ ...draft, velocity_curve: curve }))
})

test('accepts previous settings and bounds rainbow flow speed to whole percentages from 25 to 200', () => {
  const old = makeLighting()
  assert.deepEqual(lightingChanges(copyLighting(old), old), {})
  assert.equal(lightingError(old), undefined)
  for (const speed of [25, 200]) {
    assert.equal(lightingError({ ...old, rainbow_flow: { enabled: true, speed } }), undefined)
  }
  for (const speed of [24, 201, 50.5]) {
    assert(lightingError({ ...old, rainbow_flow: { enabled: true, speed } }))
  }
})
