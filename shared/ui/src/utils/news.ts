import { fetchRemoteText } from '../composables/useAclClient'

export type NewsCategory = 'news' | 'java' | 'bedrock' | 'flash'
export type NewsSource = 'mojang' | 'gamersky' | '3dmgame'

export interface NewsItem {
  id: string
  title: string
  summary: string
  category: NewsCategory
  categoryLabel: string
  source: NewsSource
  sourceLabel: string
  date: string
  image: string
  url: string
}

export type NewsTimeRange = '3m' | '1m' | '15d' | '7d'

export interface NewsLoadResult {
  items: NewsItem[]
  partial: boolean
  failed?: boolean
}

export const NEWS_TIME_RANGE_OPTIONS: Array<{ value: NewsTimeRange; label: string }> = [
  { value: '3m', label: '近3月' },
  { value: '1m', label: '近1月' },
  { value: '15d', label: '近15天' },
  { value: '7d', label: '一周内' },
]

export function newsRangeCutoff(range: NewsTimeRange, now = Date.now()): number {
  const date = new Date(now)
  if (range === '3m') {
    date.setMonth(date.getMonth() - 3)
    return date.getTime()
  }
  if (range === '1m') {
    date.setMonth(date.getMonth() - 1)
    return date.getTime()
  }
  const days = range === '15d' ? 15 : 7
  return now - days * 24 * 60 * 60 * 1000
}

export function filterNewsByRange(items: NewsItem[], range: NewsTimeRange, now = Date.now()): NewsItem[] {
  const cutoff = newsRangeCutoff(range, now)
  return items.filter((item) => {
    const value = Date.parse(item.date)
    return !Number.isNaN(value) && value >= cutoff && value <= now + 24 * 60 * 60 * 1000
  })
}

export interface NewsCacheSnapshot {
  items: NewsItem[]
  savedAt: number
}

export const NEWS_CACHE_TTL_MS = 60 * 1000
const NEWS_CACHE_KEY = 'acl.news.cache.v7'
const NEWS_CACHE_LIMIT = 140

function isCachedNewsItem(value: unknown): value is NewsItem {
  if (!value || typeof value !== 'object') {
    return false
  }
  const item = value as Record<string, unknown>
  return (
    typeof item.id === 'string' &&
    typeof item.title === 'string' &&
    typeof item.summary === 'string' &&
    typeof item.category === 'string' &&
    typeof item.categoryLabel === 'string' &&
    typeof item.source === 'string' &&
    ['mojang', 'gamersky', '3dmgame'].includes(item.source) &&
    typeof item.sourceLabel === 'string' &&
    typeof item.date === 'string' &&
    typeof item.image === 'string' &&
    typeof item.url === 'string'
  )
}

export function readNewsCache(): NewsCacheSnapshot | null {
  if (typeof window === 'undefined') {
    return null
  }
  try {
    const raw = window.localStorage.getItem(NEWS_CACHE_KEY)
    if (!raw) {
      return null
    }
    const parsed = JSON.parse(raw) as Partial<NewsCacheSnapshot>
    if (!parsed || !Array.isArray(parsed.items) || typeof parsed.savedAt !== 'number') {
      return null
    }
    const items = filterNewsByRange(parsed.items.filter(isCachedNewsItem), '3m', Date.now()).slice(0, NEWS_CACHE_LIMIT)
    if (items.length === 0) {
      return null
    }
    return { items, savedAt: parsed.savedAt }
  } catch {
    return null
  }
}

export function writeNewsCache(items: NewsItem[]): void {
  if (typeof window === 'undefined' || items.length === 0) {
    return
  }
  try {
    window.localStorage.setItem(
      NEWS_CACHE_KEY,
      JSON.stringify({ items: filterNewsByRange(items, '3m', Date.now()).slice(0, NEWS_CACHE_LIMIT), savedAt: Date.now() } satisfies NewsCacheSnapshot),
    )
  } catch {
    void 0
  }
}

export const newsViewState = {
  scrollTop: 0,
}

const CONTENT_BASE = 'https://launchercontent.mojang.com'
const NEWS_URL = `${CONTENT_BASE}/v2/news.json`
const JAVA_URL = `${CONTENT_BASE}/v2/javaPatchNotes.json`
const BEDROCK_URL = `${CONTENT_BASE}/v2/bedrockPatchNotes.json`
const GAMERSKY_URL = 'https://www.gamersky.com/z/minecraft/news/'
const GAMERSKY_THREEDM_URL = 'https://www.3dmgame.com/games/minecraft/news/'

const CATEGORY_LABELS: Record<NewsCategory, string> = {
  news: '新闻',
  java: 'Java 版',
  bedrock: '基岩版',
  flash: '快讯',
}

const FLASH_INCLUDE = /我的世界|Minecraft|\bMC\b|末影|苦力怕|基岩版/i
const FLASH_BLOCK =
  /政治|思想|Coser|COS|美女|私服|充值|未成年|盗走|屠杀|色情|赌博|毒品|擦边|男装|女装|裸|嫖|诈骗|加密币/i

function cleanText(value: unknown, maxLength: number): string {
  if (typeof value !== 'string') {
    return ''
  }
  const doc = new DOMParser().parseFromString(value, 'text/html')
  const text = (doc.body.textContent || '').replace(/\s+/g, ' ').trim()
  return text.length > maxLength ? text.slice(0, maxLength).trimEnd() : text
}

function readString(source: Record<string, unknown>, key: string): string {
  const value = source[key]
  return typeof value === 'string' ? value : ''
}

function imageFrom(value: unknown): string {
  if (!value || typeof value !== 'object') {
    return ''
  }
  const url = readString(value as Record<string, unknown>, 'url')
  if (!url) {
    return ''
  }
  if (url.startsWith('/')) {
    return `${CONTENT_BASE}${url}`
  }
  return url.startsWith('https://launchercontent.mojang.com/') ? url : ''
}

const OFFICIAL_ARTICLES_FALLBACK = 'https://www.minecraft.net/en-us/articles'
const BEDROCK_CHANGELOG_VERSIONS = new Set(['26.70', '26.60', '26.50', '26.20'])
const BEDROCK_PLAIN_ARTICLE_VERSIONS = new Set(['1.21.120'])

function patchArticleSlug(title: string): string {
  return title
    .toLowerCase()
    .replace(/[’']/g, '')
    .replace(/\./g, '-')
    .replace(/[^a-z0-9]+/g, '-')
    .replace(/^-+|-+$/g, '')
}

function javaPatchNoteUrl(title: string): string {
  if (/\bsnapshot\b/i.test(title)) {
    return OFFICIAL_ARTICLES_FALLBACK
  }
  const slug = patchArticleSlug(title)
  return slug ? `https://www.minecraft.net/en-us/article/${slug}` : OFFICIAL_ARTICLES_FALLBACK
}

function bedrockPatchNoteUrl(version: string): string {
  const dashed = version.replace(/\./g, '-')
  if (BEDROCK_CHANGELOG_VERSIONS.has(version)) {
    return `https://www.minecraft.net/en-us/article/minecraft--bedrock-edition-${dashed}-changelog`
  }
  if (BEDROCK_PLAIN_ARTICLE_VERSIONS.has(version)) {
    return `https://www.minecraft.net/en-us/article/minecraft--bedrock-edition-${dashed}`
  }
  return OFFICIAL_ARTICLES_FALLBACK
}

function normalizeDate(value: unknown): string {
  if (typeof value !== 'string') {
    return ''
  }
  const match = value.match(/(\d{4})-(\d{1,2})-(\d{1,2})/)
  if (match) {
    return `${match[1]}-${match[2].padStart(2, '0')}-${match[3].padStart(2, '0')}`
  }
  return value.trim().slice(0, 10)
}

function isRecord(value: unknown): value is Record<string, unknown> {
  return Boolean(value) && typeof value === 'object' && !Array.isArray(value)
}

function entriesFrom(raw: unknown): Record<string, unknown>[] {
  if (Array.isArray(raw)) {
    return raw.filter(isRecord)
  }
  if (isRecord(raw) && Array.isArray(raw.entries)) {
    return raw.entries.filter(isRecord)
  }
  return []
}

const NEWS_REQUEST_TIMEOUT_MS = 3800
const NEWS_SOURCE_TIMEOUT_MS = 4800

function withNewsTimeout<T>(task: Promise<T>, ms: number): Promise<T> {
  return new Promise<T>((resolve, reject) => {
    const timer = window.setTimeout(() => reject(new Error('请求超时')), ms)
    task.then(
      (value) => {
        window.clearTimeout(timer)
        resolve(value)
      },
      (cause) => {
        window.clearTimeout(timer)
        reject(cause)
      },
    )
  })
}

async function fetchJson(url: string): Promise<unknown> {
  const result = await withNewsTimeout(fetchRemoteText(url), NEWS_REQUEST_TIMEOUT_MS)
  return JSON.parse(result.body)
}

async function fetchHtml(url: string, timeoutMs = NEWS_REQUEST_TIMEOUT_MS): Promise<string> {
  const result = await withNewsTimeout(fetchRemoteText(url), timeoutMs)
  return result.body
}

async function fetchMojangNews(): Promise<NewsItem[]> {
  const raw = await fetchJson(NEWS_URL)
  const items: NewsItem[] = []
  for (const entry of entriesFrom(raw)) {
    if (items.length >= 40) {
      break
    }
    const title = cleanText(entry.title, 150)
    if (!title) {
      continue
    }
    const url = readString(entry, 'readMoreLink')
    const image = imageFrom(entry.newsPageImage) || imageFrom(entry.playPageImage)
    items.push({
      id: `news:${readString(entry, 'id') || title}`,
      title,
      summary: cleanText(entry.text, 360),
      category: 'news',
      categoryLabel: CATEGORY_LABELS.news,
      source: 'mojang',
      sourceLabel: 'Minecraft 官方',
      date: normalizeDate(entry.date),
      image,
      url: url.startsWith('https://') ? url : 'https://www.minecraft.net/',
    })
  }
  return items
}

async function fetchPatchNotes(kind: 'java' | 'bedrock', limit: number): Promise<NewsItem[]> {
  const raw = await fetchJson(kind === 'java' ? JAVA_URL : BEDROCK_URL)
  const items: NewsItem[] = []
  for (const entry of entriesFrom(raw)) {
    if (items.length >= limit) {
      break
    }
    const title = cleanText(entry.title, 150)
    if (!title) {
      continue
    }
    const version = readString(entry, 'version')
    items.push({
      id: `${kind}:${readString(entry, 'id') || title}`,
      title,
      summary: cleanText(entry.shortText, 360),
      category: kind,
      categoryLabel: CATEGORY_LABELS[kind],
      source: 'mojang',
      sourceLabel: 'Minecraft 官方',
      date: normalizeDate(entry.date),
      image: imageFrom(entry.image),
      url: kind === 'java' ? javaPatchNoteUrl(title) : bedrockPatchNoteUrl(version),
    })
  }
  return items
}

function gamerskyImageUrl(value: string, articleUrl: string): string {
  const raw = value.trim()
  if (!raw) {
    return ''
  }
  try {
    const url = new URL(raw.startsWith('//') ? `https:${raw}` : raw, articleUrl)
    if (url.protocol !== 'https:') {
      return ''
    }
    if (url.hostname !== 'gamersky.com' && !url.hostname.endsWith('.gamersky.com')) {
      return ''
    }
    return url.toString()
  } catch {
    return ''
  }
}

function gamerskyDetailFromPost(html: string, articleUrl: string): { image: string; summary: string } {
  const doc = new DOMParser().parseFromString(html, 'text/html')
  const imageNode = doc.querySelector(
    '.Mid2L_con img.picact[src], .Mid2L_con img.picact[data-src], .Mid2L_con img[src], .Mid2L_con img[data-src], img.picact[src], img.picact[data-src], .content img[src], article img[src]',
  )
  const rawImage =
    doc.querySelector('meta[property="og:image"]')?.getAttribute('content') ||
    imageNode?.getAttribute('data-src') ||
    imageNode?.getAttribute('src') ||
    ''
  const image = gamerskyImageUrl(rawImage, articleUrl)
  const summary = cleanText(
    doc.querySelector('meta[name="description"]')?.getAttribute('content') ||
      doc.querySelector('meta[property="og:description"]')?.getAttribute('content') ||
      doc.querySelector('.Mid2L_con p, .news_warp_center p, article p')?.textContent ||
      '',
    220,
  )
  return { image, summary }
}

async function fetchGamerskyFlashes(): Promise<NewsItem[]> {
  const startedAt = Date.now()
  const html = await fetchHtml(GAMERSKY_URL)
  const doc = new DOMParser().parseFromString(html, 'text/html')
  const items: NewsItem[] = []
  const seen = new Set<string>()
  for (const node of Array.from(doc.querySelectorAll('li.li1'))) {
    if (items.length >= 30) {
      break
    }
    const link = node.querySelector('a[href]')
    if (!link) {
      continue
    }
    const title = cleanText(link.getAttribute('title') || link.textContent || '', 150)
    const href = link.getAttribute('href') || ''
    if (!title || !href || !FLASH_INCLUDE.test(title) || FLASH_BLOCK.test(title)) {
      continue
    }
    let url = href
    try {
      url = new URL(href, 'https://www.gamersky.com/').toString()
    } catch {
      continue
    }
    if (!url.startsWith('https://') || seen.has(url)) {
      continue
    }
    const date = normalizeDate(node.querySelector('.time')?.textContent || '')
    if (!/^\d{4}-\d{2}-\d{2}$/.test(date) || Date.parse(date) < newsRangeCutoff('3m', Date.now())) {
      continue
    }
    seen.add(url)
    items.push({
      id: `flash:${url}`,
      title,
      summary: '',
      category: 'flash',
      categoryLabel: CATEGORY_LABELS.flash,
      source: 'gamersky',
      sourceLabel: '游民星空',
      date,
      image: '',
      url,
    })
  }
  const detailDeadline = startedAt + 4300
  await Promise.all(
    items.slice(0, 10).map(async (item) => {
      try {
        const remaining = detailDeadline - Date.now()
        if (remaining < 400) {
          return
        }
        const postHtml = await fetchHtml(item.url, Math.min(2800, remaining))
        const detail = gamerskyDetailFromPost(postHtml, item.url)
        if (detail.image) {
          item.image = detail.image
        }
        if (detail.summary) {
          item.summary = detail.summary
        }
      } catch {
        void 0
      }
    }),
  )
  return items
}

function normalizeHostedImage(rawValue: string, baseUrl: string, allowedHost: string): string {
  const raw = rawValue.trim()
  if (!raw || raw.startsWith('data:')) {
    return ''
  }
  try {
    const url = new URL(raw.startsWith('//') ? `https:${raw}` : raw, baseUrl)
    if (url.protocol !== 'https:') {
      return ''
    }
    if (url.hostname !== allowedHost && !url.hostname.endsWith(`.${allowedHost}`)) {
      return ''
    }
    return url.toString()
  } catch {
    return ''
  }
}

function firstSrcsetUrl(value: string): string {
  return value.split(',')[0]?.trim().split(/\s+/)[0] || ''
}

async function fetch3dmNews(): Promise<NewsItem[]> {
  const html = await fetchHtml(GAMERSKY_THREEDM_URL)
  const doc = new DOMParser().parseFromString(html, 'text/html')
  const items: NewsItem[] = []
  const seen = new Set<string>()
  const preferred = Array.from(doc.querySelectorAll('.Llist_b .lis.selectpost, .ZQ_Left .lis.selectpost, div.lis.selectpost'))
  const candidates = preferred.length > 0 ? preferred : Array.from(doc.querySelectorAll('.Llist_b .lis, .ZQ_Left div.lis, div.lis'))
  for (const node of candidates) {
    if (items.length >= 30) break
    const link =
      node.querySelector<HTMLAnchorElement>('a.bt[href], a.bt, a.selectarcpost[href]') ??
      node.querySelector<HTMLAnchorElement>('a[href*="/news/"]')
    if (!link) continue
    const rawHref = link.getAttribute('href') || ''
    let articleUrl = ''
    let match: RegExpMatchArray | null = null
    try {
      const parsed = new URL(rawHref, 'https://www.3dmgame.com/')
      match = parsed.pathname.match(/^\/news\/(\d{4})(\d{2})\/\d+\.html$/)
      if (match && (parsed.hostname === '3dmgame.com' || parsed.hostname.endsWith('.3dmgame.com'))) {
        articleUrl = `https://www.3dmgame.com${parsed.pathname}`
      }
    } catch {
      continue
    }
    if (!match || !articleUrl || seen.has(articleUrl)) continue
    const title = cleanText(link.getAttribute('title') || link.textContent || '', 150)
    if (!title || title.length < 8 || !FLASH_INCLUDE.test(title) || FLASH_BLOCK.test(title)) continue
    seen.add(articleUrl)
    const imageNode = node.querySelector<HTMLImageElement>('a.img img, .img img, img')
    const rawImage =
      imageNode?.getAttribute('data-original') ||
      imageNode?.getAttribute('data-src') ||
      imageNode?.getAttribute('src') ||
      firstSrcsetUrl(imageNode?.getAttribute('srcset') || '')
    const image = normalizeHostedImage(rawImage, articleUrl, '3dmgame.com')
    const summary = cleanText(node.querySelector('.miaoshu')?.textContent || '', 200)
    const dateText = node.querySelector('.time p, .time')?.textContent || ''
    const date = normalizeDate(dateText)
    const category: NewsCategory = /基岩|Bedrock/i.test(title) ? 'bedrock' : 'news'
    items.push({
      id: `3dm:${articleUrl}`,
      title,
      summary,
      category,
      categoryLabel: CATEGORY_LABELS[category],
      source: '3dmgame',
      sourceLabel: '3DM',
      date: /^\d{4}-\d{2}-\d{2}$/.test(date) ? date : `${match[1]}-${match[2]}-01`,
      image,
      url: articleUrl,
    })
  }
  return items
}

export async function loadNewsSummary(item: NewsItem): Promise<string> {
  if (item.summary && item.source !== 'gamersky') {
    return item.summary
  }
  try {
    const html = await fetchHtml(item.url)
    const doc = new DOMParser().parseFromString(html, 'text/html')
    const description = doc.querySelector('meta[name="description"]')?.getAttribute('content') || ''
    const paragraph = doc.querySelector('article p, .Mid2L_con p, .news_warp_center p, .content p')?.textContent || ''
    const detail = cleanText(description || paragraph, 320)
    if (item.category === 'flash' || item.source === 'gamersky') {
      const imageNode = doc.querySelector(
        '.Mid2L_con img.picact[src], .Mid2L_con img.picact[data-src], img.picact[src], img.picact[data-src]',
      )
      const rawImage =
        imageNode?.getAttribute('src') ||
        imageNode?.getAttribute('data-src') ||
        doc.querySelector('meta[property="og:image"]')?.getAttribute('content') ||
        ''
      const image = gamerskyImageUrl(rawImage, item.url)
      if (image) {
        item.image = image
      }
    }
    return detail
  } catch {
    return item.summary
  }
}

function timestamp(item: NewsItem): number {
  const value = Date.parse(item.date)
  return Number.isNaN(value) ? 0 : value
}

export async function loadAllNews(onUpdate?: (result: NewsLoadResult) => void): Promise<NewsLoadResult> {
  const merged: NewsItem[] = []
  const seen = new Set<string>()
  const now = Date.now()
  const sources: Array<() => Promise<NewsItem[]>> = [
    fetchMojangNews,
    () => fetchPatchNotes('java', 25),
    () => fetchPatchNotes('bedrock', 15),
    fetchGamerskyFlashes,
    fetch3dmNews,
  ]
  let settledCount = 0
  let fulfilled = 0
  const emit = (partial: boolean): NewsLoadResult => {
    merged.sort((left, right) => timestamp(right) - timestamp(left))
    const result: NewsLoadResult = { items: merged.slice(0, NEWS_CACHE_LIMIT), partial }
    onUpdate?.(result)
    return result
  }
  const addItems = (items: NewsItem[]): void => {
    for (const item of items) {
      const value = Date.parse(item.date)
      if (Number.isNaN(value) || value < newsRangeCutoff('3m', now)) {
        continue
      }
      const key = item.url || item.id
      if (seen.has(key)) {
        continue
      }
      seen.add(key)
      merged.push(item)
    }
  }
  const tasks = sources.map((source) =>
    withNewsTimeout(source(), NEWS_SOURCE_TIMEOUT_MS)
      .then((items) => {
        fulfilled += 1
        addItems(items)
        settledCount += 1
        emit(settledCount < sources.length)
      })
      .catch(() => {
        settledCount += 1
        emit(settledCount < sources.length)
      }),
  )
  await Promise.all(tasks)
  if (merged.length === 0) {
    throw new Error('当前无网络')
  }
  const final = emit(false)
  return { ...final, partial: fulfilled < sources.length }
}
