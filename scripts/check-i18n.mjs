import { readFileSync } from 'node:fs'
import { resolve, dirname } from 'node:path'
import { fileURLToPath } from 'node:url'

const root = resolve(dirname(fileURLToPath(import.meta.url)), '..')
const dir = resolve(root, 'shared/ui/src/i18n')
const en = JSON.parse(readFileSync(resolve(dir, 'en.json'), 'utf8'))
const tw = JSON.parse(readFileSync(resolve(dir, 'tw.json'), 'utf8'))

const intentionallyEmpty = new Set(['版', '个', '的', '之间', '款', '页'])
const errors = []

for (const [name, map] of [['en', en], ['tw', tw]]) {
  for (const [key, value] of Object.entries(map)) {
    if (typeof value !== 'string') errors.push(`${name}: ${key} is not a string`)
    else if (!value.trim() && !(name === 'en' && intentionallyEmpty.has(key))) {
      errors.push(`${name}: ${key} has an empty translation`)
    }
  }
}
for (const key of Object.keys(en)) {
  if (!(key in tw)) errors.push(`tw: missing key ${JSON.stringify(key)}`)
}
for (const key of ['最少支持 2 人', '最多支持 8 人', '请选择 2 到 8 之间的玩家数']) {
  if (!(key in en) || !(key in tw)) errors.push(`player-count translation missing: ${key}`)
}
if (errors.length) {
  console.error(errors.join('\n'))
  process.exit(1)
}
console.log(`i18n OK: en=${Object.keys(en).length}, tw=${Object.keys(tw).length}`)
