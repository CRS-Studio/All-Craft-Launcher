import { expect, test, type Page } from '@playwright/test'

const previewCatalog = {
  latest: { release: '26.4.1', snapshot: '26.4.1' },
  versions: [{ id: '26.4.1', type: 'release', releaseTime: '2026-12-17T14:36:40+00:00' }],
  source: 'cache',
}

async function openWithPlatform(page: Page, platform: 'linux' | 'macos'): Promise<void> {
  await page.addInitScript(
    ({ targetPlatform, catalog }) => {
      if (window.sessionStorage.getItem('acl.compat.test.seeded') === '1') {
        return
      }
      window.sessionStorage.setItem('acl.compat.test.seeded', '1')
      window.localStorage.setItem(
        'acl.preview.versions.v1',
        JSON.stringify({
          java: [{ id: '1.21.4', edition: 'java', type: 'release', releaseTime: '2024-12-03T10:00:00+00:00', hasJar: true }],
          bedrock: [],
        }),
      )
      window.localStorage.setItem('acl.preview.catalog.v1', JSON.stringify(catalog))
      window.localStorage.setItem('acl.preview.platform.v1', targetPlatform)
      window.localStorage.removeItem('acl.preview.compat.v1')
    },
    { targetPlatform: platform, catalog: previewCatalog },
  )
  await page.goto('/')
  await expect(page.locator('.core-stage__title')).toContainText('All craft')
}

async function openWithInstalledRuntime(
  page: Page,
  platform: 'linux' | 'macos',
  oldVersion: string,
  options: { failUpdate?: boolean } = {},
): Promise<void> {
  await page.addInitScript(
    ({ targetPlatform, previousVersion, failUpdate, catalog }) => {
      if (window.sessionStorage.getItem('acl.compat.test.seeded') === '1') {
        return
      }
      window.sessionStorage.setItem('acl.compat.test.seeded', '1')
      const versions = {
        java: [{ id: '1.21.4', edition: 'java', type: 'release', releaseTime: '2024-12-03T10:00:00+00:00', hasJar: true }],
        bedrock: [
          {
            id: 'release',
            edition: 'bedrock',
            type: 'compat',
            releaseTime: '',
            hasExecutable: true,
            runtimeManaged: true,
          },
        ],
      }
      window.localStorage.setItem('acl.preview.versions.v1', JSON.stringify(versions))
      window.localStorage.setItem('acl.preview.catalog.v1', JSON.stringify(catalog))
      window.localStorage.setItem('acl.preview.platform.v1', targetPlatform)
      window.localStorage.setItem(
        'acl.preview.compat.v1',
        JSON.stringify({ linux: targetPlatform === 'linux', macos: targetPlatform === 'macos' }),
      )
      window.localStorage.setItem(
        'acl.preview.compatVersion.v1',
        JSON.stringify({ [targetPlatform]: previousVersion }),
      )
      window.localStorage.setItem(
        'acl.preview.config.v1',
        JSON.stringify({
          edition: 'bedrock',
          skinId: 'steve',
          selectedJavaVersion: '1.21.4',
          selectedBedrockVersion: 'release',
        }),
      )
      if (failUpdate) {
        window.localStorage.setItem('acl.preview.compatFailUpdate.v1', '1')
      } else {
        window.localStorage.removeItem('acl.preview.compatFailUpdate.v1')
      }
    },
    { targetPlatform: platform, previousVersion: oldVersion, failUpdate: options.failUpdate === true, catalog: previewCatalog },
  )
}

async function openBedrockDownload(page: Page): Promise<void> {
  await page.locator('.bottom-nav__item', { hasText: '下载' }).click()
  await page.locator('.download-tab', { hasText: '基岩版' }).click()
  await expect(page.locator('.bedrock-card')).toBeVisible()
}

async function linkMicrosoft(page: Page): Promise<void> {
  await page.locator('.bottom-nav__item', { hasText: '启动' }).click()
  await page.locator('.chevron-button').click()
  await page.locator('.auth-switch__option', { hasText: '微软' }).click()
  await page.locator('.account-panel__add').click()
  await expect(page.locator('.user-row__name')).toHaveText('Steve', { timeout: 5000 })
  await page.locator('.chevron-button').click()
}

test('Linux installs BedrockOnLinux compatibility layer, relaunches, and keeps edition after reload', async ({ page }) => {
  await openWithPlatform(page, 'linux')
  await openBedrockDownload(page)
  await expect(page.locator('.bedrock-card__title')).toHaveText('Linux 基岩版')
  await expect(page.locator('.bedrock-card__copy')).toHaveCount(0)
  await expect(page.locator('.compat-card-status')).toContainText('BedrockOnLinux')
  await expect(page.locator('.compat-card-status__badge')).toHaveText('未安装')
  const action = page.locator('.bedrock-card__action')
  await expect(action).toContainText('安装 BedrockOnLinux')
  await expect(page.locator('.bedrock-card__secondary')).toHaveCount(0)

  await action.click()
  const dialog = page.locator('.compat-dialog')
  await expect(dialog).toBeVisible()
  await expect(page.locator('.acl-dialog__panel')).toContainText('BedrockOnLinux')
  await expect(page.locator('.acl-dialog__panel')).toContainText('版本 3.0.2')
  await expect(dialog).not.toContainText('仅支持微软正版账号')
  await expect(dialog).not.toContainText('MIT 许可证')
  await expect(dialog.locator('.compat-requirement')).toHaveCount(0)
  await expect(dialog).toContainText('ACL/runtimes')
  await expect(dialog).not.toContainText('运行方式')
  await expect(dialog).not.toContainText('环境检查')
  await expect(dialog).not.toContainText('WineGDK')
  await expect(page.locator('.compat-confirm')).toHaveText('安装')
  await page.locator('.compat-confirm').click()
  await expect(dialog).toBeHidden()

  await expect(page.locator('.compat-card-status__badge')).toHaveText('已安装')
  await expect(page.locator('.download-notice')).toContainText('已安装')
  await expect(action).toContainText('登录微软账号')
  await expect(page.locator('.bedrock-card__secondary')).toContainText('卸载兼容层')
  await expect(page.locator('.compat-card-status')).toContainText('安装位置')
  await expect(page.locator('.bedrock-card')).not.toContainText('仅限微软正版')
  await expect(page.locator('.bedrock-card')).not.toContainText('MIT')
  await expect(page.locator('.bedrock-card__note')).toHaveCount(0)

  await page.locator('.bottom-nav__item', { hasText: '启动' }).click()
  await page.locator('.edition-tab', { hasText: '基岩启动' }).click()
  await expect(page.locator('.launch-panel__state')).toHaveText('3.0.2')
  const launch = page.locator('.launch-button')
  await expect(launch).toBeEnabled()
  await expect(launch).toHaveText('需登录微软账号')
  await expect(page.locator('.launch-panel__hint')).toHaveCount(0)
  await expect(page.locator('.login-gate')).toHaveCount(0)
  await expect(page.locator('.version-trigger')).toContainText('3.0.2')
  await expect(page.locator('.core-stage__version')).toHaveText('3.0.2')
  await expect(page.locator('.launch-panel')).not.toContainText('兼容层托管')

  await linkMicrosoft(page)
  await page.locator('.edition-tab', { hasText: '基岩启动' }).click()
  await expect(launch).toBeEnabled()
  await expect(launch).toHaveText('启动游戏')
  await expect(page.locator('.launch-panel__hint')).toHaveCount(0)
  await expect(page.locator('.login-gate')).toHaveCount(0)
  await launch.click()
  await expect(launch).toHaveText('启动游戏')
  await expect(page.locator('.launch-panel__notice')).toHaveCount(0)

  await page.locator('.text-action', { hasText: '版本管理' }).click()
  const settings = page.locator('.acl-dialog__panel')
  await expect(settings).not.toContainText('兼容层')
  await expect(settings.locator('.vm-item.is-selected strong')).toHaveText('3.0.2')
  await expect(settings).toContainText('基岩版 3.0.2')
  await expect(settings).not.toContainText('BedrockOnLinux')
  await expect(settings).not.toContainText('WineGDK / Xodus / umu')
  await expect(settings).toContainText('已安装')
  await expect(settings).toContainText('占用空间')
  await expect(settings).toContainText('游戏文件')
  await expect(settings).not.toContainText('游戏文件由兼容层在微软正版账号授权后下载和管理')
  await expect(settings).not.toContainText('兼容层托管')
  await expect(settings).not.toContainText('SHA-1')
  await settings.locator('.version-settings__done').click()

  await page.reload()
  await expect(page.locator('.core-stage__title')).toContainText('All craft')
  await expect(page.locator('.edition-tab.is-active')).toHaveText('基岩启动')
  await expect(page.locator('.launch-button')).toBeEnabled()
  await expect(page.locator('.launch-button')).toHaveText('启动游戏')
  await expect(page.locator('.launch-panel__state')).toHaveText('3.0.2')
  await expect(page.locator('.launch-panel__hint')).toHaveCount(0)

  await openBedrockDownload(page)
  const uninstall = page.locator('.bedrock-card__secondary')
  await expect(uninstall).toContainText('卸载兼容层')
  await uninstall.click()
  const uninstallDialog = page.locator('.acl-dialog__panel')
  await expect(uninstallDialog).toContainText('卸载兼容层')
  await expect(uninstallDialog).toContainText('存档保留')
  await page.locator('.uninstall-dialog__confirm').click()
  await expect(uninstallDialog).toBeHidden()
  await expect(page.locator('.compat-card-status__badge')).toHaveText('未安装')
  await expect(page.locator('.bedrock-card__secondary')).toHaveCount(0)
  await expect(action).toContainText('安装 BedrockOnLinux')
  await expect(page.locator('.download-notice')).toContainText('已卸载')
  const compatAfter = await page.evaluate(() => window.localStorage.getItem('acl.preview.compat.v1'))
  expect(compatAfter).toContain('"linux":false')
})

test('Linux auto-updates an old compatibility layer on startup and keeps the new version', async ({ page }) => {
  await openWithInstalledRuntime(page, 'linux', '3.0.1')
  await page.goto('/')
  await expect(page.locator('.core-stage__title')).toContainText('All craft')
  const hint = page.locator('.launch-panel__hint')
  const launch = page.locator('.launch-button')
  await expect(hint).toContainText('正在更新 BedrockOnLinux')
  await expect(launch).toBeDisabled()
  await expect(launch).toHaveText('正在更新兼容层')
  const banner = page.locator('.launch-panel .compat-update-banner')
  await expect(banner).toContainText('BedrockOnLinux 已更新到 3.0.2', { timeout: 4000 })
  await expect(hint).toHaveCount(0)
  await expect(launch).toBeEnabled()
  await expect(launch).toHaveText('需登录微软账号')

  await openBedrockDownload(page)
  await expect(page.locator('.compat-card-status__badge')).toHaveText('已安装')
  await expect(page.locator('.compat-card-status__identity')).toContainText('版本 3.0.2')
  await expect(page.locator('.bedrock-card .compat-update-banner')).toContainText('已更新到 3.0.2')
  await expect(page.locator('.bedrock-card__secondary')).toContainText('卸载兼容层')
  const stored = await page.evaluate(() => window.localStorage.getItem('acl.preview.compatVersion.v1'))
  expect(stored).toContain('3.0.2')

  await page.reload()
  await expect(page.locator('.core-stage__title')).toContainText('All craft')
  await expect(page.locator('.launch-panel__hint')).toHaveCount(0)
  await expect(page.locator('.launch-button')).toBeEnabled()
  await expect(page.locator('.launch-button')).toHaveText('需登录微软账号')
  await expect(page.locator('.launch-panel .compat-update-banner')).toHaveCount(0)
})

test('Failed compatibility auto-update keeps the old runtime and retries from the download page', async ({ page }) => {
  await openWithInstalledRuntime(page, 'linux', '3.0.1', { failUpdate: true })
  await page.goto('/')
  await expect(page.locator('.core-stage__title')).toContainText('All craft')
  await openBedrockDownload(page)
  await expect(page.locator('.compat-card-status__badge')).toHaveText('更新失败')
  await expect(page.locator('.compat-card-status__identity')).toContainText('版本 3.0.1 到 3.0.2')
  const action = page.locator('.bedrock-card__action')
  await expect(action).toContainText('重试更新 BedrockOnLinux')
  const banner = page.locator('.bedrock-card .compat-update-banner')
  await expect(banner).toContainText('兼容层下载失败 网络中断')
  await expect(banner.locator('button')).toContainText('重试')
  const before = await page.evaluate(() => window.localStorage.getItem('acl.preview.compatVersion.v1'))
  expect(before).toContain('3.0.1')

  await action.click()
  await expect(action).toBeDisabled()
  await expect(page.locator('.compat-card-status__badge')).toHaveText('已安装', { timeout: 4000 })
  await expect(action).toBeEnabled()
  await expect(action).toContainText('登录微软账号')
  await expect(banner).toContainText('BedrockOnLinux 已更新到 3.0.2')
  await expect(page.locator('.download-notice')).toContainText('已更新到 3.0.2')
  await expect(page.locator('.compat-card-status__identity')).toContainText('版本 3.0.2')
  const after = await page.evaluate(() => window.localStorage.getItem('acl.preview.compatVersion.v1'))
  expect(after).toContain('3.0.2')

  await page.locator('.bottom-nav__item', { hasText: '启动' }).click()
  await expect(page.locator('.edition-tab.is-active')).toHaveText('基岩启动')
  await expect(page.locator('.launch-panel__hint')).toHaveCount(0)
  await expect(page.locator('.launch-button')).toBeEnabled()
  await expect(page.locator('.launch-button')).toHaveText('需登录微软账号')
  await expect(page.locator('.launch-panel .compat-update-banner')).toContainText('BedrockOnLinux 已更新到 3.0.2')
})

test('macOS manages LeviLauncher compatibility layer and fits the minimum window', async ({ page }) => {
  await openWithPlatform(page, 'macos')
  await openBedrockDownload(page)
  await expect(page.locator('.bedrock-card__title')).toHaveText('macOS 基岩版')
  await expect(page.locator('.bedrock-card__copy')).toHaveCount(0)
  await expect(page.locator('.compat-card-status')).toContainText('LeviLauncher')
  await expect(page.locator('.compat-card-status__badge')).toHaveText('未安装')
  const action = page.locator('.bedrock-card__action')
  await expect(action).toContainText('安装 LeviLauncher')

  await action.click()
  const dialog = page.locator('.compat-dialog')
  await expect(dialog).toBeVisible()
  await expect(page.locator('.acl-dialog__panel')).toContainText('LeviLauncher')
  await expect(page.locator('.acl-dialog__panel')).toContainText('版本 1.2.0-beta.7')
  await expect(dialog).not.toContainText('仅支持微软正版账号')
  await expect(dialog).not.toContainText('GPL-3.0-only 许可证')
  await expect(dialog.locator('.compat-requirement')).toHaveCount(0)
  await expect(dialog).not.toContainText('MetalSharp Wine')
  await expect(dialog).not.toContainText('运行方式')
  await page.locator('.compat-cancel').click()
  await expect(dialog).toBeHidden()
  await expect(page.locator('.compat-card-status__badge')).toHaveText('未安装')

  await action.click()
  await page.locator('.compat-confirm').click()
  await expect(dialog).toBeHidden()
  await expect(page.locator('.compat-card-status__badge')).toHaveText('已安装')
  await expect(action).toContainText('登录微软账号')
  const uninstall = page.locator('.bedrock-card__secondary')
  await expect(uninstall).toContainText('卸载兼容层')
  await uninstall.click()
  const manageDialog = page.locator('.acl-dialog__panel')
  await expect(manageDialog).toContainText('卸载兼容层')
  await expect(manageDialog).not.toContainText('重新安装兼容层')
  await manageDialog.locator('.resource-dialog__cancel').click()
  await expect(manageDialog).toBeHidden()

  for (const viewport of [
    { width: 1180, height: 760 },
    { width: 980, height: 660 },
  ]) {
    await page.setViewportSize(viewport)
    await expect(page.locator('.bedrock-card')).toBeVisible()
    await expect(action).toBeVisible()
    const metrics = await page.evaluate(() => ({
      documentOverflow: document.documentElement.scrollWidth - window.innerWidth,
      bodyOverflow: document.body.scrollWidth - window.innerWidth,
    }))
    expect(metrics.documentOverflow).toBeLessThanOrEqual(1)
    expect(metrics.bodyOverflow).toBeLessThanOrEqual(1)
    const card = await page.locator('.bedrock-card').boundingBox()
    expect(card).not.toBeNull()
    expect((card?.x ?? -1) >= 0).toBe(true)
    expect((card?.x ?? 0) + (card?.width ?? 0) <= viewport.width + 1).toBe(true)
    expect((card?.y ?? 0) + (card?.height ?? 0) <= viewport.height + 1).toBe(true)
  }
})