import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import test from 'node:test'
import {
  automaticPixel, copyMapping, effectiveOverrides, hasSameMapping, layoutMap, mappingError, pixelFor,
  pruneAutomaticOverrides, type Mapping,
} from '../src/mapping.ts'

const mapping: Mapping = {
  count: 176, density: 144, start: 2, reverse: false,
  note_min: 21, note_max: 108, pixel_order: 'GRB', offsets: [[55, 1], [92, 2]], note_map: {},
}

test('preserves the device segment boundary, reverse origin, and independent positions', () => {
  assert.equal(pixelFor(mapping, 55), 70)
  assert.equal(pixelFor(mapping, 56), 71)
  assert.equal(pixelFor(mapping, 60), 79)
  assert.equal(pixelFor({ ...mapping, reverse: true, start: 174 }, 60), 97)
  assert.equal(pixelFor({ ...mapping, reverse: true, start: 174, note_map: { '60': 5 } }, 60), 5)
  assert.equal(pixelFor({ ...mapping, note_map: { '60': -1 } }, 60), -1)
})

test('keeps local edits separate and validates persisted mappings when the strip is shortened', () => {
  const copy = copyMapping(mapping)
  assert(hasSameMapping(mapping, copy))
  copy.offsets[0][1] = 4
  assert.equal(mapping.offsets[0][1], 1)
  assert(!hasSameMapping(mapping, copy))
  assert.equal(mappingError(mapping), undefined)
  assert(mappingError({ ...mapping, count: 20, note_map: { '60': 40 } }))
  assert(mappingError({ ...mapping, note_min: 80, note_max: 40 }))
})

test('distinguishes meaningful overrides from redundant automatic values', () => {
  const redundant: Mapping = {
    ...mapping,
    note_map: { '21': automaticPixel(mapping, 21), '60': automaticPixel(mapping, 60), '61': 15, '62': -1 },
  }
  assert.deepEqual(effectiveOverrides(redundant), [[61, 15], [62, -1]])
  assert.equal(pruneAutomaticOverrides(redundant), 2)
  assert.deepEqual(redundant.note_map, { '61': 15, '62': -1 })
})

test('describes shared, missing, and segment-start positions in physical strip order', () => {
  const layout = layoutMap({
    ...mapping, note_min: 59, note_max: 63, reverse: true,
    offsets: [[59, 1], [62, 1]], note_map: { 58: 10, 59: 20, 60: 20, 61: -1, 62: 178, 63: 2 },
  })
  assert.deepEqual(layout.pixels[20], [59, 60])
  assert.deepEqual(layout.pixels[2], [63])
  assert.deepEqual(layout.missing, [61, 62])
  assert.deepEqual(layout.shared, [59, 60])
  assert.deepEqual([...layout.segmentStarts], [[20, [60]], [2, [63]]])
  assert.deepEqual(layout.pixels[10], [])
})

test('shared pixel mapping cases match the device', () => {
  // Golden file also used by the firmware host test (PianoLights::position):
  // a change to the mapping on either side must update the fixture deliberately.
  const rows = readFileSync(new URL('../../../tests/firmware/fixtures/pixel-positions.txt', import.meta.url), 'utf8')
    .split('\n')
    .map(line => line.trim())
    .filter(line => line && !line.startsWith('#'))
  assert(rows.length >= 12, 'pixel position fixture must keep its rows')
  for (const row of rows) {
    const [count, start, density, reverse, offsetsText, note, expected] = row.split(/\s+/)
    const offsets = offsetsText === '-'
      ? []
      : offsetsText.split(',').map(pair => pair.split(':').map(Number) as [number, number])
    const mapping: Mapping = {
      count: Number(count), start: Number(start), density: Number(density), reverse: reverse === '1',
      note_min: 21, note_max: 108, pixel_order: 'GRB', offsets, note_map: {},
    }
    assert.equal(automaticPixel(mapping, Number(note)), Number(expected), `note ${note} of row "${row}"`)
  }
})

test('anchors the lowest key and stretches the top with density', () => {
  assert.equal(automaticPixel(mapping, 21), 2)
  assert.equal(automaticPixel({ ...mapping, density: 120 }, 21), 2)
  assert.equal(automaticPixel({ ...mapping, density: 120 }, 108), 144)
  assert.equal(automaticPixel(mapping, 108), 173)
  assert.equal(automaticPixel({ ...mapping, start: 0 }, 21), 0)
  assert.equal(automaticPixel({ ...mapping, note_min: 60 }, 60), 2)
  assert.equal(automaticPixel({ ...mapping, reverse: true, start: 174 }, 21), 174)
  assert.equal(automaticPixel({ ...mapping, reverse: true, start: 174 }, 108), 3)
})

test('keeps segment corrections relative to the lowest key', () => {
  const anchored: Mapping = { ...mapping, offsets: [[20, 3], [55, 1], [92, 2]] }
  for (const note of [21, 55, 56, 60, 108]) {
    assert.equal(automaticPixel(anchored, note), automaticPixel(mapping, note))
  }
  const shifted: Mapping = { ...mapping, offsets: [[55, 1], [60, 2], [92, 2]] }
  assert.equal(automaticPixel(shifted, 60), automaticPixel(mapping, 60))
  assert.equal(automaticPixel(shifted, 61), automaticPixel(mapping, 61) - 2)
})
