<script setup lang="ts">
import { computed, nextTick, onBeforeUnmount, onMounted, ref, watch } from 'vue'
import AclIcon from '../components/AclIcon.vue'
import AclSelect from '../components/AclSelect.vue'
import PageLoading from '../components/PageLoading.vue'
import { openExternalUrl, useAclClient } from '../composables/useAclClient'
import { playStaggerReveal } from '../utils/reveal'
import { launcherLanguage } from '../i18n'
import {
  NEWS_TIME_RANGE_OPTIONS,
  filterNewsByRange,
  loadAllNews,
  loadNewsSummary,
  newsViewState,
  readNewsCache,
  writeNewsCache,
  type NewsCategory,
  type NewsItem,
  type NewsSource,
  type NewsTimeRange,
} from '../utils/news'
import {
  hasStrongTutorialMatch,
  scoreLiveTutorial,
  searchBingLive,
  searchBuiltinTutorials,
  searchMcmodLive,
  searchWikiLive,
  tutorialCategoryOptions,
  type TutorialCategory,
  type TutorialEntry,
} from '../utils/wiki'

interface NewsCard {
  item: NewsItem
  tall: boolean
  image: boolean
  order: number
}

type SourceFilter = 'all' | NewsSource
type CategoryFilter = 'all' | NewsCategory
type NewsTab = 'news' | 'wiki'

const client = useAclClient()
const items = ref<NewsItem[]>([])
const loading = ref(true)
const loadError = ref('')
const partial = ref(false)
const updatedAt = ref('')
const activeItem = ref<NewsItem | null>(null)
const detailLoading = ref(false)
const openError = ref('')
let detailSeq = 0
const feedRef = ref<HTMLDivElement | null>(null)
const imageFailed = ref<Record<string, boolean>>({})
const sourceFilter = ref<SourceFilter>('all')
const categoryFilter = ref<CategoryFilter>('all')
const timeRange = ref<NewsTimeRange>('3m')
const timeOptions = NEWS_TIME_RANGE_OPTIONS
const activeTab = ref<NewsTab>('news')
const searchQuery = ref('')
const tutorialCategory = ref<'all' | TutorialCategory>('all')
const tutorialDetail = ref<TutorialEntry | null>(null)
const liveWiki = ref<TutorialEntry[]>([])
const liveMcmod = ref<TutorialEntry[]>([])
const liveWeb = ref<TutorialEntry[]>([])
const liveVisibleCount = ref(24)
const wikiLiveLoading = ref(false)
const wikiLiveError = ref('')
const newItemIds = ref<Record<string, boolean>>({})
const updateNotice = ref('')
let newNoticeTimer: ReturnType<typeof setTimeout> | undefined
let wikiSearchTimer: ReturnType<typeof setTimeout> | undefined
let wikiSearchToken = 0
let requestSeq = 0
let autoTimer: number | undefined

const sourceOptions: Array<{ value: SourceFilter; label: string }> = [
  { value: 'all', label: '全部来源' },
  { value: 'mojang', label: 'Minecraft 官方' },
  { value: 'gamersky', label: '游民星空' },
  { value: '3dmgame', label: '3DM' },
]

const categoryOptions: Array<{ value: CategoryFilter; label: string }> = [
  { value: 'all', label: '全部分类' },
  { value: 'news', label: '新闻' },
  { value: 'java', label: 'Java 版' },
  { value: 'bedrock', label: '基岩版' },
  { value: 'flash', label: '快讯' },
]

const searchTokens = computed(() =>
  searchQuery.value
    .trim()
    .toLowerCase()
    .split(/\s+/)
    .filter((token) => token.length > 0),
)

const filteredItems = computed(() => {
  const tokens = searchTokens.value
  return filterNewsByRange(items.value, timeRange.value).filter((item) => {
    if (sourceFilter.value !== 'all' && item.source !== sourceFilter.value) {
      return false
    }
    if (categoryFilter.value !== 'all' && item.category !== categoryFilter.value) {
      return false
    }
    if (tokens.length === 0) {
      return true
    }
    const haystack = `${item.title} ${item.summary} ${item.sourceLabel} ${item.categoryLabel}`.toLowerCase()
    return tokens.every((token) => haystack.includes(token))
  })
})

const localTutorials = computed(() =>
  searchBuiltinTutorials(searchQuery.value, tutorialCategory.value),
)
const localVisibleCount = ref(48)
const visibleLocalTutorials = computed(() => localTutorials.value.slice(0, localVisibleCount.value))
watch([searchQuery, tutorialCategory], () => {
  localVisibleCount.value = 48
})
function showMoreLocalTutorials(): void {
  localVisibleCount.value += 48
}

const hasWikiSearch = computed(() => searchQuery.value.trim().length > 0)
const liveResults = computed<TutorialEntry[]>(() => {
  const seen = new Set<string>()
  const seenTitle = new Set<string>()
  const query = searchQuery.value.trim()
  const merged: Array<{ entry: TutorialEntry; score: number }> = []
  for (const entry of [...liveWiki.value, ...liveMcmod.value, ...liveWeb.value]) {
    const urlKey = (entry.url || entry.id).toLowerCase().replace(/^https?:\/\/(www\.)?/, '').replace(/\/+$/, '')
    const titleKey = entry.title.toLowerCase().replace(/\s+/g, '').replace(/[^\u4e00-\u9fa5a-z0-9]/g, '')
    if (seen.has(urlKey) || (titleKey && seenTitle.has(titleKey))) continue
    seen.add(urlKey)
    if (titleKey) seenTitle.add(titleKey)
    const sourceBonus = entry.source === 'wiki' ? 14 : entry.source === 'mcmod' ? 10 : 0
    merged.push({ entry, score: scoreLiveTutorial(entry, query) + sourceBonus })
  }
  return merged.sort((left, right) => right.score - left.score).map((item) => item.entry)
})
const hasLiveResults = computed(() => liveResults.value.length > 0)

function hasCover(item: NewsItem): boolean {
  return Boolean(item.image) && !imageFailed.value[item.id]
}

const columns = computed<[NewsCard[], NewsCard[]]>(() => {
  const left: NewsCard[] = []
  const right: NewsCard[] = []
  const heights: [number, number] = [0, 0]
  filteredItems.value.forEach((item, index) => {
    const image = hasCover(item)
    const tall = index === 0 && image
    const height = !image ? 246 : tall ? 372 : index % 6 === 3 ? 300 : 254
    const target = heights[0] <= heights[1] ? 0 : 1
    const card: NewsCard = { item, tall, image, order: index }
    if (target === 0) {
      left.push(card)
    } else {
      right.push(card)
    }
    heights[target] += height + 14
  })
  return [left, right]
})

const viewState = computed<'loading' | 'offline' | 'error' | 'ready'>(() => {
  if (!client.isOnline.value) {
    return 'offline'
  }
  if (loadError.value) {
    return 'error'
  }
  if (loading.value) {
    return 'loading'
  }
  return 'ready'
})

function revealNews(): void {
  if (client.activeNav.value !== 'news' || viewState.value !== 'ready') {
    return
  }
  void nextTick(() => {
    if (client.activeNav.value !== 'news' || viewState.value !== 'ready' || activeTab.value !== 'news') {
      return
    }
    const cards = Array.from(document.querySelectorAll<HTMLElement>('.page-layer[data-page="news"] .news-card'))
    cards.sort((left, right) => Number(left.dataset.revealIndex ?? '0') - Number(right.dataset.revealIndex ?? '0'))
    playStaggerReveal(cards)
  })
}

function handleContentShown(): void {
  if (viewState.value !== 'ready') {
    return
  }
  restoreScroll()
  revealNews()
}

function formatClock(date: Date): string {
  return `${String(date.getHours()).padStart(2, '0')}:${String(date.getMinutes()).padStart(2, '0')}`
}

function announceNewItems(count: number): void {
  if (newNoticeTimer !== undefined) {
    clearTimeout(newNoticeTimer)
  }
  updateNotice.value = `新增 ${count} 条资讯`
  newNoticeTimer = setTimeout(() => {
    updateNotice.value = ''
    newItemIds.value = {}
  }, 5000)
}

async function load(options: { silent?: boolean } = {}): Promise<void> {
  if (!client.isOnline.value) {
    loading.value = false
    loadError.value = ''
    return
  }
  const seq = ++requestSeq
  const silent = options.silent === true && items.value.length > 0
  if (!silent) {
    loading.value = items.value.length === 0
  }
  loadError.value = ''
  const previousIds = new Set(items.value.map((item) => item.id))
  const hadItems = items.value.length > 0
  let lastCount = 0
  let announced = false
  let appliedAny = false
  const applyResult = (result: { items: NewsItem[]; partial: boolean }, final: boolean): void => {
    if (seq !== requestSeq || result.items.length === 0) {
      return
    }
    if (final && appliedAny && result.items.length < lastCount) {
      return
    }
    lastCount = result.items.length
    if (silent && hadItems && !announced) {
      const fresh = result.items.filter((item) => !previousIds.has(item.id))
      if (fresh.length > 0) {
        announced = true
        const marks: Record<string, boolean> = {}
        for (const item of fresh.slice(0, 16)) {
          marks[item.id] = true
        }
        newItemIds.value = { ...newItemIds.value, ...marks }
        announceNewItems(fresh.length)
      }
    }
    appliedAny = true
    items.value = result.items
    partial.value = final ? result.partial : true
    updatedAt.value = formatClock(new Date())
    loading.value = false
    if (final) {
      writeNewsCache(result.items)
    }
  }
  try {
    const result = await loadAllNews((partialResult) => {
      applyResult(partialResult, false)
    })
    if (seq !== requestSeq) {
      return
    }
    applyResult(result, true)
    if (silent && hadItems) {
      const fresh = result.items.filter((item) => !previousIds.has(item.id))
      if (fresh.length > 0 && !announced) {
        const marks: Record<string, boolean> = {}
        for (const item of fresh.slice(0, 16)) {
          marks[item.id] = true
        }
        newItemIds.value = { ...newItemIds.value, ...marks }
        announceNewItems(fresh.length)
      }
    }
    partial.value = result.partial
    writeNewsCache(result.items)
  } catch {
    if (seq !== requestSeq) {
      return
    }
    if (!silent && items.value.length === 0 && client.isOnline.value) {
      loadError.value = '加载失败'
    }
  } finally {
    if (seq === requestSeq) {
      loading.value = false
    }
  }
}

async function retryNews(): Promise<void> {
  if (!client.isOnline.value) {
    await client.refreshNetworkStatus()
    if (!client.isOnline.value) {
      return
    }
  }
  void load()
}

function startAutoUpdate(): void {
  if (autoTimer !== undefined) {
    window.clearInterval(autoTimer)
  }
  autoTimer = window.setInterval(() => {
    if (document.visibilityState === 'hidden' || client.activeNav.value !== 'news') {
      return
    }
    if (client.isOnline.value) {
      void load({ silent: true })
    }
  }, 60 * 1000)
}

function markImageFailed(item: NewsItem): void {
  imageFailed.value = { ...imageFailed.value, [item.id]: true }
}

function markImageLoaded(event: Event): void {
  const target = event.target as HTMLImageElement | null
  target?.classList.add('is-loaded')
}

async function openItem(item: NewsItem): Promise<void> {
  openError.value = ''
  activeItem.value = item
  detailLoading.value = false
  const seq = ++detailSeq
  if (item.summary && item.source !== 'gamersky') {
    return
  }
  detailLoading.value = true
  const summary = await loadNewsSummary(item)
  if (seq !== detailSeq || activeItem.value?.id !== item.id) {
    return
  }
  detailLoading.value = false
  const updated = { ...item, summary: summary || item.summary, image: item.image || '' }
  activeItem.value = updated
  items.value = items.value.map((entry) => (entry.id === item.id ? updated : entry))
  writeNewsCache(items.value)
}

function closeModal(): void {
  detailSeq += 1
  detailLoading.value = false
  activeItem.value = null
  openError.value = ''
}

async function readOriginal(item: NewsItem): Promise<void> {
  openError.value = ''
  const opened = await openExternalUrl(item.url)
  if (!opened) {
    openError.value = '无法打开浏览器'
  }
}

function openTutorial(entry: TutorialEntry): void {
  openError.value = ''
  tutorialDetail.value = entry
}

function closeTutorial(): void {
  tutorialDetail.value = null
  openError.value = ''
}

async function openTutorialSource(entry: TutorialEntry): Promise<void> {
  openError.value = ''
  const opened = await openExternalUrl(entry.url)
  if (!opened) {
    openError.value = '无法打开浏览器'
  }
}

function isNewItem(item: NewsItem): boolean {
  return Boolean(newItemIds.value[item.id])
}

function submitSearch(): void {
  if (activeTab.value === 'wiki') {
    void runWikiLiveSearch()
  }
}

function resetWikiLive(): void {
  wikiSearchToken += 1
  liveWiki.value = []
  liveMcmod.value = []
  liveWeb.value = []
  liveVisibleCount.value = 24
  wikiLiveLoading.value = false
  wikiLiveError.value = ''
}

function onSearchInput(): void {
  if (wikiSearchTimer !== undefined) {
    clearTimeout(wikiSearchTimer)
    wikiSearchTimer = undefined
  }
  if (activeTab.value !== 'wiki') {
    return
  }
  resetWikiLive()
  if (!hasWikiSearch.value) {
    return
  }
  wikiLiveLoading.value = true
  wikiSearchTimer = setTimeout(() => {
    wikiSearchTimer = undefined
    if (hasWikiSearch.value) {
      void runWikiLiveSearch()
    }
  }, 180)
}

function clearSearch(): void {
  searchQuery.value = ''
  wikiSearchToken += 1
  liveWiki.value = []
  liveMcmod.value = []
  liveWeb.value = []
  liveVisibleCount.value = 24
  wikiLiveLoading.value = false
  wikiLiveError.value = ''
}

async function runWikiLiveSearch(): Promise<void> {
  if (wikiSearchTimer !== undefined) {
    clearTimeout(wikiSearchTimer)
    wikiSearchTimer = undefined
  }
  const query = searchQuery.value.trim()
  const token = ++wikiSearchToken
  if (!query) {
    liveWiki.value = []
    liveMcmod.value = []
    liveWeb.value = []
    liveVisibleCount.value = 24
    wikiLiveLoading.value = false
    wikiLiveError.value = ''
    return
  }
  if (!client.isOnline.value) {
    resetWikiLive()
    wikiLiveError.value = '当前无网络，仅显示本地教程'
    return
  }
  wikiLiveLoading.value = true
  wikiLiveError.value = ''
  liveWeb.value = []
  liveVisibleCount.value = 24
  const [wikiResult, mcmodResult] = await Promise.allSettled([
    searchWikiLive(query),
    searchMcmodLive(query),
  ])
  if (token !== wikiSearchToken) {
    return
  }
  let encyclopediaFailed = 0
  if (wikiResult.status === 'fulfilled') {
    liveWiki.value = wikiResult.value
  } else {
    liveWiki.value = []
    encyclopediaFailed += 1
  }
  if (mcmodResult.status === 'fulfilled') {
    liveMcmod.value = mcmodResult.value
  } else {
    liveMcmod.value = []
    encyclopediaFailed += 1
  }
  const officialCount = liveWiki.value.length + liveMcmod.value.length
  if (officialCount < 10 || !hasStrongTutorialMatch([...liveWiki.value, ...liveMcmod.value], query)) {
    const webResult = await Promise.allSettled([searchBingLive(query)])
    if (token !== wikiSearchToken) {
      return
    }
    liveWeb.value = webResult[0].status === 'fulfilled' ? webResult[0].value : []
  }
  wikiLiveLoading.value = false
  if (liveWeb.value.length === 0) {
    if (encyclopediaFailed === 2) wikiLiveError.value = '百科同步失败，请稍后再试'
    else if (encyclopediaFailed === 1) wikiLiveError.value = '部分百科来源暂时不可用'
    else wikiLiveError.value = ''
  } else {
    wikiLiveError.value = ''
  }
}

function selectTab(tab: NewsTab): void {
  if (activeTab.value === tab) {
    return
  }
  activeTab.value = tab
  openError.value = ''
  if (tab === 'wiki') {
    if (hasWikiSearch.value) {
      void runWikiLiveSearch()
    }
  } else {
    if (wikiSearchTimer !== undefined) {
      clearTimeout(wikiSearchTimer)
      wikiSearchTimer = undefined
    }
    resetWikiLive()
    void nextTick(() => revealNews())
  }
}

function selectTutorialCategory(category: 'all' | TutorialCategory): void {
  tutorialCategory.value = category
}

function handleKeydown(event: KeyboardEvent): void {
  if (client.activeNav.value !== 'news') return
  if (event.key === 'Escape' && activeItem.value) {
    closeModal()
  } else if (event.key === 'Escape' && tutorialDetail.value) {
    closeTutorial()
  }
}

watch(
  () => client.activeNav.value,
  (next) => {
    if (next !== 'news' && activeItem.value) {
      closeModal()
    }
    if (next !== 'news' && tutorialDetail.value) {
      closeTutorial()
    }
    if (next === 'news') {
      revealNews()
      if (client.isOnline.value) {
        void load({ silent: true })
      }
    }
  },
)

watch(
  () => client.isOnline.value,
  (online) => {
    if (!online) {
      requestSeq += 1
      loading.value = false
      loadError.value = ''
      items.value = []
      partial.value = false
      resetWikiLive()
      if (activeTab.value === 'wiki' && hasWikiSearch.value) {
        wikiLiveError.value = '当前无网络，仅显示本地教程'
      }
      return
    }
    void load()
    if (activeTab.value === 'wiki' && hasWikiSearch.value) {
      void runWikiLiveSearch()
    }
  },
)

watch([sourceFilter, categoryFilter], () => {
  newsViewState.scrollTop = 0
  if (feedRef.value) {
    feedRef.value.scrollTop = 0
  }
  void nextTick(() => revealNews())
})

watch(activeTab, () => {
  newsViewState.scrollTop = 0
  if (feedRef.value) {
    feedRef.value.scrollTop = 0
  }
})

function restoreScroll(): void {
  void nextTick(() => {
    if (feedRef.value) {
      feedRef.value.scrollTop = newsViewState.scrollTop
    }
  })
}

onMounted(() => {
  window.addEventListener('keydown', handleKeydown)
  startAutoUpdate()
  if (!client.isOnline.value) {
    loading.value = false
    void client.refreshNetworkStatus()
    return
  }
  const cached = readNewsCache()
  if (cached) {
    items.value = cached.items
    updatedAt.value = formatClock(new Date(cached.savedAt))
    loading.value = false
    restoreScroll()
    if (client.activeNav.value === 'news') {
      revealNews()
    }
    void load({ silent: true })
    return
  }
  void load()
})

onBeforeUnmount(() => {
  window.removeEventListener('keydown', handleKeydown)
  if (feedRef.value) {
    newsViewState.scrollTop = feedRef.value.scrollTop
  }
  if (autoTimer !== undefined) {
    window.clearInterval(autoTimer)
    autoTimer = undefined
  }
  if (wikiSearchTimer !== undefined) {
    clearTimeout(wikiSearchTimer)
    wikiSearchTimer = undefined
  }
  if (newNoticeTimer !== undefined) {
    clearTimeout(newNoticeTimer)
    newNoticeTimer = undefined
  }
  requestSeq += 1
  wikiSearchToken += 1
})
</script>

<template>
  <section class="news-page" aria-label="资讯">
    <Transition name="news-state" mode="out-in" @after-enter="handleContentShown">
      <div v-if="viewState === 'loading'" key="loading" class="news-center">
        <PageLoading />
      </div>

      <div v-else-if="viewState === 'offline'" key="offline" class="news-center news-center--state" role="alert">
        <span class="news-state__icon"><AclIcon name="globe_20_regular" :size="24" /></span>
        <strong>当前无网络</strong>
        <button type="button" class="news-state__button" @click="retryNews">重试</button>
      </div>

      <div v-else-if="viewState === 'error'" key="error" class="news-center news-center--state" role="alert">
        <span class="news-state__icon news-state__icon--error"><AclIcon name="info_16_regular" :size="24" /></span>
        <strong>加载失败</strong>
        <button type="button" class="news-state__button" @click="retryNews">重试</button>
      </div>

      <div v-else key="content" class="news-content">
        <header class="news-bar">
          <div class="news-bar__lead">
            <div class="news-tabs" role="tablist" aria-label="资讯与百科">
              <button
                type="button"
                role="tab"
                class="news-tab"
                :class="{ 'is-active': activeTab === 'news' }"
                :aria-selected="activeTab === 'news'"
                @click="selectTab('news')"
              >
                资讯
              </button>
              <button
                type="button"
                role="tab"
                class="news-tab"
                :class="{ 'is-active': activeTab === 'wiki' }"
                :aria-selected="activeTab === 'wiki'"
                @click="selectTab('wiki')"
              >
                百科
              </button>
            </div>
            <div v-if="activeTab === 'news'" class="news-bar__filters">
              <AclSelect v-model="sourceFilter" :options="sourceOptions" prefix="来源" label="内容来源" auto />
              <AclSelect v-model="categoryFilter" :options="categoryOptions" prefix="分类" label="内容分类" auto />
              <AclSelect v-model="timeRange" :options="timeOptions" prefix="时间" label="时间范围" auto data-news-time />
            </div>
          </div>
          <form class="news-search" role="search" @submit.prevent="submitSearch">
            <AclIcon name="search_24_regular" :size="15" />
            <input
              v-model="searchQuery"
              class="news-search__input"
              type="search"
              :placeholder="activeTab === 'news' ? '搜索资讯' : '搜索您的 Minecraft 一切疑难问题'"
              :aria-label="activeTab === 'news' ? '搜索资讯' : '搜索百科与教程'"
              spellcheck="false"
              @input="onSearchInput"
            />
            <button
              v-if="searchQuery"
              type="button"
              class="news-search__clear"
              aria-label="清除搜索"
              @click="clearSearch"
            >
              <AclIcon name="dismiss_16_regular" :size="12" />
            </button>
          </form>
          <div class="news-bar__actions">
            <Transition name="news-fade">
              <span v-if="updateNotice" class="news-updated-badge">{{ updateNotice }}</span>
            </Transition>
            <span v-if="updatedAt" class="news-updated">{{ updatedAt }} 更新<template v-if="partial">，部分来源未更新</template></span>
          </div>
        </header>

        <div v-if="activeTab === 'news'" ref="feedRef" class="news-feed">
          <div v-if="filteredItems.length === 0 && searchQuery.trim()" class="news-state">
            <span class="news-state__icon"><AclIcon name="search_24_regular" :size="22" /></span>
            <strong>没有找到相关资讯</strong>
            <span class="news-state__hint">可以切换到百科搜索教程，例如“红石”“刷石机”“模组制作”</span>
            <div class="news-state__actions">
              <button type="button" class="news-state__button" @click="clearSearch">清除搜索</button>
              <button type="button" class="news-state__button" @click="selectTab('wiki')">去百科看看</button>
            </div>
          </div>

          <div v-else-if="filteredItems.length === 0" class="news-state">
            <span class="news-state__icon"><AclIcon name="news_24_regular" :size="22" /></span>
            <strong>暂无相关资讯</strong>
            <button type="button" class="news-state__button" @click="sourceFilter = 'all'; categoryFilter = 'all'; timeRange = '3m'">查看全部</button>
          </div>

          <div v-else :key="`feed:${sourceFilter}:${categoryFilter}:${timeRange}:${searchQuery}`" class="news-columns">
            <div v-for="(column, columnIndex) in columns" :key="columnIndex" class="news-column">
              <article
                v-for="card in column"
                :key="card.item.id"
                class="news-card"
                :class="[card.image ? 'has-image' : 'is-text', `news-card--${card.item.category}`, { 'is-tall': card.tall }]"
                :data-reveal-index="card.order"
                tabindex="0"
                role="button"
                :aria-label="`${card.item.categoryLabel}：${card.item.title}`"
                @click="openItem(card.item)"
                @keydown.enter.prevent="openItem(card.item)"
                @keydown.space.prevent="openItem(card.item)"
              >
                <img
                  v-if="card.image"
                  class="news-card__image"
                  :src="card.item.image"
                  :alt="card.item.title"
                  loading="lazy"
                  referrerpolicy="no-referrer"
                  draggable="false"
                  @load="markImageLoaded"
                  @error="markImageFailed(card.item)"
                />
                <span v-else class="news-card__texture" aria-hidden="true" />
                <span v-if="card.image" class="news-card__shade" aria-hidden="true" />
                <div class="news-card__top">
                  <span :class="`news-chip news-chip--category news-chip--${card.item.category}`">{{ card.item.categoryLabel }}</span>
                  <span class="news-card__meta">
                    <span v-if="isNewItem(card.item)" class="news-card__new">新</span>
                    <span class="news-card__date">{{ card.item.date }}</span>
                  </span>
                </div>
                <div class="news-card__body">
                  <h3 class="news-card__title">{{ card.item.title }}</h3>
                  <span class="news-card__source">{{ card.item.sourceLabel }}</span>
                </div>
              </article>
            </div>
          </div>
        </div>

        <div v-else class="news-feed wiki-feed">
          <div class="wiki-categories" role="group" aria-label="教程分类">
            <button
              v-for="option in tutorialCategoryOptions"
              :key="option.value"
              type="button"
              class="wiki-category"
              :class="{ 'is-active': tutorialCategory === option.value }"
              :aria-pressed="tutorialCategory === option.value"
              @click="selectTutorialCategory(option.value)"
            >
              {{ option.label }}
            </button>
          </div>

          <section v-if="hasWikiSearch" class="wiki-section" aria-label="搜索结果">
            <header class="wiki-section__head">
              <h3>搜索结果</h3>
              <span v-if="wikiLiveLoading" class="wiki-sync">正在搜索</span>
              <span v-else-if="wikiLiveError" class="wiki-sync wiki-sync--error">{{ wikiLiveError }}</span>
            </header>
            <div v-if="wikiLiveLoading" class="wiki-live-grid">
              <div v-for="index in 4" :key="index" class="wiki-live-card wiki-live-card--skeleton">
                <span class="acl-skeleton" />
                <span class="acl-skeleton" />
                <span class="acl-skeleton" />
              </div>
            </div>
            <div v-else-if="hasLiveResults" class="wiki-live-grid">
              <button
                v-for="entry in liveResults.slice(0, liveVisibleCount)"
                :key="entry.id"
                type="button"
                class="wiki-live-card"
                @click="openTutorial(entry)"
              >
                <span class="wiki-live-card__head">
                  <span class="wiki-chip">{{ entry.sourceLabel }}</span>
                </span>
                <strong>{{ entry.title }}</strong>
                <p>{{ entry.summary }}</p>
              </button>
            </div>
            <div v-else-if="localTutorials.length === 0" class="wiki-empty">
              <strong>没有找到相关结果</strong>
              <p>换个关键词试试，例如“石镐”“红石”“刷铁机”。</p>
            </div>
            <div v-if="hasLiveResults && liveResults.length > liveVisibleCount" class="wiki-more">
              <button type="button" class="wiki-more-button" @click="liveVisibleCount += 24">
                显示更多（还有 {{ liveResults.length - liveVisibleCount }} 条）
              </button>
            </div>
          </section>

          <section v-if="hasWikiSearch && localTutorials.length > 0" class="wiki-section" aria-label="本地教程结果">
            <header class="wiki-section__head">
              <h3>教程</h3>
              <span>{{ `匹配“${searchQuery.trim()}”` }}</span>
            </header>
            <div class="wiki-grid">
              <button
                v-for="entry in visibleLocalTutorials"
                :key="entry.id"
                type="button"
                class="wiki-card"
                @click="openTutorial(entry)"
              >
                <span class="wiki-card__top">
                  <span class="wiki-chip">{{ entry.categoryLabel }}</span>
                  <span class="wiki-card__source">{{ entry.sourceLabel }}</span>
                </span>
                <strong>{{ entry.title }}</strong>
                <p>{{ entry.summary }}</p>
                <ol v-if="entry.steps.length > 0" class="wiki-card__steps">
                  <li v-for="step in entry.steps.slice(0, 2)" :key="step">{{ step }}</li>
                </ol>
              </button>
            </div>
            <div v-if="localTutorials.length > localVisibleCount" class="wiki-more">
              <button class="wiki-more-button" type="button" @click="showMoreLocalTutorials">
                显示更多（还有 {{ localTutorials.length - localVisibleCount }} 条）
              </button>
            </div>
          </section>

          <section v-if="!hasWikiSearch" class="wiki-section" aria-label="推荐教程">
            <header class="wiki-section__head">
              <h3>{{ tutorialCategory === 'all' ? '推荐教程' : tutorialCategory === 'recipe' ? '合成配方' : `${tutorialCategoryOptions.find((item) => item.value === tutorialCategory)?.label}教程` }}</h3>
              <span>{{ tutorialCategory === 'recipe' ? `共 ${localTutorials.length} 条合成配方` : 'Minecraft Wiki · MC 百科' }}</span>
            </header>
            <div class="wiki-grid">
              <button
                v-for="entry in visibleLocalTutorials"
                :key="entry.id"
                type="button"
                class="wiki-card"
                @click="openTutorial(entry)"
              >
                <span class="wiki-card__top">
                  <span class="wiki-chip">{{ entry.categoryLabel }}</span>
                  <span class="wiki-card__source">{{ entry.sourceLabel }}</span>
                </span>
                <strong>{{ entry.title }}</strong>
                <p>{{ entry.summary }}</p>
                <ol v-if="entry.steps.length > 0" class="wiki-card__steps">
                  <li v-for="step in entry.steps.slice(0, 2)" :key="step">{{ step }}</li>
                </ol>
              </button>
            </div>
            <div v-if="localTutorials.length > localVisibleCount" class="wiki-more">
              <button class="wiki-more-button" type="button" @click="showMoreLocalTutorials">
                显示更多（还有 {{ localTutorials.length - localVisibleCount }} 条）
              </button>
            </div>
          </section>
        </div>
      </div>
    </Transition>

    <Transition name="news-modal">
      <div v-if="activeItem" class="news-modal" role="dialog" aria-modal="true" aria-label="资讯详情" @click.self="closeModal">
        <section class="news-dialog">
          <button class="news-dialog__close" type="button" aria-label="关闭" @pointerdown.stop @click.stop="closeModal">
            <AclIcon name="dismiss_24_regular" :size="17" />
          </button>
          <div class="news-dialog__hero" :class="{ 'has-image': hasCover(activeItem) }">
            <img
              v-if="hasCover(activeItem)"
              class="news-dialog__image"
              :src="activeItem.image"
              :alt="activeItem.title"
              referrerpolicy="no-referrer"
              draggable="false"
              @load="markImageLoaded"
              @error="markImageFailed(activeItem)"
            />
            <span class="news-dialog__shade" aria-hidden="true" />
            <div class="news-dialog__heading">
              <div class="news-dialog__meta">
                <span :class="`news-chip news-chip--category news-chip--${activeItem.category}`">{{ activeItem.categoryLabel }}</span>
                <span class="news-chip news-chip--date">
                  <AclIcon name="calendar_24_regular" :size="11" />
                  {{ activeItem.date }}
                </span>
                <span class="news-chip news-chip--source">{{ activeItem.sourceLabel }}</span>
              </div>
              <h2>{{ activeItem.title }}</h2>
            </div>
          </div>
          <div class="news-dialog__content" :aria-busy="detailLoading">
            <Transition name="news-fade" mode="out-in">
              <p v-if="detailLoading" key="loading" class="news-dialog__loading">正在加载</p>
              <p v-else-if="activeItem.summary" key="summary">{{ activeItem.summary }}</p>
              <p v-else key="empty" class="news-dialog__loading">这条资讯没有摘要，点击阅读原文查看完整内容。</p>
            </Transition>
            <p v-if="openError" class="news-dialog__error" role="alert">{{ openError }}</p>
          </div>
          <footer class="news-dialog__footer">
            <button class="news-dialog__button" type="button" @click="closeModal">关闭</button>
            <button class="news-dialog__button news-dialog__button--primary" type="button" @click="readOriginal(activeItem)">
              阅读原文
              <AclIcon name="arrow_up_right_24_regular" :size="14" />
            </button>
          </footer>
        </section>
      </div>
    </Transition>

    <Transition name="news-modal">
      <div v-if="tutorialDetail" class="news-modal" role="dialog" aria-modal="true" aria-label="教程详情" @click.self="closeTutorial">
        <section class="news-dialog wiki-dialog">
          <button class="news-dialog__close" type="button" aria-label="关闭" @pointerdown.stop @click.stop="closeTutorial">
            <AclIcon name="dismiss_24_regular" :size="17" />
          </button>
          <header class="wiki-dialog__head">
            <span class="wiki-chip">{{ tutorialDetail.categoryLabel }}</span>
            <span class="wiki-card__source">{{ tutorialDetail.sourceLabel }}</span>
            <h2>{{ tutorialDetail.title }}</h2>
            <p>{{ tutorialDetail.summary }}</p>
          </header>
          <div class="news-dialog__content wiki-dialog__content">
            <div v-if="tutorialDetail.recipe" class="wiki-recipe">
              <div class="wiki-recipe__head">
                <span>{{ tutorialDetail.recipe.station }}</span>
                <span>{{ tutorialDetail.recipe.kind === 'shaped' ? '有序合成' : tutorialDetail.recipe.kind === 'shapeless' ? '无序合成' : tutorialDetail.recipe.kind === 'cooking' ? '烧炼' : tutorialDetail.recipe.kind === 'stonecutting' ? '切石' : '锻造升级' }}</span>
              </div>
              <div v-if="tutorialDetail.recipe.kind === 'shaped' && tutorialDetail.recipe.grid" class="wiki-recipe__body">
                <div class="wiki-recipe__grid">
                  <span v-for="(cell, cellIndex) in tutorialDetail.recipe.grid" :key="cellIndex" class="wiki-recipe__cell" :class="{ 'is-empty': !cell }">{{ cell || '' }}</span>
                </div>
                <span class="wiki-recipe__arrow" aria-hidden="true">→</span>
                <div class="wiki-recipe__output">
                  <strong>{{ tutorialDetail.title.replace('的合成与制作', '') }}</strong>
                  <span>× {{ tutorialDetail.recipe.outputCount }}</span>
                </div>
              </div>
              <div class="wiki-recipe__ingredients">
                <span v-for="(ingredient, ingredientIndex) in tutorialDetail.recipe.ingredients" :key="`${ingredient[0]}-${ingredientIndex}`">
                  {{ ingredient[0] }} × {{ ingredient[1] }}
                </span>
              </div>
            </div>
            <ol v-if="tutorialDetail.steps.length > 0" class="wiki-dialog__steps">
              <li v-for="(step, index) in tutorialDetail.steps" :key="step">
                <span>{{ index + 1 }}</span>
                <p>{{ step }}</p>
              </li>
            </ol>
            <p v-else class="news-dialog__loading">该词条来自 {{ tutorialDetail.sourceLabel }}，点击下方按钮打开来源查看完整内容。</p>
            <p v-if="openError" class="news-dialog__error" role="alert">{{ openError }}</p>
          </div>
          <footer class="news-dialog__footer">
            <button class="news-dialog__button" type="button" @click="closeTutorial">关闭</button>
            <button class="news-dialog__button news-dialog__button--primary" type="button" @click="openTutorialSource(tutorialDetail)">
              打开来源
              <AclIcon name="arrow_up_right_24_regular" :size="14" />
            </button>
          </footer>
        </section>
      </div>
    </Transition>
  </section>
</template>

<style scoped>
.news-page {
  display: flex;
  flex-direction: column;
  gap: 12px;
  width: 100%;
  height: 100%;
  padding: 6px 30px 0;
  box-sizing: border-box;
}

.news-content {
  display: flex;
  flex: 1;
  flex-direction: column;
  gap: 12px;
  min-height: 0;
}

.news-center {
  display: flex;
  flex: 1;
  flex-direction: column;
  align-items: center;
  justify-content: center;
  min-height: 0;
}

.news-center--state {
  gap: 6px;
}

.news-bar {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 14px;
  min-height: 44px;
  padding: 5px 6px 5px 10px;
  border: 1px solid var(--border);
  border-radius: 13px;
  background: color-mix(in srgb, var(--surface) 90%, transparent);
  box-shadow: 0 12px 28px -24px var(--shadow);
}

.news-bar__filters {
  display: flex;
  align-items: center;
  gap: 4px;
  min-width: 0;
}

.news-bar__actions {
  display: flex;
  align-items: center;
  gap: 10px;
  min-width: 0;
  padding-right: 4px;
}

.news-updated {
  color: var(--text-3);
  font-size: 11px;
  font-weight: 600;
  white-space: nowrap;
}

.news-partial {
  display: inline-flex;
  align-items: center;
  height: 22px;
  padding: 0 8px;
  border-radius: 999px;
  background: color-mix(in srgb, var(--danger) 12%, transparent);
  color: var(--danger);
  font-size: 10.5px;
  font-weight: 700;
  white-space: nowrap;
}

.news-refresh {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  width: 32px;
  height: 32px;
  border: 1px solid var(--border);
  border-radius: 9px;
  background: var(--surface-2);
  color: var(--text-2);
  cursor: pointer;
  transition: background 140ms ease, color 140ms ease, transform 140ms var(--ease-out);
}

.news-refresh:hover:not(:disabled) {
  background: var(--accent-soft);
  color: var(--accent-strong);
}

.news-refresh:active:not(:disabled) {
  transform: scale(0.94);
}

.news-refresh:disabled {
  cursor: default;
  opacity: 0.65;
}

.news-refresh.is-spinning .acl-icon {
  animation: news-spin 900ms linear infinite;
}

.news-feed {
  display: flex;
  flex: 1;
  flex-direction: column;
  width: 100%;
  min-width: 0;
  min-height: 0;
  box-sizing: border-box;
  overflow-x: hidden;
  overflow-y: auto;
  padding: 2px 8px 14px 2px;
  scrollbar-color: color-mix(in srgb, var(--text-3) 34%, transparent) transparent;
  scrollbar-width: thin;
}

.news-feed::-webkit-scrollbar {
  width: 7px;
}

.news-feed::-webkit-scrollbar-thumb {
  border-radius: 999px;
  background: color-mix(in srgb, var(--text-3) 30%, transparent);
}

.news-columns {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 14px;
  align-items: start;
}

.news-column {
  display: flex;
  flex-direction: column;
  gap: 14px;
  min-width: 0;
}

.news-card {
  position: relative;
  display: flex;
  flex-direction: column;
  justify-content: space-between;
  min-height: 252px;
  padding: 14px 16px 16px;
  overflow: hidden;
  border: 1px solid rgba(255, 255, 255, 0.09);
  border-radius: 14px;
  background: #1c1e21;
  box-shadow: 0 18px 34px -26px rgba(0, 0, 0, 0.62);
  box-sizing: border-box;
  color: #fff;
  cursor: pointer;
  isolation: isolate;
  transition: transform 200ms var(--ease-out), box-shadow 200ms ease;
}

.news-card.is-tall {
  min-height: 372px;
}

.news-card.is-text {
  min-height: 246px;
  background: linear-gradient(150deg, #35453c 0%, #26322c 48%, #18201c 100%);
  border-color: rgba(255, 255, 255, 0.1);
}

.news-card--flash.is-text {
  background: linear-gradient(150deg, #423a29 0%, #2d2a20 48%, #1b1a15 100%);
}

.news-card--bedrock.is-text {
  background: linear-gradient(150deg, #323d47 0%, #242c34 48%, #171b20 100%);
}

.news-card--java.is-text {
  background: linear-gradient(150deg, #34463d 0%, #25332c 48%, #171f1b 100%);
}

.news-card.is-text.is-tall {
  min-height: 330px;
}

.news-card:hover {
  transform: translateY(-2px);
  box-shadow: 0 24px 42px -24px rgba(0, 0, 0, 0.72);
}

.news-card:focus-visible {
  outline: 2px solid var(--focus-ring);
  outline-offset: 2px;
}

.news-card__image {
  position: absolute;
  inset: 0;
  z-index: 0;
  width: 100%;
  height: 100%;
  object-fit: cover;
  opacity: 0;
  user-select: none;
  transition: transform 560ms var(--ease-out), opacity 320ms ease;
}

.news-card__image.is-loaded {
  opacity: 1;
}

.news-card:hover .news-card__image {
  transform: scale(1.035);
}

.news-card__texture {
  position: absolute;
  inset: 0;
  z-index: 0;
  background-image:
    radial-gradient(circle at 1px 1px, rgba(255, 255, 255, 0.08) 1px, transparent 1.2px),
    radial-gradient(ellipse 72% 62% at 88% 0%, rgba(102, 190, 128, 0.22) 0%, transparent 66%);
  background-size: 17px 17px, auto;
  opacity: 0.9;
}

.news-card--flash .news-card__texture {
  background-image:
    radial-gradient(circle at 1px 1px, rgba(255, 255, 255, 0.08) 1px, transparent 1.2px),
    radial-gradient(ellipse 72% 62% at 88% 0%, rgba(214, 158, 72, 0.22) 0%, transparent 66%);
}

.news-card--bedrock .news-card__texture {
  background-image:
    radial-gradient(circle at 1px 1px, rgba(255, 255, 255, 0.08) 1px, transparent 1.2px),
    radial-gradient(ellipse 72% 62% at 88% 0%, rgba(108, 136, 214, 0.22) 0%, transparent 66%);
}

.news-card__shade {
  position: absolute;
  inset: 0;
  z-index: 1;
  background: linear-gradient(180deg, rgba(8, 10, 12, 0.52) 0%, rgba(8, 10, 12, 0.14) 24%, rgba(8, 10, 12, 0) 40%, rgba(8, 10, 12, 0.56) 68%, rgba(8, 10, 12, 0.92) 100%);
}

.news-card__top {
  position: relative;
  z-index: 2;
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 8px;
  min-width: 0;
}

.news-card__date {
  display: inline-flex;
  align-items: center;
  height: 22px;
  padding: 0 8px;
  border-radius: 6px;
  background: rgba(9, 11, 13, 0.68);
  color: rgba(255, 255, 255, 0.88);
  font-size: 10.5px;
  font-weight: 650;
  white-space: nowrap;
}

.news-card__body {
  position: relative;
  z-index: 2;
  display: flex;
  flex-direction: column;
  gap: 8px;
  min-width: 0;
}

.news-card__source {
  color: rgba(255, 255, 255, 0.7);
  font-size: 11px;
  font-weight: 600;
  letter-spacing: 0.02em;
}

.news-card__title {
  display: -webkit-box;
  margin: 0;
  overflow: hidden;
  color: #fff;
  font-family: var(--font-display);
  font-size: 20px;
  font-weight: 800;
  line-height: 1.24;
  letter-spacing: -0.012em;
  text-overflow: ellipsis;
  text-shadow: 0 2px 18px rgba(0, 0, 0, 0.4);
  -webkit-box-orient: vertical;
  -webkit-line-clamp: 3;
}

.news-card.is-tall .news-card__title {
  font-size: 30px;
  line-height: 1.17;
  -webkit-line-clamp: 4;
}

.news-card.is-text .news-card__title {
  font-size: 19px;
  -webkit-line-clamp: 4;
}

.news-dialog__meta {
  display: flex;
  flex-wrap: wrap;
  align-items: center;
  gap: 5px;
}

.news-chip {
  display: inline-flex;
  align-items: center;
  gap: 4px;
  height: 22px;
  padding: 0 8px;
  border-radius: 5px;
  font-size: 10.5px;
  font-weight: 700;
  line-height: 1;
  white-space: nowrap;
}

.news-chip--category {
  background: #2f90d8;
  color: #fff;
  box-shadow: inset 0 0 0 1px rgba(255, 255, 255, 0.12);
}

.news-chip--news {
  background: #2f90d8;
}

.news-chip--java {
  background: #41955f;
}

.news-chip--bedrock {
  background: #5c70c4;
}

.news-chip--flash {
  background: #b98231;
}

.news-chip--date {
  background: rgba(28, 43, 58, 0.78);
  color: #d9ecfa;
  box-shadow: inset 0 0 0 1px rgba(120, 190, 240, 0.22);
}

.news-chip--source {
  background: #f1f3f5;
  color: #1c2024;
  box-shadow: 0 1px 0 rgba(0, 0, 0, 0.16);
}

.news-state-enter-active,
.news-state-leave-active {
  transition: opacity 160ms ease;
}

.news-state-enter-from,
.news-state-leave-to {
  opacity: 0;
}

.news-content.news-state-enter-active,
.news-content.news-state-leave-active {
  transition: none;
}

.news-fade-enter-active {
  transition: opacity 240ms ease, transform 240ms var(--ease-out);
}

.news-fade-leave-active {
  transition: opacity 140ms ease;
}

.news-fade-enter-from {
  opacity: 0;
  transform: translateY(5px);
}

.news-fade-leave-to {
  opacity: 0;
}

.news-state {
  display: flex;
  flex-direction: column;
  align-items: center;
  justify-content: center;
  gap: 6px;
  min-height: 320px;
  padding: 36px;
  border: 1px solid var(--border);
  border-radius: 16px;
  background: color-mix(in srgb, var(--surface) 82%, transparent);
  color: var(--text-2);
  text-align: center;
}

.news-state__icon {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  width: 48px;
  height: 48px;
  margin-bottom: 6px;
  border-radius: 14px;
  background: var(--surface-2);
  color: var(--text-3);
}

.news-state strong,
.news-center strong {
  color: var(--text);
  font-size: 15px;
  font-weight: 750;
}

.news-state__icon--error {
  background: var(--danger-soft);
  color: var(--danger);
}

.news-state p {
  margin: 0;
  font-size: 12px;
}

.news-state__button {
  height: 34px;
  margin-top: 10px;
  padding: 0 16px;
  border: 0;
  border-radius: 9px;
  background: var(--accent);
  color: var(--accent-contrast);
  font: inherit;
  font-size: 12px;
  font-weight: 700;
  cursor: pointer;
}

.news-modal {
  position: fixed;
  inset: 0;
  z-index: 160;
  display: flex;
  align-items: center;
  justify-content: center;
  padding: 32px;
  background: rgba(12, 15, 18, 0.62);
}

.news-dialog {
  position: relative;
  display: flex;
  flex-direction: column;
  width: min(680px, 100%);
  max-height: 84vh;
  overflow: hidden;
  border: 1px solid var(--border);
  border-radius: 18px;
  background: var(--surface);
  box-shadow: 0 36px 90px -32px rgba(0, 0, 0, 0.62);
}

.news-dialog__close {
  position: absolute;
  top: 12px;
  right: 12px;
  z-index: 3;
  display: inline-flex;
  align-items: center;
  justify-content: center;
  width: 32px;
  height: 32px;
  border: 0;
  border-radius: 9px;
  background: rgba(12, 14, 16, 0.66);
  color: #fff;
  cursor: pointer;
  transition: background 140ms ease, transform 140ms var(--ease-out);
}

.news-dialog__close:hover {
  background: rgba(12, 14, 16, 0.78);
}

.news-dialog__close:active {
  transform: scale(0.94);
}

.news-dialog__hero {
  position: relative;
  display: flex;
  flex-direction: column;
  justify-content: flex-end;
  min-height: 210px;
  padding: 22px 24px 20px;
  overflow: hidden;
  background: linear-gradient(150deg, #34383d 0%, #232629 52%, #17191b 100%);
  color: #fff;
}

.news-dialog__hero.has-image {
  min-height: 250px;
}

.news-dialog__image {
  position: absolute;
  inset: 0;
  width: 100%;
  height: 100%;
  object-fit: cover;
  opacity: 0;
  transition: opacity 220ms ease;
}

.news-dialog__image.is-loaded {
  opacity: 1;
}

.news-dialog__shade {
  position: absolute;
  inset: 0;
  background: linear-gradient(180deg, rgba(8, 10, 12, 0.25) 0%, rgba(8, 10, 12, 0.1) 36%, rgba(8, 10, 12, 0.78) 78%, rgba(8, 10, 12, 0.94) 100%);
}

.news-dialog__heading {
  position: relative;
  z-index: 1;
  display: flex;
  flex-direction: column;
  gap: 10px;
  padding-right: 32px;
}

.news-dialog__heading h2 {
  margin: 0;
  color: #fff;
  font-family: var(--font-display);
  font-size: 25px;
  font-weight: 800;
  line-height: 1.24;
  letter-spacing: -0.015em;
  text-shadow: 0 2px 16px rgba(0, 0, 0, 0.36);
}

.news-dialog__content {
  min-height: 72px;
  overflow-y: auto;
  padding: 18px 24px 8px;
}

.news-dialog__content p {
  margin: 0;
  color: var(--text-2);
  font-size: 13.5px;
  line-height: 1.8;
  white-space: pre-wrap;
  word-break: break-word;
}

.news-dialog__content p.news-dialog__loading {
  color: var(--text-3);
  font-size: 12.5px;
}

.news-dialog__content p.news-dialog__error {
  margin-top: 10px;
  color: var(--danger);
  font-size: 12px;
  font-weight: 650;
  white-space: normal;
}

.news-dialog__footer {
  display: flex;
  justify-content: flex-end;
  gap: 8px;
  padding: 16px 24px 20px;
}

.news-dialog__button {
  display: inline-flex;
  align-items: center;
  gap: 5px;
  height: 36px;
  padding: 0 16px;
  border: 1px solid var(--border);
  border-radius: 10px;
  background: var(--surface);
  color: var(--text-2);
  font: inherit;
  font-size: 12.5px;
  font-weight: 700;
  cursor: pointer;
  transition: background 140ms ease, transform 140ms var(--ease-out);
}

.news-dialog__button:hover {
  background: var(--surface-2);
}

.news-dialog__button:active {
  transform: scale(0.97);
}

.news-dialog__button--primary {
  border-color: transparent;
  background: var(--accent);
  color: var(--accent-contrast);
}

.news-dialog__button--primary:hover {
  background: var(--accent-strong);
}

.news-modal-enter-active,
.news-modal-leave-active {
  transition: opacity 160ms ease;
}

.news-modal-enter-active .news-dialog,
.news-modal-leave-active .news-dialog {
  transition: transform 200ms var(--ease-out), opacity 160ms ease;
}

.news-modal-enter-from,
.news-modal-leave-to {
  opacity: 0;
}

.news-modal-enter-from .news-dialog,
.news-modal-leave-to .news-dialog {
  opacity: 0;
  transform: translateY(10px) scale(0.985);
}

:global(.app-shell[data-motion='off']) .news-card,
:global(.app-shell[data-motion='off']) .news-card__image,
:global(.app-shell[data-motion='off']) .news-refresh .acl-icon,
:global(.app-shell[data-motion='off']) .news-loading__spinner,
:global(.app-shell[data-motion='off']) .news-fade-enter-active,
:global(.app-shell[data-motion='off']) .news-fade-leave-active {
  transition: none;
  animation: none;
}

@media (max-width: 1040px) {
  .news-page {
    padding: 6px 20px 0;
  }

  .news-card__title {
    font-size: 18px;
  }

  .news-card.is-tall .news-card__title {
    font-size: 24px;
  }
}

@keyframes news-spin {
  to {
    transform: rotate(360deg);
  }
}

.news-bar__lead {
  display: flex;
  align-items: center;
  gap: 10px;
  min-width: 0;
}

.news-tabs {
  display: inline-flex;
  flex: 0 0 auto;
  gap: 3px;
  padding: 3px;
  border-radius: 10px;
  background: var(--surface-2);
}

.news-tab {
  height: 30px;
  padding: 0 16px;
  border-radius: 8px;
  color: var(--text-2);
  font-size: 12px;
  font-weight: 700;
  transition: background 140ms ease, color 140ms ease;
}

.news-tab.is-active {
  background: var(--surface);
  color: var(--text);
  box-shadow: 0 1px 4px rgba(0, 0, 0, 0.08);
}

.news-search {
  display: flex;
  align-items: center;
  gap: 7px;
  flex: 1 1 220px;
  min-width: 160px;
  max-width: 420px;
  height: 34px;
  padding: 0 10px;
  border: 1px solid var(--border);
  border-radius: 10px;
  background: var(--surface-2);
  color: var(--text-3);
}

.news-search:focus-within {
  border-color: color-mix(in srgb, var(--accent) 48%, var(--border));
  background: var(--surface);
}

.news-search__input {
  flex: 1;
  min-width: 0;
  height: 100%;
  border: 0;
  outline: none;
  background: transparent;
  color: var(--text);
  font-size: 12px;
}

.news-search__clear {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  width: 20px;
  height: 20px;
  border-radius: 6px;
  color: var(--text-3);
}

.news-search__clear:hover {
  background: var(--border);
  color: var(--text);
}

.news-updated-badge {
  display: inline-flex;
  align-items: center;
  height: 24px;
  padding: 0 9px;
  border-radius: 999px;
  background: color-mix(in srgb, var(--accent) 14%, transparent);
  color: var(--accent-strong);
  font-size: 11px;
  font-weight: 700;
  white-space: nowrap;
}

.news-card__meta {
  display: inline-flex;
  align-items: center;
  gap: 5px;
}

.news-card__new {
  display: inline-flex;
  align-items: center;
  height: 22px;
  padding: 0 7px;
  border-radius: 6px;
  background: var(--accent);
  color: #fff;
  font-size: 10.5px;
  font-weight: 800;
}

.news-state__hint {
  max-width: 420px;
  color: var(--text-3);
  font-size: 12px;
  line-height: 1.5;
  text-align: center;
}

.news-state__actions {
  display: flex;
  align-items: center;
  gap: 8px;
}

.wiki-feed {
  gap: 14px;
  padding: 2px 8px 24px 2px;
}

.wiki-categories {
  position: sticky;
  top: 2px;
  z-index: 3;
  display: flex;
  flex-wrap: wrap;
  align-self: stretch;
  gap: 6px;
  width: 100%;
  max-width: 100%;
  box-sizing: border-box;
  padding: 5px 6px;
  border: 1px solid var(--border);
  border-radius: 13px;
  background: color-mix(in srgb, var(--surface) 90%, transparent);
  box-shadow: 0 8px 18px -16px var(--shadow);
  backdrop-filter: blur(10px);
}

.wiki-category {
  height: 30px;
  padding: 0 13px;
  border: 1px solid var(--border);
  border-radius: 9px;
  background: var(--surface);
  color: var(--text-2);
  font-size: 12px;
  font-weight: 650;
  transition: background 140ms ease, color 140ms ease, border-color 140ms ease;
}

.wiki-category:hover {
  background: var(--surface-2);
  color: var(--text);
}

.wiki-category.is-active {
  border-color: var(--accent);
  background: var(--accent);
  color: #fff;
}

.wiki-section {
  display: flex;
  flex-direction: column;
  gap: 10px;
}

.wiki-section__head {
  display: flex;
  align-items: baseline;
  justify-content: space-between;
  gap: 12px;
}

.wiki-section__head h3 {
  margin: 0;
  color: var(--text);
  font-family: var(--font-display);
  font-size: 15px;
  font-weight: 800;
}

.wiki-section__head span {
  color: var(--text-3);
  font-size: 11px;
  font-weight: 600;
}

.wiki-sync {
  color: var(--accent-strong) !important;
}

.wiki-sync--error {
  color: var(--danger) !important;
}

.wiki-grid,
.wiki-live-grid {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 12px;
  align-items: stretch;
}

.wiki-empty {
  display: flex;
  flex-direction: column;
  align-items: flex-start;
  gap: 6px;
  padding: 22px 4px 8px;
  color: var(--text-secondary);
}

.wiki-empty strong {
  font-size: 14px;
  font-weight: 600;
  color: var(--text-primary);
}

.wiki-empty p {
  margin: 0;
  font-size: 12.5px;
}

.wiki-more {
  display: flex;
  justify-content: center;
  margin-top: 14px;
}

.wiki-more-button {
  height: 34px;
  padding: 0 18px;
  border: 1px solid var(--border);
  border-radius: 10px;
  background: var(--surface);
  color: var(--text-2);
  font: inherit;
  font-size: 12px;
  font-weight: 650;
  cursor: pointer;
  transition: border-color 160ms ease, color 160ms ease, background 160ms ease;
}

.wiki-more-button:hover {
  border-color: color-mix(in srgb, var(--accent) 42%, var(--border));
  background: var(--accent-soft);
  color: var(--text);
}

.wiki-card,
.wiki-live-card {
  display: flex;
  flex-direction: column;
  gap: 8px;
  min-width: 0;
  padding: 15px 16px;
  border: 1px solid var(--border);
  border-radius: 14px;
  background: var(--surface);
  box-shadow: 0 14px 30px -26px var(--shadow);
  color: var(--text);
  text-align: left;
  transition: transform 180ms var(--ease-out), border-color 160ms ease, box-shadow 180ms ease;
}

.wiki-card:hover,
.wiki-live-card:hover {
  transform: translateY(-2px);
  border-color: color-mix(in srgb, var(--accent) 38%, var(--border));
  box-shadow: 0 20px 38px -26px var(--shadow);
}

.wiki-card__top,
.wiki-live-card__head {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 8px;
}

.wiki-chip {
  display: inline-flex;
  align-items: center;
  height: 22px;
  padding: 0 8px;
  border-radius: 6px;
  background: var(--accent-soft);
  color: var(--accent-strong);
  font-size: 10.5px;
  font-weight: 700;
  white-space: nowrap;
}

.wiki-chip--mcmod {
  background: color-mix(in srgb, #2f90d8 14%, transparent);
  color: #2374b5;
}

.wiki-chip--web {
  background: color-mix(in srgb, #2e9b63 14%, transparent);
  color: #22784b;
}

.wiki-card__source {
  color: var(--text-3);
  font-size: 10.5px;
  font-weight: 650;
}

.wiki-card strong,
.wiki-live-card strong {
  color: var(--text);
  font-family: var(--font-display);
  font-size: 15px;
  font-weight: 800;
  line-height: 1.35;
}

.wiki-card p,
.wiki-live-card p {
  margin: 0;
  color: var(--text-2);
  font-size: 12px;
  line-height: 1.6;
  display: -webkit-box;
  overflow: hidden;
  -webkit-box-orient: vertical;
  -webkit-line-clamp: 3;
}

.wiki-card__steps {
  display: flex;
  flex-direction: column;
  gap: 4px;
  margin: 2px 0 0;
  padding: 0 0 0 16px;
  color: var(--text-3);
  font-size: 11px;
  line-height: 1.55;
}

.wiki-card__steps li {
  overflow: hidden;
  display: -webkit-box;
  -webkit-box-orient: vertical;
  -webkit-line-clamp: 2;
}

.wiki-empty {
  padding: 18px;
  border: 1px dashed var(--border);
  border-radius: 12px;
  color: var(--text-3);
  font-size: 12px;
  text-align: center;
}

.wiki-live-card--skeleton {
  pointer-events: none;
}

.wiki-live-card--skeleton .acl-skeleton {
  height: 12px;
  border-radius: 6px;
}

.wiki-live-card--skeleton .acl-skeleton:first-child {
  width: 34%;
}

.wiki-live-card--skeleton .acl-skeleton:nth-child(2) {
  width: 68%;
  height: 18px;
}

.wiki-dialog {
  width: min(720px, 92vw);
}

.wiki-dialog__head {
  display: flex;
  flex-direction: column;
  gap: 8px;
  padding: 22px 24px 14px;
}

.wiki-dialog__head h2 {
  margin: 2px 0 0;
  color: var(--text);
  font-family: var(--font-display);
  font-size: 22px;
  font-weight: 800;
  line-height: 1.3;
}

.wiki-dialog__head p {
  margin: 0;
  color: var(--text-2);
  font-size: 12.5px;
  line-height: 1.65;
}

.wiki-dialog__content {
  max-height: 46vh;
  overflow-y: auto;
  padding: 4px 24px 20px;
}

.wiki-dialog__steps {
  display: flex;
  flex-direction: column;
  gap: 10px;
  margin: 0;
  padding: 0;
  list-style: none;
}

.wiki-dialog__steps li {
  display: flex;
  align-items: flex-start;
  gap: 10px;
  padding: 11px 13px;
  border: 1px solid var(--border);
  border-radius: 11px;
  background: var(--surface-2);
}

.wiki-dialog__steps li span {
  display: inline-flex;
  flex: 0 0 auto;
  align-items: center;
  justify-content: center;
  width: 22px;
  height: 22px;
  border-radius: 7px;
  background: var(--accent);
  color: #fff;
  font-size: 11px;
  font-weight: 800;
}

.wiki-dialog__steps li p {
  margin: 0;
  color: var(--text);
  font-size: 12.5px;
  line-height: 1.65;
}

.wiki-recipe {
  display: flex;
  flex-direction: column;
  gap: 10px;
  margin-bottom: 14px;
  padding: 12px;
  border: 1px solid var(--border);
  border-radius: 12px;
  background: var(--surface-2);
}

.wiki-recipe__head {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 8px;
  color: var(--text-3);
  font-size: 11px;
  font-weight: 650;
}

.wiki-recipe__body {
  display: flex;
  align-items: center;
  justify-content: center;
  gap: 12px;
  flex-wrap: wrap;
}

.wiki-recipe__grid {
  display: grid;
  grid-template-columns: repeat(3, 48px);
  grid-auto-rows: 48px;
  gap: 4px;
}

.wiki-recipe__cell {
  display: flex;
  align-items: center;
  justify-content: center;
  padding: 2px;
  border: 1px solid var(--border);
  border-radius: 7px;
  background: var(--surface);
  color: var(--text);
  font-size: 9.5px;
  line-height: 1.25;
  text-align: center;
  overflow: hidden;
  word-break: break-all;
}

.wiki-recipe__cell.is-empty {
  border-style: dashed;
  background: transparent;
}

.wiki-recipe__arrow {
  color: var(--text-3);
  font-size: 18px;
}

.wiki-recipe__output {
  display: flex;
  flex-direction: column;
  align-items: center;
  gap: 2px;
  min-width: 64px;
  padding: 8px 10px;
  border: 1px solid color-mix(in srgb, var(--accent) 35%, var(--border));
  border-radius: 10px;
  background: var(--accent-soft);
  color: var(--text);
}

.wiki-recipe__output span {
  color: var(--accent-strong);
  font-size: 11px;
  font-weight: 700;
}

.wiki-recipe__ingredients {
  display: flex;
  flex-wrap: wrap;
  gap: 6px;
}

.wiki-recipe__ingredients span {
  padding: 4px 8px;
  border-radius: 6px;
  background: var(--surface);
  color: var(--text-2);
  font-size: 11px;
}

@media (max-width: 980px) {
  .news-bar {
    flex-wrap: wrap;
  }

  .news-search {
    order: 3;
    max-width: none;
    flex-basis: 100%;
  }

  .news-updated {
    display: none;
  }
}

@media (max-width: 760px) {
  .wiki-grid,
  .wiki-live-grid {
    grid-template-columns: 1fr;
  }
}

.wiki-live-groups {
  display: flex;
  flex-direction: column;
  gap: 16px;
}

.wiki-live-group {
  display: flex;
  flex-direction: column;
  gap: 8px;
}

.wiki-live-group__head {
  display: flex;
  align-items: baseline;
  justify-content: space-between;
  gap: 8px;
  padding: 0 2px;
}

.wiki-live-group__head strong {
  color: var(--text);
  font-size: 12.5px;
  font-weight: 680;
}

.wiki-live-group__head span {
  color: var(--text-3);
  font-size: 10.5px;
  font-variant-numeric: tabular-nums;
}
</style>
