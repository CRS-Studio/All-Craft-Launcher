import { expect, test, type Page } from '@playwright/test'

const previewVersions = {
  java: [{ id: '1.21.4', edition: 'java', type: 'release', releaseTime: '2024-12-03T10:00:00+00:00', hasJar: true }],
  bedrock: [{ id: '1.21.50', edition: 'bedrock', type: 'release', releaseTime: '2024-12-10T10:00:00+00:00', hasExecutable: true }],
}

const mockRemoteSkins = Array.from({ length: 12 }, (_, index) => ({
  id: `mock-skin-${index + 1}`,
  slug: `mock-skin-${index + 1}`,
  name: index === 0 ? 'Mock Knight' : `Studio Sample ${index + 1}`,
  model: index % 3 === 0 ? 'slim' : 'classic',
  author: { username: `maker-${index + 1}`, display_name: `Maker ${index + 1}` },
  hd: false,
  likes: 8 + index,
  downloads: 40 + index,
  skin_png_url: 'http://127.0.0.1:4173/skins/alex.png',
  render_url: 'http://127.0.0.1:4173/skins/steve.png',
  page_url: `https://app.photo2skin.com/skin/mock-skin-${index + 1}`,
}))

const previewCatalog = {
  latest: { release: '26.4.1', snapshot: '26.5-snapshot' },
  versions: [
    { id: '26.4.1', type: 'release', iconKind: 'release', releaseTime: '2026-12-17T14:36:40+00:00' },
    { id: '26.5-snapshot', type: 'snapshot', iconKind: 'snapshot', releaseTime: '2026-12-18T10:00:00+00:00' },
    { id: '25w14craftmine', type: 'snapshot', iconKind: 'april_fools', releaseTime: '2025-04-01T12:00:00+00:00' },
    { id: 'b1.7.3', type: 'old_beta', iconKind: 'old_beta', releaseTime: '2011-07-08T10:00:00+00:00' },
  ],
  source: 'cache',
}

async function loginMicrosoftTopbar(page: Page): Promise<void> {
  await page.locator('.auth-switch__option', { hasText: '微软' }).click()
  await page.locator('.account-panel__add').click()
  await expect(page.locator('.user-row__name')).toHaveText('Steve', { timeout: 5000 })
}

async function confirmInstallDialog(page: Page): Promise<void> {
  const dialog = page.locator('.acl-dialog__panel')
  await expect(dialog).toBeVisible()
  await dialog.locator('.installer-confirm').click()
  await expect(page.locator('.acl-dialog')).toHaveCount(0, { timeout: 10000 })
}

async function acceptOnlineAgreementIfNeeded(page: Page): Promise<void> {
  const dialog = page.locator('[data-online-agreement]')
  const appeared = await dialog
    .waitFor({ state: 'visible', timeout: 900 })
    .then(() => true)
    .catch(() => false)
  if (!appeared) return
  const continueButton = dialog.locator('[data-agreement-continue]')
  await expect(continueButton).toBeDisabled()
  await dialog.locator('[data-agreement-doc="terms"]').click()
  await expect(dialog.locator('[data-agreement-reader="terms"]')).toBeVisible()
  await dialog.locator('[data-agreement-back]').click()
  await expect(continueButton).toBeDisabled()
  await dialog.locator('[data-agreement-doc="privacy"]').click()
  await expect(dialog.locator('[data-agreement-reader="privacy"]')).toBeVisible()
  await dialog.locator('[data-agreement-back]').click()
  await expect(continueButton).toBeEnabled()
  await continueButton.click()
  await expect(dialog).toHaveCount(0)
}

async function openFriendsPage(page: Page): Promise<void> {
  await page.locator('.bottom-nav__item', { hasText: '联机' }).click()
  await expect(page.locator('.online-page')).toBeVisible()
  await acceptOnlineAgreementIfNeeded(page)
  await page.locator('[data-online-tab="friends"]').click()
  await expect(page.locator('.friends-page')).toBeVisible()
}

async function openAccountPage(page: Page): Promise<void> {
  await page.locator('.bottom-nav__item', { hasText: '账户' }).click()
  await expect(page.locator('.account-page')).toBeVisible()
}

async function registerPreviewAccount(page: Page, username: string): Promise<string> {
  await openAccountPage(page)
  await expect(page.locator('.auth-card')).toBeVisible()
  await page.locator('[data-account-tab="register"]').click()
  await page.locator('[data-account-field="username"]').fill(username)
  await page.locator('[data-account-field="password"]').fill('secret123')
  await page.locator('.auth-form .primary-button').click()
  await expect(page.locator('.profile-card .id-row code')).toBeVisible()
  const aclId = (await page.locator('.profile-card .id-row code').textContent())?.trim() ?? ''
  expect(aclId).toMatch(/^ACL-[A-Z0-9]{4}-[A-Z0-9]{4}-[A-Z0-9]{4}$/)
  return aclId
}

async function logoutPreviewAccount(page: Page): Promise<void> {
  await openAccountPage(page)
  await page.locator('.profile-actions .secondary-button', { hasText: '退出登录' }).click()
  await expect(page.locator('.logout-confirm')).toBeVisible()
  await page.locator('.logout-confirm .danger-button').click()
  await expect(page.locator('.auth-card')).toBeVisible()
}

async function loginPreviewAccount(page: Page, aclId: string): Promise<void> {
  await openAccountPage(page)
  await expect(page.locator('.auth-card')).toBeVisible()
  await page.locator('[data-account-tab="login"]').click()
  const aclInput = page.locator('[data-account-field="aclId"]')
  await aclInput.fill(aclId.replace(/-/g, '').toLowerCase())
  await expect(aclInput).toHaveValue(aclId)
  await page.locator('[data-account-field="password"]').fill('secret123')
  await page.locator('.auth-form .primary-button').click()
  await expect(page.locator('.profile-card .id-row code')).toContainText(aclId)
}

async function renamePreviewAccount(page: Page, username: string): Promise<void> {
  await openAccountPage(page)
  await page.locator('.profile-name .text-button', { hasText: '修改用户名' }).click()
  await page.locator('.rename-form input').fill(username)
  await page.locator('.rename-form button[type="submit"]').click()
  await expect(page.locator('.profile-name strong')).toHaveText(username)
}

test.beforeEach(async ({ page }) => {
  await page.addInitScript(
    ({ versions, catalog }) => {
      window.localStorage.setItem('acl.preview.versions.v1', JSON.stringify(versions))
      window.localStorage.setItem('acl.preview.catalog.v1', JSON.stringify(catalog))
      window.localStorage.setItem('acl.online.agreement.v4.local', JSON.stringify({ version: 4 }))
    },
    { versions: previewVersions, catalog: previewCatalog },
  )
  await page.route(/^https:\/\/app\.photo2skin\.com\/api\/library\/skins/, async (route) => {
    const url = new URL(route.request().url())
    const query = (url.searchParams.get('q') ?? '').trim().toLowerCase()
    const pageNumber = Number(url.searchParams.get('page') ?? '1')
    const filtered = query ? mockRemoteSkins.filter((item) => item.name.toLowerCase().includes(query)) : mockRemoteSkins
    const ordered = url.searchParams.get('sort') === 'likes' ? [...filtered].sort((left, right) => right.likes - left.likes) : filtered
    await route.fulfill({
      status: 200,
      contentType: 'application/json',
      headers: { 'access-control-allow-origin': '*' },
      body: JSON.stringify({
        skins: ordered,
        total: ordered.length,
        page: pageNumber,
        pages: Math.max(1, Math.ceil(ordered.length / 6)),
      }),
    })
  })
  await page.goto('/')
})

test('homepage defaults to Java with official Steve avatar, block app icon, and compact launch panel', async ({ page }) => {
  const pageErrors: string[] = []
  page.on('pageerror', (error) => pageErrors.push(error.message))

  await expect(page).toHaveTitle('All craft launcher')
  await expect(page.locator('.titlebar__logo')).toBeVisible()
  await expect(page.locator('.titlebar__badge')).toHaveCount(0)
  await expect(page.locator('.user-panel')).toBeVisible()

  const avatar = page.locator('.user-row__avatar-image img')
  await expect(avatar).toBeVisible()
  expect(await avatar.getAttribute('src')).toBe('/skins/steve-face.png')
  const avatarBox = await page.locator('.user-row__avatar').boundingBox()
  expect(avatarBox).not.toBeNull()
  expect(Math.round(avatarBox?.width ?? 0)).toBe(40)
  expect(Math.round(avatarBox?.height ?? 0)).toBe(40)
  const avatarLoaded = await avatar.evaluate((element) => {
    const image = element as HTMLImageElement
    return image.complete && image.naturalWidth > 0
  })
  expect(avatarLoaded).toBe(true)

  const logo = page.locator('.launch-logo-stage .edition-logo')
  await expect(logo).toHaveAttribute('src', '/logos/java-edition-app.png')
  const logoLoaded = await logo.evaluate((element) => {
    const image = element as HTMLImageElement
    return image.complete && image.naturalWidth > 0
  })
  expect(logoLoaded).toBe(true)

  const tabs = page.locator('.edition-tab')
  await expect(tabs).toHaveCount(2)
  await expect(tabs.nth(0)).toHaveText('Java 启动')
  await expect(tabs.nth(1)).toHaveText('基岩启动')
  await expect(tabs.nth(0)).toHaveClass(/is-active/)

  const panelBox = await page.locator('.launch-panel').boundingBox()
  expect(panelBox).not.toBeNull()
  expect((panelBox?.width ?? 0) <= 330).toBe(true)
  expect((panelBox?.height ?? 0) <= 390).toBe(true)

  await expect(page.locator('.core-stage__title')).toContainText('All craft')
  await expect(page.locator('.core-stage img')).toHaveCount(0)
  await expect(page.locator('.core-stage__title')).toContainText('All craft')
  await expect(page.locator('.launch-button')).toBeEnabled()
  await expect(page.locator('.launch-button')).toHaveText('启动游戏')
  await expect(page.locator('.launch-panel__state')).toHaveText('1.21.4')

  const navItems = page.locator('.bottom-nav__item')
  await expect(navItems).toHaveCount(8)
  expect((await navItems.allTextContents()).map((text) => text.trim())).toEqual(['启动', '下载', '联机', '个性化', '皮肤库', '资讯', '账户', '设置'])
  expect(pageErrors).toEqual([])
})

test('skin library selection updates the top-left avatar and survives reload', async ({ page }) => {
  await page.locator('.bottom-nav__item', { hasText: '皮肤库' }).click()
  await expect(page.locator('.skin-browser__heading')).toHaveText('皮肤库')
  await expect(page.locator('.skin-card')).toHaveCount(12)
  await expect(page.locator('.skin-stage-card__identity h2')).toHaveText('史蒂夫')

  await page.locator('.skin-tabs button', { hasText: '官方' }).click()
  await expect(page.locator('.skin-card')).toHaveCount(9)
  await page.locator('.skin-card', { hasText: '艾莉克斯' }).click()
  await expect(page.locator('.skin-stage-card__identity h2')).toHaveText('艾莉克斯')
  await expect(page.locator('.skin-card.is-selected')).toContainText('艾莉克斯')
  await page.locator('.skin-use-button').click()
  await expect(page.locator('.skin-use-button')).toHaveText('使用中')

  await page.locator('.bottom-nav__item', { hasText: '启动' }).click()
  await expect(page.locator('.user-row__avatar-image img')).toHaveAttribute('src', '/skins/alex-face.png')

  await page.reload()
  await expect(page.locator('.user-row__avatar-image img')).toHaveAttribute('src', '/skins/alex-face.png')
  await page.locator('.bottom-nav__item', { hasText: '皮肤库' }).click()
  await page.locator('.skin-tabs button', { hasText: '官方' }).click()
  await expect(page.locator('.skin-card.is-selected')).toContainText('艾莉克斯')
})

test('edition switch swaps official block app icons, filters versions, gates Bedrock, and restores last edition', async ({ page }) => {
  await page.locator('.version-trigger').click()
  const javaOptions = page.locator('.version-option')
  await expect(javaOptions).toHaveCount(1)
  await expect(javaOptions.nth(0)).toContainText('1.21.4')
  await expect(page.locator('.version-list')).not.toContainText('1.21.50')
  await javaOptions.nth(0).click()
  await expect(page.locator('.launch-button')).toBeEnabled()
  await expect(page.locator('.launch-button')).toHaveText('启动游戏')

  await page.locator('.edition-tab', { hasText: '基岩启动' }).click()
  await expect(page.locator('.launch-logo-stage .edition-logo--bedrock')).toHaveAttribute('src', '/logos/bedrock-edition-app.png')
  await expect(page.locator('.edition-tab.is-active')).toHaveText('基岩启动')
  await expect(page.locator('.launch-button')).toBeEnabled()
  await expect(page.locator('.launch-button')).toHaveText('需登录微软账号')
  await expect(page.locator('.launch-panel__hint')).toHaveCount(0)
  await expect(page.locator('.login-gate')).toHaveCount(0)

  await page.locator('.version-trigger').click()
  const bedrockOptions = page.locator('.version-option')
  await expect(bedrockOptions).toHaveCount(1)
  await expect(bedrockOptions.nth(0)).toContainText('1.21.50')
  await expect(page.locator('.version-list')).not.toContainText('1.21.4')
  await bedrockOptions.nth(0).click()
  await expect(page.locator('.launch-button')).toBeEnabled()
  await expect(page.locator('.launch-button')).toHaveText('需登录微软账号')
  await expect(page.locator('.launch-panel__hint')).toHaveCount(0)

  await page.locator('.launch-button').click()
  await expect(page.locator('#account-panel')).toBeVisible()
  await expect(page.locator('.account-panel__subtitle')).toHaveText('微软账号')
  await page.locator('.chevron-button').click()
  await page.locator('.bottom-nav__item', { hasText: '设置' }).click()
  await expect(page.locator('.settings-head__title')).toHaveText('设置')
  await expect(page.locator('#settings-oauth-client')).toHaveCount(0)
  await expect(page.locator('#settings-memory-auto')).toHaveAttribute('aria-pressed', 'true')
  await expect(page.locator('.memory-auto-summary')).toContainText('4096')

  await page.reload()
  await expect(page.locator('.edition-tab.is-active')).toHaveText('基岩启动')
  await expect(page.locator('.launch-logo-stage .edition-logo--bedrock')).toHaveAttribute('src', '/logos/bedrock-edition-app.png')
  await expect(page.locator('.launch-panel__state')).toContainText('1.21.50')
})

test('switching between Java and Bedrock keeps the launch card frame height unchanged', async ({ page }) => {
  await expect(page.locator('.edition-tab.is-active')).toHaveText('Java 启动')
  const javaBox = await page.locator('.launch-panel').boundingBox()
  const javaButtonBox = await page.locator('.launch-button').boundingBox()

  await page.locator('.edition-tab', { hasText: '基岩启动' }).click()
  await expect(page.locator('.edition-tab.is-active')).toHaveText('基岩启动')
  await expect(page.locator('.launch-button')).toHaveText('需登录微软账号')
  await page.waitForTimeout(320)
  const bedrockBox = await page.locator('.launch-panel').boundingBox()
  const bedrockButtonBox = await page.locator('.launch-button').boundingBox()

  expect(javaBox).not.toBeNull()
  expect(bedrockBox).not.toBeNull()
  expect(javaButtonBox).not.toBeNull()
  expect(bedrockButtonBox).not.toBeNull()
  expect(Math.abs((bedrockBox?.height ?? 0) - (javaBox?.height ?? 0))).toBeLessThan(0.5)
  expect(Math.abs((bedrockBox?.y ?? 0) - (javaBox?.y ?? 0))).toBeLessThan(0.5)
  expect(Math.abs((bedrockButtonBox?.y ?? 0) - (javaButtonBox?.y ?? 0))).toBeLessThan(0.5)
})

test('download page installs Java version for real UI flow and shows Bedrock account gate', async ({ page }) => {
  await page.locator('.bottom-nav__item', { hasText: '下载' }).click()
  await expect(page.locator('.download-head__title')).toHaveText('下载游戏')
  await expect(page.locator('.release-ledger__source')).toHaveCount(0)
  await expect(page.locator('[data-download-source]')).toBeVisible()
  await expect(page.locator('[data-download-source-option="auto"]')).toHaveAttribute('aria-checked', 'true')
  await expect(page.locator('.download-source__state')).toHaveText('官方源')
  await page.locator('[data-download-source-option="official"]').click()
  await expect(page.locator('[data-download-source-option="official"]')).toHaveAttribute('aria-checked', 'true')
  await expect(page.locator('.download-source__state')).toContainText('官方源')
  await page.locator('[data-download-source-option="auto"]').click()
  await expect(page.locator('[data-download-source-option="auto"]')).toHaveAttribute('aria-checked', 'true')
  await expect(page.locator('[data-latest-install]')).toHaveText('下载最新正式版')
  await expect(page.locator('.catalog-row')).toHaveCount(4)
  await expect(page.locator('.catalog-row').nth(0)).toContainText('26.4.1')
  const versionLogos = page.locator('.catalog-row .version-logo img')
  await expect(versionLogos.nth(0)).toHaveAttribute('src', '/logos/version-release.png')
  await expect(versionLogos.nth(1)).toHaveAttribute('src', '/logos/version-snapshot.png')
  await expect(versionLogos.nth(2)).toHaveAttribute('src', '/logos/version-april-fools.png')
  await expect(versionLogos.nth(3)).toHaveAttribute('src', '/logos/version-legacy.png')
  await page.locator('[data-latest-install]').click()
  await expect(page.locator('.acl-dialog__title')).toHaveText('安装游戏')
  await expect(page.locator('.installer-version.is-selected')).toContainText('26.4.1')
  await confirmInstallDialog(page)
  await expect(page.locator('.download-notice')).toContainText('安装完成 已选中')
  await expect(page.locator('.catalog-row').nth(0)).toContainText('已安装')
  await expect(page.locator('.catalog-row__action').nth(0)).toContainText('重装')
  await expect(page.locator('[data-latest-install]')).toHaveText('重新安装最新正式版')
  await expect(page.locator('[data-latest-install]')).toBeEnabled()

  await page.locator('.download-tab', { hasText: '基岩版' }).click()
  await expect(page.locator('.bedrock-card')).toContainText('登录微软账号')
  await expect(page.locator('.bedrock-card__logo')).toHaveAttribute('src', '/logos/bedrock-edition-app.png')
  await page.locator('.bedrock-card__action').click()
  await expect(page.locator('.home-grid')).toBeVisible()
  await expect(page.locator('#account-panel')).toBeVisible()
})

test('runtime managed Bedrock version never exposes metadata bytes as game size', async ({ page }) => {
  await page.addInitScript(() => {
    const raw = JSON.parse(window.localStorage.getItem('acl.preview.versions.v1') || '{}') as { java?: unknown[] }
    const versions = {
      java: raw.java || [],
      bedrock: [{ id: '1.21.50', edition: 'bedrock', type: 'release', releaseTime: '', hasExecutable: true, runtimeManaged: true }],
    }
    window.localStorage.setItem('acl.preview.versions.v1', JSON.stringify(versions))
    const config = JSON.parse(window.localStorage.getItem('acl.preview.config.v1') || '{}') as Record<string, unknown>
    window.localStorage.setItem('acl.preview.config.v1', JSON.stringify({ ...config, edition: 'bedrock', selectedBedrockVersion: '1.21.50' }))
  })
  await page.reload()
  await page.locator('.text-action', { hasText: '版本管理' }).click()
  const settings = page.locator('.version-settings')
  await expect(settings).toContainText('占用空间')
  await expect(settings).toContainText('游戏文件')
  await expect(settings).not.toContainText('游戏文件由兼容层在微软正版账号授权后下载和管理')
  await expect(settings).not.toContainText('SHA-1')
  await expect(settings).not.toContainText('92 B')
  await expect(page.locator('.vm-sidebar')).toContainText('1.21.50')
  await expect(page.locator('.vm-sidebar')).not.toContainText('兼容层托管')
  await page.locator('.acl-dialog__panel .version-settings__done').click()
})

test('version manager shows hash and uninstalls the selected version after confirmation', async ({ page }) => {
  await page.locator('.bottom-nav__item', { hasText: '下载' }).click()
  await page.locator('.catalog-row__action').nth(0).click()
  await confirmInstallDialog(page)
  await expect(page.locator('.download-notice')).toContainText('安装完成 已选中')
  await page.locator('.bottom-nav__item', { hasText: '启动' }).click()
  await expect(page.locator('.version-trigger__label')).toHaveText('26.4.1')
  await expect(page.locator('.launch-button')).toHaveText('启动游戏')
  await page.locator('.text-action', { hasText: '版本管理' }).click()
  await expect(page.locator('.version-settings')).toBeVisible()
  await expect(page.locator('.vm-sidebar__head')).toContainText('已安装版本')
  await expect(page.locator('.version-settings')).toContainText('自动分配')
  await expect(page.locator('.version-settings')).toContainText('占用空间')
  await expect(page.locator('.version-settings')).toContainText('客户端核心 含于版本文件')
  await expect(page.locator('.version-settings')).toContainText('版本文件 含 Natives')
  await expect(page.locator('.version-settings')).toContainText('运行依赖')
  await expect(page.locator('.version-settings')).toContainText('资源文件')
  await expect(page.locator('.version-settings .vs-row--total')).toContainText('合计占用')
  await expect(page.locator('.version-settings .vs-row--total')).toContainText('661.0 MB')
  await expect(page.locator('.version-settings')).not.toContainText('SHA-1')
  await expect(page.locator('.version-settings')).not.toContainText('文件大小')
  await page.locator('.version-settings__remove').click()
  await expect(page.locator('.version-settings__remove')).toContainText('再次点击确认卸载')
  await page.locator('.version-settings__remove').click()
  await expect(page.locator('.vm-message')).toContainText('已卸载 Java 版 26.4.1')
  await page.locator('.version-settings__done').click()
  await expect(page.locator('.acl-dialog')).toHaveCount(0)
  await expect(page.locator('.launch-button')).toBeEnabled()
  await expect(page.locator('.launch-button')).toHaveText('启动游戏')
  await expect(page.locator('.launch-panel__state')).toHaveText('1.21.4')
})

test('download offers reinstall and installed versions are managed from version manager', async ({ page }) => {
  await page.locator('.bottom-nav__item', { hasText: '下载' }).click()
  const firstRow = page.locator('.catalog-row').first()
  await expect(firstRow.locator('.catalog-row__installed')).toHaveText('未安装')
  await expect(firstRow.locator('.catalog-row__action')).toContainText('下载')
  await firstRow.locator('.catalog-row__action').click()
  const installDialog = page.locator('.acl-dialog__panel')
  await expect(installDialog.locator('.acl-dialog__title')).toHaveText('安装游戏')
  await expect(installDialog.locator('.installer-confirm')).toContainText('下载并安装')
  await confirmInstallDialog(page)
  await expect(firstRow.locator('.catalog-row__installed')).toHaveText('已安装')
  await expect(firstRow.locator('.catalog-row__action')).toContainText('重装')
  await firstRow.locator('.catalog-row__action').click()
  await expect(installDialog.locator('.acl-dialog__title')).toHaveText('重新安装游戏')
  await expect(installDialog.locator('.installer-confirm')).toContainText('重新安装')
  await installDialog.locator('.installer-cancel').click()
  await expect(page.locator('.acl-dialog')).toHaveCount(0)

  await page.locator('.bottom-nav__item', { hasText: '启动' }).click()
  await page.locator('.text-action', { hasText: '版本管理' }).click()
  const manager = page.locator('.acl-dialog__panel')
  await expect(manager.locator('.acl-dialog__title')).toHaveText('版本管理')
  await expect(manager.locator('.vm-sidebar__head')).toContainText('已安装版本')
  await expect(manager.locator('.vm-item')).toHaveCount(3)
  await expect(manager.locator('.vm-item.is-selected')).toContainText('26.4.1')
  await expect(manager.locator('.vm-item.is-selected .vm-item__badge')).toHaveText('当前')
  await expect(manager.locator('.vm-action').first()).toContainText('当前版本')
  await expect(manager.locator('.vm-action', { hasText: '打开版本目录' })).toBeVisible()
  await expect(manager.locator('.version-settings__remove')).toContainText('卸载此版本')
  await manager.locator('.vm-item', { hasText: '1.21.50' }).click()
  await expect(manager.locator('.vm-item.is-selected')).toContainText('1.21.50')
  await expect(manager.locator('.version-settings')).not.toContainText('加载器')
  await expect(manager.locator('.version-settings')).not.toContainText('内存上限')
  await expect(manager.locator('.vm-action').first()).toContainText('设为当前版本')
  await manager.locator('.vm-item', { hasText: '1.21.4' }).click()
  await expect(manager.locator('.vm-item.is-selected')).toContainText('1.21.4')
  await expect(manager.locator('.vm-action').first()).toContainText('设为当前版本')
  await manager.locator('.vm-action').first().click()
  await expect(manager.locator('.vm-message')).toContainText('已设为当前版本')
  await expect(manager.locator('.vm-item.is-selected .vm-item__badge')).toHaveText('当前')
  await manager.locator('.version-settings__done').click()
  await expect(page.locator('.launch-panel__state')).toHaveText('1.21.4')
})

test('settings persist Java runtime, memory allocation and launch options', async ({ page }) => {
  await page.locator('.bottom-nav__item', { hasText: '设置' }).click()
  await expect(page.locator('.settings-head__title')).toHaveText('设置')
  await expect(page.locator('.settings-head__subtitle')).toHaveCount(0)
  await expect(page.locator('#settings-oauth-client')).toHaveCount(0)
  await expect(page.locator('.settings-head__account')).toHaveCount(0)
  await expect(page.locator('#settings-memory-auto')).toHaveAttribute('aria-pressed', 'true')
  await expect(page.locator('.memory-auto-summary')).toContainText('4096')

  await page.locator('#settings-java-path').fill('/opt/jdk-25/bin/java')
  await page.locator('.secondary-button').click()
  await expect(page.locator('.detect-result')).toContainText('Java 21.0.8')
  await page.locator('#settings-memory-manual').click()
  await expect(page.locator('#settings-memory')).toHaveValue('2048')
  await page.locator('#settings-memory').fill('4096')
  await page.locator('#settings-jvm-args').fill('-XX:+UseG1GC "-Dacl.title=All craft"')
  await page.locator('.settings-nav__item', { hasText: '下载' }).click()
  await page.locator('.switch', { hasText: '显示快照版本' }).click()
  await page.locator('.settings-nav__item', { hasText: '启动' }).click()
  await page.locator('.switch:has(#settings-minimize-launch)').click()
  await expect(page.locator('.settings-footer__hint')).toContainText('未保存')
  await page.locator('.settings-footer .primary-button').click()
  await expect(page.locator('.feedback')).toContainText('设置已保存')

  await page.reload()
  await page.locator('.bottom-nav__item', { hasText: '设置' }).click()
  await expect(page.locator('#settings-java-path')).toHaveValue('/opt/jdk-25/bin/java')
  await expect(page.locator('#settings-memory-manual')).toHaveAttribute('aria-pressed', 'true')
  await expect(page.locator('#settings-memory')).toHaveValue('4096')
  await expect(page.locator('#settings-jvm-args')).toHaveValue('-XX:+UseG1GC "-Dacl.title=All craft"')
  await expect(page.locator('#settings-minimize-launch')).toBeChecked()
  await page.locator('.settings-nav__item', { hasText: '下载' }).click()
  await expect(page.locator('#settings-show-snapshots')).toBeChecked()
  await page.locator('.settings-nav__item', { hasText: '启动' }).click()

  await page.locator('#settings-memory').fill('128')
  await page.locator('.settings-footer .primary-button').click()
  await expect(page.locator('.feedback--error')).toContainText('512')
  await page.locator('#settings-memory').fill('4096')
  await page.locator('#settings-jvm-args').fill('-Dacl.title="open')
  await page.locator('.settings-footer .primary-button').click()
  await expect(page.locator('.feedback--error')).toContainText('引号')

  await page.locator('#settings-jvm-args').fill('')
  await page.locator('#settings-memory-auto').click()
  await expect(page.locator('.memory-auto-summary')).toContainText('4096')
  await page.locator('.settings-footer .primary-button').click()
  await expect(page.locator('.feedback')).toContainText('设置已保存')

  await page.reload()
  await page.locator('.bottom-nav__item', { hasText: '设置' }).click()
  await expect(page.locator('#settings-memory-auto')).toHaveAttribute('aria-pressed', 'true')
  await expect(page.locator('.memory-auto-summary')).toContainText('4096')
  await page.locator('#settings-memory-manual').click()
  await expect(page.locator('#settings-memory')).toHaveValue('4096')
})

test('settings reset restores defaults after inline confirmation', async ({ page }) => {
  await page.locator('.bottom-nav__item', { hasText: '设置' }).click()
  await page.locator('#settings-memory-manual').click()
  await page.locator('#settings-memory').fill('8192')
  await page.locator('#settings-jvm-args').fill('-XX:+UseG1GC')
  await page.locator('.switch:has(#settings-minimize-launch)').click()
  await page.locator('.settings-footer .primary-button').click()
  await expect(page.locator('.feedback')).toContainText('设置已保存')
  await expect(page.locator('.settings-footer__hint')).toContainText('已保存')

  await page.locator('.settings-reset-button').click()
  await expect(page.locator('.settings-reset-button')).toHaveText('确认恢复默认')
  await page.locator('.settings-reset-button').click()
  await expect(page.locator('.feedback')).toContainText('已恢复默认设置')
  await expect(page.locator('#settings-memory-auto')).toHaveAttribute('aria-pressed', 'true')
  await expect(page.locator('.memory-auto-summary')).toContainText('4096')
  await expect(page.locator('#settings-jvm-args')).toHaveValue('')
  await expect(page.locator('#settings-minimize-launch')).not.toBeChecked()
  await page.locator('.settings-nav__item', { hasText: '下载' }).click()
  await expect(page.locator('#settings-show-snapshots')).not.toBeChecked()
  await expect(page.locator('#settings-show-april-fools')).toBeChecked()
  await expect(page.locator('#settings-show-legacy')).toBeChecked()
  await expect(page.locator('#settings-auto-select')).toBeChecked()
  await expect(page.locator('[data-concurrency="64"]')).toHaveClass(/is-active/)

  await page.reload()
  await page.locator('.bottom-nav__item', { hasText: '设置' }).click()
  await expect(page.locator('#settings-memory-auto')).toHaveAttribute('aria-pressed', 'true')
  await expect(page.locator('#settings-jvm-args')).toHaveValue('')
  await expect(page.locator('#settings-minimize-launch')).not.toBeChecked()
  await page.locator('.settings-nav__item', { hasText: '下载' }).click()
  await expect(page.locator('#settings-show-snapshots')).not.toBeChecked()
  await page.locator('.settings-nav__item', { hasText: '启动' }).click()
  await page.locator('#settings-memory-manual').click()
  await expect(page.locator('#settings-memory')).toHaveValue('2048')
})

test('Microsoft browser PKCE login links account, launches Bedrock gate-free, and signs out', async ({ page }) => {
  await page.locator('.bottom-nav__item', { hasText: '启动' }).click()
  await page.locator('.chevron-button').click()
  await page.locator('.auth-switch__option', { hasText: '微软' }).click()
  await page.locator('.account-panel__add').click()
  await expect(page.locator('[data-testid="browser-login-card"]')).toBeVisible()
  await expect(page.locator('.browser-card__title')).toHaveText('在浏览器中登录微软账号')
  await expect(page.locator('.browser-card__reopen')).toBeVisible()
  await expect(page.locator('.user-row__name')).toHaveText('Steve', { timeout: 5000 })
  await expect(page.locator('.user-row__meta')).toHaveText('微软账号')
  await expect(page.locator('.account-profile')).toHaveCount(1)
  await expect(page.locator('.account-profile.is-active')).toContainText('Steve')
  await expect(page.locator('.account-profile.is-active')).toContainText('当前账户')
  await expect(page.locator('.account-profile.is-active .account-profile__switch')).toHaveCount(0)

  await page.locator('.chevron-button').click()
  await page.locator('.edition-tab', { hasText: '基岩启动' }).click()
  await page.locator('.version-trigger').click()
  await page.locator('.version-option').first().click()
  await expect(page.locator('.launch-button')).toBeEnabled()
  await expect(page.locator('.launch-button')).toHaveText('启动游戏')
  await expect(page.locator('.login-gate')).toHaveCount(0)
  await page.locator('.launch-button').click()
  await expect(page.locator('.launch-button')).toHaveText(/启动游戏|启动成功/)
  await expect(page.locator('.launch-panel__notice')).toHaveCount(0)

  await page.locator('.chevron-button').click()
  await page.locator('.account-profile.is-active .account-profile__remove').click()
  await expect(page.locator('.signout-confirm__message')).toHaveText('此操作将会退出您的微软账号，是否继续？')
  await page.locator('.signout-confirm__confirm').click()
  await expect(page.locator('.user-row__name')).toHaveText('尚未登录')
  await expect(page.locator('.user-row__meta')).toHaveText('未登录正版账号')
  await expect(page.locator('.launch-button')).toBeEnabled()
  await expect(page.locator('.launch-button')).toHaveText('需登录微软账号')
})

test('account manager confirms sign out, switches saved accounts, and enforces the ten account limit', async ({ page }) => {
  await page.locator('.bottom-nav__item', { hasText: '启动' }).click()
  await page.locator('.chevron-button').click()
  await page.locator('.auth-switch__option', { hasText: '微软' }).click()
  await expect(page.locator('.account-panel__subtitle')).toHaveText('正版账号')
  await expect(page.locator('.account-panel__empty-title')).toHaveText('未登录正版账号')
  await page.locator('.account-panel__primary').click()
  await expect(page.locator('.account-profile.is-active')).toContainText('Steve', { timeout: 5000 })
  await expect(page.locator('.account-profile.is-active')).toContainText('当前账户')
  await expect(page.locator('.account-profile')).toHaveCount(1)
  await expect(page.locator('.user-row__meta')).toHaveText('微软账号')

  await page.locator('.account-profile.is-active .account-profile__remove').click()
  await expect(page.locator('.signout-confirm')).toBeVisible()
  await expect(page.locator('.signout-confirm__message')).toHaveText('此操作将会退出您的微软账号，是否继续？')
  await page.locator('.signout-confirm__cancel').click()
  await expect(page.locator('.signout-confirm')).toHaveCount(0)
  await expect(page.locator('.account-profile.is-active')).toContainText('Steve')

  await page.locator('.account-profile.is-active .account-profile__remove').click()
  await page.locator('.signout-confirm__confirm').click()
  await expect(page.locator('.signout-confirm')).toHaveCount(0)
  await expect(page.locator('.user-row__name')).toHaveText('尚未登录')
  await expect(page.locator('.user-row__meta')).toHaveText('未登录正版账号')

  await page.locator('.account-panel__add').click()
  await expect(page.locator('.account-profile.is-active')).toContainText('Player2', { timeout: 6000 })
  await expect(page.locator('.user-row__name')).toHaveText('Player2')
  await expect(page.locator('.account-profile')).toHaveCount(2)
  await expect(page.locator('.account-profile').first()).toContainText('Player2')
  await expect(page.locator('.account-profile').first()).toContainText('当前账户')
  await expect(page.locator('.account-profile').nth(1)).toContainText('Steve')
  await expect(page.locator('.account-profile').nth(1).locator('.account-profile__switch')).toHaveText('切换')

  await page.locator('.account-profile', { hasText: 'Steve' }).locator('.account-profile__switch').click()
  await expect(page.locator('.account-profile').first()).toContainText('Steve')
  await expect(page.locator('.account-profile').first()).toContainText('当前账户')
  await expect(page.locator('.user-row__name')).toHaveText('Steve')
  await expect(page.locator('.account-profile', { hasText: 'Player2' }).locator('.account-profile__switch')).toHaveText('切换')

  await page.evaluate(() => {
    const saved = Array.from({ length: 10 }, (_, index) => ({
      id: String(index + 1).padStart(32, '0'),
      name: `Saved${index + 1}`,
      active: false,
    }))
    window.localStorage.setItem('acl.preview.savedAccounts.v1', JSON.stringify(saved))
  })
  await page.reload()
  await page.locator('.bottom-nav__item', { hasText: '启动' }).click()
  await page.locator('.chevron-button').click()
  await expect(page.locator('.account-profile')).toHaveCount(10)
  await page.locator('.account-panel__add').click()
  await expect(page.locator('.account-panel__notice.is-error')).toHaveText('最多支持10个账户管理')
  await expect(page.locator('[data-testid="browser-login-card"]')).toHaveCount(0)
})

test('personalization switches themes, uploads and persists a custom background, toggles icon theme, and resets', async ({ page }) => {
  await page.locator('.bottom-nav__item', { hasText: '个性化' }).click()
  await expect(page.locator('.personalize-page')).toBeVisible()
  await expect(page.locator('.appearance-preview__copy h1')).toHaveText('晨白')
  await expect(page.locator('.theme-card')).toHaveCount(7)
  await expect(page.locator('.app-shell')).toHaveAttribute('data-theme', 'white')
  await expect(page.locator('.app-shell')).toHaveAttribute('data-icons', 'fluent')
  await expect(page.locator('.reset-button')).toBeDisabled()

  await page.locator('.theme-card', { hasText: '墨夜' }).click()
  await expect(page.locator('.appearance-preview__copy h1')).toHaveText('墨夜')
  await expect(page.locator('.app-shell')).toHaveAttribute('data-theme', 'ink')
  await expect(page.locator('.personalize-feedback')).toHaveCount(0)
  const inkBackground = await page.locator('.app-shell').evaluate((element) => getComputedStyle(element).backgroundColor)
  expect(inkBackground).toBe('rgb(27, 33, 30)')

  await page.locator('.icon-option', { hasText: '柔彩卡片' }).click()
  await expect(page.locator('.app-shell')).toHaveAttribute('data-icons', 'color')
  await expect(page.locator('.icon-option.is-selected')).toContainText('柔彩卡片')
  await expect
    .poll(async () =>
      page.locator('.bottom-nav__item.is-active .acl-icon').evaluate((element) => getComputedStyle(element).backgroundColor),
    )
    .not.toBe('rgba(0, 0, 0, 0)')

  await page.locator('.background-input').setInputFiles('public/skins/steve.png')
  await expect(page.locator('.background-current')).toBeVisible()
  await expect(page.locator('.personalize-feedback')).toHaveCount(0)
  await expect(page.locator('.app-shell')).toHaveClass(/has-background/)
  await expect(page.locator('.app-backdrop')).toBeVisible()
  expect(await page.locator('.app-backdrop').evaluate((element) => getComputedStyle(element).backgroundImage)).toContain(
    'data:image/jpeg;base64,',
  )

  await page.reload()
  await expect(page.locator('.app-shell')).toHaveAttribute('data-theme', 'ink')
  await expect(page.locator('.app-shell')).toHaveAttribute('data-icons', 'color')
  await expect(page.locator('.app-shell')).toHaveClass(/has-background/)
  await expect(page.locator('.app-backdrop')).toBeVisible()
  await page.locator('.bottom-nav__item', { hasText: '个性化' }).click()
  await expect(page.locator('.theme-card.is-selected')).toContainText('墨夜')
  await expect(page.locator('.icon-option.is-selected')).toContainText('柔彩卡片')
  await expect(page.locator('.background-current')).toBeVisible()

  await page.locator('.ghost-button--danger').click()
  await expect(page.locator('.background-empty')).toBeVisible()
  await expect(page.locator('.app-backdrop')).toHaveCount(0)
  await expect(page.locator('.personalize-feedback')).toHaveCount(0)

  await page.locator('.reset-button').click()
  await expect(page.locator('.app-shell')).toHaveAttribute('data-theme', 'white')
  await expect(page.locator('.app-shell')).toHaveAttribute('data-icons', 'fluent')
  await expect(page.locator('.appearance-preview__copy h1')).toHaveText('晨白')
  await expect(page.locator('.reset-button')).toBeDisabled()
})

test('Java launch uses prepared version in preview', async ({ page }) => {
  await page.locator('.version-trigger').click()
  await page.locator('.version-option').first().click()
  await page.locator('.launch-button').click()
  await expect.poll(() => page.evaluate(() => window.localStorage.getItem('acl.preview.java-launch.v1'))).toContain('"version":"1.21.4"')
  await expect(page.locator('.launch-panel__notice')).toHaveCount(0)
})

test('launch toast shows started status and closes after three seconds', async ({ page }) => {
  await page.locator('.version-trigger').click()
  await page.locator('.version-option').first().click()
  await page.locator('.launch-button').click()
  await expect(page.locator('.launch-toast')).toContainText('游戏已启动')
  await expect(page.locator('.launch-button')).toBeEnabled()
  await expect(page.locator('.launch-toast__timer')).toBeVisible()
  await expect(page.locator('.launch-toast')).toHaveCount(0, { timeout: 4500 })
})

test('fresh install with no Java versions shows installation guidance instead of an unselected state', async ({ page }) => {
  await page.addInitScript(() => {
    window.localStorage.setItem('acl.preview.versions.v1', JSON.stringify({ java: [], bedrock: [] }))
    window.localStorage.removeItem('acl.preview.config.v1')
  })
  await page.reload()
  await expect(page.locator('.edition-tab.is-active')).toHaveText('Java 启动')
  await expect(page.locator('.launch-panel__state')).toHaveText('尚未安装版本')
  await expect(page.locator('.launch-button')).toBeDisabled()
  await expect(page.locator('.launch-button')).toHaveText('尚未安装版本')
  await expect(page.locator('.launch-panel__hint')).toHaveCount(0)
  await expect(page.locator('.core-stage__version')).toHaveText('尚未安装')
  await expect(page.locator('.core-stage img')).toHaveCount(0)
})

test('download catalog shows official type logos, filters version kinds, installs a loader and lists Bedrock versions', async ({ page }) => {
  const pageErrors: string[] = []
  page.on('pageerror', (error) => pageErrors.push(error.message))
  await page.locator('.bottom-nav__item', { hasText: '下载' }).click()
  await expect(page.locator('.download-head__title')).toHaveText('下载游戏')
  const categories = page.locator('.download-category')
  await expect(categories).toHaveCount(6)
  expect((await categories.allTextContents()).map((text) => text.trim())).toEqual(['原版', 'Mod', '光影', '资源包', '整合包', '我的资源'])
  await expect(page.locator('.loader-option')).toHaveCount(0)

  const filters = page.locator('.version-filters button')
  await filters.filter({ hasText: '快照' }).click()
  await expect(page.locator('.catalog-row')).toHaveCount(1)
  await expect(page.locator('.catalog-row')).toContainText('26.5-snapshot')
  await expect(page.locator('.catalog-row .version-logo img')).toHaveAttribute('src', '/logos/version-snapshot.png')
  await filters.filter({ hasText: '愚人节' }).click()
  await expect(page.locator('.catalog-row')).toContainText('25w14craftmine')
  await expect(page.locator('.catalog-row .version-logo img')).toHaveAttribute('src', '/logos/version-april-fools.png')
  await filters.filter({ hasText: '远古版' }).click()
  await expect(page.locator('.catalog-row')).toContainText('b1.7.3')
  await expect(page.locator('.catalog-row .version-logo img')).toHaveAttribute('src', '/logos/version-legacy.png')
  await filters.filter({ hasText: '全部' }).click()
  await expect(page.locator('.catalog-row')).toHaveCount(4)

  const javaSearch = page.locator('[data-java-version-search]')
  await javaSearch.fill('snapshot')
  await expect(page.locator('.catalog-row')).toHaveCount(1)
  await expect(page.locator('.catalog-row')).toContainText('26.5-snapshot')
  await expect(page.locator('.version-filter-count')).toHaveText('1 个')
  await javaSearch.fill('not-a-version')
  await expect(page.locator('.catalog-empty')).toContainText('没有符合条件的版本')
  await expect(page.locator('.catalog-empty__copy')).toHaveCount(0)
  await javaSearch.fill('')
  await expect(page.locator('.catalog-row')).toHaveCount(4)

  await page.locator('.catalog-row__action').nth(0).click()
  const dialog = page.locator('.acl-dialog__panel')
  await expect(dialog).toBeVisible()
  await expect(page.locator('.acl-dialog__title')).toHaveText('安装游戏')
  await expect(dialog.locator('.installer-version.is-selected')).toContainText('26.4.1')
  await expect(dialog.locator('.installer-loader')).toHaveCount(5)
  const loaderLogos = dialog.locator('.installer-loader img')
  await expect(loaderLogos.nth(0)).toHaveAttribute('src', '/logos/java-edition-app.png')
  await expect(loaderLogos.nth(1)).toHaveAttribute('src', '/logos/loader-fabric.png')
  await expect(loaderLogos.nth(2)).toHaveAttribute('src', '/logos/loader-quilt.svg')
  await expect(loaderLogos.nth(3)).toHaveAttribute('src', '/logos/loader-forge-maven.png')
  await expect(loaderLogos.nth(4)).toHaveAttribute('src', '/logos/loader-neoforge.png')
  await dialog.locator('.installer-loader', { hasText: 'Fabric' }).click()
  await expect(page.locator('.acl-dialog__title')).toHaveText('安装 Fabric')
  await expect(dialog.locator('.installer-loader.is-selected')).toContainText('Fabric')
  await expect(dialog.locator('.installer-lv')).toHaveCount(2)
  await expect(dialog.locator('.installer-lv.is-selected')).toContainText('0.16.10')
  await expect(dialog.locator('.installer-confirm')).toContainText('安装 Fabric')
  await dialog.locator('.installer-confirm').click()
  await expect(page.locator('.acl-dialog')).toHaveCount(0, { timeout: 10000 })
  await expect(page.locator('.download-notice')).toContainText('Fabric 0.16.10 安装完成 已选中')
  await page.locator('.bottom-nav__item', { hasText: '启动' }).click()
  await expect(page.locator('.launch-panel__state')).toHaveText('26.4.1-Fabric 0.16.10')

  await page.locator('.bottom-nav__item', { hasText: '下载' }).click()
  await page.locator('.download-tab', { hasText: '基岩版' }).click()
  await expect(page.locator('.bedrock-row')).toHaveCount(18)
  await expect(page.locator('.bedrock-row').first()).toContainText('26.70')
  await expect(page.locator('.bedrock-row .version-logo img').first()).toHaveAttribute('src', '/logos/bedrock-edition-app.png')
  const bedrockSearch = page.locator('[data-bedrock-version-search]')
  await bedrockSearch.fill('deep freeze')
  await expect(page.locator('.bedrock-row')).toHaveCount(1)
  await expect(page.locator('.bedrock-row')).toContainText('26.70')
  await bedrockSearch.fill('missing-build')
  await expect(page.locator('.bedrock-catalog__state')).toContainText('没有匹配的基岩版版本')
  await bedrockSearch.fill('')
  await expect(page.locator('.bedrock-row')).toHaveCount(18)
  await expect(page.locator('.bedrock-card')).toContainText('登录微软账号')
  await expect(page.locator('.bedrock-card__note')).toHaveCount(0)
  await expect(page.locator('.bedrock-card')).not.toContainText('仅限微软正版')
  expect(pageErrors).toEqual([])
})

test('offline skin library imports a PNG, previews it in 3D, edits name and model, selects it, and deletes it', async ({ page }) => {
  const skinPng =
    'iVBORw0KGgoAAAANSUhEUgAAAEAAAABACAYAAACqaXHeAAAAeUlEQVR42u3QMRHAMAwEQSNJbRACGzgBYS5yWHyhLa6/2fW8X0erbAsAAAAAAAAAAAAAAAAAAAAYCbA7WmUDAAAAAAAAAAAAAAAAAAAAJgKcfyJaZQMAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAGAFwO4aIO3AibpwAAAABJRU5ErkJggg=='
  await page.locator('.bottom-nav__item', { hasText: '皮肤库' }).click()
  await expect(page.locator('.skin-card')).toHaveCount(12)
  await page.locator('.skin-import-button').click()
  await expect(page.locator('.skin-dialog')).toBeVisible()
  await page.locator('.skin-dropzone input[type="file"]').setInputFiles({
    name: 'lumen.png',
    mimeType: 'image/png',
    buffer: Buffer.from(skinPng, 'base64'),
  })
  await expect(page.locator('.skin-dropzone__copy')).toContainText('lumen.png')
  await expect(page.locator('.skin-dialog__preview .skin-preview')).toBeVisible()
  await page.locator('.skin-field input').fill('lumen')
  await page.locator('.skin-button-primary').click()
  await expect(page.locator('.skin-dialog')).toHaveCount(0)
  await expect(page.locator('.skin-status')).toContainText('已导入并使用皮肤 lumen')
  await expect(page.locator('.skin-tabs button.is-active')).toContainText('我的')
  const own = page.locator('.skin-own-card')
  await expect(own).toHaveCount(1)
  await expect(own).toContainText('lumen')
  await expect(own).toHaveClass(/is-selected/)
  await expect(page.locator('.skin-stage-card__identity h2')).toHaveText('lumen')

  await own.locator('.skin-own-card__tools button', { hasText: '编辑' }).click()
  await expect(page.locator('.skin-dialog')).toContainText('编辑皮肤信息')
  await page.locator('.skin-field input').fill('夜行者')
  await page.locator('.skin-model-choice button', { hasText: '细臂' }).click()
  await page.locator('.skin-button-primary').click()
  await expect(page.locator('.skin-dialog')).toHaveCount(0)
  await expect(page.locator('.skin-own-card')).toContainText('夜行者')
  await expect(page.locator('.skin-own-card')).toContainText('细臂')
  await expect(page.locator('.skin-stage-card__identity h2')).toHaveText('夜行者')

  await page.reload()
  await page.locator('.bottom-nav__item', { hasText: '皮肤库' }).click()
  await page.locator('.skin-tabs button', { hasText: '我的' }).click()
  await expect(page.locator('.skin-own-card')).toContainText('夜行者')
  await expect(page.locator('.skin-own-card')).toContainText('细臂')
  await page.locator('.skin-own-card__tools button', { hasText: '删除' }).click()
  await expect(page.locator('.skin-own-card__tools button', { hasText: '确认删除' })).toBeVisible()
  await page.locator('.skin-own-card__tools button', { hasText: '确认删除' }).click()
  await expect(page.locator('.skin-own-card')).toHaveCount(0)
  await expect(page.locator('.skin-empty')).toBeVisible()
})

test('skin station search, live 3D preview and one-click apply installs the remote skin with source metadata', async ({ page }) => {
  const pageErrors: string[] = []
  page.on('pageerror', (error) => pageErrors.push(error.message))
  await page.locator('.bottom-nav__item', { hasText: '皮肤库' }).click()
  await expect(page.locator('.skin-card')).toHaveCount(12)
  await expect(page.locator('.skin-search-row__meta')).toContainText('12 款')

  await page.locator('.skin-search input').fill('knight')
  await expect(page.locator('.skin-card')).toHaveCount(1)
  await expect(page.locator('.skin-card').first()).toContainText('Mock Knight')
  await expect(page.locator('.skin-search-row__meta')).toContainText('1 款')

  await page.locator('.skin-card').first().click()
  await expect(page.locator('.skin-stage-card__identity h2')).toHaveText('Mock Knight')
  await expect(page.locator('.skin-stage-card__identity')).toContainText('Photo2Skin 皮肤站')
  await expect(page.locator('.skin-stage-card__identity')).toContainText('Maker 1')
  await expect(page.locator('.skin-preview__canvas')).toBeVisible()
  expect(await page.locator('.skin-preview').getAttribute('style')).toContain('data:image/png')
  await page.locator('.skin-stage-card__views button', { hasText: '背面' }).click()
  await expect(page.locator('.skin-preview')).toHaveAttribute('data-yaw', '152.0')

  await page.locator('.skin-use-button').click()
  await expect(page.locator('.skin-status')).toContainText('已应用 Mock Knight')
  await expect(page.locator('.skin-use-button')).toHaveText('使用中')
  await expect(page.locator('.skin-card__badge')).toContainText('使用中')

  await page.locator('.skin-tabs button', { hasText: '我的' }).click()
  await expect(page.locator('.skin-own-card')).toHaveCount(1)
  await expect(page.locator('.skin-own-card')).toContainText('Mock Knight')
  await expect(page.locator('.skin-own-card')).toContainText('Photo2Skin 皮肤站')
  await expect(page.locator('.skin-own-card')).toHaveClass(/is-selected/)

  await page.locator('.bottom-nav__item', { hasText: '启动' }).click()
  await expect(page.locator('.user-row__avatar-image canvas')).toBeVisible()
  await page.reload()
  await page.locator('.bottom-nav__item', { hasText: '皮肤库' }).click()
  await page.locator('.skin-tabs button', { hasText: '我的' }).click()
  await expect(page.locator('.skin-own-card')).toContainText('Mock Knight')
  await expect(page.locator('.skin-own-card')).toContainText('使用中')
  expect(pageErrors).toEqual([])
})

test('bedrock direct download requires Microsoft account, shows CDN progress and selects the installed version', async ({ page }) => {
  await page.locator('.bottom-nav__item', { hasText: '下载' }).click()
  await page.locator('.download-tab', { hasText: '基岩版' }).click()
  await expect(page.locator('.bedrock-row')).toHaveCount(18)
  const firstRow = page.locator('.bedrock-row').first()
  await expect(firstRow).toContainText('26.70')
  await expect(firstRow).not.toContainText('GDK')
  await expect(firstRow.locator('.bedrock-row__action')).toHaveText('登录后下载')
  await expect(page.locator('.bedrock-card__note')).toHaveCount(0)
  await expect(page.locator('.bedrock-card')).not.toContainText('微软商店')

  await firstRow.locator('.bedrock-row__action').click()
  await expect(page.locator('.home-grid')).toBeVisible()
  await expect(page.locator('#account-panel')).toBeVisible()
  await page.getByRole('button', { name: '使用浏览器登录微软账号' }).click()
  await expect(page.locator('.user-row__name')).toHaveText('Steve', { timeout: 5000 })

  await page.locator('.bottom-nav__item', { hasText: '下载' }).click()
  await page.locator('.download-tab', { hasText: '基岩版' }).click()
  await expect(firstRow.locator('.bedrock-row__action')).toHaveText('下载')
  await firstRow.locator('.bedrock-row__action').click()
  await expect(page.locator('.bedrock-row__progress')).toBeVisible()
  await expect(page.locator('.bedrock-row__bar')).toBeVisible()
  await expect(firstRow.locator('.bedrock-row__action')).toHaveText('已选中', { timeout: 5000 })
  await expect(page.locator('.bedrock-card__notice')).toContainText('已安装并选中')
  await expect(page.locator('.bedrock-card__notice')).toContainText('d1.xboxlive.cn')

  const stored = await page.evaluate(() => JSON.parse(window.localStorage.getItem('acl.preview.versions.v1') ?? '{}'))
  expect(stored.bedrock.some((item: { id: string; directInstall?: boolean }) => item.id === '26.70' && item.directInstall === true)).toBe(true)
  const config = await page.evaluate(() => JSON.parse(window.localStorage.getItem('acl.preview.config.v1') ?? '{}'))
  expect(config.selectedBedrockVersion).toBe('26.70')
})

test('M4 visual system uses new tokens, four-column version dialog, keyboard custom selects, and no page overflow', async ({ page }) => {
  const pageErrors: string[] = []
  page.on('pageerror', (error) => pageErrors.push(error.message))

  await expect(page.locator('.titlebar__badge')).toHaveCount(0)
  expect(await page.locator('.app-shell').evaluate((element) => getComputedStyle(element).backgroundColor)).toBe(
    'rgb(242, 245, 239)',
  )

  for (const label of ['下载', '联机', '个性化', '皮肤库', '资讯', '账户', '设置', '启动']) {
    await page.locator('.bottom-nav__item', { hasText: label }).click()
    const overflow = await page.evaluate(() => document.documentElement.scrollWidth - window.innerWidth)
    expect(overflow).toBeLessThanOrEqual(1)
  }

  await page.locator('.bottom-nav__item', { hasText: '下载' }).click()
  await page.locator('.catalog-row__action').nth(0).click()
  await confirmInstallDialog(page)
  await expect(page.locator('.download-notice')).toContainText('安装完成 已选中')
  await page.locator('.bottom-nav__item', { hasText: '启动' }).click()

  const settingsTrigger = page.locator('.text-action', { hasText: '版本管理' })
  await settingsTrigger.click()
  await expect(page.locator('.acl-dialog')).toBeVisible()
  await expect(page.locator('.acl-dialog__title')).toHaveText('版本管理')
  await expect(page.locator('.acl-dialog__subtitle')).toHaveText('Java 版 26.4.1')
  await expect(page.locator('.vs-col')).toHaveCount(4)
  expect((await page.locator('.vs-col__title').allTextContents()).map((text) => text.trim())).toEqual([
    '版本',
    '运行',
    '占用空间',
    '维护',
  ])
  for (let index = 0; index < 5; index += 1) {
    await page.keyboard.press('Tab')
    const insideDialog = await page.evaluate(() => Boolean(document.activeElement?.closest('.acl-dialog')))
    expect(insideDialog).toBe(true)
  }
  await page.keyboard.press('Escape')
  await expect(page.locator('.acl-dialog')).toHaveCount(0)
  await expect(settingsTrigger).toBeFocused()

  await page.locator('.bottom-nav__item', { hasText: '联机' }).click()
  await expect(page.locator('.online-page')).toBeVisible()
  await page.locator('[data-online-tab="server"]').click()
  await expect(page.locator('.server-panel')).toBeVisible()
  expect(pageErrors).toEqual([])
})

test('M4 minimum window 980x660 keeps pages inside viewport and primary actions reachable', async ({ page }) => {
  const pageErrors: string[] = []
  page.on('pageerror', (error) => pageErrors.push(error.message))
  await page.setViewportSize({ width: 980, height: 660 })
  await page.reload()

  for (const label of ['下载', '联机', '个性化', '皮肤库', '资讯', '账户', '设置', '启动']) {
    await page.locator('.bottom-nav__item', { hasText: label }).click()
    await page.waitForTimeout(220)
    const overflow = await page.evaluate(() => document.documentElement.scrollWidth - window.innerWidth)
    expect(overflow).toBeLessThanOrEqual(1)
  }

  await page.locator('.bottom-nav__item', { hasText: '启动' }).click()
  const launchBox = await page.locator('.launch-panel').boundingBox()
  expect(launchBox).not.toBeNull()
  expect((launchBox?.height ?? 0) <= 390).toBe(true)
  expect((launchBox?.y ?? 0) + (launchBox?.height ?? 0) <= 660).toBe(true)

  await page.locator('.bottom-nav__item', { hasText: '设置' }).click()
  await page.waitForTimeout(260)
  const footerBox = await page.locator('.settings-footer').boundingBox()
  const navBox = await page.locator('.bottom-nav').boundingBox()
  expect(footerBox).not.toBeNull()
  expect(navBox).not.toBeNull()
  expect((footerBox?.y ?? 0) + (footerBox?.height ?? 0) <= (navBox?.y ?? 0) + 1).toBe(true)
  await expect(page.locator('.settings-footer .primary-button')).toBeVisible()
  await expect(page.locator('#settings-memory-auto')).toHaveAttribute('aria-pressed', 'true')
  await expect(page.locator('.memory-auto-summary')).toContainText('4096')

  await page.locator('.bottom-nav__item', { hasText: '联机' }).click()
  await page.waitForTimeout(260)
  const lobbyOverflow = await page.evaluate(() => document.documentElement.scrollWidth - window.innerWidth)
  expect(lobbyOverflow).toBeLessThanOrEqual(1)
  await expect(page.locator('.lobby')).toBeVisible()

  await page.locator('[data-online-tab="server"]').click()
  await page.waitForTimeout(260)
  await expect(page.locator('.server-panel')).toBeVisible()
  const serverOverflow = await page.evaluate(() => document.documentElement.scrollWidth - window.innerWidth)
  expect(serverOverflow).toBeLessThanOrEqual(1)
  expect(pageErrors).toEqual([])
})

test('compact 900x580 keeps settings navigation above footer and personalization scrollable', async ({ page }) => {
  const pageErrors: string[] = []
  page.on('pageerror', (error) => pageErrors.push(error.message))
  await page.setViewportSize({ width: 900, height: 580 })
  await page.reload()

  await page.locator('.bottom-nav__item', { hasText: '设置' }).click()
  await page.waitForTimeout(260)
  const settings = await page.evaluate(() => {
    const nav = document.querySelector('.settings-nav') as HTMLElement
    const footer = document.querySelector('.settings-footer') as HTMLElement
    const bottom = document.querySelector('.bottom-nav') as HTMLElement
    const navRect = nav.getBoundingClientRect()
    const footerRect = footer.getBoundingClientRect()
    const bottomRect = bottom.getBoundingClientRect()
    return {
      navBottom: navRect.bottom,
      navScroll: nav.scrollHeight - nav.clientHeight,
      footerTop: footerRect.top,
      footerBottom: footerRect.bottom,
      bottomTop: bottomRect.top,
    }
  })
  expect(settings.navBottom).toBeLessThanOrEqual(settings.footerTop + 1)
  expect(settings.navScroll).toBeLessThanOrEqual(1)
  expect(settings.footerBottom).toBeLessThanOrEqual(settings.bottomTop + 1)

  await page.locator('.bottom-nav__item', { hasText: '个性化' }).click()
  await page.waitForTimeout(260)
  const personalize = await page.evaluate(() => {
    const panel = document.querySelector('.personalize-page') as HTMLElement
    const bottom = document.querySelector('.bottom-nav') as HTMLElement
    return {
      overflowY: getComputedStyle(panel).overflowY,
      bottom: panel.getBoundingClientRect().bottom,
      navTop: bottom.getBoundingClientRect().top,
    }
  })
  expect(personalize.overflowY).toBe('auto')
  expect(personalize.bottom).toBeLessThanOrEqual(personalize.navTop + 1)
  expect(pageErrors).toEqual([])
})

test('Microsoft account profile drives avatar, syncs skin, manages official capes and falls back to offline skin', async ({ page }) => {
  await page.locator('.bottom-nav__item', { hasText: '皮肤库' }).click()
  await page.locator('.skin-tabs button', { hasText: '官方' }).click()
  await page.locator('.skin-card', { hasText: '艾莉克斯' }).click()
  await page.locator('.skin-use-button').click()
  await page.locator('.bottom-nav__item', { hasText: '启动' }).click()
  await expect(page.locator('.user-row__avatar-image img')).toHaveAttribute('src', '/skins/alex-face.png')
  await page.waitForTimeout(260)

  await page.locator('.chevron-button').click()
  await loginMicrosoftTopbar(page)
  await expect(page.locator('.user-row__avatar-image img')).toHaveAttribute('src', '/skins/steve-face.png')
  await page.locator('.chevron-button').click()

  await page.locator('.bottom-nav__item', { hasText: '皮肤库' }).click()
  await page.locator('.skin-tabs button', { hasText: '官方' }).click()
  await expect(page.locator('.skin-card--microsoft')).toContainText('使用中')
  await expect(page.locator('.skin-card', { hasText: '史蒂夫' })).not.toContainText('使用中')
  await page.locator('.skin-tabs button', { hasText: '皮肤站' }).click()
  await page.locator('.skin-card').first().click()
  await expect(page.locator('.skin-use-button')).toHaveText('使用')
  await page.locator('.skin-use-button').click()
  await expect(page.locator('.skin-status')).toContainText('已同步')
  await expect(page.locator('.skin-use-button')).toHaveText('使用中')
  await page.locator('.bottom-nav__item', { hasText: '启动' }).click()
  await expect(page.locator('.user-row__avatar-image canvas')).toHaveAttribute('aria-label', 'Steve 头像')
  await page.locator('.bottom-nav__item', { hasText: '皮肤库' }).click()

  await page.locator('.skin-tabs button', { hasText: '披风' }).click()
  await expect(page.locator('.cape-scope button.is-active')).toContainText('微软披风')
  await expect(page.locator('.cape-card')).toHaveCount(4)
  await expect(page.locator('.cape-card', { hasText: 'Migrator 披风' })).toContainText('当前')
  await page.locator('.cape-card', { hasText: '樱花披风' }).click()
  await expect(page.locator('.skin-use-button')).toHaveText('使用')
  await page.locator('.skin-use-button').click()
  await expect(page.locator('.skin-status')).toContainText('已切换披风')
  await expect(page.locator('.cape-card.is-selected')).toContainText('樱花披风')
  await expect(page.locator('.skin-preview[data-cape-id]')).toHaveAttribute('data-cape-id', 'mock-cape-cherry')
  await expect(page.locator('.skin-preview[data-cape-id]')).toHaveAttribute('data-cape-texture', /official-cherry/)

  await page.locator('.cape-card', { hasText: '不显示披风' }).click()
  await expect(page.locator('.skin-use-button')).toHaveText('隐藏披风')
  await page.locator('.skin-use-button').click()
  await expect(page.locator('.skin-status')).toContainText('已隐藏披风')
  await expect(page.locator('.skin-preview[data-cape-id]')).toHaveCount(0)

  await page.locator('.cape-scope button', { hasText: '离线披风' }).click()
  await expect(page.locator('.cape-card')).toHaveCount(7)
  await page.locator('.cape-card', { hasText: '钻石披风' }).click()
  await page.locator('.skin-use-button').click()
  await expect(page.locator('.skin-status')).toContainText('已选择离线披风 钻石披风')
  await expect(page.locator('.skin-preview[data-cape-id]')).toHaveAttribute('data-cape-id', 'builtin-diamond')

  await page.locator('.skin-import-button').click()
  await expect(page.locator('.cape-dialog')).toBeVisible()
  const capeResponse = await page.request.get('http://127.0.0.1:4173/capes/builtin-gold.png')
  const capeBuffer = await capeResponse.body()
  await page.locator('.cape-dialog input[type="file"]').setInputFiles({ name: 'gold-copy.png', mimeType: 'image/png', buffer: capeBuffer })
  await page.locator('.cape-dialog input[type="text"]').fill('星金披风')
  await expect(page.locator('.cape-dialog .skin-dialog__preview .skin-preview')).toBeVisible()
  await page.locator('.cape-dialog .skin-button-primary').click()
  await expect(page.locator('.skin-status')).toContainText('已导入离线披风 星金披风')
  await expect(page.locator('.cape-card')).toHaveCount(8)
  await expect(page.locator('.cape-card.is-selected')).toContainText('星金披风')
  await page.locator('.cape-card', { hasText: '星金披风' }).locator('.cape-card__remove').click()
  await expect(page.locator('.cape-card')).toHaveCount(7)

  await page.locator('.bottom-nav__item', { hasText: '启动' }).click()
  await page.waitForTimeout(260)
  await page.locator('.chevron-button').click()
  await page.locator('.account-profile.is-active .account-profile__remove').click()
  await page.locator('.signout-confirm__confirm').click()
  await expect(page.locator('.user-row__name')).toHaveText('尚未登录')
  await expect(page.locator('.user-row__avatar-image img')).toHaveAttribute('src', '/skins/alex-face.png')
})

test('offline capes persist across reload and can be hidden for offline mode', async ({ page }) => {
  await page.locator('.bottom-nav__item', { hasText: '皮肤库' }).click()
  await page.locator('.skin-tabs button', { hasText: '披风' }).click()
  await expect(page.locator('.cape-scope button.is-active')).toContainText('离线披风')
  await expect(page.locator('.cape-card')).toHaveCount(7)
  await page.locator('.cape-card', { hasText: '红石披风' }).click()
  await page.locator('.skin-use-button').click()
  await expect(page.locator('.skin-preview[data-cape-id]')).toHaveAttribute('data-cape-id', 'builtin-redstone')

  await page.reload()
  await page.locator('.bottom-nav__item', { hasText: '皮肤库' }).click()
  await page.locator('.skin-tabs button', { hasText: '披风' }).click()
  await expect(page.locator('.cape-card.is-selected')).toContainText('红石披风')
  await expect(page.locator('.skin-preview[data-cape-id]')).toHaveAttribute('data-cape-id', 'builtin-redstone')

  await page.locator('.cape-card', { hasText: '不使用披风' }).click()
  await page.locator('.skin-use-button').click()
  await expect(page.locator('.skin-status')).toContainText('已关闭离线披风')
  await expect(page.locator('.skin-preview[data-cape-id]')).toHaveCount(0)
})

test('skin station recommends top 50 by likes, updates on refresh, and rotates 3D preview 360 degrees with face overlay', async ({ page }) => {
  const requests: string[] = []
  page.on('request', (request) => {
    if (request.url().includes('/api/library/skins')) {
      requests.push(request.url())
    }
  })
  const ranked = Array.from({ length: 60 }, (_, index) => {
    const likes = index + 1
    return {
      ...mockRemoteSkins[0],
      id: `ranked-${likes}`,
      slug: `ranked-${likes}`,
      name: likes === 60 ? 'Top 60' : `Ranked ${likes}`,
      likes,
      page_url: `https://app.photo2skin.com/skin/ranked-${likes}`,
    }
  })
  await page.route(/^https:\/\/app\.photo2skin\.com\/api\/library\/skins/, async (route) => {
    const query = (new URL(route.request().url()).searchParams.get('q') ?? '').trim().toLowerCase()
    const skins = query ? mockRemoteSkins.filter((item) => item.name.toLowerCase().includes(query)) : ranked
    await route.fulfill({
      status: 200,
      contentType: 'application/json',
      headers: { 'access-control-allow-origin': '*' },
      body: JSON.stringify({ skins, total: skins.length, page: 1, pages: 1 }),
    })
  })

  await page.locator('.bottom-nav__item', { hasText: '皮肤库' }).click()
  await expect(page.locator('.skin-card')).toHaveCount(50)
  await expect(page.locator('.skin-card').first()).toContainText('Top 60')
  await expect(page.locator('.skin-search-row__meta')).toContainText('50 款')
  await expect(page.locator('.skin-feed-tabs button.is-active')).toHaveText('推荐')
  expect(requests.some((url) => url.includes('sort=likes'))).toBe(true)
  const firstRequestCount = requests.length
  await page.locator('.skin-feed-refresh').click()
  await expect.poll(() => requests.length).toBeGreaterThan(firstRequestCount)

  const viewport = page.locator('.skin-stage-card__viewport')
  const viewportBox = await viewport.boundingBox()
  const avatar = page.locator('.skin-stage-card__avatar')
  await expect(avatar).toBeVisible()
  const avatarBox = await avatar.boundingBox()
  expect(viewportBox).not.toBeNull()
  expect(avatarBox).not.toBeNull()
  expect((avatarBox?.x ?? 0) + (avatarBox?.width ?? 0)).toBeLessThanOrEqual((viewportBox?.x ?? 0) + (viewportBox?.width ?? 0) + 1)
  expect((avatarBox?.y ?? 0) + (avatarBox?.height ?? 0)).toBeLessThanOrEqual((viewportBox?.y ?? 0) + (viewportBox?.height ?? 0) + 1)
  await expect(avatar.locator('.skin-face canvas, .skin-face img').first()).toBeVisible()

  await page.locator('.skin-feed-tabs button', { hasText: '全部' }).click()
  await expect(page.locator('.skin-card')).toHaveCount(60)
  await page.locator('.skin-search input').fill('knight')
  await expect(page.locator('.skin-card')).toHaveCount(1)
  await page.locator('.skin-card').first().click()
  await expect(page.locator('.skin-stage-card__identity h2')).toHaveText('Mock Knight')
  await expect(avatar.locator('.skin-face canvas, .skin-face img').first()).toBeVisible()
  await expect(page.locator('.skin-preview__canvas')).toBeVisible()

  const preview = page.locator('.skin-preview')
  const box = await preview.boundingBox()
  expect(box).not.toBeNull()
  const cx = (box?.x ?? 0) + (box?.width ?? 0) / 2
  const cy = (box?.y ?? 0) + (box?.height ?? 0) / 2
  const before = `${await preview.getAttribute('data-yaw')}:${await preview.getAttribute('data-pitch')}`
  await page.mouse.move(cx, cy)
  await page.mouse.down()
  await page.mouse.move(cx + 120, cy + 170, { steps: 10 })
  await page.mouse.up()
  const after = `${await preview.getAttribute('data-yaw')}:${await preview.getAttribute('data-pitch')}`
  expect(after).not.toBe(before)
  const pitch = Number(await preview.getAttribute('data-pitch'))
  expect(Math.abs(pitch)).toBeGreaterThan(40)
  await page.mouse.move(cx, cy)
  await page.mouse.down()
  await page.mouse.move(cx + 340, cy, { steps: 12 })
  await page.mouse.up()
  await page.mouse.move(cx, cy)
  await page.mouse.down()
  await page.mouse.move(cx + 340, cy, { steps: 12 })
  await page.mouse.up()
  const finalYaw = Number(await preview.getAttribute('data-yaw'))
  const finalPitch = Number(await preview.getAttribute('data-pitch'))
  expect(Number.isFinite(finalYaw)).toBe(true)
  expect(Number.isFinite(finalPitch)).toBe(true)
  expect(await page.locator('.skin-preview__canvas').evaluate((element) => (element as HTMLCanvasElement).width)).toBeGreaterThan(0)
})

test('skin library filters wide, slim and HD skins and resets filters when switching search', async ({ page }) => {
  const filterSkins = [
    { ...mockRemoteSkins[0], id: 'wide-one', slug: 'wide-one', name: 'Wide One', model: 'classic', hd: false, likes: 4 },
    { ...mockRemoteSkins[0], id: 'slim-one', slug: 'slim-one', name: 'Slim One', model: 'slim', hd: false, likes: 3 },
    { ...mockRemoteSkins[0], id: 'hd-wide', slug: 'hd-wide', name: 'HD Wide', model: 'classic', hd: true, likes: 2 },
    { ...mockRemoteSkins[0], id: 'hd-slim', slug: 'hd-slim', name: 'HD Slim', model: 'slim', hd: true, likes: 1 },
  ]
  await page.route(/^https:\/\/app\.photo2skin\.com\/api\/library\/skins/, async (route) => {
    const query = (new URL(route.request().url()).searchParams.get('q') ?? '').trim().toLowerCase()
    const skins = query ? filterSkins.filter((item) => item.name.toLowerCase().includes(query)) : filterSkins
    await route.fulfill({
      status: 200,
      contentType: 'application/json',
      headers: { 'access-control-allow-origin': '*' },
      body: JSON.stringify({ skins, total: skins.length, page: 1, pages: 1 }),
    })
  })

  await page.locator('.bottom-nav__item', { hasText: '皮肤库' }).click()
  await expect(page.locator('.skin-card')).toHaveCount(4)
  await expect(page.locator('.skin-model-filters')).toBeVisible()
  await expect(page.locator('.skin-model-filter.is-active')).toHaveText('全部')

  await page.locator('.skin-model-filter', { hasText: '宽臂' }).click()
  await expect(page.locator('.skin-card')).toHaveCount(2)
  await expect(page.locator('.skin-card', { hasText: 'Slim One' })).toHaveCount(0)
  await expect(page.locator('.skin-search-row__meta')).toHaveText('筛选 2 款')

  await page.locator('.skin-model-filter', { hasText: '细臂' }).click()
  await expect(page.locator('.skin-card')).toHaveCount(2)
  await expect(page.locator('.skin-card', { hasText: 'Slim One' })).toBeVisible()
  await expect(page.locator('.skin-card', { hasText: 'Wide One' })).toHaveCount(0)

  await page.locator('.skin-model-filter', { hasText: '高清' }).click()
  await expect(page.locator('.skin-card')).toHaveCount(2)
  await expect(page.locator('.skin-card__model', { hasText: '高清' })).toHaveCount(2)

  await page.locator('.skin-model-filter', { hasText: '全部' }).click()
  await expect(page.locator('.skin-card')).toHaveCount(4)
  await expect(page.locator('.skin-search-row__meta')).toHaveText('4 款')

  await page.locator('.skin-search input').fill('wide')
  await expect(page.locator('.skin-card')).toHaveCount(2)
  await expect(page.locator('.skin-model-filter.is-active')).toHaveText('全部')
  await page.locator('.skin-model-filter', { hasText: '细臂' }).click()
  await expect(page.locator('.skin-empty strong')).toHaveText('没有符合条件的皮肤')
  await page.locator('.skin-empty__action', { hasText: '查看全部' }).click()
  await expect(page.locator('.skin-card')).toHaveCount(2)
  await expect(page.locator('.skin-model-filter.is-active')).toHaveText('全部')
})

test('skin library shows 当前无网络 without requests while offline and reloads automatically when online', async ({ page, context }) => {
  await page.locator('.bottom-nav__item', { hasText: '皮肤库' }).click()
  await expect(page.locator('.skin-card')).toHaveCount(12)

  const requests: string[] = []
  page.on('request', (request) => {
    if (request.url().includes('photo2skin.com')) {
      requests.push(request.url())
    }
  })
  await context.setOffline(true)
  await expect(page.locator('.network-banner')).toContainText('当前无网络')
  await expect(page.locator('.skin-empty--offline strong')).toHaveText('当前无网络')
  await expect(page.locator('.skin-card')).toHaveCount(0)
  await expect(page.locator('.skin-feed-refresh')).toBeDisabled()
  await expect(page.locator('.skin-search-row__meta')).toHaveText('当前无网络')

  await page.locator('.skin-feed-tabs button', { hasText: '全部' }).click()
  await expect(page.locator('.skin-empty--offline strong')).toHaveText('当前无网络')
  await page.locator('.bottom-nav__item', { hasText: '启动' }).click()
  await expect(page.locator('.network-banner')).toContainText('当前无网络')
  await page.locator('.bottom-nav__item', { hasText: '皮肤库' }).click()
  await expect(page.locator('.skin-empty--offline strong')).toHaveText('当前无网络')
  await page.waitForTimeout(350)
  expect(requests).toHaveLength(0)

  await context.setOffline(false)
  await expect(page.locator('.network-banner')).toHaveCount(0)
  await expect(page.locator('.skin-card')).toHaveCount(12)
  await expect(page.locator('.skin-search-row__meta')).toContainText('12 款')
})

test('My skins separates Java and Bedrock management and Bedrock switches existing official skins without importing', async ({ page }) => {
  await page.locator('.chevron-button').click()
  await loginMicrosoftTopbar(page)
  await page.locator('.chevron-button').click()

  await page.locator('.bottom-nav__item', { hasText: '皮肤库' }).click()
  await page.locator('.skin-search input').fill('knight')
  await expect(page.locator('.skin-card')).toHaveCount(1)
  await page.locator('.skin-card').first().click()
  await page.locator('.skin-use-button').click()
  await expect(page.locator('.skin-status')).toContainText('已同步')

  await page.locator('.skin-tabs button', { hasText: '我的' }).click()
  await expect(page.locator('.cape-scope button.is-active')).toContainText('Java 皮肤')
  await page.locator('.cape-scope button', { hasText: '基岩皮肤' }).click()
  await expect(page.locator('.bedrock-skin-bar')).toContainText('同步')
  await expect(page.locator('.bedrock-skin-bar')).not.toContainText('仅同步官方')
  await expect(page.locator('.cape-toolbar__hint')).toHaveCount(0)
  await expect(page.locator('.skin-import-button')).toHaveCount(0)
  await expect(page.locator('.skin-card--microsoft')).toContainText('当前')
  await expect(page.locator('.skin-card--microsoft')).toContainText('Mock Knight')
  const saved = page.locator('.skin-card--face', { hasText: '已保存' })
  await expect(saved).toHaveCount(1)
  await expect(saved).toContainText('Steve')
  await expect(saved.locator('.skin-own-card__tools')).toHaveCount(0)
  await saved.click()
  await expect(page.locator('.skin-use-button')).toHaveText('使用')
  await page.locator('.skin-use-button').click()
  await expect(page.locator('.skin-status')).toContainText('已同步')
  await expect(page.locator('.skin-use-button')).toHaveText('使用中')
  await expect(saved).toHaveCount(1)
  await expect(saved).toContainText('Mock Knight')
})

test('every visible Fluent icon renders real SVG markup and skin avatars are never blank across all pages', async ({ page }) => {
  const pages: Array<[string, string]> = [
    ['启动', '.home-grid'],
    ['下载', '.download-page'],
    ['联机', '.online-page'],
    ['个性化', '.personalize-page'],
    ['皮肤库', '.skins-page'],
    ['资讯', '.news-page'],
    ['账户', '.account-page'],
    ['设置', '.settings-page'],
  ]
  for (const [label, selector] of pages) {
    await page.locator('.bottom-nav__item', { hasText: label }).click()
    await expect(page.locator(selector)).toBeVisible()
    await page.waitForFunction(() => {
      const images = Array.from(document.querySelectorAll('.skin-face img')) as HTMLImageElement[]
      return images.length > 0 && images.every((image) => image.complete && image.naturalWidth > 0)
    })
    const report = await page.evaluate(() => {
      const icons = Array.from(document.querySelectorAll('.acl-icon'))
      return {
        iconCount: icons.length,
        missingIcons: icons.filter((icon) => !icon.querySelector('svg') && !icon.querySelector('.acl-icon__fallback')).map((icon) => icon.getAttribute('data-icon')),
        blankFaces: Array.from(document.querySelectorAll('.skin-face img')).filter((image) => {
          const img = image as HTMLImageElement
          return !(img.complete && img.naturalWidth > 0)
        }).map((image) => image.getAttribute('src')),
      }
    })
    expect(report.iconCount).toBeGreaterThan(0)
    expect(report.missingIcons).toEqual([])
    expect(report.blankFaces).toEqual([])
  }
})


test('Windows settings hide the compatibility layer directory', async ({ page }) => {
  await page.locator('.bottom-nav__item', { hasText: '设置' }).click()
  await page.locator('.settings-nav__item', { hasText: '数据' }).click()
  await expect(page.locator('[data-storage-path="javaDir"]')).toBeVisible()
  await expect(page.locator('[data-storage-path="runtimeDir"]')).toHaveCount(0)
  await expect(page.locator('.settings-group', { hasText: '存储位置' })).not.toContainText('兼容层')
  await page.evaluate(() => window.localStorage.setItem('acl.preview.platform.v1', 'linux'))
  await page.reload()
  await page.locator('.bottom-nav__item', { hasText: '设置' }).click()
  await page.locator('.settings-nav__item', { hasText: '数据' }).click()
  await expect(page.locator('[data-storage-path="runtimeDir"]')).toHaveCount(1)
})

test('download catalog rows reveal downward on load and page change', async ({ page }) => {
  await page.locator('.bottom-nav__item', { hasText: '下载' }).click()
  await expect(page.locator('.catalog-row').first()).toBeVisible()
  const firstPage = await page.locator('.catalog-row').evaluateAll((rows) =>
    rows.slice(0, 4).map((row) => {
      const animations = row.getAnimations() as Array<Animation & { id?: string }>
      const reveal = animations.find((animation) => animation.id === 'acl-list-reveal')
      const timing = reveal?.effect?.getTiming()
      return { reveal: Boolean(reveal), delay: Number(timing?.delay ?? 0) }
    }),
  )
  expect(firstPage.every((row) => row.reveal)).toBe(true)
  expect(firstPage[0].delay).toBe(0)
  expect(firstPage[1].delay).toBeGreaterThan(0)
  await page.locator('.download-tab', { hasText: '基岩版' }).click()
  await expect(page.locator('.bedrock-row').first()).toBeVisible()
  const bedrockRows = await page.locator('.bedrock-row').evaluateAll((rows) =>
    rows.slice(0, 4).map((row) => row.getAnimations().some((animation) => (animation as Animation & { id?: string }).id === 'acl-list-reveal')),
  )
  expect(bedrockRows.every(Boolean)).toBe(true)
})

test('storage locations can be edited, persisted, and opened', async ({ page }) => {
  await page.evaluate(() => window.localStorage.setItem('acl.preview.platform.v1', 'linux'))
  await page.reload()
  await page.locator('.bottom-nav__item', { hasText: '设置' }).click()
  await page.locator('.settings-nav__item', { hasText: '数据' }).click()
  const javaInput = page.locator('[data-storage-path="javaDir"]')
  const bedrockInput = page.locator('[data-storage-path="bedrockDir"]')
  const runtimeInput = page.locator('[data-storage-path="runtimeDir"]')
  await expect(javaInput).toHaveValue('/home/user/.local/share/com.crsstudio.acl/.minecraft-Java')
  await expect(runtimeInput).toHaveValue('/home/user/.local/share/com.crsstudio.acl/ACL/runtimes')
  await javaInput.fill('/tmp/acl-java')
  await bedrockInput.fill('/tmp/acl-bedrock')
  await runtimeInput.fill('/tmp/acl-runtime')
  await expect(page.locator('.settings-footer__hint')).toContainText('未保存')
  await page.locator('.settings-footer .primary-button').click()
  await expect(page.locator('.feedback')).toContainText('设置已保存')
  const stored = await page.evaluate(() => JSON.parse(window.localStorage.getItem('acl.preview.config.v1') || '{}'))
  expect(stored.javaDir).toBe('/tmp/acl-java')
  expect(stored.bedrockDir).toBe('/tmp/acl-bedrock')
  expect(stored.runtimeDir).toBe('/tmp/acl-runtime')
  await page.locator('[data-storage-open="runtimeDir"]').click()
  await expect(page.locator('.feedback')).toContainText('已打开兼容层目录')
  await page.reload()
  await page.locator('.bottom-nav__item', { hasText: '设置' }).click()
  await page.locator('.settings-nav__item', { hasText: '数据' }).click()
  await expect(page.locator('[data-storage-path="javaDir"]')).toHaveValue('/tmp/acl-java')
  await expect(page.locator('[data-storage-path="bedrockDir"]')).toHaveValue('/tmp/acl-bedrock')
  await expect(page.locator('[data-storage-path="runtimeDir"]')).toHaveValue('/tmp/acl-runtime')
  await page.locator('[data-storage-path="javaDir"]').fill('relative/java')
  await page.locator('.settings-footer .primary-button').click()
  await expect(page.locator('.feedback--error')).toContainText('绝对路径')
  await page.locator('[data-storage-path="javaDir"]').fill('\\\\server\\share\\mc')
  await page.locator('.settings-footer .primary-button').click()
  await expect(page.locator('.feedback')).toContainText('设置已保存')
  const uncStored = await page.evaluate(() => JSON.parse(window.localStorage.getItem('acl.preview.config.v1') || '{}'))
  expect(uncStored.javaDir).toBe('\\\\server\\share\\mc')
})

test('switching Java storage directory reconciles stale version selection', async ({ page }) => {
  await expect(page.locator('.launch-panel__state')).toHaveText('1.21.4')
  await page.locator('.bottom-nav__item', { hasText: '设置' }).click()
  await page.locator('.settings-nav__item', { hasText: '数据' }).click()
  await page.locator('[data-storage-path="javaDir"]').fill('/tmp/acl-java-empty')
  await page.locator('.settings-footer .primary-button').click()
  await expect(page.locator('.feedback')).toContainText('设置已保存')
  const stored = await page.evaluate(() => JSON.parse(window.localStorage.getItem('acl.preview.config.v1') || '{}'))
  expect(stored.javaDir).toBe('/tmp/acl-java-empty')
  expect(stored.selectedJavaVersion).toBe('')
  await page.locator('.bottom-nav__item', { hasText: '启动' }).click()
  await expect(page.locator('.launch-panel__state')).toHaveText('尚未安装版本')

  await page.locator('.bottom-nav__item', { hasText: '设置' }).click()
  await page.locator('.settings-nav__item', { hasText: '数据' }).click()
  await page.locator('.storage-path__button', { hasText: '默认' }).click()
  await page.locator('.settings-footer .primary-button').click()
  await expect(page.locator('.feedback')).toContainText('设置已保存')
  const restored = await page.evaluate(() => JSON.parse(window.localStorage.getItem('acl.preview.config.v1') || '{}'))
  expect(restored.javaDir).toBe('')
  expect(restored.selectedJavaVersion).toBe('1.21.4')
  await page.locator('.bottom-nav__item', { hasText: '启动' }).click()
  await expect(page.locator('.launch-panel__state')).toHaveText('1.21.4')
})

test('extended settings cover launch, download, updates and data with persistence', async ({ page }) => {
  await page.locator('.bottom-nav__item', { hasText: '设置' }).click()
  await expect(page.locator('.settings-nav__item')).toHaveCount(6)
  await expect(page.locator('.settings-nav__item', { hasText: '外观' })).toHaveCount(0)

  await page.locator('#settings-window-custom').click()
  await expect(page.locator('#settings-window-width')).toBeVisible()
  await page.locator('#settings-window-width').fill('1280')
  await page.locator('#settings-window-height').fill('720')
  await page.locator('.switch:has(#settings-verify-before-launch)').click()
  await page.locator('.switch:has(#settings-auto-download-java)').click()
  await page.locator('#settings-game-args').fill('--demo')
  await page.locator('.check-option:has(#settings-auto-chinese)').click()
  await page.locator('.check-option:has(#settings-disable-java-launch-wrapper)').click()
  await expect(page.locator('#settings-use-high-performance-gpu')).toBeChecked()
  await page.locator('#settings-process-priority').click()
  await page.getByRole('option', { name: '高', exact: true }).click()

  await page.locator('.settings-nav__item', { hasText: '下载' }).click()
  await page.locator('[data-concurrency="96"]').click()
  await page.locator('#settings-download-speed').fill('2048')
  await page.locator('.switch', { hasText: '显示愚人节版本' }).click()
  await page.locator('.switch:has(#settings-auto-select)').click()

  await page.locator('.settings-nav__item', { hasText: '更新' }).click()
  await expect(page.locator('.update-box')).toContainText('当前已是最新版本')
  await page.locator('#settings-update-channel-beta').click()
  await page.locator('.switch:has(#settings-auto-check-updates)').click()

  await page.locator('.settings-nav__item', { hasText: '数据' }).click()
  await page.locator('[data-retention="10"]').click()
  await page.locator('.settings-open-directory').first().click()
  await expect(page.locator('.feedback')).toContainText('已打开启动器目录')
  await page.locator('.settings-footer .primary-button').click()
  await expect(page.locator('.feedback')).toContainText('设置已保存')

  await page.locator('.bottom-nav__item', { hasText: '个性化' }).click()
  await expect(page.locator('[data-personalize-animations]')).toBeChecked()
  await page.locator('.effect-row').click()
  await expect(page.locator('.app-shell')).toHaveAttribute('data-motion', 'off')
  await expect(page.locator('[data-personalize-transparency]')).toHaveCount(0)
  await expect(page.locator('.app-shell')).not.toHaveAttribute('data-transparency', 'off')

  await page.evaluate(() => window.localStorage.setItem('acl.preview.updateAvailable', '1'))
  await page.reload()
  await page.locator('.bottom-nav__item', { hasText: '设置' }).click()
  await page.locator('.settings-nav__item', { hasText: '更新' }).click()
  await expect(page.locator('.update-box')).toContainText('尚未检查')
  await page.locator('.update-check-button').click()
  await expect(page.locator('.update-box__status')).toContainText('发现新版本 0.2.0-beta.1')

  await page.locator('.settings-nav__item', { hasText: '启动' }).click()
  await expect(page.locator('#settings-window-custom')).toHaveAttribute('aria-pressed', 'true')
  await expect(page.locator('#settings-window-width')).toHaveValue('1280')
  await expect(page.locator('#settings-window-height')).toHaveValue('720')
  await expect(page.locator('#settings-verify-before-launch')).toBeChecked()
  await expect(page.locator('#settings-auto-download-java')).not.toBeChecked()
  await expect(page.locator('#settings-game-args')).toHaveValue('--demo')
  await expect(page.locator('#settings-version-isolation')).toBeChecked()
  await expect(page.locator('#settings-auto-chinese')).not.toBeChecked()
  await expect(page.locator('#settings-disable-java-launch-wrapper')).toBeChecked()
  await expect(page.locator('#settings-use-high-performance-gpu')).toBeChecked()
  await expect(page.locator('#settings-process-priority')).toContainText('高')
  await page.locator('#settings-window-width').fill('100')
  await page.locator('.settings-footer .primary-button').click()
  await expect(page.locator('.feedback--error')).toContainText('窗口宽度')
  await page.locator('#settings-window-width').fill('1280')

  await page.locator('.settings-nav__item', { hasText: '下载' }).click()
  await expect(page.locator('[data-concurrency="96"]')).toHaveClass(/is-active/)
  await expect(page.locator('#settings-download-speed')).toHaveValue('2048')
  await expect(page.locator('.preset-chip', { hasText: '2 MB/s' })).toHaveClass(/is-active/)
  await expect(page.locator('#settings-show-april-fools')).not.toBeChecked()
  await expect(page.locator('#settings-auto-select')).not.toBeChecked()
  await page.locator('.settings-nav__item', { hasText: '更新' }).click()
  await expect(page.locator('#settings-update-channel-beta')).toHaveAttribute('aria-pressed', 'true')
  await expect(page.locator('#settings-auto-check-updates')).not.toBeChecked()
  await page.locator('.settings-nav__item', { hasText: '数据' }).click()
  await expect(page.locator('[data-retention="10"]')).toHaveClass(/is-active/)
  await expect(page.locator('.settings-open-directory').first()).toBeVisible()

  await page.locator('.bottom-nav__item', { hasText: '个性化' }).click()
  await page.locator('.theme-card[aria-label="选择晴空主题"]').click()
  await expect(page.locator('.app-shell')).toHaveAttribute('data-theme', 'sky')
  await page.locator('.icon-option').nth(1).click()
  await expect(page.locator('.app-shell')).toHaveAttribute('data-icons', 'color')
  await page.locator('.theme-card[aria-label="选择晨白主题"]').click()
  await page.locator('.icon-option').nth(0).click()
  await expect(page.locator('.app-shell')).toHaveAttribute('data-theme', 'white')

  await expect(page.locator('[data-personalize-animations]')).not.toBeChecked()
})

test('download page respects version visibility and automatic selection settings', async ({ page }) => {
  await page.locator('.bottom-nav__item', { hasText: '设置' }).click()
  await page.locator('.settings-nav__item', { hasText: '下载' }).click()
  await page.locator('.switch', { hasText: '显示愚人节版本' }).click()
  await page.locator('.switch', { hasText: '显示远古版本' }).click()
  await page.locator('.switch:has(#settings-auto-select)').click()
  await page.locator('.settings-footer .primary-button').click()
  await expect(page.locator('.feedback')).toContainText('设置已保存')

  await page.locator('.bottom-nav__item', { hasText: '下载' }).click()
  await expect(page.locator('.catalog-row')).toHaveCount(2)
  await expect(page.locator('.catalog-row').nth(0)).toContainText('26.4.1')
  await expect(page.locator('.catalog-row').nth(1)).toContainText('26.5-snapshot')
  await page.locator('.catalog-row__action').nth(0).click()
  await confirmInstallDialog(page)
  await expect(page.locator('.download-notice')).toContainText('Java 26.4.1 安装完成')
  await expect(page.locator('.download-notice')).not.toContainText('已选中')
})

test('ACL friends: duplicate usernames, requests, invite, auto-install Fabric, auto-join room and manage friends', async ({ page }) => {
  const pageErrors: string[] = []
  page.on('pageerror', (error) => pageErrors.push(error.message))

  const hostId = await registerPreviewAccount(page, 'HostA')
  await renamePreviewAccount(page, 'HostA')
  await logoutPreviewAccount(page)

  const guestId = await registerPreviewAccount(page, 'GuestB')
  expect(guestId).not.toBe(hostId)
  await renamePreviewAccount(page, 'HostA')
  await renamePreviewAccount(page, 'GuestB')
  await logoutPreviewAccount(page)

  await loginPreviewAccount(page, hostId)
  await openFriendsPage(page)
  await page.locator('[data-friend-add-input]').fill('ACL-AAAA-BBBB-CCCC')
  await page.locator('.add-form button').click()
  await expect(page.locator('.add-error')).toContainText('未找到')
  await page.locator('[data-friend-add-input]').fill(guestId.replace(/-/g, '').toLowerCase())
  await expect(page.locator('[data-friend-add-input]')).toHaveValue(guestId)
  await page.locator('.add-form button').click()
  await expect(page.locator('.friends-banner')).toContainText('好友申请已发送')
  await expect(page.locator('.outgoing-block')).toContainText('GuestB')
  await expect(page.locator('.outgoing-block')).toContainText('取消申请')
  await page.locator('[data-request-cancel]').click()
  await expect(page.locator('.friends-banner')).toContainText('已取消好友申请')
  await expect(page.locator('.outgoing-block')).toHaveCount(0)
  await page.locator('[data-friend-add-input]').fill(guestId)
  await page.locator('.add-form button').click()
  await expect(page.locator('.outgoing-block')).toContainText('GuestB')
  await logoutPreviewAccount(page)

  await loginPreviewAccount(page, guestId)
  await openFriendsPage(page)
  await expect(page.locator('.bottom-nav__badge')).toHaveText('1')
  await expect(page.locator('[data-friend-request]')).toContainText('HostA')
  await page.locator('[data-friend-request] .mini-button--primary').click()
  await expect(page.locator('[data-friend-row]')).toContainText('HostA')
  await expect(page.locator('.bottom-nav__badge')).toHaveCount(0)
  await logoutPreviewAccount(page)

  await loginPreviewAccount(page, hostId)
  await openFriendsPage(page)
  await expect(page.locator('[data-friend-row]')).toContainText('GuestB')
  await page.locator('.bottom-nav__item', { hasText: '启动' }).click()
  await page.locator('.launch-button').click()
  await page.waitForTimeout(320)
  await openFriendsPage(page)
  await expect(page.locator('.game-card')).toContainText('游戏中')
  await expect(page.locator('.game-card')).toContainText('1.21.4')
  await page.locator('[data-friend-row] .row-action--invite').click()
  await expect(page.locator('.outgoing-block')).toContainText('GuestB')
  await expect(page.locator('.outgoing-block')).toContainText('1.21.4')
  await expect(page.locator('.outgoing-block')).toContainText('分钟内有效')
  await logoutPreviewAccount(page)

  await loginPreviewAccount(page, guestId)
  await openFriendsPage(page)
  await expect(page.locator('.bottom-nav__badge')).toHaveText('1')
  await expect(page.locator('[data-friend-invite]')).toContainText('HostA')
  await page.locator('[data-invite-join]').click()
  await expect(page.locator('.join-dialog')).toBeVisible()
  await page.keyboard.press('Escape')
  await expect(page.locator('.join-dialog')).toHaveCount(0)
  await page.locator('[data-invite-join]').click()
  await expect(page.locator('.join-dialog')).toBeVisible()
  await expect(page.locator('.join-dialog__eyebrow')).toContainText('分钟内有效')
  await expect(page.locator('.loader-option')).toHaveCount(5)
  await expect(page.locator('[data-join-loader="vanilla"]')).toContainText('已安装')
  await expect(page.locator('[data-join-loader="fabric"]')).toContainText('需安装')
  await page.locator('[data-join-loader="fabric"]').click()
  await expect(page.locator('.join-install-hint')).toHaveText('当前没有安装此版本')
  await expect(page.locator('[data-join-confirm]')).toHaveText('安装并加入')
  await page.locator('[data-join-confirm]').click()
  await expect(page.locator('.join-dialog')).toHaveCount(0, { timeout: 10000 })
  await expect(page.locator('.joined-banner')).toContainText('已加入 HostA 的房间')
  await expect(page.locator('.game-card')).toContainText('Fabric')

  const guestState = await page.evaluate(() => {
    const versions = JSON.parse(localStorage.getItem('acl.preview.versions.v1') || '{}') as { java?: Array<Record<string, unknown>> }
    const config = JSON.parse(localStorage.getItem('acl.preview.config.v1') || '{}') as Record<string, unknown>
    const friends = JSON.parse(localStorage.getItem('acl.preview.friends.v1') || '{}') as { session: string; presence: Record<string, Record<string, unknown>> }
    const terracotta = JSON.parse(localStorage.getItem('acl.preview.terracotta.v1') || '{}') as Record<string, unknown>
    const lastLaunch = JSON.parse(localStorage.getItem('acl.preview.java-launch.v1') || '{}') as Record<string, unknown>
    return { versions, config, friends, terracotta, lastLaunch }
  })
  const fabricVersion = guestState.versions.java?.find((item) => item.loader === 'fabric')
  expect(fabricVersion?.mcVersion).toBe('1.21.4')
  expect(fabricVersion?.loaderVersion).toBe('0.16.10')
  expect(String(guestState.config.selectedJavaVersion)).toBe('1.21.4-Fabric 0.16.10')
  expect(guestState.terracotta.phase).toBe('guest-ok')
  expect(guestState.terracotta.room).toBe('U/7K2M-9Q4X-W6RT-1D8P')
  expect(guestState.terracotta.profile).toBe('GuestB')
  expect(guestState.friends.presence[guestId]?.running).toBe(true)
  expect(guestState.friends.presence[guestId]?.loader).toBe('fabric')
  expect(String(guestState.lastLaunch.version)).toBe('1.21.4-Fabric 0.16.10')
  expect(guestState.lastLaunch.quickPlayMultiplayer).toBe('127.0.0.1')
  await logoutPreviewAccount(page)

  await loginPreviewAccount(page, hostId)
  await openFriendsPage(page)
  const guestRow = page.locator('[data-friend-row]', { hasText: 'GuestB' })
  await expect(guestRow).toContainText('正在玩')
  await expect(guestRow).toContainText('Fabric')
  const faceSources = await page.locator('.friends-page img').evaluateAll((nodes) =>
    nodes.map((node) => ({
      src: node.getAttribute('src') ?? '',
      loaded: (node as HTMLImageElement).complete && (node as HTMLImageElement).naturalWidth > 0,
    })),
  )
  expect(faceSources.length).toBeGreaterThanOrEqual(2)
  expect(faceSources.every((item) => item.loaded && /^\/skins\/(alex|ari|efe|kai|makena|noor|steve|sunny|zuri)-face\.png$/.test(item.src))).toBe(true)
  await guestRow.locator('.row-action', { hasText: '收藏' }).click()
  await expect(guestRow.locator('.favorite-tag')).toHaveText('收藏')
  await guestRow.locator('.row-action', { hasText: '备注' }).click()
  await guestRow.locator('.note-form input').fill('周末开荒')
  await guestRow.locator('.note-form button[type="submit"]').click()
  await expect(guestRow.locator('.friend-note')).toHaveText('周末开荒')
  await page.locator('.filter-pill', { hasText: '收藏' }).click()
  await expect(page.locator('[data-friend-row]')).toHaveCount(1)
  await page.locator('.filter-pill', { hasText: '在线' }).click()
  await expect(page.locator('[data-friend-row]')).toHaveCount(1)
  await page.locator('.filter-pill', { hasText: '全部' }).click()
  await guestRow.locator('.row-action', { hasText: '删除' }).click()
  await expect(guestRow.locator('.row-action--danger')).toHaveText('确认删除')
  await guestRow.locator('.row-action--danger').click()
  await expect(page.locator('.friends-empty')).toContainText('还没有好友')
  expect(pageErrors).toEqual([])
})

test('ACL friends locked Fabric invite shows inviter config, prompts install, and fits 980x660', async ({ page }) => {
  const pageErrors: string[] = []
  page.on('pageerror', (error) => pageErrors.push(error.message))
  await page.setViewportSize({ width: 980, height: 660 })
  const now = Math.floor(Date.now() / 1000)
  const hostId = 'ACL-7K2M-9Q4X-W6RT'
  const guestId = 'ACL-3N8P-5V7C-2H6J'
  const fabricId = 'fabric-loader-0.16.10-1.21.4'
  await page.addInitScript(
    ({ now, hostId, guestId, fabricId }) => {
      const versions = JSON.parse(localStorage.getItem('acl.preview.versions.v1') || '{}') as Record<string, unknown>
      const java = Array.isArray(versions.java) ? (versions.java as Array<Record<string, unknown>>) : []
      versions.java = [
        ...java.filter((item) => item.id !== fabricId),
        {
          id: fabricId,
          edition: 'java',
          type: 'release',
          releaseTime: '2026-12-20T00:00:00+00:00',
          hasJar: true,
          loader: 'fabric',
          loaderVersion: '0.16.10',
          mcVersion: '1.21.4',
          modCount: 2,
        },
      ]
      localStorage.setItem('acl.preview.versions.v1', JSON.stringify(versions))
      const config = JSON.parse(localStorage.getItem('acl.preview.config.v1') || '{}') as Record<string, unknown>
      config.edition = 'java'
      config.selectedJavaVersion = fabricId
      localStorage.setItem('acl.preview.config.v1', JSON.stringify(config))
      localStorage.setItem(
        'acl.preview.friends.v1',
        JSON.stringify({
          accounts: [
            { aclId: hostId, username: 'FabricHost', password: 'secret123', createdAt: now - 120 },
            { aclId: guestId, username: 'FabricGuest', password: 'secret123', createdAt: now - 100 },
          ],
          session: hostId,
          friendships: [{ a: hostId, b: guestId, createdAt: now - 80 }],
          meta: {
            [hostId]: { [guestId]: { favorite: false, note: '', addedAt: now - 80 } },
            [guestId]: { [hostId]: { favorite: false, note: '', addedAt: now - 80 } },
          },
          requests: [],
          invites: [],
          presence: {},
        }),
      )
    },
    { now, hostId, guestId, fabricId },
  )
  await page.reload()
  await openFriendsPage(page)
  await expect(page.locator('.account-card__name strong')).toHaveText('FabricHost')
  const overflowHost = await page.evaluate(() => document.documentElement.scrollWidth - window.innerWidth)
  expect(overflowHost).toBeLessThanOrEqual(1)
  await expect(page.locator('[data-friend-row]')).toContainText('FabricGuest')

  await page.locator('.bottom-nav__item', { hasText: '启动' }).click()
  await expect(page.locator('.launch-panel__state')).toHaveText(fabricId)
  await page.locator('.launch-button').click()
  await page.waitForTimeout(300)
  await openFriendsPage(page)
  await expect(page.locator('.game-card')).toContainText('Fabric')
  await page.locator('[data-friend-row] .row-action--invite').click()
  await expect(page.locator('.outgoing-block')).toContainText('FabricGuest')
  await page.locator('.outgoing-block .text-action', { hasText: '取消邀请' }).click()
  await expect(page.locator('.outgoing-block')).toHaveCount(0)
  await page.locator('[data-friend-row] .row-action--invite').click()
  await expect(page.locator('.outgoing-block')).toContainText('FabricGuest')
  await logoutPreviewAccount(page)
  await page.locator('.bottom-nav__item', { hasText: '启动' }).click()
  await page.locator('.text-action', { hasText: '版本管理' }).click()
  await page.locator('.version-settings__remove').click()
  await expect(page.locator('.version-settings__remove')).toContainText('再次点击')
  await page.locator('.version-settings__remove').click()
  await expect(page.locator('.acl-dialog__body')).toContainText('已卸载 Java 版')
  await page.locator('.version-settings__done').click()
  await expect(page.locator('.acl-dialog')).toHaveCount(0)
  await page.waitForTimeout(220)
  await openFriendsPage(page)

  await loginPreviewAccount(page, guestId)
  await openFriendsPage(page)
  await expect(page.locator('[data-friend-invite]')).toContainText('FabricHost')
  await page.locator('[data-invite-join]').click()
  await expect(page.locator('.join-loaders')).toHaveCount(0)
  await expect(page.locator('.join-locked')).toContainText('Fabric')
  await expect(page.locator('.join-locked')).toContainText(fabricId)
  await expect(page.locator('.join-note')).toHaveCount(0)
  await expect(page.locator('.join-install-hint')).toContainText('当前没有安装此版本')
  await expect(page.locator('[data-join-confirm]')).toHaveText('安装并加入')
  const overflowDialog = await page.evaluate(() => document.documentElement.scrollWidth - window.innerWidth)
  expect(overflowDialog).toBeLessThanOrEqual(1)
  await expect(page.locator('[data-join-confirm]')).toBeInViewport()
  await page.locator('[data-join-confirm]').click()
  await expect(page.locator('.join-dialog')).toHaveCount(0, { timeout: 10000 })
  await expect(page.locator('.joined-banner')).toContainText('已加入 FabricHost 的房间')
  const state = await page.evaluate(() => {
    const versions = JSON.parse(localStorage.getItem('acl.preview.versions.v1') || '{}') as { java?: Array<Record<string, unknown>> }
    const config = JSON.parse(localStorage.getItem('acl.preview.config.v1') || '{}') as Record<string, unknown>
    const friends = JSON.parse(localStorage.getItem('acl.preview.friends.v1') || '{}') as { presence: Record<string, Record<string, unknown>> }
    const terracotta = JSON.parse(localStorage.getItem('acl.preview.terracotta.v1') || '{}') as Record<string, unknown>
    const lastLaunch = JSON.parse(localStorage.getItem('acl.preview.java-launch.v1') || '{}') as Record<string, unknown>
    return { versions, config, friends, terracotta, lastLaunch }
  })
  expect(state.versions.java?.filter((item) => item.loader === 'fabric').length).toBe(1)
  expect(String(state.config.selectedJavaVersion)).toBe('1.21.4-Fabric 0.16.10')
  expect(state.friends.presence[guestId]?.loader).toBe('fabric')
  expect(state.terracotta.phase).toBe('guest-ok')
  expect(String(state.lastLaunch.version)).toBe('1.21.4-Fabric 0.16.10')
  expect(state.lastLaunch.quickPlayMultiplayer).toBe('127.0.0.1')
  expect(pageErrors).toEqual([])
})
test('account page handles ACL auth, offline username sync, Microsoft linking and logout confirmation', async ({ page }) => {
  const pageErrors: string[] = []
  page.on('pageerror', (error) => pageErrors.push(error.message))
  await openAccountPage(page)
  await expect(page.locator('.account-state')).toHaveCount(0)
  await expect(page.locator('.account-head')).not.toContainText('未登录')
  await expect(page.locator('.account-head')).not.toContainText('已登录')
  await page.locator('[data-account-tab="register"]').click()
  await page.locator('[data-account-field="username"]').fill('陈默')
  await page.locator('[data-account-field="password"]').fill('secret123')
  await page.locator('.auth-form .primary-button').click()
  await expect(page.locator('.field-error')).toContainText('3 至 16 位字母数字下划线')

  await page.locator('[data-account-field="username"]').fill('ChenMo')
  await page.locator('.auth-form .primary-button').click()
  await expect(page.locator('.profile-name strong')).toHaveText('ChenMo')
  const aclId = (await page.locator('.profile-card .id-row code').textContent())?.trim() ?? ''
  expect(aclId).toMatch(/^ACL-[A-Z0-9]{4}-[A-Z0-9]{4}-[A-Z0-9]{4}$/)

  await page.locator('.offline-card [data-offline-username]').fill('中文名')
  await expect(page.locator('.offline-card .primary-button')).toBeDisabled()
  await page.locator('.offline-card [data-offline-username]').fill('Ab_12')
  await page.locator('.offline-card .primary-button').click()
  await expect(page.locator('.account-banner')).toContainText('离线用户名已保存')
  await expect(page.locator('.offline-current')).toContainText('当前 Ab_12')
  await page.locator('[data-offline-use-acl]').click()
  await expect(page.locator('.offline-card [data-offline-username]')).toHaveValue('ChenMo')
  await expect(page.locator('.offline-current')).toContainText('当前 ChenMo')

  await page.locator('.microsoft-card .primary-button', { hasText: '登录并关联微软账号' }).click()
  await expect(page.locator('.microsoft-card .bind-chip')).toHaveText('已关联', { timeout: 8000 })
  await expect(page.locator('.microsoft-bound')).toContainText('Steve')
  await expect(page.locator('.account-banner')).toContainText('已关联')

  await logoutPreviewAccount(page)
  await loginPreviewAccount(page, aclId)
  await expect(page.locator('.microsoft-card .bind-chip')).toHaveText('已关联')
  await page.locator('.microsoft-card .secondary-button', { hasText: '解除关联' }).click()
  await expect(page.locator('.microsoft-card .bind-chip')).toHaveText('未关联')

  await page.locator('.profile-actions .secondary-button', { hasText: '退出登录' }).click()
  await expect(page.locator('.logout-confirm')).toBeVisible()
  await page.locator('.logout-confirm .secondary-button', { hasText: '取消' }).click()
  await expect(page.locator('.profile-name strong')).toHaveText('ChenMo')
  expect(pageErrors).toEqual([])
})

test('friends page gates unauthenticated users to account login', async ({ page }) => {
  await openFriendsPage(page)
  const gate = page.locator('.friends-gate')
  await expect(gate).toBeVisible()
  await expect(gate).toContainText('未登录 ACL 账户')
  await expect(page.locator('.friends-auth')).toHaveCount(0)
  await expect(page.locator('[data-friend-add-input]')).toHaveCount(0)
  await gate.locator('[data-friends-login]').click()
  await expect(page.locator('.auth-card')).toBeVisible()
  await expect(page.locator('[data-account-tab="register"]')).toBeVisible()
})

test('download resource categories search, match installed game version, install and manage library', async ({ page }) => {
  const pageErrors: string[] = []
  page.on('pageerror', (error) => pageErrors.push(error.message))
  await page.addInitScript(() => {
    const raw = JSON.parse(localStorage.getItem('acl.preview.versions.v1') || '{}') as { java?: Array<Record<string, unknown>> }
    const list = Array.isArray(raw.java) ? raw.java : []
    if (!list.some((item) => item.id === 'fabric-loader-0.16.10-1.21.4')) {
      list.push({
        id: 'fabric-loader-0.16.10-1.21.4',
        edition: 'java',
        type: 'release',
        releaseTime: '2026-12-20T00:00:00+00:00',
        hasJar: true,
        loader: 'fabric',
        loaderVersion: '0.16.10',
        mcVersion: '1.21.4',
      })
    }
    localStorage.setItem('acl.preview.versions.v1', JSON.stringify({ ...raw, java: list }))
  })
  await page.reload()
  await page.locator('.bottom-nav__item', { hasText: '下载' }).click()
  const category = (id: string) => page.locator(`[data-download-category="${id}"]`)
  await category('mod').click()
  await expect(page.locator('.download-head__title')).toHaveText('下载Mod')
  await expect(page.locator('[data-resource-card]')).toHaveCount(3)
  await expect(page.locator('[data-resource-card]').nth(0)).toContainText('Sodium')
  await expect(page.locator('[data-resource-card]').nth(1)).toContainText('Lithium')
  await expect(page.locator('[data-resource-card]').nth(2)).toContainText('Iris Shaders')

  const search = page.locator('[data-resource-search]')
  await search.fill('lithium')
  await search.press('Enter')
  await expect(page.locator('[data-resource-card]')).toHaveCount(1)
  await expect(page.locator('[data-resource-card]')).toContainText('Lithium')
  await search.fill('')
  await search.press('Enter')
  await expect(page.locator('[data-resource-card]')).toHaveCount(3)

  await page.locator('[data-resource-card]').filter({ hasText: 'Sodium' }).first().locator('[data-resource-download]').click()
  const dialog = page.locator('.acl-dialog__panel')
  await expect(page.locator('.acl-dialog__title')).toHaveText('Sodium')
  await expect(dialog.locator('[data-resource-game]')).toHaveCount(2)
  await dialog.locator('[data-resource-game="1.21.4"]').click()
  await expect(dialog.locator('.resource-dialog__state')).toContainText('原版不支持 Mod')
  await dialog.locator('[data-resource-game="fabric-loader-0.16.10-1.21.4"]').click()
  await expect(dialog.locator('[data-resource-version]')).toHaveCount(1)
  await expect(dialog.locator('[data-resource-version]')).toContainText('1.0.0')
  await dialog.locator('.resource-dialog__confirm').click()
  await expect(page.locator('.acl-dialog')).toHaveCount(0)
  await expect(page.locator('.download-notice')).toContainText('Sodium 1.0.0 已安装到 fabric-loader-0.16.10-1.21.4')

  await category('library').click()
  await expect(page.locator('.download-head__title')).toHaveText('我的资源')
  await expect(page.locator('[data-library-row]')).toHaveCount(1)
  await expect(page.locator('[data-library-row]')).toContainText('Sodium')
  await expect(page.locator('[data-library-row]')).toContainText('sodium-1.21.4-fabric.zip')
  await page.locator('[data-library-row] .library-action', { hasText: '删除' }).click()
  await page.locator('[data-library-row] .library-action--danger').click()
  await expect(page.locator('[data-library-row]')).toHaveCount(0)
  await expect(page.locator('.resource-state')).toContainText('还没有已安装的资源')

  await category('shader').click()
  await expect(page.locator('[data-resource-card]')).toHaveCount(2)
  await page.context().setOffline(true)
  await expect(page.locator('.download-head__title')).toHaveText('下载光影')
  await category('resourcepack').click()
  await expect(page.locator('.catalog-message--error')).toContainText('当前无网络')
  await page.context().setOffline(false)
  expect(pageErrors).toEqual([])
})

test('download resource sorting covers relevance, downloads, follows, updated and newest orders', async ({ page }) => {
  await page.locator('.bottom-nav__item', { hasText: '下载' }).click()
  const category = (id: string) => page.locator(`[data-download-category="${id}"]`)
  const cards = page.locator('[data-resource-card]')
  const sort = page.locator('[data-resource-sort]')
  const titles = async () => (await cards.locator('.resource-card__title strong').allTextContents()).map((text) => text.trim())
  const chooseSort = async (label: string): Promise<void> => {
    await sort.locator('.acl-select__trigger').click()
    await page.locator('.acl-select__menu .acl-select__option', { hasText: label }).click()
  }
  await category('mod').click()
  await expect(cards).toHaveCount(3)
  await expect(sort.locator('.acl-select__value')).toHaveText('下载量从高到低')
  await sort.locator('.acl-select__trigger').click()
  await expect(page.locator('.acl-select__menu .acl-select__option')).toHaveCount(5)
  await expect(page.locator('.acl-select__menu .acl-select__option')).toHaveText(['相关度优先', '下载量从高到低', '关注量从高到低', '最近更新', '最新发布'])
  await page.keyboard.press('Escape')
  expect(await titles()).toEqual(['Sodium', 'Lithium', 'Iris Shaders'])
  await expect(cards.first()).toContainText('2026-12-20')

  await chooseSort('关注量从高到低')
  await expect.poll(titles).toEqual(['Lithium', 'Sodium', 'Iris Shaders'])
  await chooseSort('最近更新')
  await expect.poll(titles).toEqual(['Iris Shaders', 'Sodium', 'Lithium'])
  await chooseSort('最新发布')
  await expect.poll(titles).toEqual(['Iris Shaders', 'Lithium', 'Sodium'])
  await expect(cards.first()).toContainText('2026-12-22')
  await chooseSort('相关度优先')
  await expect.poll(titles).toEqual(['Sodium', 'Lithium', 'Iris Shaders'])

  const search = page.locator('[data-resource-search]')
  await search.fill('lithium')
  await search.press('Enter')
  await expect(cards).toHaveCount(1)
  await expect(cards).toContainText('Lithium')
  await search.fill('')
  await search.press('Enter')
  await expect(cards).toHaveCount(3)

  await category('shader').click()
  await expect(cards).toHaveCount(2)
  await chooseSort('最近更新')
  await expect.poll(titles).toEqual(['Complementary Shaders', 'BSL Shaders'])
  await chooseSort('最新发布')
  await expect.poll(titles).toEqual(['BSL Shaders', 'Complementary Shaders'])
})

test('download search, latest shortcut and source status fit a 980x660 window', async ({ page }) => {
  await page.setViewportSize({ width: 980, height: 660 })
  await page.locator('.bottom-nav__item', { hasText: '下载' }).click()
  await expect(page.locator('[data-latest-install]')).toBeVisible()
  await expect(page.locator('[data-java-version-search]')).toBeVisible()
  const javaOverflow = await page.evaluate(() => document.documentElement.scrollWidth - window.innerWidth)
  expect(javaOverflow).toBeLessThanOrEqual(1)
  await page.locator('[data-java-version-search]').fill('26.4')
  await expect(page.locator('.catalog-row')).toHaveCount(1)
  await page.locator('[data-java-version-search]').fill('')
  await page.locator('.download-tab', { hasText: '基岩版' }).click()
  await expect(page.locator('[data-bedrock-version-search]')).toBeVisible()
  const bedrockOverflow = await page.evaluate(() => document.documentElement.scrollWidth - window.innerWidth)
  expect(bedrockOverflow).toBeLessThanOrEqual(1)
  await page.locator('[data-bedrock-version-search]').fill('26.70')
  await expect(page.locator('.bedrock-row')).toHaveCount(1)
  await expect(page.locator('.bedrock-row')).toContainText('26.70')
})

test('offline launch counter reminds at 5, 10 and 20 launches and supports muting', async ({ page }) => {
  const configKey = 'acl.preview.config.v1'
  const readConfig = async () => page.evaluate((key) => JSON.parse(window.localStorage.getItem(key) ?? '{}'), configKey)
  const setCount = async (count: number, muted = false) => {
    await page.evaluate(
      ({ key, value }) => window.localStorage.setItem(key, JSON.stringify(value)),
      { key: configKey, value: { offlineLaunchCount: count, offlineLaunchPromptMuted: muted } },
    )
    await page.reload()
    await expect(page.locator('.launch-button')).toBeEnabled()
  }

  await setCount(4)
  await page.locator('.launch-button').click()
  const dialog = page.locator('.offline-reminder')
  await expect(dialog).toBeVisible()
  await expect(page.locator('.acl-dialog__title')).toHaveText('离线启动')
  await expect(dialog.locator('.offline-reminder__text')).toHaveText('您已经离线启动minecraft5次啦，去看看正版吧！')
  await expect(page.locator('.offline-reminder__ignore')).toHaveText('无视')
  await expect(page.locator('.offline-reminder__store')).toHaveText('去购买')
  await expect(dialog.locator('.offline-reminder__mute')).toHaveCount(0)
  expect((await readConfig()).offlineLaunchCount).toBe(5)
  await page.locator('.offline-reminder__ignore').click()
  await expect(page.locator('.offline-reminder')).toHaveCount(0)

  await setCount(9)
  await page.evaluate(() => {
    window.open = ((url?: string | URL) => {
      ;(window as unknown as { __aclOpenedUrl?: string }).__aclOpenedUrl = String(url ?? '')
      return null
    }) as typeof window.open
  })
  await page.locator('.launch-button').click()
  await expect(dialog.locator('.offline-reminder__text')).toHaveText('您已经离线启动minecraft10次啦，真的不去试试正版吗？')
  await expect(dialog.locator('.offline-reminder__mute')).toHaveCount(0)
  await page.locator('.offline-reminder__store').click()
  await expect(page.locator('.offline-reminder')).toHaveCount(0)
  expect(await page.evaluate(() => (window as unknown as { __aclOpenedUrl?: string }).__aclOpenedUrl)).toBe(
    'https://www.minecraft.net/zh-hans/store/minecraft-java-bedrock-edition',
  )
  expect((await readConfig()).offlineLaunchCount).toBe(10)

  await setCount(19)
  await page.locator('.launch-button').click()
  await expect(dialog.locator('.offline-reminder__text')).toHaveText('您已经离线启动minecraft20次啦，拥有正版更快乐哦！这是最后一次提醒哦！')
  const mute = page.locator('.offline-reminder__mute input')
  await expect(mute).toBeVisible()
  await mute.check()
  await page.locator('.offline-reminder__ignore').click()
  await expect(page.locator('.offline-reminder')).toHaveCount(0)
  await expect.poll(async () => (await readConfig()).offlineLaunchPromptMuted).toBe(true)
  expect((await readConfig()).offlineLaunchCount).toBe(20)

  await setCount(39, true)
  await page.locator('.launch-button').click()
  await expect.poll(async () => (await readConfig()).offlineLaunchCount).toBe(40)
  await expect(page.locator('.acl-dialog')).toHaveCount(0)
})

test('redundant explanatory copy is removed across launcher pages', async ({ page }) => {
  await page.setViewportSize({ width: 980, height: 660 })
  await page.locator('.bottom-nav__item', { hasText: '设置' }).click()
  const settings = page.locator('.settings-page')
  await expect(settings).toContainText('Java 运行环境')
  await expect(settings).not.toContainText('留空自动选择')
  await expect(settings).not.toContainText('按版本自动匹配 Java 主版本')
  await expect(settings).not.toContainText('多个参数用空格分隔')
  await expect(settings).not.toContainText('范围 1–32')
  await expect(settings).not.toContainText('更新源未配置')
  await expect(settings.locator('.setting-row__copy')).toHaveCount(0)

  await page.locator('.bottom-nav__item', { hasText: '个性化' }).click()
  const personalize = page.locator('.personalize-page')
  await expect(personalize).not.toContainText('页面切换与控件过渡动画')
  await expect(personalize).not.toContainText('毛玻璃导航与自定义背景显示')
  await expect(personalize).not.toContainText('暖白底色与松绿色强调色')
  await expect(personalize.locator('.effect-row small')).toHaveCount(0)

  await page.locator('.bottom-nav__item', { hasText: '下载' }).click()
  await page.locator('.download-tab', { hasText: '基岩版' }).click()
  const download = page.locator('.download-page')
  await expect(download.locator('.bedrock-card__copy')).toHaveCount(0)
  await expect(download.locator('.bedrock-steps__copy')).toHaveCount(0)

})

test('online agreement gate requires both documents and titlebar back returns to previous page', async ({ page }) => {
  const pageErrors: string[] = []
  page.on('pageerror', (error) => pageErrors.push(error.message))
  const accountId = await registerPreviewAccount(page, 'GateUser')
  await logoutPreviewAccount(page)
  await loginPreviewAccount(page, accountId)

  await expect(page.locator('[data-page-back]')).toBeEnabled()
  await page.locator('[data-page-back]').click()
  await expect(page.locator('.launch-panel')).toBeVisible()
  await expect(page.locator('[data-page-back]')).toBeDisabled()

  await page.locator('.bottom-nav__item', { hasText: '联机' }).click()
  const dialog = page.locator('[data-online-agreement]')
  await expect(dialog).toBeVisible()
  const continueButton = dialog.locator('[data-agreement-continue]')
  await expect(continueButton).toBeDisabled()
  await expect(dialog).not.toContainText('内网穿透')

  await dialog.locator('[data-agreement-doc="terms"]').click()
  await expect(dialog.locator('[data-agreement-reader="terms"]')).toBeVisible()
  await expect(dialog).toContainText('ACL 联机服务条款')
  await expect(dialog).toContainText('公共 MQTT')
  await expect(dialog).toContainText('Terracotta')
  await expect(dialog).not.toContainText('内网穿透')
  await dialog.locator('[data-agreement-back]').click()
  await expect(dialog.locator('[data-agreement-doc="terms"]')).toContainText('已读')
  await expect(continueButton).toBeDisabled()

  await dialog.locator('[data-agreement-doc="privacy"]').click()
  await expect(dialog.locator('[data-agreement-reader="privacy"]')).toBeVisible()
  await expect(dialog).toContainText('ACL 联机隐私政策')
  await expect(dialog).toContainText('EasyTier')
  await expect(dialog).toContainText('保留消息')
  await dialog.locator('[data-agreement-back]').click()
  await expect(continueButton).toBeEnabled()
  await continueButton.click()
  await expect(dialog).toHaveCount(0)
  await expect(page.locator('.lobby')).toBeVisible()
  await expect(page.locator('.online-page')).not.toContainText('内网穿透')

  await page.reload()
  await page.locator('.bottom-nav__item', { hasText: '联机' }).click()
  await expect(page.locator('.online-page')).toBeVisible()
  await expect(page.locator('[data-online-agreement]')).toHaveCount(0)
  await expect(page.locator('.lobby')).toBeVisible()

  await page.locator('.bottom-nav__item', { hasText: '设置' }).click()
  await page.locator('.bottom-nav__item', { hasText: '账户' }).click()
  await expect(page.locator('.account-page')).toBeVisible()
  await page.locator('[data-page-back]').click()
  await expect(page.locator('.settings-page')).toBeVisible()
  await page.locator('[data-page-back]').click()
  await expect(page.locator('.online-page')).toBeVisible()
  expect(pageErrors).toEqual([])
})

test('personalize page stays above bottom navigation at 1000x620', async ({ page }) => {
  await page.locator('.bottom-nav__item', { hasText: '个性化' }).click()
  await expect(page.locator('.personalize-page')).toBeVisible()
  const layout = await page.evaluate(() => {
    const pageElement = document.querySelector('.personalize-page') as HTMLElement
    const nav = document.querySelector('.bottom-nav') as HTMLElement
    const preview = document.querySelector('.appearance-preview') as HTMLElement
    const effects = document.querySelector('.personalize-effects') as HTMLElement
    const navRect = nav.getBoundingClientRect()
    return {
      pageBottom: pageElement.getBoundingClientRect().bottom,
      navTop: navRect.top,
      previewBottom: preview.getBoundingClientRect().bottom,
      effectsBottom: effects.getBoundingClientRect().bottom,
      scrollHeight: pageElement.scrollHeight,
      clientHeight: pageElement.clientHeight,
    }
  })
  expect(layout.pageBottom).toBeLessThanOrEqual(layout.navTop + 1)
  expect(layout.previewBottom).toBeLessThanOrEqual(layout.navTop)
  expect(layout.effectsBottom).toBeLessThanOrEqual(layout.navTop)
  expect(layout.scrollHeight).toBeLessThanOrEqual(layout.clientHeight + 2)
})

test('download dialog minimizes to floating progress and cancel shows toast and clears task', async ({ page }) => {
  await page.locator('.bottom-nav__item', { hasText: '下载' }).click()
  await page.locator('[data-latest-install]').click()
  await expect(page.locator('.acl-dialog__title')).toHaveText('安装游戏')
  await page.locator('.installer-confirm').click()
  await expect(page.locator('.installer-progress')).toBeVisible()
  await page.locator('.acl-dialog__close').click()
  await expect(page.locator('.acl-dialog')).toHaveCount(0)
  const floating = page.locator('[data-download-float]')
  await expect(floating).toBeVisible()
  await page.locator('.bottom-nav__item', { hasText: '启动' }).click()
  await expect(page.locator('.page-layer[data-page="launch"].is-active')).toBeVisible()
  await expect(floating).toBeVisible()
  await floating.click()
  await expect(page.locator('.acl-dialog__title')).toHaveText('安装游戏')
  await expect(page.locator('.installer-progress')).toBeVisible()
  await page.locator('.installer-cancel').click()
  await expect(page.locator('.acl-dialog')).toHaveCount(0)
  await expect(page.locator('[data-app-toast]')).toHaveText('已取消下载')
  await page.waitForTimeout(1100)
  await expect(page.locator('[data-download-float]')).toHaveCount(0)
  await expect(page.locator('[data-download-complete]')).toHaveCount(0)
})

test('finished download shows completion notice from any page', async ({ page }) => {
  await page.locator('.bottom-nav__item', { hasText: '下载' }).click()
  await page.locator('[data-latest-install]').click()
  await page.locator('.installer-confirm').click()
  await expect(page.locator('.installer-progress')).toBeVisible()
  await page.locator('.acl-dialog__close').click()
  await page.locator('.bottom-nav__item', { hasText: '资讯' }).click()
  const complete = page.locator('[data-download-complete]')
  await expect(complete).toBeVisible({ timeout: 6000 })
  await expect(complete).toContainText('下载完成')
  await expect(complete).toContainText('Minecraft Java 26.4.1')
  await expect(page.locator('[data-download-float]')).toHaveCount(0)
  await complete.locator('.download-complete__close').click()
  await expect(complete).toHaveCount(0)
})
