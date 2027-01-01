import { expect, test } from '@playwright/test'

test.beforeEach(async ({ page }) => {
  await page.addInitScript(() => {
    window.localStorage.clear()
  })
  await page.goto('/')
  await expect(page.locator('.bottom-nav__item')).toHaveCount(7)
})

test('home shows the launcher shell and main navigation', async ({ page }) => {
  await expect(page.getByText('离线模式').first()).toBeVisible()
  await expect(page.getByRole('button', { name: '启动', exact: true }).last()).toBeVisible()
  await expect(page.getByRole('button', { name: '下载', exact: true }).last()).toBeVisible()
  await expect(page.getByRole('button', { name: '联机', exact: true }).last()).toBeVisible()
})

test('multiplayer page reports that the multiplayer service is not open source', async ({ page }) => {
  await page.locator('.bottom-nav__item', { hasText: '联机' }).click()
  const dialog = page.locator('.acl-dialog')
  await expect(dialog).toBeVisible()
  await expect(dialog).toContainText('联机服务未开源')
  await expect(dialog).toContainText('联机服务相关代码与后端不在开源范围内')
  await dialog.getByRole('button', { name: '知道了' }).click()
  await expect(dialog).toBeHidden()
  await expect(page.locator('body')).toContainText('联机服务未开源')
})

test('download page lists Java versions and downloadable Bedrock versions', async ({ page }) => {
  await page.locator('.bottom-nav__item', { hasText: '下载' }).click()
  await expect(page.getByText('下载游戏')).toBeVisible()
  await expect(page.getByText('26.4.1').first()).toBeVisible()
  await page.locator('.download-tab', { hasText: '基岩版' }).click()
  await expect(page.getByText('下载基岩版')).toBeVisible()
  await expect(page.getByText('基岩版版本目录')).toBeVisible()
  await expect(page.locator('body')).toContainText('个版本')
})

test('update check explains that open-source builds update through GitHub Releases', async ({ page }) => {
  await page.locator('.bottom-nav__item', { hasText: '设置' }).click()
  await page.getByRole('button', { name: '更新', exact: true }).click()
  await expect(page.getByText('当前版本 0.1.0')).toBeVisible()
  await page.getByRole('button', { name: '检查更新', exact: true }).last().click()
  await expect(page.getByText('开源版请前往 GitHub 仓库的 Releases 页面获取更新')).toBeVisible()
})

test('backup retention accepts keeping no backups', async ({ page }) => {
  await page.locator('.bottom-nav__item', { hasText: '设置' }).click()
  await page.getByRole('button', { name: '数据', exact: true }).click()
  await expect(page.getByText('存档备份')).toBeVisible()
  const none = page.getByRole('button', { name: '不保留', exact: true })
  await expect(none).toBeVisible()
  await none.click()
  await expect(none).toHaveClass(/is-active/)
})
