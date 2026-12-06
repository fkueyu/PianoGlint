import assert from 'node:assert/strict'
import test from 'node:test'
import { translateString } from '../../shared/ui-language.js'

test('translates static UI strings', () => {
  assert.equal(translateString('灯光设置'), 'Lighting')
  assert.equal(translateString('设备正忙，请重试'), 'Device is busy. Try again.')
  assert.equal(translateString('未知中文内容'), '未知中文内容')
})

test('translates dynamic status patterns', () => {
  assert.equal(translateString('当前第 80 颗灯珠'), 'Current LED 80')
  assert.equal(translateString('176 颗灯珠 · 69%'), '176 LEDs · 69%')
  assert.equal(translateString('3 首曲目 · 可用空间 700 KiB'), '3 songs · 700 KiB free')
})
