<script setup lang="ts">
import { computed, onBeforeUnmount, onMounted, ref, shallowRef, watch } from 'vue'
import { useAclClient, type SkinInfo } from '../composables/useAclClient'
import { isDocumentVisible, onDocumentVisibility } from '../utils/visibility'

type FaceSide = 'front' | 'back' | 'right' | 'left' | 'top' | 'bottom'
type Vec3 = [number, number, number]

interface FaceDef {
  side: FaceSide
  sx: number
  sy: number
  u: number
  v: number
  outer?: boolean
}

interface PartDef {
  name: string
  w: number
  h: number
  d: number
  faces: FaceDef[]
}

interface TextureData {
  w: number
  h: number
  data: Uint8ClampedArray
}

interface Texel {
  u0: number
  u1: number
  v0: number
  v1: number
  r: number
  g: number
  b: number
  a: number
}

interface ProjectedPoint {
  x: number
  y: number
  z: number
}

interface RenderFace {
  corners: [ProjectedPoint, ProjectedPoint, ProjectedPoint, ProjectedPoint]
  light: number
  texels: Texel[]
  depth: number
  order: number
}

function cubeFaces(ox: number, oy: number, w: number, h: number, d: number, outer = false): FaceDef[] {
  return [
    { side: 'top', sx: ox + d, sy: oy, u: w, v: d, outer },
    { side: 'bottom', sx: ox + d + w, sy: oy, u: w, v: d, outer },
    { side: 'right', sx: ox, sy: oy + d, u: d, v: h, outer },
    { side: 'front', sx: ox + d, sy: oy + d, u: w, v: h, outer },
    { side: 'left', sx: ox + d + w, sy: oy + d, u: d, v: h, outer },
    { side: 'back', sx: ox + d + w + d, sy: oy + d, u: w, v: h, outer },
  ]
}

const props = withDefaults(
  defineProps<{
    skin: SkinInfo
    cape?: { id: string; name: string; url: string } | null
    compact?: boolean
    active?: boolean
  }>(),
  {
    cape: null,
    compact: false,
    active: true,
  },
)

const client = useAclClient()
const yaw = ref(-28)
const pitch = ref(-10)
const dragging = ref(false)
const textureReady = ref(false)
const reducedMotion = ref(false)
const canvas = ref<HTMLCanvasElement | null>(null)
const skinTexture = shallowRef<TextureData | null>(null)
const capeTexture = shallowRef<TextureData | null>(null)
let lastX = 0
let lastY = 0
let lastMoveAt = 0
let velocityYaw = 0
let velocityPitch = 0
let idleTime = 0
let frame = 0
let liveFrame = 0
let liveLast = 0
let liveRunning = false
let resizeObserver: ResizeObserver | null = null
let motionQuery: MediaQueryList | null = null
let motionListener: ((event: MediaQueryListEvent) => void) | null = null
let skinGeneration = 0
let capeGeneration = 0
let removeVisibilityListener: (() => void) | null = null
const pageVisible = ref(true)

const motionEnabled = computed(() => true)
const liveActive = computed(() => props.active && pageVisible.value)

const textureCache = new Map<string, TextureData | null>()
const pendingTextures = new Map<string, Promise<TextureData | null>>()
const faceTexelCache = new WeakMap<TextureData, Map<string, Texel[]>>()
const capeTexelCache = new WeakMap<TextureData, Texel[]>()

const slim = computed(() => props.skin.model === 'slim')
const armWidth = computed(() => (slim.value ? 3 : 4))

const parts = computed<PartDef[]>(() => {
  const width = armWidth.value
  return [
    {
      name: 'head',
      w: 8,
      h: 8,
      d: 8,
      faces: [...cubeFaces(0, 0, 8, 8, 8), ...cubeFaces(32, 0, 8, 8, 8, true)],
    },
    {
      name: 'body',
      w: 8,
      h: 12,
      d: 4,
      faces: [...cubeFaces(16, 16, 8, 12, 4), ...cubeFaces(16, 32, 8, 12, 4, true)],
    },
    {
      name: 'arm-right',
      w: width,
      h: 12,
      d: 4,
      faces: [...cubeFaces(40, 16, width, 12, 4), ...cubeFaces(40, 32, width, 12, 4, true)],
    },
    {
      name: 'arm-left',
      w: width,
      h: 12,
      d: 4,
      faces: [...cubeFaces(32, 48, width, 12, 4), ...cubeFaces(48, 48, width, 12, 4, true)],
    },
    {
      name: 'leg-right',
      w: 4,
      h: 12,
      d: 4,
      faces: [...cubeFaces(0, 16, 4, 12, 4), ...cubeFaces(0, 32, 4, 12, 4, true)],
    },
    {
      name: 'leg-left',
      w: 4,
      h: 12,
      d: 4,
      faces: [...cubeFaces(16, 48, 4, 12, 4), ...cubeFaces(0, 48, 4, 12, 4, true)],
    },
  ]
})

function readPixels(url: string): Promise<TextureData | null> {
  if (textureCache.has(url)) {
    return Promise.resolve(textureCache.get(url) ?? null)
  }
  const pending = pendingTextures.get(url)
  if (pending) {
    return pending
  }
  const task = (async (): Promise<TextureData | null> => {
    let source = url
    if (/^https?:/i.test(url)) {
      try {
        source = await client.loadRemoteSkinImage(url)
      } catch {
        source = url
      }
    }
    return await new Promise<TextureData | null>((resolve) => {
      const image = new Image()
      image.decoding = 'async'
      image.onload = () => {
        const width = image.naturalWidth
        const height = image.naturalHeight
        if (!width || !height) {
          textureCache.set(url, null)
          resolve(null)
          return
        }
        try {
          const surface = document.createElement('canvas')
          surface.width = width
          surface.height = height
          const context = surface.getContext('2d', { willReadFrequently: true })
          if (!context) {
            textureCache.set(url, null)
            resolve(null)
            return
          }
          context.imageSmoothingEnabled = false
          context.drawImage(image, 0, 0)
          const pixels = context.getImageData(0, 0, width, height)
          const result: TextureData = { w: width, h: height, data: pixels.data }
          if (textureCache.size >= 48) {
            const oldest = textureCache.keys().next().value
            if (oldest !== undefined) {
              textureCache.delete(oldest)
            }
          }
          textureCache.set(url, result)
          resolve(result)
        } catch {
          textureCache.delete(url)
          resolve(null)
        }
      }
      image.onerror = () => {
        textureCache.set(url, null)
        resolve(null)
      }
      image.src = source
    })
  })()
  pendingTextures.set(url, task)
  task.finally(() => {
    pendingTextures.delete(url)
  })
  return task
}

function getFaceTexels(texture: TextureData, face: FaceDef): Texel[] {
  let bucket = faceTexelCache.get(texture)
  if (!bucket) {
    bucket = new Map<string, Texel[]>()
    faceTexelCache.set(texture, bucket)
  }
  const key = `${face.sx}:${face.sy}:${face.u}:${face.v}`
  const cached = bucket.get(key)
  if (cached) {
    return cached
  }
  const scale = texture.w >= 128 ? 2 : 1
  const cols = Math.max(1, Math.round(face.u * scale))
  const rows = Math.max(1, Math.round(face.v * scale))
  const startX = face.sx * scale
  const startY = face.sy * scale
  const texels: Texel[] = []
  for (let row = 0; row < rows; row += 1) {
    const py = startY + row
    if (py < 0 || py >= texture.h) {
      continue
    }
    for (let col = 0; col < cols; col += 1) {
      const px = startX + col
      if (px < 0 || px >= texture.w) {
        continue
      }
      const offset = (py * texture.w + px) * 4
      const alpha = texture.data[offset + 3]
      if (alpha === 0) {
        continue
      }
      texels.push({
        u0: col / cols,
        u1: (col + 1) / cols,
        v0: row / rows,
        v1: (row + 1) / rows,
        r: texture.data[offset],
        g: texture.data[offset + 1],
        b: texture.data[offset + 2],
        a: alpha,
      })
    }
  }
  bucket.set(key, texels)
  return texels
}

function getCapeTexels(texture: TextureData): Texel[] {
  const cached = capeTexelCache.get(texture)
  if (cached) {
    return cached
  }
  const cols = 20
  const rows = 24
  const ratio = texture.w / texture.h
  let sampleX = 0
  let sampleY = 0
  let sampleW = texture.w
  let sampleH = texture.h
  if (texture.w >= 64 && texture.h >= 32 && Math.abs(ratio - 2) < 0.12) {
    const scale = texture.w / 64
    sampleX = 1 * scale
    sampleY = 1 * scale
    sampleW = 10 * scale
    sampleH = 16 * scale
  } else if (texture.w >= 22 && texture.h >= 17 && Math.abs(ratio - 22 / 17) < 0.12) {
    sampleX = 0
    sampleY = 0
    sampleW = texture.w * (10 / 22)
    sampleH = texture.h * (16 / 17)
  }
  const texels: Texel[] = []
  for (let row = 0; row < rows; row += 1) {
    const sy = Math.min(texture.h - 1, Math.floor(sampleY + ((row + 0.5) * sampleH) / rows))
    for (let col = 0; col < cols; col += 1) {
      const sx = Math.min(texture.w - 1, Math.floor(sampleX + ((col + 0.5) * sampleW) / cols))
      const offset = (sy * texture.w + sx) * 4
      const alpha = texture.data[offset + 3]
      if (alpha < 8) {
        continue
      }
      texels.push({
        u0: col / cols,
        u1: (col + 1) / cols,
        v0: row / rows,
        v1: (row + 1) / rows,
        r: texture.data[offset],
        g: texture.data[offset + 1],
        b: texture.data[offset + 2],
        a: alpha,
      })
    }
  }
  capeTexelCache.set(texture, texels)
  return texels
}

function partCenter(part: PartDef): Vec3 {
  if (part.name === 'head') {
    return [0, -12, 0]
  }
  if (part.name === 'body') {
    return [0, -2, 0]
  }
  if (part.name === 'arm-right') {
    return [-(4 + part.w / 2), -2, 0]
  }
  if (part.name === 'arm-left') {
    return [4 + part.w / 2, -2, 0]
  }
  if (part.name === 'leg-right') {
    return [-2, 10, 0]
  }
  return [2, 10, 0]
}

function faceFrame(
  side: FaceSide,
  part: PartDef,
  cx: number,
  cy: number,
  cz: number,
  hw: number,
  hh: number,
  hd: number,
): { normal: Vec3; right: Vec3; down: Vec3; center: Vec3; width: number; height: number; light: number } {
  if (side === 'top') {
    return { normal: [0, -1, 0], right: [1, 0, 0], down: [0, 0, 1], center: [cx, cy - hh, cz], width: part.w, height: part.d, light: 1.07 }
  }
  if (side === 'bottom') {
    return { normal: [0, 1, 0], right: [-1, 0, 0], down: [0, 0, 1], center: [cx, cy + hh, cz], width: part.w, height: part.d, light: 0.68 }
  }
  if (side === 'right') {
    return { normal: [-1, 0, 0], right: [0, 0, 1], down: [0, 1, 0], center: [cx - hw, cy, cz], width: part.d, height: part.h, light: 0.82 }
  }
  if (side === 'left') {
    return { normal: [1, 0, 0], right: [0, 0, -1], down: [0, 1, 0], center: [cx + hw, cy, cz], width: part.d, height: part.h, light: 0.82 }
  }
  if (side === 'front') {
    return { normal: [0, 0, 1], right: [1, 0, 0], down: [0, 1, 0], center: [cx, cy, cz + hd], width: part.w, height: part.h, light: 1 }
  }
  return { normal: [0, 0, -1], right: [-1, 0, 0], down: [0, 1, 0], center: [cx, cy, cz - hd], width: part.w, height: part.h, light: 0.88 }
}

function rotateAroundX(point: Vec3, pivot: Vec3, angle: number): Vec3 {
  const cos = Math.cos(angle)
  const sin = Math.sin(angle)
  const y = point[1] - pivot[1]
  const z = point[2] - pivot[2]
  return [point[0], pivot[1] + y * cos - z * sin, pivot[2] + y * sin + z * cos]
}

function rotateAroundY(point: Vec3, pivot: Vec3, angle: number): Vec3 {
  const cos = Math.cos(angle)
  const sin = Math.sin(angle)
  const x = point[0] - pivot[0]
  const z = point[2] - pivot[2]
  return [pivot[0] + x * cos + z * sin, point[1], pivot[2] - x * sin + z * cos]
}

function animatePartPoint(name: string, point: Vec3, time: number, width: number): Vec3 {
  if (name === 'head') {
    const nod = rotateAroundX(point, [0, -8, 0], Math.sin(time * 0.82) * 0.026)
    const turn = rotateAroundY(nod, [0, -8, 0], Math.sin(time * 0.52) * 0.105)
    return turn
  }
  if (name === 'arm-right') {
    const swing = rotateAroundX(point, [-(4 + width / 2), -8, 0], Math.sin(time * 1.32) * 0.075)
    return rotateAroundY(swing, [-(4 + width / 2), -8, 0], Math.sin(time * 0.52) * 0.02)
  }
  if (name === 'arm-left') {
    const swing = rotateAroundX(point, [4 + width / 2, -8, 0], Math.sin(time * 1.32 + Math.PI) * 0.075)
    return rotateAroundY(swing, [4 + width / 2, -8, 0], Math.sin(time * 0.52) * 0.02)
  }
  if (name === 'leg-right') {
    return rotateAroundX(point, [-2, 4, 0], Math.sin(time * 1.32 + Math.PI) * 0.012)
  }
  if (name === 'leg-left') {
    return rotateAroundX(point, [2, 4, 0], Math.sin(time * 1.32) * 0.012)
  }
  return point
}

function drawShadow(ctx: CanvasRenderingContext2D, x: number, y: number, radius: number): void {
  ctx.save()
  ctx.translate(x, y)
  ctx.scale(1, 0.26)
  const gradient = ctx.createRadialGradient(0, 0, 0, 0, 0, radius)
  gradient.addColorStop(0, 'rgba(32, 42, 35, 0.22)')
  gradient.addColorStop(0.55, 'rgba(32, 42, 35, 0.11)')
  gradient.addColorStop(1, 'rgba(32, 42, 35, 0)')
  ctx.fillStyle = gradient
  ctx.beginPath()
  ctx.arc(0, 0, radius, 0, Math.PI * 2)
  ctx.fill()
  ctx.restore()
}

function drawFace(ctx: CanvasRenderingContext2D, face: RenderFace): void {
  const [tl, tr, br, bl] = face.corners
  const sample = (u: number, v: number): ProjectedPoint => {
    const topX = tl.x + (tr.x - tl.x) * u
    const topY = tl.y + (tr.y - tl.y) * u
    const bottomX = bl.x + (br.x - bl.x) * u
    const bottomY = bl.y + (br.y - bl.y) * u
    return { x: topX + (bottomX - topX) * v, y: topY + (bottomY - topY) * v, z: 0 }
  }
  for (const texel of face.texels) {
    const p0 = sample(texel.u0, texel.v0)
    const p1 = sample(texel.u1, texel.v0)
    const p2 = sample(texel.u1, texel.v1)
    const p3 = sample(texel.u0, texel.v1)
    const centerX = (p0.x + p1.x + p2.x + p3.x) / 4
    const centerY = (p0.y + p1.y + p2.y + p3.y) / 4
    const expand = 1.035
    const r = Math.min(255, Math.round(texel.r * face.light))
    const g = Math.min(255, Math.round(texel.g * face.light))
    const b = Math.min(255, Math.round(texel.b * face.light))
    ctx.fillStyle = texel.a === 255 ? `rgb(${r},${g},${b})` : `rgba(${r},${g},${b},${(texel.a / 255).toFixed(3)})`
    ctx.beginPath()
    ctx.moveTo(centerX + (p0.x - centerX) * expand, centerY + (p0.y - centerY) * expand)
    ctx.lineTo(centerX + (p1.x - centerX) * expand, centerY + (p1.y - centerY) * expand)
    ctx.lineTo(centerX + (p2.x - centerX) * expand, centerY + (p2.y - centerY) * expand)
    ctx.lineTo(centerX + (p3.x - centerX) * expand, centerY + (p3.y - centerY) * expand)
    ctx.closePath()
    ctx.fill()
  }
}

function draw(): void {
  const element = canvas.value
  if (!element) {
    return
  }
  const bounds = element.getBoundingClientRect()
  const width = Math.round(bounds.width)
  const height = Math.round(bounds.height)
  if (width < 4 || height < 4) {
    return
  }
  const ratio = Math.min(window.devicePixelRatio || 1, 2)
  const pixelWidth = Math.round(width * ratio)
  const pixelHeight = Math.round(height * ratio)
  if (element.width !== pixelWidth || element.height !== pixelHeight) {
    element.width = pixelWidth
    element.height = pixelHeight
  }
  const ctx = element.getContext('2d')
  if (!ctx) {
    return
  }
  ctx.setTransform(ratio, 0, 0, ratio, 0, 0)
  ctx.clearRect(0, 0, width, height)
  ctx.imageSmoothingEnabled = false

  const animated = motionEnabled.value && textureReady.value
  const time = idleTime
  const bob = animated ? Math.sin(time * 1.55) * 0.32 : 0
  const breath = animated ? 1 + Math.sin(time * 1.55 + 0.6) * 0.006 : 1
  const scale = Math.min((height * 0.67) / 34, (width * 0.82) / 19) * breath
  const originX = width / 2
  const baseOriginY = height * 0.485
  const originY = baseOriginY - bob * scale
  const yawRad = ((yaw.value + (animated ? Math.sin(time * 0.46) * 5.5 : 0)) * Math.PI) / 180
  const pitchRad = ((pitch.value + (animated ? Math.sin(time * 0.72) * 1.4 : 0)) * Math.PI) / 180
  const roll = animated ? Math.sin(time * 0.44) * 0.012 : 0
  const cosYaw = Math.cos(yawRad)
  const sinYaw = Math.sin(yawRad)
  const cosPitch = Math.cos(pitchRad)
  const sinPitch = Math.sin(pitchRad)
  const cosRoll = Math.cos(roll)
  const sinRoll = Math.sin(roll)
  const cameraDistance = 72

  const rotate = (x: number, y: number, z: number): Vec3 => {
    const rx = x * cosYaw + z * sinYaw
    const rz = -x * sinYaw + z * cosYaw
    const rolledX = rx * cosRoll - y * sinRoll
    const rolledY = rx * sinRoll + y * cosRoll
    return [rolledX, rolledY * cosPitch - rz * sinPitch, rolledY * sinPitch + rz * cosPitch]
  }
  const project = (point: Vec3): ProjectedPoint => {
    const factor = cameraDistance / (cameraDistance - point[2])
    return {
      x: originX + point[0] * scale * factor,
      y: originY + point[1] * scale * factor,
      z: point[2],
    }
  }

  drawShadow(ctx, originX, baseOriginY + 17.2 * scale, 8.4 * scale * (1 - bob * 0.008))

  const texture = skinTexture.value
  if (!texture) {
    return
  }
  const faces: RenderFace[] = []
  const capeFaces: RenderFace[] = []
  let order = 0

  for (const part of parts.value) {
    const [cx, cy, cz] = partCenter(part)
    for (const face of part.faces) {
      const pad = face.outer ? 0.42 : 0
      const hw = part.w / 2 + pad
      const hh = part.h / 2 + pad
      const hd = part.d / 2 + pad
      const frame = faceFrame(face.side, part, cx, cy, cz, hw, hh, hd)
      const normal = rotate(frame.normal[0], frame.normal[1], frame.normal[2])
      if (normal[2] <= 0.015) {
        continue
      }
      const texels = getFaceTexels(texture, face)
      if (texels.length === 0) {
        continue
      }
      const corner = (u: number, v: number): ProjectedPoint => {
        const offsetX = (u - 0.5) * frame.width
        const offsetY = (v - 0.5) * frame.height
        const worldX = frame.center[0] + frame.right[0] * offsetX + frame.down[0] * offsetY
        const worldY = frame.center[1] + frame.right[1] * offsetX + frame.down[1] * offsetY
        const worldZ = frame.center[2] + frame.right[2] * offsetX + frame.down[2] * offsetY
        if (animated) {
          const moved = animatePartPoint(part.name, [worldX, worldY, worldZ], time, armWidth.value)
          return project(rotate(moved[0], moved[1], moved[2]))
        }
        return project(rotate(worldX, worldY, worldZ))
      }
      const corners: [ProjectedPoint, ProjectedPoint, ProjectedPoint, ProjectedPoint] = [
        corner(0, 0),
        corner(1, 0),
        corner(1, 1),
        corner(0, 1),
      ]
      faces.push({
        corners,
        light: frame.light,
        texels,
        depth: (corners[0].z + corners[1].z + corners[2].z + corners[3].z) / 4,
        order,
      })
      order += 1
    }
  }

  const cape = props.cape
  const capePixels = capeTexture.value
  if (cape && capePixels) {
    const normal = rotate(0, 0, -1)
    if (normal[2] > 0.015) {
      const texels = getCapeTexels(capePixels)
      if (texels.length > 0) {
        const capePoint = (u: number, v: number): ProjectedPoint => {
          const offsetX = (u - 0.5) * 10
          const offsetY = (v - 0.5) * 16
          const wave = animated ? (Math.sin(time * 2.35 + v * 2.8 + u * 0.8) * 0.5 + 0.5) * 0.7 * v : 0
          const sway = animated ? Math.sin(time * 1.65 + u * 1.4) * 0.14 * v : 0
          return project(rotate(-offsetX + sway, 2 + offsetY, -4.25 - wave))
        }
        const strips = 8
        for (let strip = 0; strip < strips; strip += 1) {
          const v0 = strip / strips
          const v1 = (strip + 1) / strips
          const rowTexels: Texel[] = []
          for (const texel of texels) {
            if (texel.v0 < v0 - 1e-6 || texel.v1 > v1 + 1e-6) {
              continue
            }
            rowTexels.push({
              ...texel,
              v0: (texel.v0 - v0) / (v1 - v0),
              v1: (texel.v1 - v0) / (v1 - v0),
            })
          }
          if (rowTexels.length === 0) {
            continue
          }
          const corners: [ProjectedPoint, ProjectedPoint, ProjectedPoint, ProjectedPoint] = [
            capePoint(0, v0),
            capePoint(1, v0),
            capePoint(1, v1),
            capePoint(0, v1),
          ]
          capeFaces.push({
            corners,
            light: 0.88 - strip * 0.006,
            texels: rowTexels,
            depth: (corners[0].z + corners[1].z + corners[2].z + corners[3].z) / 4,
            order,
          })
          order += 1
        }
      }
    }
  }

  faces.sort((a, b) => a.depth - b.depth || a.order - b.order)
  for (const face of faces) {
    drawFace(ctx, face)
  }
  for (const face of capeFaces) {
    drawFace(ctx, face)
  }
}

function scheduleDraw(): void {
  if (frame || liveRunning) {
    return
  }
  frame = requestAnimationFrame(() => {
    frame = 0
    draw()
  })
}

function stopLive(): void {
  liveRunning = false
  if (liveFrame) {
    cancelAnimationFrame(liveFrame)
    liveFrame = 0
  }
}

function tickLive(now: number): void {
  if (!liveRunning) {
    return
  }
  const delta = Math.min(0.05, Math.max(0.001, (now - liveLast) / 1000))
  liveLast = now
  idleTime += delta
  if (!dragging.value) {
    const decay = Math.exp(-delta * 3.6)
    if (Math.abs(velocityYaw) > 0.6 || Math.abs(velocityPitch) > 0.6) {
      yaw.value = normalizeAngle(yaw.value + velocityYaw * delta)
      pitch.value = Math.max(-75, Math.min(75, pitch.value + velocityPitch * delta))
    }
    velocityYaw *= decay
    velocityPitch *= decay
    if (Math.abs(velocityYaw) < 0.6) {
      velocityYaw = 0
    }
    if (Math.abs(velocityPitch) < 0.6) {
      velocityPitch = 0
    }
  }
  draw()
  liveFrame = requestAnimationFrame(tickLive)
}

function startLive(): void {
  if (liveRunning || !motionEnabled.value || !textureReady.value) {
    return
  }
  liveRunning = true
  liveLast = performance.now()
  liveFrame = requestAnimationFrame(tickLive)
}

function normalizeAngle(value: number): number {
  return ((value + 180) % 360 + 360) % 360 - 180
}

function onPointerDown(event: PointerEvent): void {
  if (event.button !== 0) {
    return
  }
  velocityYaw = 0
  velocityPitch = 0
  dragging.value = true
  lastX = event.clientX
  lastY = event.clientY
  lastMoveAt = performance.now()
  try {
    ;(event.currentTarget as HTMLElement).setPointerCapture(event.pointerId)
  } catch {
    dragging.value = false
  }
}

function onPointerMove(event: PointerEvent): void {
  if (!dragging.value) {
    return
  }
  const now = performance.now()
  const elapsed = Math.max(0.001, (now - lastMoveAt) / 1000)
  const dx = event.clientX - lastX
  const dy = event.clientY - lastY
  lastX = event.clientX
  lastY = event.clientY
  lastMoveAt = now
  const deltaYaw = dx * 0.55
  const deltaPitch = -dy * 0.35
  yaw.value = normalizeAngle(yaw.value + deltaYaw)
  pitch.value = Math.max(-75, Math.min(75, pitch.value + deltaPitch))
  velocityYaw = Math.max(-720, Math.min(720, deltaYaw / elapsed))
  velocityPitch = Math.max(-720, Math.min(720, deltaPitch / elapsed))
}

function onPointerUp(event: PointerEvent): void {
  dragging.value = false
  if (!motionEnabled.value) {
    velocityYaw = 0
    velocityPitch = 0
  }
  const target = event.currentTarget as HTMLElement
  try {
    if (target.hasPointerCapture(event.pointerId)) {
      target.releasePointerCapture(event.pointerId)
    }
  } catch {
    return
  }
}

function setView(view: 'front' | 'back'): void {
  velocityYaw = 0
  velocityPitch = 0
  idleTime = 0
  pitch.value = -10
  yaw.value = view === 'back' ? 152 : -28
  scheduleDraw()
}

function reset(): void {
  setView('front')
}

defineExpose({ setView, reset })

watch([yaw, pitch], scheduleDraw)
watch(() => props.skin.model, scheduleDraw)
watch(
  [motionEnabled, textureReady, liveActive],
  ([enabled, ready, active]) => {
    if (enabled && ready && active) {
      startLive()
      return
    }
    velocityYaw = 0
    velocityPitch = 0
    stopLive()
    scheduleDraw()
  },
)
watch(
  () => props.skin.texture,
  async (url) => {
    const generation = ++skinGeneration
    textureReady.value = false
    skinTexture.value = null
    scheduleDraw()
    const result = await readPixels(url)
    if (generation !== skinGeneration) {
      return
    }
    skinTexture.value = result
    textureReady.value = result !== null
    scheduleDraw()
  },
  { immediate: true },
)
watch(
  () => props.cape?.url ?? '',
  async (url) => {
    const generation = ++capeGeneration
    capeTexture.value = null
    if (!url) {
      scheduleDraw()
      return
    }
    const result = await readPixels(url)
    if (generation !== capeGeneration) {
      return
    }
    capeTexture.value = result
    scheduleDraw()
  },
  { immediate: true },
)

onMounted(() => {
  if (typeof window !== 'undefined' && typeof window.matchMedia === 'function') {
    motionQuery = window.matchMedia('(prefers-reduced-motion: reduce)')
    reducedMotion.value = motionQuery.matches
    motionListener = (event: MediaQueryListEvent) => {
      reducedMotion.value = event.matches
    }
    motionQuery.addEventListener('change', motionListener)
  }
  if (typeof ResizeObserver !== 'undefined' && canvas.value) {
    resizeObserver = new ResizeObserver(scheduleDraw)
    resizeObserver.observe(canvas.value)
  }
  pageVisible.value = isDocumentVisible()
  removeVisibilityListener = onDocumentVisibility((visible) => {
    pageVisible.value = visible
  })
  scheduleDraw()
  startLive()
})

onBeforeUnmount(() => {
  skinGeneration += 1
  capeGeneration += 1
  velocityYaw = 0
  velocityPitch = 0
  stopLive()
  if (frame) {
    cancelAnimationFrame(frame)
    frame = 0
  }
  if (motionQuery && motionListener) {
    motionQuery.removeEventListener('change', motionListener)
  }
  motionQuery = null
  motionListener = null
  removeVisibilityListener?.()
  removeVisibilityListener = null
  resizeObserver?.disconnect()
  resizeObserver = null
  dragging.value = false
})
</script>

<template>
  <div
    class="skin-preview"
    :class="{ 'is-dragging': dragging, 'is-compact': compact, 'is-ready': textureReady }"
    :style="{ '--skin-texture': `url('${skin.texture}')` }"
    :data-yaw="yaw.toFixed(1)"
    :data-pitch="pitch.toFixed(1)"
    :data-cape-id="cape?.id || null"
    :data-cape-texture="cape?.url || null"
    role="img"
    :aria-label="`${skin.name}${cape ? ` 与 ${cape.name} 披风` : ''} 预览`"
    @pointerdown="onPointerDown"
    @pointermove="onPointerMove"
    @pointerup="onPointerUp"
    @pointercancel="onPointerUp"
    @dblclick="reset"
    @dragstart.prevent
  >
    <div class="skin-preview__halo" aria-hidden="true" />
    <canvas ref="canvas" class="skin-preview__canvas" aria-hidden="true" />
  </div>
</template>

<style scoped>
.skin-preview {
  position: relative;
  display: grid;
  place-items: center;
  width: 100%;
  height: 100%;
  min-height: 220px;
  overflow: hidden;
  cursor: grab;
  touch-action: none;
  user-select: none;
}

.skin-preview.is-dragging {
  cursor: grabbing;
}

.skin-preview__halo {
  position: absolute;
  z-index: 0;
  width: 72%;
  aspect-ratio: 1;
  border-radius: 50%;
  background:
    radial-gradient(circle at 50% 44%, color-mix(in srgb, var(--accent) 13%, transparent) 0, transparent 61%),
    radial-gradient(circle at 50% 58%, color-mix(in srgb, var(--accent-soft) 86%, var(--surface)) 0, transparent 68%);
  pointer-events: none;
}

.skin-preview__canvas {
  position: absolute;
  inset: 0;
  z-index: 1;
  display: block;
  width: 100%;
  height: 100%;
  opacity: 0;
  pointer-events: none;
  transition: opacity 120ms ease;
}

.skin-preview.is-ready .skin-preview__canvas {
  opacity: 1;
}

.skin-preview.is-compact {
  min-height: 170px;
}
</style>