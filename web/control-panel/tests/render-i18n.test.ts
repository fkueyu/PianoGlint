import assert from 'node:assert/strict'
import test from 'node:test'
import { language, setLanguage, t } from '../src/i18n.ts'

test('render-time i18n uses the shared catalog', () => {
  setLanguage('en')
  assert.equal(t('灯光设置'), 'Lighting')
  assert.equal(t('当前第 80 颗灯珠'), 'Current LED 80')
  assert.equal(t('起始灯珠'), 'First LED')
  assert.equal(t('请检查灯珠数量、每米灯珠数和起始灯珠。'), 'Check the LED count, LEDs per meter, and first LED.')
  assert.equal(t(176), '176')
  setLanguage('zh')
  assert.equal(t('灯光设置'), '灯光设置')
  assert.equal(language.value, 'zh')
})
