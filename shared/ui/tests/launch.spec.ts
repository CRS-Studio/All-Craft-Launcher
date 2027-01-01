import { test, expect } from '@playwright/test'

test('launch shows staged checks before returning', async ({ page }) => {
  await page.addInitScript(() => {
    window.localStorage.clear()
    window.localStorage.setItem('acl.preview.versions.v1', JSON.stringify({ java: [{ id: '26.4.1', edition: 'java', type: 'release', releaseTime: '2026-12-17T14:36:40+00:00', hasJar: true }], bedrock: [] }))
  })
  await page.goto('/')
  const button = page.locator('.launch-button')
  await expect(button).toBeEnabled({ timeout: 10000 })
  await page.evaluate(() => {
    const target = document.querySelector('.launch-button') as HTMLButtonElement
    const log: Array<{ label: string; at: number }> = []
    let last = ''
    ;(window as unknown as { __launchLog: typeof log }).__launchLog = log
    new MutationObserver(() => {
      const label = (target.textContent || '').replace(/\s+/g, ' ').trim()
      if (label !== last) {
        last = label
        log.push({ label, at: Math.round(performance.now()) })
      }
    }).observe(target, { subtree: true, childList: true, characterData: true })
  })
  await button.click()
  await expect(button).toHaveAttribute('aria-busy', 'true')
  await expect(page.locator('.edition-tab').first()).toBeDisabled()
  await expect(button).toContainText('检查版本配置', { timeout: 1000 })
  await expect(button).toContainText('检查版本元数据', { timeout: 1500 })
  await expect(button).toContainText('检查 Java 运行环境', { timeout: 1500 })
  await expect(button).toContainText('准备启动参数', { timeout: 1500 })
  await expect(button).toContainText('启动游戏', { timeout: 1500 })
  await expect(button).toContainText('启动成功', { timeout: 1500 })
  await expect(button).toHaveText('启动游戏', { timeout: 3000 })
  await page.waitForTimeout(80)
  const log = await page.evaluate(() => (window as unknown as { __launchLog: Array<{ label: string; at: number }> }).__launchLog)
  const labels = log.map((item) => item.label)
  expect(labels).toEqual(expect.arrayContaining(['检查版本配置', '检查版本元数据', '检查 Java 运行环境', '准备启动参数', '启动游戏', '启动成功', '启动游戏']))
  for (let i = 1; i < log.length; i += 1) {
    expect(log[i].at - log[i - 1].at).toBeGreaterThan(120)
  }
})

test('verify files stage and English launch labels', async ({ page }) => {
  await page.addInitScript(() => {
    window.localStorage.clear()
    window.localStorage.setItem('acl.launcherLanguage', 'en_us')
    window.localStorage.setItem('acl.preview.config.v1', JSON.stringify({ selectedJavaVersion: '26.4.1', verifyBeforeLaunch: true }))
    window.localStorage.setItem('acl.preview.versions.v1', JSON.stringify({ java: [{ id: '26.4.1', edition: 'java', type: 'release', releaseTime: '2026-12-17T14:36:40+00:00', hasJar: true }], bedrock: [] }))
  })
  await page.goto('/')
  const button = page.locator('.launch-button')
  await expect(button).toContainText(/Launch Game/i, { timeout: 10000 })
  await expect(button).toBeEnabled()
  await button.click()
  await expect(button).toContainText(/Check version settings/i, { timeout: 1500 })
  await expect(button).toContainText(/Check version metadata/i, { timeout: 1500 })
  await expect(button).toContainText(/Check Java runtime/i, { timeout: 1500 })
  await expect(button).toContainText(/Check game files/i, { timeout: 1500 })
  await expect(button).toContainText(/Launch Game/i, { timeout: 1500 })
  await expect(button).toContainText(/Launched/i, { timeout: 1500 })
  await expect(button).toHaveText(/Launch Game/i, { timeout: 3000 })
})

test('failed launch holds stages then shows failure notice', async ({ page }) => {
  await page.addInitScript(() => {
    window.localStorage.clear()
    window.localStorage.setItem('acl.preview.versions.v1', JSON.stringify({ java: [{ id: '1.21.4', edition: 'java', type: 'release', releaseTime: '2024-12-03T10:00:00+00:00', hasJar: true }], bedrock: [] }))
  })
  await page.goto('/')
  const button = page.locator('.launch-button')
  await expect(button).toBeEnabled({ timeout: 10000 })
  await page.evaluate(() => {
    window.localStorage.setItem('acl.preview.versions.v1', JSON.stringify({ java: [], bedrock: [] }))
  })
  await page.evaluate(() => {
    const target = document.querySelector('.launch-button') as HTMLButtonElement
    const log: Array<{ label: string; at: number }> = []
    let last = ''
    ;(window as unknown as { __launchLog: typeof log }).__launchLog = log
    new MutationObserver(() => {
      const label = (target.textContent || '').replace(/\s+/g, ' ').trim()
      if (label !== last) {
        last = label
        log.push({ label, at: Math.round(performance.now()) })
      }
    }).observe(target, { subtree: true, childList: true, characterData: true })
  })
  await button.click()
  await expect(button).toContainText(/Check|检查 Java/, { timeout: 2000 })
  await expect(button).toHaveText('启动失败', { timeout: 1500 })
  await expect(button).toHaveText('启动游戏', { timeout: 2000 })
  await expect(page.locator('.launch-panel__notice')).toContainText('所选版本已不存在')
  await page.waitForTimeout(80)
  const log = await page.evaluate(() => (window as unknown as { __launchLog: Array<{ label: string; at: number }> }).__launchLog)
  const labels = log.map((item) => item.label)
  expect(labels).toContain('检查版本配置')
  expect(labels).toContain('启动失败')
  expect(labels[labels.length - 1]).toBe('启动游戏')
  for (let i = 1; i < log.length; i += 1) {
    expect(log[i].at - log[i - 1].at).toBeGreaterThan(120)
  }
})

test('crash analysis runs first then shows diagnosis and repair', async ({ page }) => {
  await page.addInitScript(() => {
    window.localStorage.clear()
    window.localStorage.setItem(
      'acl.preview.config.v1',
      JSON.stringify({ selectedJavaVersion: '26.4.1', javaPath: 'missing-java', memoryAuto: false, memoryMb: 7000, jvmArgs: '-Xmx6G' }),
    )
    window.localStorage.setItem('acl.preview.versions.v1', JSON.stringify({ java: [{ id: '26.4.1', edition: 'java', type: 'release', releaseTime: '2026-12-17T14:36:40+00:00', hasJar: true }], bedrock: [] }))
    window.localStorage.setItem('acl.preview.crash.v1', JSON.stringify({ version: '26.4.1', exitCode: 143, at: 1797871714 }))
  })
  await page.goto('/')
  const dialog = page.locator('.acl-dialog__panel')
  await expect(dialog).toBeVisible({ timeout: 10000 })
  await expect(dialog).toContainText('游戏崩溃了')
  await expect(dialog).toContainText('26.4.1 退出代码 143')
  await expect(dialog).toContainText('游戏进程未正常退出')
  await expect(dialog.getByRole('button', { name: '关闭', exact: true })).toBeVisible()
  await dialog.getByRole('button', { name: '分析', exact: true }).click()
  await expect(dialog.getByRole('button', { name: '分析中' })).toBeDisabled()
  await expect(dialog).toContainText('正在分析')
  await expect(dialog).toContainText('崩溃分析', { timeout: 3000 })
  await expect(dialog).toContainText('4 个问题', { timeout: 3000 })
  await expect(dialog).toContainText('3 个可修复')
  await expect(dialog).toContainText('缺少 Java 21 运行环境')
  await expect(dialog).toContainText('游戏内存分配过高')
  await expect(dialog).toContainText('JVM 参数覆盖内存设置')
  await expect(dialog).toContainText('模组冲突')
  await expect(dialog).toContainText('渲染冲突 optifine-1.21-HD.jar 与 sodium-fabric-0.6.0+mc1.21.jar 不能同时启用')
  await expect(dialog).toContainText('在工具检测中停用其中一个模组')
  await expect(dialog.locator('.crash-issue', { hasText: '缺少 Java 21 运行环境' }).locator('.crash-issue__evidence')).toContainText('missing-java')
  await expect(dialog.locator('.crash-issue__tag')).toContainText('需手动处理')
  await expect(dialog.getByRole('button', { name: '修复', exact: true })).toBeVisible()
  await expect(dialog.getByRole('button', { name: '关闭', exact: true })).toBeVisible()
  await dialog.getByRole('button', { name: '修复', exact: true }).click()
  await expect(dialog.getByRole('button', { name: '修复中' })).toBeDisabled()
  await expect(dialog).toContainText('正在修复')
  await expect(dialog).toContainText('修复完成', { timeout: 3000 })
  await expect(dialog.locator('.crash-issue')).toHaveCount(1)
  await expect(dialog).not.toContainText('缺少 Java 21 运行环境')
  await expect(dialog).not.toContainText('游戏内存分配过高')
  await expect(dialog).toContainText('模组冲突')
  await expect(dialog).toContainText('1 个问题')
  await expect(dialog).toContainText('需手动处理')
  await expect(dialog).toContainText('已安装 Java 21')
  await expect(dialog).toContainText('已启用自动内存分配')
  await expect(dialog).toContainText('已移除 JVM 内存参数')
  await expect(dialog.getByRole('button', { name: '修复', exact: true })).toHaveCount(0)
  await dialog.getByRole('button', { name: '关闭', exact: true }).click()
  await expect(page.locator('.acl-dialog__panel')).toHaveCount(0)
})

test('crash analysis reports manual-only issues and repair stays explicit without fixes', async ({ page }) => {
  await page.addInitScript(() => {
    window.localStorage.clear()
    window.localStorage.setItem('acl.preview.config.v1', JSON.stringify({ selectedJavaVersion: '26.4.1' }))
    window.localStorage.setItem('acl.preview.versions.v1', JSON.stringify({ java: [{ id: '26.4.1', edition: 'java', type: 'release', releaseTime: '2026-12-17T14:36:40+00:00', hasJar: true }], bedrock: [] }))
    window.localStorage.setItem('acl.preview.crash.v1', JSON.stringify({ version: '26.4.1', exitCode: 1, at: 1797871714 }))
  })
  await page.goto('/')
  const dialog = page.locator('.acl-dialog__panel')
  await expect(dialog).toBeVisible({ timeout: 10000 })
  await dialog.getByRole('button', { name: '分析', exact: true }).click()
  await expect(dialog).toContainText('1 个问题', { timeout: 3000 })
  await expect(dialog).toContainText('需手动处理')
  await expect(dialog).toContainText('模组冲突')
  await expect(dialog).toContainText('optifine-1.21-HD.jar')
  await expect(dialog).toContainText('sodium-fabric-0.6.0+mc1.21.jar')
  await expect(dialog).toContainText('需手动处理')
  await expect(dialog.getByRole('button', { name: '修复', exact: true })).toHaveCount(0)
  await dialog.getByRole('button', { name: '关闭', exact: true }).click()
  await expect(page.locator('.acl-dialog__panel')).toHaveCount(0)
})
