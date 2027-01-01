const TEXTURE_LIMIT = 160
const THUMB_LIMIT = 240

export const skinTextureCache = new Map<string, string>()
export const skinThumbCache = new Map<string, string>()

function remember(cache: Map<string, string>, key: string, value: string, limit: number): void {
  if (cache.has(key)) {
    cache.delete(key)
  }
  cache.set(key, value)
  while (cache.size > limit) {
    const oldest = cache.keys().next().value
    if (oldest === undefined) {
      break
    }
    cache.delete(oldest)
  }
}

export function rememberSkinTexture(url: string, value: string): void {
  remember(skinTextureCache, url, value, TEXTURE_LIMIT)
}

export function rememberSkinThumb(url: string, value: string): void {
  remember(skinThumbCache, url, value, THUMB_LIMIT)
}