import { expect, test, type Page } from '@playwright/test'

const previewVersions = {
  java: [{ id: '1.21.4', edition: 'java', type: 'release', releaseTime: '2024-12-03T10:00:00+00:00', hasJar: true }],
  bedrock: [{ id: '1.21.50', edition: 'bedrock', type: 'release', releaseTime: '2024-12-10T10:00:00+00:00', hasExecutable: true }],
}

const previewCatalog = {
  latest: { release: '26.4.1', snapshot: '26.5-snapshot' },
  versions: [{ id: '26.4.1', type: 'release', iconKind: 'release', releaseTime: '2026-12-17T14:36:40+00:00' }],
  source: 'cache',
}

function seededNews(savedAt: number) {
  return Array.from({ length: 24 }, (_, index) => ({
    id: `seed-${index}`,
    title: `Minecraft 26.4.1 快照更新与社区新闻第 ${index + 1} 条`,
    summary: index === 0 ? '这是一条用于资讯弹窗的测试摘要。' : '',
    category: index % 4 === 0 ? 'flash' : index % 4 === 1 ? 'java' : index % 4 === 2 ? 'bedrock' : 'news',
    categoryLabel: index % 4 === 0 ? '快讯' : index % 4 === 1 ? 'Java 版' : index % 4 === 2 ? '基岩版' : '新闻',
    source: index % 3 === 0 ? 'gamersky' : 'mojang',
    sourceLabel: index % 3 === 0 ? '游民星空' : 'Minecraft 官方',
    date: '2026-12-23',
    image: index % 2 === 0 ? '/logos/java-edition-app.png' : '',
    url: 'https://www.minecraft.net/',
    at: Math.floor(savedAt / 1000) - index * 60,
  }))
}

async function clickNav(page: Page, label: string): Promise<void> {
  await page.locator('.bottom-nav__item', { hasText: label }).click()
}

test.beforeEach(async ({ page }) => {
  const savedAt = Date.now()
  await page.addInitScript(
    ({ versions, catalog, news, savedAt }) => {
      window.localStorage.setItem('acl.preview.versions.v1', JSON.stringify(versions))
      window.localStorage.setItem('acl.preview.catalog.v1', JSON.stringify(catalog))
      window.localStorage.setItem('acl.news.cache.v2', JSON.stringify({ items: news, savedAt }))
    },
    { versions: previewVersions, catalog: previewCatalog, news: seededNews(savedAt), savedAt },
  )
  await page.goto('/')
})

test('news modal stacks above navigation and feed keeps stable scroll height', async ({ page }) => {
  const pageErrors: string[] = []
  page.on('pageerror', (error) => pageErrors.push(error.message))
  await clickNav(page, '资讯')
  await expect(page.locator('.news-page')).toBeVisible()
  await expect(page.locator('.news-card').first()).toBeVisible()

  await page.waitForFunction(() =>
    Array.from(document.querySelectorAll('.news-card__image')).every(
      (image) => image.classList.contains('is-loaded') && (image as HTMLImageElement).complete,
    ),
  )

  const stable = await page.evaluate(async () => {
    const feed = document.querySelector('.news-feed') as HTMLElement
    const before = feed.scrollHeight
    for (let offset = 0; offset <= 1800; offset += 150) {
      feed.scrollTop = offset
      await new Promise((resolve) => requestAnimationFrame(() => requestAnimationFrame(resolve)))
    }
    const after = feed.scrollHeight
    feed.scrollTop = 0
    return { before, after }
  })
  expect(stable.after).toBe(stable.before)

  await page.locator('.news-card').first().click()
  await expect(page.locator('.news-modal')).toBeVisible()
  await page.waitForTimeout(280)
  const topElement = await page.evaluate(() => {
    const element = document.elementFromPoint(window.innerWidth / 2, window.innerHeight - 50)
    return { insideModal: Boolean(element?.closest('.news-modal')), elementClass: element?.className || '' }
  })
  expect(topElement.insideModal).toBe(true)
  await page.keyboard.press('Escape')
  await expect(page.locator('.news-modal')).toHaveCount(0)

  await page.locator('.news-card').first().click()
  await expect(page.locator('.news-modal')).toBeVisible()
  await page.keyboard.press('Alt+Digit8')
  await expect(page.locator('.news-modal')).toBeVisible()
  await expect(page.locator('.news-modal')).toHaveCount(1)
  await page.keyboard.press('Escape')
  await expect(page.locator('.news-modal')).toHaveCount(0)
  await page.keyboard.press('Alt+Digit8')
  await expect(page.locator('.settings-page')).toBeVisible()
  expect(pageErrors).toEqual([])
})

test('early click during page transition settles the layer before opening a modal', async ({ page }) => {
  await page.waitForFunction(() => Boolean(document.querySelector('.page-layer[data-page="news"] .news-card')), null, {
    timeout: 5000,
  })
  const flags = await page.evaluate(async () => {
    const button = Array.from(document.querySelectorAll('.bottom-nav__item')).find((item) =>
      item.textContent?.includes('资讯'),
    ) as HTMLButtonElement
    button.click()
    await new Promise((resolve) => requestAnimationFrame(() => requestAnimationFrame(resolve)))
    const layer = document.querySelector('.page-layer[data-page="news"]') as HTMLElement
    const card = layer.querySelector('.news-card') as HTMLElement
    const before = layer.classList.contains('is-animating')
    card.dispatchEvent(new PointerEvent('pointerdown', { bubbles: true, pointerId: 1 }))
    const after = layer.classList.contains('is-animating')
    card.dispatchEvent(new MouseEvent('click', { bubbles: true }))
    return { before, after }
  })
  expect(flags.before).toBe(true)
  expect(flags.after).toBe(false)
  await expect(page.locator('.news-modal')).toBeVisible()
  const rect = await page.locator('.news-modal').evaluate((element) => {
    const box = element.getBoundingClientRect()
    return { x: Math.round(box.x), y: Math.round(box.y), width: Math.round(box.width), height: Math.round(box.height) }
  })
  expect(rect).toEqual({ x: 0, y: 0, width: 1000, height: 620 })
  await page.keyboard.press('Escape')
  await expect(page.locator('.news-modal')).toHaveCount(0)
})

test('online sub tabs stay mounted, switch immediately and close messages on navigation', async ({ page }) => {
  const pageErrors: string[] = []
  page.on('pageerror', (error) => pageErrors.push(error.message))
  await clickNav(page, '联机')
  await expect(page.locator('.online-page')).toBeVisible()
  await expect(page.locator('.lobby')).toBeVisible()

  await page.locator('[data-online-tab="server"]').click()
  await expect(page.locator('.server-panel')).toBeVisible()
  await expect(page.locator('.lobby')).toBeHidden()
  await expect(page.locator('.lobby')).toHaveCount(1)

  await page.locator('[data-online-tab="friends"]').click()
  await expect(page.locator('.friends-page')).toBeVisible()
  await expect(page.locator('.server-panel')).toBeHidden()
  await expect(page.locator('.server-panel')).toHaveCount(1)

  await page.locator('[data-online-tab="server"]').click()
  await page.locator('[data-online-tab="friends"]').click()
  await page.locator('[data-online-tab="lobby"]').click()
  await page.locator('[data-online-tab="friends"]').click()
  await expect(page.locator('.friends-page')).toBeVisible()
  await expect(page.locator('.lobby')).toBeHidden()

  await page.locator('[data-online-tab="lobby"]').click()
  await page.locator('[data-online-message-bell]').click()
  await expect(page.locator('[data-message-panel]')).toBeVisible()
  await page.waitForTimeout(180)
  await page.keyboard.press('Escape')
  await expect(page.locator('[data-message-panel]')).toHaveCount(0)

  await page.locator('[data-online-message-bell]').click()
  await expect(page.locator('[data-message-panel]')).toBeVisible()
  await page.keyboard.press('Alt+Digit8')
  await expect(page.locator('.settings-page')).toBeVisible()
  await expect(page.locator('[data-message-panel]')).toHaveCount(0)
  await clickNav(page, '联机')
  await expect(page.locator('.online-page')).toBeVisible()
  await expect(page.locator('[data-message-panel]')).toHaveCount(0)

  await page.locator('[data-online-tab="friends"]').click()
  await expect(page.locator('.friends-page')).toBeVisible()
  expect(pageErrors).toEqual([])
})

test('pre-mounted pages keep polling timers stopped until their tab is active', async ({ page }) => {
  await page.addInitScript(() => {
    const originalSet = window.setInterval.bind(window)
    const originalClear = window.clearInterval.bind(window)
    const active = new Map<number, number>()
    ;(window as unknown as { __aclIntervals: Map<number, number> }).__aclIntervals = active
    window.setInterval = ((handler: TimerHandler, timeout?: number, ...args: unknown[]) => {
      const id = originalSet(handler, timeout, ...args)
      active.set(id, timeout ?? 0)
      return id
    }) as typeof window.setInterval
    window.clearInterval = ((id?: number) => {
      if (id !== undefined) active.delete(id)
      return originalClear(id)
    }) as typeof window.clearInterval
  })
  const intervals = () =>
    page.evaluate(() =>
      Array.from((window as unknown as { __aclIntervals: Map<number, number> }).__aclIntervals.values()),
    )
  await page.goto('/')
  await page.waitForTimeout(3200)
  expect(await intervals()).toEqual([])
  await clickNav(page, '下载')
  await page.waitForTimeout(450)
  expect(await intervals()).toEqual([])
  await clickNav(page, '联机')
  await page.waitForTimeout(450)
  expect(await intervals()).toEqual([2000])
  await clickNav(page, '下载')
  await page.waitForTimeout(450)
  expect(await intervals()).toEqual([])
  await clickNav(page, '皮肤库')
  await page.waitForTimeout(450)
  expect(await intervals()).toEqual([60000])
  await clickNav(page, '设置')
  await page.waitForTimeout(450)
  expect(await intervals()).toEqual([])
})

test('polling timers pause while window is hidden and resume on return', async ({ page }) => {
  await page.addInitScript(() => {
    const originalSet = window.setInterval.bind(window)
    const originalClear = window.clearInterval.bind(window)
    const active = new Map<number, number>()
    ;(window as unknown as { __aclIntervals: Map<number, number> }).__aclIntervals = active
    window.setInterval = ((handler: TimerHandler, timeout?: number, ...args: unknown[]) => {
      const id = originalSet(handler, timeout, ...args)
      active.set(id, timeout ?? 0)
      return id
    }) as typeof window.setInterval
    window.clearInterval = ((id?: number) => {
      if (id !== undefined) active.delete(id)
      return originalClear(id)
    }) as typeof window.clearInterval
  })
  const intervals = () =>
    page.evaluate(() =>
      Array.from((window as unknown as { __aclIntervals: Map<number, number> }).__aclIntervals.values()),
    )
  const setVisibility = (state: 'hidden' | 'visible') =>
    page.evaluate((value) => {
      Object.defineProperty(document, 'visibilityState', { configurable: true, get: () => value })
      document.dispatchEvent(new Event('visibilitychange'))
    }, state)
  const pageErrors: string[] = []
  page.on('pageerror', (error) => pageErrors.push(error.message))
  await page.goto('/')
  await clickNav(page, '联机')
  await page.waitForTimeout(450)
  expect(await intervals()).toEqual([2000])
  await setVisibility('hidden')
  await page.waitForTimeout(120)
  expect(await intervals()).toEqual([])
  await setVisibility('visible')
  await page.waitForTimeout(120)
  expect(await intervals()).toEqual([2000])
  await clickNav(page, '皮肤库')
  await page.waitForTimeout(450)
  expect(await intervals()).toEqual([60000])
  await setVisibility('hidden')
  await page.waitForTimeout(120)
  expect(await intervals()).toEqual([])
  await setVisibility('visible')
  await page.waitForTimeout(120)
  expect(await intervals()).toEqual([60000])
  expect(pageErrors).toEqual([])
})

test('every page can be revisited rapidly without errors or blank active roots', async ({ page }) => {
  const pageErrors: string[] = []
  page.on('pageerror', (error) => pageErrors.push(error.message))
  const routes: Array<[string, string]> = [
    ['启动', '.home-grid'],
    ['下载', '.download-page'],
    ['联机', '.online-page'],
    ['个性化', '.personalize-page'],
    ['皮肤库', '.skins-page'],
    ['资讯', '.news-page'],
    ['账户', '.account-page'],
    ['设置', '.settings-page'],
  ]
  for (let round = 0; round < 2; round += 1) {
    for (const [label, selector] of routes) {
      await clickNav(page, label)
      await expect(page.locator(selector)).toBeVisible()
    }
  }
  expect(pageErrors).toEqual([])
})