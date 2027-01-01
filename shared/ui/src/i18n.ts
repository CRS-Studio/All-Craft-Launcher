import { invoke } from '@tauri-apps/api/core'
import { nextTick, ref } from 'vue'
import enMessages from './i18n/en.json'
import twMessages from './i18n/tw.json'
import twChars from './i18n/chars.json'

export type LauncherLanguage = 'zh_cn' | 'zh_tw' | 'en_us'

const STORAGE_KEY = 'acl.launcherLanguage'
const CHOICE_KEY = 'acl.launcherLanguageChosen'
const HAN_RE = /[\u4e00-\u9fff]/
const HAN_ALL_RE = /[\u4e00-\u9fff]/g
const TRACKED_ATTRIBUTES = ['placeholder', 'title', 'aria-label', 'alt']
const SKIP_TAGS = new Set(['SCRIPT', 'STYLE', 'NOSCRIPT'])
const HAN_RUN_RE = /[\u4e00-\u9fff]+/g
const CACHE_LIMIT = 5000

const enMap = enMessages as Record<string, string>
const twMap = twMessages as Record<string, string>
const charMap = twChars as Record<string, string>
const runCache = new Map<string, string>()
const translationCaches: Record<LauncherLanguage, Map<string, string>> = {
  zh_cn: new Map(),
  zh_tw: new Map(),
  en_us: new Map(),
}

function readStoredLanguage(): LauncherLanguage {
  try {
    // Older builds could leave an en_us value behind in the WebView2 profile even though the
    // user never picked a language. Only honor the stored value after an explicit choice.
    if (window.localStorage.getItem(CHOICE_KEY) !== '1') {
      window.localStorage.removeItem(STORAGE_KEY)
      return 'zh_cn'
    }
    const stored = window.localStorage.getItem(STORAGE_KEY)
    if (stored === 'zh_cn' || stored === 'zh_tw' || stored === 'en_us') return stored
  } catch {
    return 'zh_cn'
  }
  return 'zh_cn'
}

export const launcherLanguage = ref<LauncherLanguage>(readStoredLanguage())

function formatLargeNumber(value: number): string {
  if (!Number.isFinite(value)) return ''
  return value.toLocaleString('en-US', { maximumFractionDigits: 1 })
}

function normalizeEnglishText(text: string): string {
  return text
    .replace(/、/g, ', ')
    .replace(/，/g, ', ')
    .replace(/。/g, '.')
    .replace(/；/g, '; ')
    .replace(/：/g, ': ')
    .replace(/！/g, '!')
    .replace(/？/g, '?')
    .replace(/（/g, ' (')
    .replace(/）/g, ') ')
    .replace(/【/g, '[')
    .replace(/】/g, ']')
    .replace(/「/g, '"')
    .replace(/」/g, '"')
    .replace(/“/g, '"')
    .replace(/”/g, '"')
    .replace(/‘/g, "'")
    .replace(/’/g, "'")
    .replace(/…/g, '...')
    .replace(/—/g, ' - ')
    .replace(/[ \t]{2,}/g, ' ')
    .replace(/\s+([,.;:!?])/g, '$1')
    .replace(/\(\s+/g, '(')
    .replace(/\s+\)/g, ')')
    .replace(/([,;:])(?=[^\s\d])/g, '$1 ')
    .replace(/between\s+(\d+)\s+to\s+(\d+)/g, 'between $1 and $2')
}

function translateRun(run: string): string {
  const cached = runCache.get(run)
  if (cached !== undefined) return cached
  const direct = enMap[run]
  if (direct !== undefined) {
    if (runCache.size >= CACHE_LIMIT) runCache.clear()
    runCache.set(run, direct)
    return direct
  }
  const length = run.length
  if (length < 4) return run
  const best: Array<string | null> = new Array(length + 1).fill(null)
  best[0] = ''
  for (let start = 0; start < length; start += 1) {
    if (best[start] === null) continue
    for (let end = length; end - start >= 2; end -= 1) {
      const part = run.slice(start, end)
      const translated = enMap[part]
      if (translated === undefined) continue
      if (best[end] !== null) continue
      best[end] = best[start] ? `${best[start]} ${translated}` : translated
    }
  }
  const result = best[length] ?? run
  if (runCache.size >= CACHE_LIMIT) runCache.clear()
  runCache.set(run, result)
  return result
}

function englishCount(count: string, singular: string, plural: string): string {
  return `${count} ${count === '1' ? singular : plural}`
}

function translateToEnglish(source: string): string {
  const lead = source.match(/^\s*/)?.[0] ?? ''
  const trail = source.match(/\s*$/)?.[0] ?? ''
  const trimmed = source.trim()
  if (!trimmed) return source
  let core = trimmed
  if (/^\d+(?:\.\d+)?\s*万$/.test(core)) {
    core = formatLargeNumber(Number(core.replace(/\s*万$/, '')) * 10000)
    return lead + core + trail
  }
  if (/^\d+(?:\.\d+)?\s*亿$/.test(core)) {
    core = formatLargeNumber(Number(core.replace(/\s*亿$/, '')) * 100000000)
    return lead + core + trail
  }
  const windowsBits = core.match(/^(\d+)\s*位\s*Windows$/)
  if (windowsBits) return lead + `${windowsBits[1]}-bit Windows` + trail
  core = core
    .replace(/(\d+(?:\.\d+)?)\s*万(?![\u4e00-\u9fff])/g, (_match, amount: string) => formatLargeNumber(Number(amount) * 10000))
    .replace(/(\d+(?:\.\d+)?)\s*亿(?![\u4e00-\u9fff])/g, (_match, amount: string) => formatLargeNumber(Number(amount) * 100000000))
  let countMatch = core.match(/^已安装 (\d+) 个$/)
  if (countMatch) return lead + englishCount(countMatch[1], 'installed', 'installed') + trail
  countMatch = core.match(/^(\d+) 个版本$/)
  if (countMatch) return lead + englishCount(countMatch[1], 'version', 'versions') + trail
  countMatch = core.match(/^(\d+) 个模组$/)
  if (countMatch) return lead + englishCount(countMatch[1], 'mod', 'mods') + trail
  countMatch = core.match(/^(\d+) 位好友$/)
  if (countMatch) return lead + englishCount(countMatch[1], 'friend', 'friends') + trail
  countMatch = core.match(/^筛选 (\d+) 款$/)
  if (countMatch) return lead + englishCount(countMatch[1], 'result', 'results') + trail
  countMatch = core.match(/^点赞前 (\d+) 款$/)
  if (countMatch) return lead + `Top ${englishCount(countMatch[1], 'skin', 'skins')} by likes` + trail
  const wanLikes = core.match(/^(\d+(?:\.\d+)?)\s*万\s*赞$/)
  if (wanLikes) return lead + `${formatLargeNumber(Number(wanLikes[1]) * 10000)} likes` + trail
  countMatch = core.match(/^([\d,.]+)\s*赞$/)
  if (countMatch) return lead + englishCount(countMatch[1], 'like', 'likes') + trail
  const skinShown = core.match(/^已显示 (\d+) 款皮肤$/)
  if (skinShown) return lead + `Showing ${englishCount(skinShown[1], 'skin', 'skins')}` + trail
  const skinLoaded = core.match(/^已加载 (\d+) 款皮肤$/)
  if (skinLoaded) return lead + `Loaded ${englishCount(skinLoaded[1], 'skin', 'skins')}` + trail
  const skinLoadedTotal = core.match(/^已加载 (\d+) 款 \/ 共 ([\d,.]+) 款皮肤$/)
  if (skinLoadedTotal) return lead + `Loaded ${skinLoadedTotal[1]} of ${skinLoadedTotal[2]} skins` + trail
  const skinPageIndexed = core.match(/^第 (\d+) \/ (\d+) 页 · 已收录 ([\d,.]+) 款皮肤$/)
  if (skinPageIndexed) return lead + `Page ${skinPageIndexed[1]} of ${skinPageIndexed[2]} · ${skinPageIndexed[3]} skins indexed` + trail
  const skinPageLoaded = core.match(/^第 (\d+) \/ (\d+) 页 · 已加载 (\d+) 款皮肤$/)
  if (skinPageLoaded) return lead + `Page ${skinPageLoaded[1]} of ${skinPageLoaded[2]} · ${englishCount(skinPageLoaded[3], 'skin', 'skins')} loaded` + trail
  const skinPageFiltered = core.match(/^第 (\d+) \/ (\d+) 页 · 本页 (\d+) 款$/)
  if (skinPageFiltered) return lead + `Page ${skinPageFiltered[1]} of ${skinPageFiltered[2]} · ${skinPageFiltered[3]} on this page` + trail
  const capeShown = core.match(/^已显示 (\d+) 款披风$/)
  if (capeShown) return lead + `Showing ${englishCount(capeShown[1], 'cape', 'capes')}` + trail
  const capeLoaded = core.match(/^已加载 (\d+) 款披风$/)
  if (capeLoaded) return lead + `Loaded ${englishCount(capeLoaded[1], 'cape', 'capes')}` + trail
  const capeLoadedTotal = core.match(/^已加载 (\d+) 款 \/ 共 ([\d,.]+) 款披风$/)
  if (capeLoadedTotal) return lead + `Loaded ${capeLoadedTotal[1]} of ${capeLoadedTotal[2]} capes` + trail
  const capePageIndexed = core.match(/^第 (\d+) \/ (\d+) 页 · 已收录 ([\d,.]+) 款披风$/)
  if (capePageIndexed) return lead + `Page ${capePageIndexed[1]} of ${capePageIndexed[2]} · ${capePageIndexed[3]} capes indexed` + trail
  const capePageLoaded = core.match(/^第 (\d+) \/ (\d+) 页 · 已加载 (\d+) 款披风$/)
  if (capePageLoaded) return lead + `Page ${capePageLoaded[1]} of ${capePageLoaded[2]} · ${englishCount(capePageLoaded[3], 'cape', 'capes')} loaded` + trail
  const msCapes = core.match(/^微软披风 (\d+) 款$/)
  if (msCapes) return lead + `${englishCount(msCapes[1], 'Microsoft cape', 'Microsoft capes')}` + trail
  const offlineCapes = core.match(/^离线披风 (\d+) 款$/)
  if (offlineCapes) return lead + `${englishCount(offlineCapes[1], 'offline cape', 'offline capes')}` + trail
  const installedPacks = core.match(/^已安装 (\d+) 个资源包$/)
  if (installedPacks) return lead + `${installedPacks[1]} ${installedPacks[1] === '1' ? 'resource pack' : 'resource packs'} installed` + trail
  const playingJava = core.match(/^正在玩 (\d+) 个 Java 版本$/)
  if (playingJava) return lead + `Playing ${englishCount(playingJava[1], 'Java version', 'Java versions')}` + trail
  const playingBedrock = core.match(/^正在玩 (\d+) 个基岩版$/)
  if (playingBedrock) return lead + `Playing ${englishCount(playingBedrock[1], 'Bedrock instance', 'Bedrock instances')}` + trail
  const resourceTitle = core.match(/^下载(Mod|光影|资源包|整合包)$/)
  if (resourceTitle) return lead + `Download ${resourceTitle[1] === 'Mod' ? 'Mods' : translateRun(resourceTitle[1])}` + trail
  const bedrockSearch = core.match(/^搜索基岩版(模组|光影|材质|地图)$/)
  if (bedrockSearch) {
    const labels: Record<string, string> = { 模组: 'Mods', 光影: 'Shaders', 材质: 'Textures', 地图: 'Maps' }
    return lead + `Search Bedrock ${labels[bedrockSearch[1]]}` + trail
  }
  const bedrockLibraryEmpty = core.match(/^还没有已安装的(资源包|行为包|皮肤包)$/)
  if (bedrockLibraryEmpty) {
    const labels: Record<string, string> = { 资源包: 'resource packs', 行为包: 'behavior packs', 皮肤包: 'skin packs' }
    return lead + `No installed ${labels[bedrockLibraryEmpty[1]]}` + trail
  }
  const bedrockInstallTitle = core.match(/^安装 Minecraft 基岩版(?: (.+))?$/)
  if (bedrockInstallTitle) return lead + `Install Minecraft Bedrock${bedrockInstallTitle[1] ? ` ${bedrockInstallTitle[1]}` : ''}` + trail
  const bedrockSubtitle = core.match(/^Minecraft 基岩版(?: (.+))?$/)
  if (bedrockSubtitle) return lead + `Minecraft Bedrock${bedrockSubtitle[1] ? ` ${bedrockSubtitle[1]}` : ''}` + trail
  const autoRepairCount = core.match(/^自动修复 (\d+) 项$/)
  if (autoRepairCount) return lead + `Auto repair ${englishCount(autoRepairCount[1], 'item', 'items')}` + trail
  const pageCount = core.match(/^第 (\d+) \/ (\d+) 页$/)
  if (pageCount) return lead + `Page ${pageCount[1]} of ${pageCount[2]}` + trail
  const downloadPercentLabel = core.match(/^下载中 (\d+)%$/)
  if (downloadPercentLabel) return lead + `Downloading ${downloadPercentLabel[1]}%` + trail
  const etaHours = core.match(/^剩余约 (\d+(?:\.\d+)?) 小时$/)
  if (etaHours) return lead + `About ${etaHours[1]} hours left` + trail
  const etaMinutes = core.match(/^剩余 (\d+) 分 (\d+) 秒$/)
  if (etaMinutes) return lead + `${etaMinutes[1]} min ${etaMinutes[2]} sec left` + trail
  const etaSeconds = core.match(/^剩余 (\d+) 秒$/)
  if (etaSeconds) return lead + `${etaSeconds[1]} sec left` + trail
  const downloadSourceLabel = core.match(/^下载源 (.+)$/)
  if (downloadSourceLabel) return lead + `Source: ${downloadSourceLabel[1]}` + trail
  const extractedPrefixLabel = core.match(/^已解包 (.+)$/)
  if (extractedPrefixLabel) return lead + `Extracted ${extractedPrefixLabel[1]}` + trail
  const installedAndSelected = core.match(/^(.+) 已安装并选中$/)
  if (installedAndSelected) return lead + `${installedAndSelected[1]} installed and selected` + trail
  const installedVersion = core.match(/^(.+) 已安装$/)
  if (installedVersion) return lead + `${installedVersion[1]} installed` + trail
  const selectedVersion = core.match(/^已选择 (.+)$/)
  if (selectedVersion) return lead + `Selected ${selectedVersion[1]}` + trail
  const importedBedrock = core.match(/^已导入 (\d+) 个基岩版资源$/)
  if (importedBedrock) return lead + `Imported ${englishCount(importedBedrock[1], 'Bedrock resource', 'Bedrock resources')}` + trail
  if (core === '搜索 Mod') return lead + 'Search Mods' + trail
  if (enMap[core]) return lead + normalizeEnglishText(enMap[core]) + trail
  core = core.replace(HAN_RUN_RE, translateRun)
  core = normalizeEnglishText(core)
  return lead + core + trail
}

function translateToTraditional(source: string): string {
  const lead = source.match(/^\s*/)?.[0] ?? ''
  const trail = source.match(/\s*$/)?.[0] ?? ''
  const trimmed = source.trim()
  if (!trimmed) return source
  if (twMap[trimmed]) return lead + twMap[trimmed] + trail
  const converted = trimmed.replace(HAN_RUN_RE, (run) => {
    if (twMap[run]) return twMap[run]
    return run.replace(HAN_ALL_RE, (char) => charMap[char] ?? char)
  })
  return lead + converted + trail
}

export function translateText(source: string, language: LauncherLanguage): string {
  if (language === 'zh_cn' || !source) return source
  const cache = translationCaches[language]
  const cached = cache.get(source)
  if (cached !== undefined) return cached
  let result: string
  if (language === 'zh_tw') {
    result = translateToTraditional(source)
  } else if (!HAN_RE.test(source) && !/[，。、；：！？（）【】“”‘’]/.test(source)) {
    result = source
  } else {
    result = translateToEnglish(source)
  }
  if (cache.size >= CACHE_LIMIT) cache.clear()
  cache.set(source, result)
  return result
}

const textOriginals = new WeakMap<Text, string>()
const attrOriginals = new WeakMap<Element, Map<string, string>>()
let observer: MutationObserver | null = null
let activeTranslationRun = 0
let pendingLanguage: LauncherLanguage | null = null

function observeRoot(): void {
  if (!observer) return
  observer.observe(document.documentElement, {
    childList: true,
    subtree: true,
    characterData: true,
    attributes: true,
    attributeFilter: TRACKED_ATTRIBUTES,
  })
}

function shouldSkipNode(node: Node): boolean {
  const parent = node.parentElement
  return Boolean(parent && SKIP_TAGS.has(parent.tagName))
}

function translateOriginal(original: string): string {
  return translateText(original, launcherLanguage.value)
}

function isKnownTranslation(original: string, current: string): boolean {
  return current === original || current === translateText(original, 'en_us') || current === translateText(original, 'zh_tw')
}

function processTextNode(node: Text): void {
  if (shouldSkipNode(node)) return
  const current = node.data
  const stored = textOriginals.get(node)
  if (stored === undefined) {
    if (!HAN_RE.test(current)) return
    textOriginals.set(node, current)
  } else {
    const expected = translateOriginal(stored)
    if (current !== stored && current !== expected && !isKnownTranslation(stored, current)) {
      if (!HAN_RE.test(current)) {
        textOriginals.delete(node)
        return
      }
      textOriginals.set(node, current)
    }
  }
  const original = textOriginals.get(node)
  if (original === undefined) return
  const output = translateOriginal(original)
  if (output !== node.data) node.data = output
}

function processAttribute(element: Element, name: string): void {
  if (!TRACKED_ATTRIBUTES.includes(name)) return
  const current = element.getAttribute(name)
  if (current === null) return
  let map = attrOriginals.get(element)
  if (!map) {
    map = new Map<string, string>()
    attrOriginals.set(element, map)
  }
  const stored = map.get(name)
  if (stored === undefined) {
    if (!HAN_RE.test(current)) return
    map.set(name, current)
  } else {
    const expected = translateOriginal(stored)
    if (current !== stored && current !== expected && !isKnownTranslation(stored, current)) {
      if (!HAN_RE.test(current)) {
        map.delete(name)
        return
      }
      map.set(name, current)
    }
  }
  const original = map.get(name)
  if (original === undefined) return
  const output = translateOriginal(original)
  if (output !== current) element.setAttribute(name, output)
}

function processNode(node: Node): void {
  if (node.nodeType === Node.TEXT_NODE) {
    processTextNode(node as Text)
    return
  }
  if (node.nodeType === Node.ELEMENT_NODE) {
    const element = node as Element
    if (SKIP_TAGS.has(element.tagName)) return
    for (const name of TRACKED_ATTRIBUTES) {
      if (element.hasAttribute(name)) processAttribute(element, name)
    }
    const children = element.childNodes
    for (let index = 0; index < children.length; index += 1) processNode(children[index])
    return
  }
  if (node.nodeType === Node.DOCUMENT_FRAGMENT_NODE) {
    const children = node.childNodes
    for (let index = 0; index < children.length; index += 1) processNode(children[index])
  }
}

function handleMutations(records: MutationRecord[]): void {
  if (!observer) return
  try {
    for (const record of records) {
      if (record.type === 'childList') {
        record.addedNodes.forEach((node) => processNode(node))
      } else if (record.type === 'characterData') {
        processTextNode(record.target as Text)
      } else if (record.type === 'attributes' && record.attributeName) {
        processAttribute(record.target as Element, record.attributeName)
      }
    }
  } finally {
    observer.takeRecords()
  }
}

type TranslationWork =
  | { kind: 'text'; node: Text }
  | { kind: 'attribute'; element: Element; name: string }

function collectTranslationWork(): TranslationWork[] {
  const work: TranslationWork[] = []
  const walker = document.createTreeWalker(document.documentElement, NodeFilter.SHOW_TEXT)
  let current = walker.nextNode()
  while (current) {
    const node = current as Text
    if (!shouldSkipNode(node) && (textOriginals.has(node) || HAN_RE.test(node.data))) {
      work.push({ kind: 'text', node })
    }
    current = walker.nextNode()
  }
  const elements = document.querySelectorAll('[placeholder], [title], [aria-label], [alt]')
  elements.forEach((element) => {
    if (SKIP_TAGS.has(element.tagName)) return
    for (const name of TRACKED_ATTRIBUTES) {
      if (element.hasAttribute(name)) work.push({ kind: 'attribute', element, name })
    }
  })
  return work
}

function applyWork(item: TranslationWork): void {
  if (item.kind === 'text') processTextNode(item.node)
  else processAttribute(item.element, item.name)
}

function nextFrame(): Promise<void> {
  return new Promise((resolve) => {
    window.requestAnimationFrame(() => resolve())
  })
}

async function retranslateAll(runId: number): Promise<void> {
  const work = collectTranslationWork()
  if (!work.length) return
  let index = 0
  while (index < work.length) {
    if (runId !== activeTranslationRun) return
    const started = performance.now()
    let processed = 0
    while (index < work.length) {
      applyWork(work[index])
      index += 1
      processed += 1
      if ((processed & 3) === 0 && performance.now() - started >= 4) break
    }
    observer?.takeRecords()
    if (index < work.length) await nextFrame()
  }
}

function syncDocumentLanguage(): void {
  const language = launcherLanguage.value
  document.documentElement.lang = language === 'en_us' ? 'en' : language === 'zh_tw' ? 'zh-TW' : 'zh-CN'
}

function syncTrayLanguage(): void {
  if (typeof window === 'undefined' || !('__TAURI_INTERNALS__' in window)) return
  invoke('set_tray_language', { language: launcherLanguage.value }).catch(() => undefined)
}

async function applyLanguage(language: LauncherLanguage, runId: number): Promise<void> {
  pendingLanguage = null
  launcherLanguage.value = language
  try {
    window.localStorage.setItem(STORAGE_KEY, language)
    window.localStorage.setItem(CHOICE_KEY, '1')
  } catch {
    void 0
  }
  syncDocumentLanguage()
  syncTrayLanguage()
  await nextTick()
  if (runId !== activeTranslationRun) return
  await retranslateAll(runId)
}

export function setLauncherLanguage(language: LauncherLanguage): void {
  if (language === launcherLanguage.value) {
    if (pendingLanguage !== null) {
      activeTranslationRun += 1
      pendingLanguage = null
    }
    return
  }
  const runId = ++activeTranslationRun
  pendingLanguage = language
  launcherLanguage.value = language
  void applyLanguage(language, runId)
}

export function installI18n(): void {
  if (observer) return
  syncDocumentLanguage()
  syncTrayLanguage()
  observer = new MutationObserver(handleMutations)
  observeRoot()
  void retranslateAll(++activeTranslationRun)
}