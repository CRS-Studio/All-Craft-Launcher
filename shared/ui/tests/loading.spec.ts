import { expect, test, type Page, type Route } from '@playwright/test'

const previewVersions = {
  java: [{ id: '1.21.4', edition: 'java', type: 'release', releaseTime: '2024-12-03T10:00:00+00:00', hasJar: true }],
  bedrock: [{ id: '1.21.50', edition: 'bedrock', type: 'release', releaseTime: '2024-12-10T10:00:00+00:00', hasExecutable: true }],
}

const previewCatalog = {
  latest: { release: '26.4.1', snapshot: '26.5-snapshot' },
  versions: [{ id: '26.4.1', type: 'release', iconKind: 'release', releaseTime: '2026-12-17T14:36:40+00:00' }],
  source: 'cache',
}

const mockSkins = Array.from({ length: 12 }, (_, index) => ({
  id: `load-skin-${index + 1}`,
  slug: `load-skin-${index + 1}`,
  name: index === 0 ? 'Loading Knight' : `Loading Sample ${index + 1}`,
  model: index % 3 === 0 ? 'slim' : 'classic',
  author: { username: `maker-${index + 1}`, display_name: `Maker ${index + 1}` },
  hd: false,
  likes: 20 - index,
  downloads: 60 - index,
  skin_png_url: 'http://127.0.0.1:4173/skins/alex.png',
  render_url: 'http://127.0.0.1:4173/skins/steve.png',
  page_url: `https://app.photo2skin.com/skin/load-skin-${index + 1}`,
}))

function newsPayloads() {
  const date = '2026-12-23'
  const news = {
    entries: Array.from({ length: 14 }, (_, index) => ({
      id: `loading-news-${index + 1}`,
      title: `Minecraft 加载测试资讯 ${index + 1}`,
      date,
      text: `第 ${index + 1} 条资讯摘要`,
      readMoreLink: `https://www.minecraft.net/article/loading-${index + 1}`,
      newsPageImage: { url: '' },
    })),
  }
  return { news }
}

async function fulfillMojangNews(route: Route): Promise<void> {
  const url = route.request().url()
  const headers = { 'access-control-allow-origin': '*' }
  if (url.includes('gamersky.com')) {
    await route.fulfill({ status: 200, contentType: 'text/html', headers, body: '<html><body></body></html>' })
    return
  }
  const body = url.includes('PatchNotes') ? { entries: [] } : newsPayloads().news
  await route.fulfill({ status: 200, contentType: 'application/json', headers, body: JSON.stringify(body) })
}

async function fulfillSkins(route: Route): Promise<void> {
  await route.fulfill({
    status: 200,
    contentType: 'application/json',
    headers: { 'access-control-allow-origin': '*' },
    body: JSON.stringify({ skins: mockSkins, total: mockSkins.length, page: 1, pages: 1 }),
  })
}

async function clickNav(page: Page, label: string): Promise<void> {
  await page.locator('.bottom-nav__item', { hasText: label }).click()
}

test.beforeEach(async ({ page }) => {
  await page.addInitScript(
    ({ versions, catalog }) => {
      window.localStorage.removeItem('acl.news.cache.v2')
      Object.defineProperty(navigator, 'onLine', { configurable: true, get: () => (window as unknown as { __aclOnline?: boolean }).__aclOnline !== false })
      window.localStorage.setItem('acl.preview.versions.v1', JSON.stringify(versions))
      window.localStorage.setItem('acl.preview.catalog.v1', JSON.stringify(catalog))
    },
    { versions: previewVersions, catalog: previewCatalog },
  )
})

test('news shows only a centered spinner while online loading then reveals cards with BHL stagger', async ({ page }) => {
  let releaseNews = () => {}
  const newsGate = new Promise<void>((resolve) => {
    releaseNews = resolve
  })
  await page.route(/launchercontent\.mojang\.com|gamersky\.com/, async (route) => {
    await newsGate
    await fulfillMojangNews(route)
  })
  await page.goto('/')
  await clickNav(page, '资讯')
  const newsLayer = page.locator('.page-layer[data-page="news"]')
  await expect(newsLayer.locator('.page-loading')).toBeVisible()
  await expect(newsLayer.locator('.page-loading')).toContainText('正在加载')
  await expect(newsLayer.locator('.news-bar')).toHaveCount(0)
  await expect(newsLayer.locator('.news-card')).toHaveCount(0)
  await expect(newsLayer.locator('.news-columns')).toHaveCount(0)

  releaseNews()
  await page.waitForFunction(() => {
    const cards = Array.from(document.querySelectorAll('.page-layer[data-page="news"] .news-card'))
    return cards.length === 14 && cards.some((card) => card.getAnimations().some((animation) => animation.id === 'acl-list-reveal'))
  })
  const motion = await page.evaluate(() => {
    const cards = Array.from(document.querySelectorAll<HTMLElement>('.page-layer[data-page="news"] .news-card'))
    const ordered = cards.sort(
      (left, right) => Number(left.dataset.revealIndex ?? '0') - Number(right.dataset.revealIndex ?? '0'),
    )
    return ordered.map((card) => {
      const animation = card.getAnimations().find((entry) => entry.id === 'acl-list-reveal')
      if (!animation) return null
      const timing = animation.effect?.getTiming()
      const keyframes = animation.effect?.getKeyframes() ?? []
      return {
        delay: Number(timing?.delay ?? -1),
        duration: Number(timing?.duration ?? -1),
        easing: timing?.easing ?? '',
        firstOpacity: keyframes[0]?.opacity,
        lastOpacity: keyframes[1]?.opacity,
        firstTransform: String(keyframes[0]?.transform ?? ''),
        lastTransform: String(keyframes[1]?.transform ?? ''),
      }
    })
  })
  expect(motion[0]?.delay).toBe(0)
  expect(motion[1]?.delay).toBe(30)
  expect(motion[12]?.delay).toBe(360)
  expect(motion[13]?.delay).toBe(360)
  expect(motion[0]?.duration).toBe(330)
  expect(motion[0]?.easing).toBe('cubic-bezier(0.33, 1, 0.68, 1)')
  expect(String(motion[0]?.firstOpacity)).toBe('0')
  expect(String(motion[0]?.lastOpacity)).toBe('1')
  expect(motion[0]?.firstTransform).toContain('translateY(14px)')
  expect(motion[0]?.firstTransform).toContain('scale(0.96)')
  await expect(newsLayer.locator('.news-bar')).toBeVisible()
  await expect(newsLayer.locator('.news-card').first()).toBeVisible()
  await expect(newsLayer.locator('.news-card')).toHaveCount(14)
})

test('news offline stays request-free and recovers online while failures show 加载失败 with retry', async ({ page }) => {
  let failNews = false
  const newsRequests: string[] = []
  let trackRequests = false
  page.on('request', (request) => {
    if (trackRequests && /launchercontent\.mojang\.com|gamersky\.com/.test(request.url())) newsRequests.push(request.url())
  })
  await page.route(/launchercontent\.mojang\.com|gamersky\.com/, async (route) => {
    if (failNews) {
      await route.fulfill({ status: 500, contentType: 'text/plain', body: 'failed' })
      return
    }
    await fulfillMojangNews(route)
  })
  await page.goto('/')
  await page.evaluate(() => {
    ;(window as unknown as { __aclOnline: boolean }).__aclOnline = false
    window.dispatchEvent(new Event('offline'))
  })
  trackRequests = true
  await clickNav(page, '资讯')
  const newsLayer = page.locator('.page-layer[data-page="news"]')
  await expect(newsLayer.locator('.news-center strong')).toHaveText('当前无网络')
  await expect(newsLayer.locator('.news-state__button')).toHaveText('重试')
  await expect(newsLayer.locator('.news-bar')).toHaveCount(0)
  await page.waitForTimeout(250)
  expect(newsRequests).toHaveLength(0)

  await page.evaluate(() => {
    ;(window as unknown as { __aclOnline: boolean }).__aclOnline = true
    window.dispatchEvent(new Event('online'))
  })
  await expect(newsLayer.locator('.news-card')).toHaveCount(14)
  await expect(newsLayer.locator('.news-bar')).toBeVisible()

  await page.reload()
  failNews = true
  await clickNav(page, '资讯')
  await expect(newsLayer.locator('.news-center strong')).toHaveText('加载失败')
  await expect(newsLayer.locator('.news-state__button')).toHaveText('重试')
  failNews = false
  await newsLayer.locator('.news-state__button').click()
  await expect(newsLayer.locator('.news-card')).toHaveCount(14)
})

test('skin library loading is blank with centered spinner and reveals cards with BHL stagger', async ({ page }) => {
  let releaseSkins = () => {}
  const skinGate = new Promise<void>((resolve) => {
    releaseSkins = resolve
  })
  await page.route(/photo2skin\.com\/api\/library\/skins/, async (route) => {
    await skinGate
    await fulfillSkins(route)
  })
  await page.goto('/')
  await clickNav(page, '皮肤库')
  const skinLayer = page.locator('.page-layer[data-page="skins"]')
  await expect(skinLayer.locator('.skin-page-loading .page-loading')).toBeVisible()
  await expect(skinLayer.locator('.skin-page-loading .page-loading')).toContainText('正在加载')
  await expect(skinLayer.locator('.skin-grid')).toHaveCount(0)
  await expect(skinLayer.locator('.skin-skeleton')).toHaveCount(0)
  await expect(skinLayer.locator('.skin-search-row')).toHaveCount(0)
  await expect(skinLayer.locator('.skin-browser')).toBeHidden()

  releaseSkins()
  await page.waitForFunction(() => {
    const cards = Array.from(document.querySelectorAll('.page-layer[data-page="skins"] .skin-card'))
    return cards.length === 12 && cards.some((card) => card.getAnimations().some((animation) => animation.id === 'acl-list-reveal'))
  })
  const motion = await page.evaluate(() => {
    const cards = Array.from(document.querySelectorAll<HTMLElement>('.page-layer[data-page="skins"] .skin-card'))
    return cards.slice(0, 3).map((card) => {
      const animation = card.getAnimations().find((entry) => entry.id === 'acl-list-reveal')
      const timing = animation?.effect?.getTiming()
      const keyframes = animation?.effect?.getKeyframes() ?? []
      return {
        delay: Number(timing?.delay ?? -1),
        duration: Number(timing?.duration ?? -1),
        firstTransform: String(keyframes[0]?.transform ?? ''),
      }
    })
  })
  expect(motion.map((item) => item.delay)).toEqual([0, 30, 60])
  expect(motion.every((item) => item.duration === 330)).toBe(true)
  expect(motion[0]?.firstTransform).toContain('translateY(14px)')
  expect(motion[0]?.firstTransform).toContain('scale(0.96)')
  await expect(skinLayer.locator('.skin-browser')).toBeVisible()
  await expect(skinLayer.locator('.skin-search-row')).toBeVisible()
  await expect(skinLayer.locator('.skin-card')).toHaveCount(12)
})

test('skin library failure shows 加载失败 and retry loads the real cards', async ({ page }) => {
  let failSkins = true
  await page.route(/photo2skin\.com\/api\/library\/skins/, async (route) => {
    if (failSkins) {
      await route.fulfill({ status: 500, contentType: 'text/plain', body: 'failed' })
      return
    }
    await fulfillSkins(route)
  })
  await page.goto('/')
  await clickNav(page, '皮肤库')
  const skinLayer = page.locator('.page-layer[data-page="skins"]')
  await expect(skinLayer.locator('.skin-empty--error strong')).toHaveText('加载失败')
  await expect(skinLayer.locator('.skin-empty--error .skin-empty__action')).toHaveText('重试')
  await expect(skinLayer.locator('.skin-skeleton')).toHaveCount(0)
  failSkins = false
  await skinLayer.locator('.skin-empty--error .skin-empty__action').click()
  await expect(skinLayer.locator('.skin-card')).toHaveCount(12)
})
