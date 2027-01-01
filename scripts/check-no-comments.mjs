import fs from 'node:fs'
import path from 'node:path'
import { fileURLToPath } from 'node:url'

const scriptDir = path.dirname(fileURLToPath(import.meta.url))
const root = path.resolve(scriptDir, '..')
const ignoredDirs = new Set(['node_modules', 'target', 'build', 'dist', 'gen', 'artifacts'])
const codeExtensions = new Set(['.cpp', '.hpp', '.h', '.c', '.rs', '.ts', '.js', '.mjs', '.vue', '.css', '.html', '.ps1', '.sh', '.cmake'])
const cLike = new Set(['.cpp', '.hpp', '.h', '.c', '.rs', '.ts', '.js', '.mjs'])
const violations = []

function scanCode(file, text, language) {
  let i = 0
  let state = 'code'
  let line = 1
  const allowSlashComment = language !== 'css'
  while (i < text.length) {
    const ch = text[i]
    const next = text[i + 1]
    if (state === 'code') {
      if (ch === '\n') {
        line += 1
      } else if (allowSlashComment && ch === '/' && next === '/') {
        violations.push(`${path.relative(root, file)}:${line}: line comment`)
        state = 'line'
        i += 1
      } else if (ch === '/' && next === '*') {
        violations.push(`${path.relative(root, file)}:${line}: block comment`)
        state = 'block'
        i += 1
      } else if (ch === '"') {
        state = 'double'
      } else if (ch === "'") {
        state = 'single'
      } else if (ch === '`') {
        state = 'template'
      }
    } else if (state === 'line') {
      if (ch === '\n') {
        state = 'code'
        line += 1
      }
    } else if (state === 'block') {
      if (ch === '\n') {
        line += 1
      } else if (ch === '*' && next === '/') {
        state = 'code'
        i += 1
      }
    } else if (state === 'double' || state === 'single' || state === 'template') {
      if (ch === '\\') {
        i += 1
      } else if ((state === 'double' && ch === '"') || (state === 'single' && ch === "'") || (state === 'template' && ch === '`')) {
        state = 'code'
      } else if (ch === '\n') {
        line += 1
        if (state !== 'template') {
          state = 'code'
        }
      }
    }
    i += 1
  }
}

function scanLineHash(file, text, allowShebang) {
  const lines = text.split('\n')
  lines.forEach((value, index) => {
    if (allowShebang && index === 0 && value.startsWith('#!')) {
      return
    }
    let quote = ''
    for (let i = 0; i < value.length; i += 1) {
      const ch = value[i]
      if (quote) {
        if (ch === quote && value[i - 1] !== '`') {
          quote = ''
        }
      } else if (ch === '"' || ch === "'") {
        quote = ch
      } else if (ch === '#') {
        violations.push(`${path.relative(root, file)}:${index + 1}: hash comment`)
        break
      }
    }
  })
}

function walk(dir) {
  for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
    if (ignoredDirs.has(entry.name) || entry.name.endsWith('.lock')) {
      continue
    }
    const full = path.join(dir, entry.name)
    if (entry.isDirectory()) {
      walk(full)
      continue
    }
    const ext = path.extname(entry.name)
    const base = path.basename(entry.name)
    if (entry.name === 'pnpm-lock.yaml' || entry.name === 'Cargo.lock') {
      continue
    }
    if (!codeExtensions.has(ext) && base !== 'CMakeLists.txt') {
      continue
    }
    const text = fs.readFileSync(full, 'utf8')
    if (ext === '.vue') {
      if (text.includes('<!--')) {
        violations.push(`${path.relative(root, full)}: html comment`)
      }
      const script = text.match(/<script[^>]*>([\s\S]*?)<\/script>/)
      const style = text.match(/<style[^>]*>([\s\S]*?)<\/style>/)
      if (script) {
        scanCode(full, script[1], 'ts')
      }
      if (style) {
        scanCode(full, style[1], 'css')
      }
      continue
    }
    if (cLike.has(ext)) {
      scanCode(full, text, 'code')
    } else if (ext === '.css') {
      scanCode(full, text, 'css')
    } else if (ext === '.html') {
      if (text.includes('<!--')) {
        violations.push(`${path.relative(root, full)}: html comment`)
      }
    } else if (ext === '.sh') {
      scanLineHash(full, text, true)
    } else if (ext === '.ps1' || ext === '.cmake' || base === 'CMakeLists.txt') {
      scanLineHash(full, text, false)
    }
  }
}

walk(root)

if (violations.length > 0) {
  console.error(violations.join('\n'))
  process.exit(1)
}
console.log('no-comments check passed')