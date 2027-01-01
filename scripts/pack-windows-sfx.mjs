import { createHash } from 'node:crypto'
import { readFile, writeFile, stat } from 'node:fs/promises'
import { resolve } from 'node:path'

const [stubArg, launcherArg, dllArg, outputArg] = process.argv.slice(2)
if (!stubArg || !launcherArg || !dllArg || !outputArg) {
  console.error('Usage: node scripts/pack-windows-sfx.mjs <stub.exe> <launcher.exe> <WebView2Loader.dll> <output.exe>')
  process.exit(1)
}

const stubPath = resolve(stubArg)
const launcherPath = resolve(launcherArg)
const dllPath = resolve(dllArg)
const outputPath = resolve(outputArg)
const [stub, launcher, dll] = await Promise.all([readFile(stubPath), readFile(launcherPath), readFile(dllPath)])
for (const [name, path] of [['stub', stubPath], ['launcher', launcherPath], ['dll', dllPath]]) {
  const info = await stat(path)
  if (!info.isFile() || info.size === 0) {
    console.error(`Invalid ${name}: ${path}`)
    process.exit(1)
  }
}
const buildId = createHash('sha256').update(launcher).update(dll).update(stub).digest('hex').slice(0, 16)
const footer = Buffer.alloc(48)
footer.write('ACLSFX01', 0, 'ascii')
footer.writeUInt32LE(launcher.length, 8)
footer.writeUInt32LE(dll.length, 12)
footer.write(buildId, 16, 'ascii')
await writeFile(outputPath, Buffer.concat([stub, launcher, dll, footer]))
console.log(JSON.stringify({ output: outputPath, bytes: stub.length + launcher.length + dll.length + footer.length, buildId, stubBytes: stub.length, launcherBytes: launcher.length, dllBytes: dll.length }))
