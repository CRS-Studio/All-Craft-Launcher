import type { ResourceItem, ResourceKind, ResourceSort } from '../composables/useAclClient'

export interface ResourceCategoryCache {
  items: ResourceItem[]
  total: number
  page: number
  nextOffset: number
  query: string
  sort: ResourceSort
  updatedAt: number
}

const CACHE_KEY = 'acl.resource.browser.cache.v2'
const CACHE_LIMIT = 24
const memoryCache: Partial<Record<ResourceKind, ResourceCategoryCache>> = {}
const sessionVisited = new Set<ResourceKind>()
let storageLoaded = false

function isResourceKind(value: unknown): value is ResourceKind {
  return value === 'mod' || value === 'shader' || value === 'resourcepack' || value === 'modpack'
}

function isResourceSort(value: unknown): value is ResourceSort {
  return value === 'relevance' || value === 'downloads' || value === 'follows' || value === 'updated' || value === 'newest'
}

function sanitize(value: unknown): ResourceCategoryCache | null {
  if (!value || typeof value !== 'object') return null
  const raw = value as Record<string, unknown>
  if (!Array.isArray(raw.items) || !isResourceSort(raw.sort)) return null
  const items = raw.items.filter((item): item is ResourceItem => Boolean(item) && typeof item === 'object' && typeof (item as ResourceItem).id === 'string').slice(0, CACHE_LIMIT)
  if (items.length === 0) return null
  return {
    items,
    total: typeof raw.total === 'number' ? raw.total : items.length,
    page: typeof raw.page === 'number' && raw.page >= 1 ? Math.floor(raw.page) : 1,
    nextOffset: typeof raw.nextOffset === 'number' ? raw.nextOffset : items.length,
    query: typeof raw.query === 'string' ? raw.query : '',
    sort: raw.sort,
    updatedAt: typeof raw.updatedAt === 'number' ? raw.updatedAt : Date.now(),
  }
}

function loadStorage(): void {
  if (storageLoaded || typeof window === 'undefined') return
  storageLoaded = true
  try {
    const raw = window.localStorage.getItem(CACHE_KEY)
    if (!raw) return
    const parsed = JSON.parse(raw) as Record<string, unknown>
    if (!parsed || typeof parsed !== 'object') return
    for (const kind of ['mod', 'shader', 'resourcepack', 'modpack'] as ResourceKind[]) {
      const entry = sanitize(parsed[kind])
      if (entry) memoryCache[kind] = entry
    }
  } catch {
    void 0
  }
}

function persist(): void {
  if (typeof window === 'undefined') return
  try {
    window.localStorage.setItem(CACHE_KEY, JSON.stringify(memoryCache))
  } catch {
    void 0
  }
}

export function readResourceCategoryCache(kind: ResourceKind): ResourceCategoryCache | null {
  loadStorage()
  const entry = memoryCache[kind]
  return entry ? { ...entry, items: entry.items.slice(0, CACHE_LIMIT) } : null
}

export function writeResourceCategoryCache(kind: ResourceKind, state: Omit<ResourceCategoryCache, 'updatedAt'>): void {
  loadStorage()
  memoryCache[kind] = {
    ...state,
    items: state.items.slice(0, CACHE_LIMIT),
    updatedAt: Date.now(),
  }
  persist()
}

export function hasResourceCategoryVisited(kind: ResourceKind): boolean {
  return sessionVisited.has(kind)
}

export function markResourceCategoryVisited(kind: ResourceKind): void {
  sessionVisited.add(kind)
}
