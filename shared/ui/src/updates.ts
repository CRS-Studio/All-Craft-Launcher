import { officialSiteUrl } from './branding'

export type UpdateChannel = 'stable' | 'beta'

export type UpdateStatus =
  | 'idle'
  | 'checking'
  | 'up-to-date'
  | 'update-available'
  | 'not-configured'
  | 'offline'
  | 'error'

export interface UpdateManifest {
  channel: UpdateChannel
  version: string
  publishedAt?: string
  notes?: string
  downloadUrl?: string
  downloads?: Record<string, string>
  sha256?: string
  sha256ByPlatform?: Record<string, string>
  size?: number
}

export interface AppUpdateResult {
  status: UpdateStatus
  channel: UpdateChannel
  currentVersion: string
  latestVersion: string
  notes: string
  downloadUrl: string
  sha256: string
  size: number
  publishedAt: string
  checkedAt: number
  source: string
  message: string
}

const rawUpdateBaseOverride = String(import.meta.env.VITE_ACL_UPDATE_BASE_URL ?? '').trim()
const rawUpdateBase = rawUpdateBaseOverride || `${officialSiteUrl}/updates`

export const updateBaseUrl = rawUpdateBase.replace(/\/+$/, '')

export function normalizeUpdatePlatform(platform = ''): string {
  const value = platform.trim().toLowerCase()
  if (value === 'darwin' || value === 'mac' || value === 'osx') {
    return 'macos'
  }
  if (value === 'win32' || value === 'win') {
    return 'windows'
  }
  return value
}

export function updateChannelLabel(channel: UpdateChannel): string {
  return channel === 'beta' ? '测试版' : '正式版'
}

export function updateEndpoints(channel: UpdateChannel, platform = ''): string[] {
  if (!updateBaseUrl) {
    return []
  }
  const normalizedPlatform = normalizeUpdatePlatform(platform)
  const suffix = normalizedPlatform ? `?platform=${encodeURIComponent(normalizedPlatform)}` : ''
  const endpoints = [
    `${updateBaseUrl}/${channel}.json${suffix}`,
    `https://api.aclmc.com/api/v1/app-updates/${channel}${suffix}`,
  ]
  if (!rawUpdateBaseOverride) {
    endpoints.push(`https://download.aclmc.com/updates/${channel}.json${suffix}`)
  }
  return endpoints
}

export function updateEndpoint(channel: UpdateChannel, platform = ''): string {
  return updateEndpoints(channel, platform)[0] ?? ''
}

export function compareVersions(left: string, right: string): number {
  const parse = (value: string) => {
    const [core, prerelease = ''] = value.replace(/^v/i, '').split('-', 2)
    const numbers = core.split('.').map((part) => Number.parseInt(part, 10) || 0)
    while (numbers.length < 3) {
      numbers.push(0)
    }
    return { numbers, prerelease }
  }
  const a = parse(left)
  const b = parse(right)
  for (let index = 0; index < 3; index += 1) {
    if (a.numbers[index] !== b.numbers[index]) {
      return a.numbers[index] > b.numbers[index] ? 1 : -1
    }
  }
  if (a.prerelease === b.prerelease) {
    return 0
  }
  if (!a.prerelease) {
    return 1
  }
  if (!b.prerelease) {
    return -1
  }
  const leftParts = a.prerelease.split('.')
  const rightParts = b.prerelease.split('.')
  const length = Math.max(leftParts.length, rightParts.length)
  for (let index = 0; index < length; index += 1) {
    const l = leftParts[index]
    const r = rightParts[index]
    if (l === undefined) {
      return -1
    }
    if (r === undefined) {
      return 1
    }
    const lNumber = /^\d+$/.test(l)
    const rNumber = /^\d+$/.test(r)
    if (lNumber && rNumber) {
      if (Number(l) !== Number(r)) {
        return Number(l) > Number(r) ? 1 : -1
      }
    } else if (lNumber !== rNumber) {
      return lNumber ? -1 : 1
    } else if (l !== r) {
      return l > r ? 1 : -1
    }
  }
  return 0
}

function isHttpUrl(value: unknown): value is string {
  return typeof value === 'string' && (value.startsWith('https://') || value.startsWith('http://'))
}

function validateManifest(value: unknown, expectedChannel?: UpdateChannel): UpdateManifest | null {
  if (!value || typeof value !== 'object') {
    return null
  }
  const item = value as Record<string, unknown>
  const channel = item.channel === 'beta' ? 'beta' : item.channel === 'stable' ? 'stable' : null
  const version = typeof item.version === 'string' ? item.version.trim() : ''
  if (!channel || !/^\d+\.\d+\.\d+(-[0-9A-Za-z.-]+)?$/.test(version)) {
    return null
  }
  if (expectedChannel && channel !== expectedChannel) {
    return null
  }
  const downloads: Record<string, string> = {}
  if (item.downloads && typeof item.downloads === 'object' && !Array.isArray(item.downloads)) {
    for (const [key, rawUrl] of Object.entries(item.downloads as Record<string, unknown>)) {
      if (isHttpUrl(rawUrl)) {
        downloads[normalizeUpdatePlatform(key)] = rawUrl
      }
    }
  }
  const sha256ByPlatform: Record<string, string> = {}
  let sha256 = ''
  if (typeof item.sha256 === 'string' && /^[0-9a-fA-F]{64}$/.test(item.sha256.trim())) {
    sha256 = item.sha256.trim().toLowerCase()
  } else if (item.sha256 && typeof item.sha256 === 'object' && !Array.isArray(item.sha256)) {
    for (const [key, rawHash] of Object.entries(item.sha256 as Record<string, unknown>)) {
      if (typeof rawHash === 'string' && /^[0-9a-fA-F]{64}$/.test(rawHash.trim())) {
        sha256ByPlatform[normalizeUpdatePlatform(key)] = rawHash.trim().toLowerCase()
      }
    }
  }
  return {
    channel,
    version,
    publishedAt: typeof item.publishedAt === 'string' ? item.publishedAt : '',
    notes: typeof item.notes === 'string' ? item.notes.slice(0, 1200) : '',
    downloadUrl: isHttpUrl(item.downloadUrl) ? item.downloadUrl : '',
    downloads,
    sha256,
    sha256ByPlatform,
    size: typeof item.size === 'number' && Number.isFinite(item.size) && item.size > 0 ? item.size : 0,
  }
}

export function updateResult(
  status: UpdateStatus,
  channel: UpdateChannel,
  currentVersion: string,
  extra: Partial<AppUpdateResult> = {},
): AppUpdateResult {
  return {
    status,
    channel,
    currentVersion,
    latestVersion: extra.latestVersion ?? currentVersion,
    notes: extra.notes ?? '',
    downloadUrl: extra.downloadUrl ?? '',
    sha256: extra.sha256 ?? '',
    size: extra.size ?? 0,
    publishedAt: extra.publishedAt ?? '',
    checkedAt: Date.now(),
    source: extra.source ?? updateEndpoint(channel),
    message: extra.message ?? '',
  }
}

export interface UpdateHttpResponse {
  status: number
  ok: boolean
  json(): Promise<unknown>
}

export type UpdateFetcher = (url: string) => Promise<UpdateHttpResponse>

export async function runUpdateCheck(
  channel: UpdateChannel,
  currentVersion: string,
  platform = '',
  fetcher?: UpdateFetcher,
): Promise<AppUpdateResult> {
  const normalizedPlatform = normalizeUpdatePlatform(platform)
  const endpoints = updateEndpoints(channel, normalizedPlatform)
  const endpoint = endpoints[0] ?? ''
  if (!endpoint) {
    return updateResult('not-configured', channel, currentVersion, {
      message: '更新源尚未配置',
    })
  }
  let lastError: AppUpdateResult | null = null
  for (const candidate of endpoints) {
    const controller = new AbortController()
    const timer = window.setTimeout(() => controller.abort(), 7000)
    try {
      const response = fetcher
        ? await fetcher(candidate)
        : await fetch(candidate, { cache: 'no-store', signal: controller.signal })
      if (response.status === 404) {
        lastError = updateResult('not-configured', channel, currentVersion, {
          source: candidate,
          message: channel === 'beta' ? '测试通道暂无可用版本' : '更新源暂无可用版本',
        })
        continue
      }
      if (!response.ok) {
        lastError = updateResult('error', channel, currentVersion, {
          source: candidate,
          message: `更新源返回 HTTP ${response.status}`,
        })
        continue
      }
      const manifest = validateManifest(await response.json(), channel)
      if (!manifest) {
        lastError = updateResult('error', channel, currentVersion, {
          source: candidate,
          message: '更新清单格式无效',
        })
        continue
      }
      const resolvedDownloadUrl =
        (normalizedPlatform && manifest.downloads?.[normalizedPlatform]) || manifest.downloadUrl || ''
      const resolvedSha256 =
        (normalizedPlatform && manifest.sha256ByPlatform?.[normalizedPlatform]) || manifest.sha256 || ''
      if (compareVersions(manifest.version, currentVersion) > 0) {
        return updateResult('update-available', channel, currentVersion, {
          latestVersion: manifest.version,
          notes: manifest.notes,
          downloadUrl: resolvedDownloadUrl,
          sha256: resolvedSha256,
          size: manifest.size ?? 0,
          publishedAt: manifest.publishedAt,
          source: candidate,
          message: `发现新版本 ${manifest.version}`,
        })
      }
      return updateResult('up-to-date', channel, currentVersion, {
        latestVersion: manifest.version,
        notes: manifest.notes,
        publishedAt: manifest.publishedAt,
        source: candidate,
        message: '当前已是最新版本',
      })
    } catch (cause) {
      const aborted = cause instanceof DOMException && cause.name === 'AbortError'
      lastError = updateResult(aborted ? 'error' : 'offline', channel, currentVersion, {
        source: candidate,
        message: aborted ? '检查更新超时' : '当前无网络',
      })
    } finally {
      window.clearTimeout(timer)
    }
  }
  return lastError ?? updateResult('error', channel, currentVersion, {
    source: endpoint,
    message: '检查更新失败',
  })
}
