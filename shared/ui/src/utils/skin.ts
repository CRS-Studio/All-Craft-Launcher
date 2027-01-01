import type { SkinInfo } from '../composables/useAclClient'

export function loadSkinImage(src: string): Promise<HTMLImageElement> {
  return new Promise((resolve, reject) => {
    const image = new Image()
    image.crossOrigin = 'anonymous'
    image.onload = () => resolve(image)
    image.onerror = () => reject(new Error('无法读取这张 PNG 图片'))
    image.src = src
  })
}

export function readFileAsDataUrl(file: File): Promise<string> {
  return new Promise((resolve, reject) => {
    const reader = new FileReader()
    reader.onload = () => resolve(String(reader.result ?? ''))
    reader.onerror = () => reject(new Error('读取文件失败'))
    reader.readAsDataURL(file)
  })
}

function mirrorRect(
  context: CanvasRenderingContext2D,
  source: HTMLCanvasElement | HTMLImageElement,
  sx: number,
  sy: number,
  sw: number,
  sh: number,
  dx: number,
  dy: number,
  flipX = false,
  flipY = false,
) {
  context.save()
  context.translate(dx + (flipX ? sw : 0), dy + (flipY ? sh : 0))
  context.scale(flipX ? -1 : 1, flipY ? -1 : 1)
  context.drawImage(source, sx, sy, sw, sh, 0, 0, sw, sh)
  context.restore()
}

function expandLegacySkin(context: CanvasRenderingContext2D, source: CanvasImageSource) {
  context.drawImage(source, 0, 0, 64, 32, 0, 0, 64, 32)
  const sidePairs: Array<[number, number, number, number, number, number, number, number, boolean]> = [
    [4, 16, 4, 4, 20, 48, 4, 4, false],
    [8, 16, 4, 4, 24, 48, 4, 4, true],
    [0, 20, 4, 12, 16, 52, 4, 12, true],
    [4, 20, 4, 12, 20, 52, 4, 12, false],
    [8, 20, 4, 12, 24, 52, 4, 12, false],
    [12, 20, 4, 12, 28, 52, 4, 12, true],
    [44, 16, 4, 4, 36, 48, 4, 4, false],
    [48, 16, 4, 4, 40, 48, 4, 4, true],
    [40, 20, 4, 12, 32, 52, 4, 12, true],
    [44, 20, 4, 12, 36, 52, 4, 12, false],
    [48, 20, 4, 12, 40, 52, 4, 12, false],
    [52, 20, 4, 12, 44, 52, 4, 12, true],
  ]
  for (const [sx, sy, sw, sh, dx, dy, dw, dh, flip] of sidePairs) {
    context.save()
    context.imageSmoothingEnabled = false
    context.translate(dx + (flip ? dw : 0), dy)
    context.scale(flip ? -1 : 1, 1)
    context.drawImage(source, sx, sy, sw, sh, 0, 0, dw, dh)
    context.restore()
  }
}

export function isSupportedSkinSize(width: number, height: number): boolean {
  const square = width === height && width >= 64 && width % 64 === 0
  const legacy = height * 2 === width && width >= 64 && width % 64 === 0
  return (square || legacy) && width <= 512
}

export function normalizeSkinImage(image: HTMLImageElement): string {
  const width = image.naturalWidth
  const height = image.naturalHeight
  if (!isSupportedSkinSize(width, height)) {
    throw new Error('皮肤尺寸需要是 64x64、64x32，或同布局的高清 PNG')
  }
  const canvas = document.createElement('canvas')
  canvas.width = 64
  canvas.height = 64
  const context = canvas.getContext('2d')
  if (!context) {
    throw new Error('浏览器无法处理这张皮肤')
  }
  context.imageSmoothingEnabled = false
  if (width === height) {
    context.drawImage(image, 0, 0, 64, 64)
  } else if (width === 64) {
    expandLegacySkin(context, image)
  } else {
    const scaled = document.createElement('canvas')
    scaled.width = 64
    scaled.height = 32
    const scaledContext = scaled.getContext('2d')
    if (!scaledContext) {
      throw new Error('浏览器无法处理这张皮肤')
    }
    scaledContext.imageSmoothingEnabled = false
    scaledContext.drawImage(image, 0, 0, 64, 32)
    expandLegacySkin(context, scaled)
  }
  return canvas.toDataURL('image/png')
}

export function cropSkinFace(texture: string): Promise<string> {
  return loadSkinImage(texture).then((image) => {
    const canvas = document.createElement('canvas')
    canvas.width = 64
    canvas.height = 64
    const context = canvas.getContext('2d')
    if (!context) {
      return texture
    }
    context.imageSmoothingEnabled = false
    if (image.naturalHeight >= 16) {
      context.drawImage(image, 8, 8, 8, 8, 0, 0, 64, 64)
    } else {
      context.drawImage(image, 0, 0, 64, 64)
    }
    return canvas.toDataURL('image/png')
  })
}

export async function fetchRemoteSkinTexture(url: string): Promise<string> {
  const controller = new AbortController()
  const timeout = window.setTimeout(() => controller.abort(), 8000)
  let response: Response
  try {
    response = await fetch(url, { headers: { Accept: 'image/png' }, signal: controller.signal })
  } catch (cause) {
    if (cause instanceof DOMException && cause.name === 'AbortError') {
      throw new Error('当前无网络')
    }
    throw cause
  } finally {
    window.clearTimeout(timeout)
  }
  if (!response.ok) {
    throw new Error(`皮肤贴图下载失败 ${response.status}`)
  }
  const blob = await response.blob()
  const objectUrl = URL.createObjectURL(blob)
  try {
    const image = await loadSkinImage(objectUrl)
    if (!isSupportedSkinSize(image.naturalWidth, image.naturalHeight)) {
      throw new Error('皮肤站贴图尺寸不受支持')
    }
    return normalizeSkinImage(image)
  } finally {
    URL.revokeObjectURL(objectUrl)
  }
}

export async function loadSkinTextureDataUrl(source: string): Promise<string> {
  if (source.startsWith('data:image/png;base64,')) {
    return source
  }
  const response = await fetch(source)
  if (!response.ok) {
    throw new Error(`皮肤贴图读取失败 ${response.status}`)
  }
  const blob = await response.blob()
  const dataUrl = await new Promise<string>((resolve, reject) => {
    const reader = new FileReader()
    reader.onload = () => resolve(String(reader.result ?? ''))
    reader.onerror = () => reject(new Error('皮肤贴图读取失败'))
    reader.readAsDataURL(blob)
  })
  const image = await loadSkinImage(dataUrl)
  return normalizeSkinImage(image)
}

export function normalizeCapeImage(image: HTMLImageElement): string {
  const width = image.naturalWidth
  const height = image.naturalHeight
  if (width < 64 || height < 32 || width !== height * 2 || width % 64 !== 0 || width > 2048) {
    throw new Error('披风尺寸需要是 2:1 的 PNG（64x32 至 2048x1024）')
  }
  if (image.src.startsWith('data:image/png;base64,')) {
    return image.src
  }
  const canvas = document.createElement('canvas')
  canvas.width = width
  canvas.height = height
  const context = canvas.getContext('2d')
  if (!context) {
    throw new Error('浏览器无法处理这张披风')
  }
  context.imageSmoothingEnabled = false
  context.drawImage(image, 0, 0, width, height)
  return canvas.toDataURL('image/png')
}

export async function normalizeCapeDataUrl(dataUrl: string): Promise<string> {
  const image = await loadSkinImage(dataUrl)
  return normalizeCapeImage(image)
}

export async function normalizeCapeFile(file: File): Promise<string> {
  if (!file.type.startsWith('image/png') && !file.name.toLowerCase().endsWith('.png')) {
    throw new Error('仅支持 PNG 披风图片')
  }
  if (file.size > 16 * 1024 * 1024) {
    throw new Error('披风 PNG 不能超过 16 MB')
  }
  const dataUrl = await readFileAsDataUrl(file)
  const image = await loadSkinImage(dataUrl)
  return normalizeCapeImage(image)
}


export async function skinFaceDataUrl(skin: SkinInfo, size = 256): Promise<string> {
  const canvas = document.createElement('canvas')
  canvas.width = size
  canvas.height = size
  const context = canvas.getContext('2d')
  if (!context) {
    throw new Error('浏览器无法处理头像')
  }
  context.imageSmoothingEnabled = false
  if (skin.face && skin.face !== skin.texture && !skin.face.startsWith('data:')) {
    const face = await loadSkinImage(skin.face)
    context.drawImage(face, 0, 0, size, size)
  } else {
    const texture = await loadSkinImage(skin.texture)
    context.drawImage(texture, 8, 8, 8, 8, 0, 0, size, size)
  }
  return canvas.toDataURL('image/png')
}
