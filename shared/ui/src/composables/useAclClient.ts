import { invoke } from '@tauri-apps/api/core'
import { listen } from '@tauri-apps/api/event'
import { computed, ref } from 'vue'
import type { NavId } from '../navigation'
import { isIconThemeId, isThemeId, type IconThemeId, type ThemeId } from '../themes'
import { terracottaIsActive, terracottaPhase, terracottaRoomCode } from '../terracotta'
import { fetchRemoteSkinTexture, loadSkinImage, loadSkinTextureDataUrl, normalizeSkinImage } from '../utils/skin'
import { runUpdateCheck, updateResult, type AppUpdateResult, type UpdateChannel } from '../updates'
import { launcherLanguage, translateText } from '../i18n'
import {
  emptyFriendsOverview,
  previewFriendCommand,
  previewRecordBedrockLaunch,
  previewRecordJavaLaunch,
  type AclFriend,
  type FriendAccount,
  type FriendActivity,
  type FriendInvite,
  type FriendJoinRequest,
  type FriendRequest,
  type FriendsOverview,
} from '../friends'

export type Edition = 'java' | 'bedrock'
export type AccountGroup = 'official' | 'offline'

export interface CoreError {
  code: string
  message: string
}

export type DownloadSourceId = 'auto' | 'official' | 'bmclapi'
const KNOWN_DOWNLOAD_SOURCES = ['official', 'bmclapi']

export interface DownloadSourceProbeItem {
  id: string
  label: string
  available: boolean
  latencyMs: number
  speedBytesPerSecond?: number
}

export interface DownloadSourceProbe {
  mode: DownloadSourceId
  resolved: string
  fallback: boolean
  latencyMs: number
  speedBytesPerSecond?: number
  sources: DownloadSourceProbeItem[]
}

export interface CoreEnvelope<T> {
  apiVersion: number
  ok: boolean
  data: T | null
  error: CoreError | null
}

export interface AclConfig {
  edition: Edition
  startupEdition: 'last' | Edition
  lastEdition: Edition
  skinId: string
  bedrockSkinId: string
  capeId: string
  bedrockCapeId: string
  selectedJavaVersion: string
  selectedBedrockVersion: string
  offlineUsername: string
  memoryMb: number
  memoryAuto: boolean
  javaPath: string
  javaDir: string
  bedrockDir: string
  bedrockDataDir: string
  runtimeDir: string
  jvmArgs: string
  gameArgs: string
  autoDownloadJava: boolean
  disableJavaLaunchWrapper: boolean
  disableLwjglUnsafeAgent: boolean
  useHighPerformanceGpu: boolean
  gameLanguage: 'zh_cn' | 'zh_tw' | 'en_us'
  versionIsolation: boolean
  versionIsolationMode: 'off' | 'moddable' | 'non_release' | 'moddable_non_release' | 'all'
  processPriority: 'low' | 'below_normal' | 'normal' | 'above_normal' | 'high'
  downloadSpeedLimitKbps: number
  showSnapshots: boolean
  minimizeOnLaunch: boolean
  minimizeOnClose: boolean
  windowMode: 'default' | 'custom' | 'fullscreen'
  windowWidth: number
  windowHeight: number
  bedrockWindowMode: 'default' | 'custom' | 'fullscreen'
  bedrockWindowWidth: number
  bedrockWindowHeight: number
  verifyBeforeLaunch: boolean
  showAprilFools: boolean
  showLegacyVersions: boolean
  autoSelectAfterInstall: boolean
  downloadConcurrency: number
  downloadSource: DownloadSourceId
  animationsEnabled: boolean
  transparencyEnabled: boolean
  updateChannel: UpdateChannel
  autoCheckUpdates: boolean
  backupRetention: number
  offlineLaunchCount: number
  offlineLaunchPromptMuted: boolean
  oauthClientId: string
  theme: ThemeId
  backgroundImage: string
  iconTheme: IconThemeId
}

export interface SkinInfo {
  id: string
  name: string
  model: string
  face: string
  texture: string
  source?: 'official' | 'offline' | 'library' | 'microsoft'
  sourceLabel?: string
  sourceUrl?: string
  author?: string
  remoteId?: string
  editable?: boolean
}

export interface OfflineCape {
  id: string
  name: string
  url: string
  builtin: boolean
  editable: boolean
}

export interface MicrosoftCape {
  id: string
  alias: string
  url: string
  active: boolean
}

export interface MicrosoftProfile {
  linked: boolean
  skin: SkinInfo | null
  capes: MicrosoftCape[]
  activeCapeId: string
}

export interface OfflineCapeState {
  capes: OfflineCape[]
  selected: string
}

export interface SkinImportMetadata {
  source?: 'offline' | 'library'
  sourceLabel?: string
  sourceUrl?: string
  author?: string
  remoteId?: string
}

export type JavaLoader = 'fabric' | 'quilt' | 'forge' | 'neoforge'
export type JavaVersionKind = 'release' | 'snapshot' | 'april_fools' | 'legacy'

export interface LoaderVersion {
  version: string
  stable: boolean
}

export interface BedrockCatalogVersion {
  id: string
  type: string
  channel: string
  releaseTime: string
  title: string
  image: string
  iconKind: string
  directInstall?: boolean
  buildType?: string
  requiresStore?: boolean
  gdkVersion?: string
  packageName?: string
  packageFamilyName?: string
  directChannel?: string
}

export interface BedrockCatalog {
  latest: string
  versions: BedrockCatalogVersion[]
  source: string
  directInstallAvailable?: boolean
}

export interface BedrockInstallProgress {
  id: string
  gdkVersion: string
  phase: 'probing' | 'downloading' | 'verifying' | 'authorizing' | 'extracting' | 'installing' | 'installed' | 'completed' | 'error' | 'cancelled' | 'store' | string
  percent: number
  downloadedBytes: number
  totalBytes: number
  speedBytesPerSecond: number
  mirror: string
  label?: string
  message?: string
  source?: string
}

export interface BedrockInstallSummary {
  id: string
  gdkVersion: string
  packageName: string
  packageFamilyName: string
  applicationId: string
  packageBytes: number
  downloadedBytes: number
  alreadyInstalled: boolean
  installed: boolean
  path: string
  versionDir: string
  mirror: string
  source: string
  storeInstall?: boolean
  storePageOpened?: boolean
  message?: string
}

export interface JavaInstallProgress {
  id: string
  phase: string
  percent: number
  downloadedBytes: number
  totalBytes: number
  speedBytesPerSecond: number
  label: string
}

export interface JavaInstallTask {
  requestId: string
  id: string
  loader: JavaLoader | 'vanilla'
  loaderVersion: string
  phase: string
  percent: number
  downloadedBytes: number
  totalBytes: number
  speedBytesPerSecond: number
  label: string
  status: 'running' | 'error'
  errorMessage: string
}

export interface DownloadCompleteNotice {
  id: number
  title: string
  detail: string
}

export interface AppToastMessage {
  id: number
  text: string
}

export type ResourceKind = 'mod' | 'shader' | 'resourcepack' | 'modpack'

export type ResourceSort = 'relevance' | 'downloads' | 'follows' | 'updated' | 'newest'

export interface ResourceItem {
  id: string
  slug: string
  title: string
  description: string
  icon: string
  cover?: string
  author: string
  downloads: number
  follows: number
  rating: number
  categories: string[]
  versions: string[]
  projectType: string
  dateCreated?: string
  dateModified?: string
}

export interface RemoteSkinSummary {
  id: string
  slug?: string
  name: string
  model?: string
  author?: { username?: string; display_name?: string } | string
  hd?: boolean
  likes?: number
  downloads?: number
  skin_png_url: string
  render_url?: string
  page_url?: string
  palette?: string[]
}

export interface SkinLibrarySearchResult {
  skins: RemoteSkinSummary[]
  total: number
  totalPages?: number
  page: number
  pages: number
  hasMore?: boolean
  source: string
}

export type SkinLibrarySort = '' | 'likes' | 'likes_asc' | 'time' | 'time_asc' | 'random'

export interface ResourceSearchResult {
  kind: ResourceKind
  query: string
  sort: ResourceSort
  total: number
  limit: number
  offset: number
  source: string
  items: ResourceItem[]
}

export interface ResourceVersionFile {
  filename: string
  url: string
  size: number
  sha1: string
}

export interface ResourceVersion {
  id: string
  projectId: string
  name: string
  versionNumber: string
  versionType: string
  datePublished: string
  downloads: number
  gameVersions: string[]
  loaders: string[]
  file: ResourceVersionFile
}

export interface ResourceVersionResult {
  projectId: string
  kind: ResourceKind
  gameVersion: string
  loader: string
  source: string
  versions: ResourceVersion[]
}

export interface LibraryResource {
  projectId: string
  versionId: string
  title: string
  versionName: string
  fileName: string
  kind: ResourceKind
  gameVersion: string
  targetVersion: string
  iconUrl: string
  localIcon?: string
  installedAt: number
  size: number
  sha1: string
  path?: string
}

export interface ResourceLibrary {
  items: LibraryResource[]
  counts: Record<ResourceKind, number>
}

export interface TerracottaState {
  state?: string
  room?: { id?: string } | string | null
  url?: string
  type?: number
  difficulty?: string
  index?: number
  message?: string
  error?: string
  reason?: string
}

export interface TerracottaStatus {
  installed: boolean
  version: string
  running: boolean
  port: number
  profile: string
  room: string
  phase?: string
  index?: number
  runtimeVersion?: string
  profiles?: Array<{ name?: string; kind?: string; machine_id?: string }>
  license: string
  source: string
  state?: TerracottaState
  type?: number
  url?: string
  difficulty?: string
  transport?: string
  natTraversal?: boolean
  publicNodes?: string[]
}

export interface TerracottaInstallProgress {
  phase: string
  percent: number
  downloadedBytes: number
  totalBytes: number
  speedBytesPerSecond: number
  label: string
}

export interface VersionEntry {
  id: string
  edition: Edition
  type: string
  releaseTime: string
  hasJar?: boolean
  hasExecutable?: boolean
  runtimeManaged?: boolean
  directInstall?: boolean
  storeInstall?: boolean
  gdkVersion?: string
  packageName?: string
  packageBytes?: number
  packageFamilyName?: string
  applicationId?: string
  loader?: string
  loaderVersion?: string
  mcVersion?: string
  modCount?: number
  customName?: string
  description?: string
  favorite?: boolean
  icon?: string
  category?: string
}

export interface VersionMeta {
  name: string
  description: string
  favorite: boolean
  icon: string
  category: string
}

export interface MicrosoftAccount {
  id: string
  name: string
  expiresAt: number
  skinUrl: string
  skinVariant?: string
  xuid: string
  bedrockOwned?: boolean
  capes?: MicrosoftCape[]
}

export interface AccountsStatus {
  microsoft: {
    linked: boolean
    loginAvailable: boolean
    oauthConfigured: boolean
    reason: string
    account: Partial<MicrosoftAccount>
    profile?: MicrosoftProfile
    profiles?: Array<{ id: string; name: string; active: boolean; bedrockOwned?: boolean; skinFace?: string }>
  }
  official: unknown[]
  offline: unknown[]
}

export interface JavaCatalog {
  latest: {
    release: string
    snapshot: string
  }
  versions: Array<{
    id: string
    type: string
    releaseTime: string
    iconKind?: string
    image?: string
  }>
  source: string
}

export interface BootstrapData {
  config: AclConfig
  dirs: Array<{ id: string; path: string }>
  bedrockDataDefault?: string
  root: string
  platform: string
  arch?: string
  core: string
  version: string
  abiVersion: number
  memoryTotalMb?: number
  memoryAvailableMb?: number
  memoryRecommendedMb?: number
}

export interface DeviceCodeInfo {
  deviceCode: string
  userCode: string
  verificationUri: string
  expiresIn: number
  interval: number
  message: string
}

export interface MicrosoftPollResult {
  status: 'pending' | 'slow_down' | 'expired' | 'denied' | 'failed' | 'linked'
  message?: string
  interval?: number
  account?: Partial<MicrosoftAccount>
  accounts?: AccountsStatus
}

export interface AuthorizationStart {
  authUrl: string
  redirectUri: string
  expiresIn: number
  browserOpened: boolean
}

export interface AuthorizationPollResult {
  status: 'idle' | 'pending' | 'slow_down' | 'denied' | 'expired' | 'failed' | 'linked'
  message?: string
  account?: Partial<MicrosoftAccount>
  accounts?: AccountsStatus
}

export type BedrockPlatform = 'windows' | 'linux' | 'macos'

export interface BedrockRequirement {
  id: string
  label: string
  detail: string
  satisfied: boolean
  required: boolean
}

export interface BedrockRuntimeInfo {
  id: string
  name: string
  displayName: string
  modeLabel: string
  version: string
  source: string
  license: string
  licenseUrl: string
  summary: string
  notes: string
  packageBytes: number
  installedBytes: number
  diskRequirementBytes: number
  archiveType: string
  entryRelPath: string
}

export interface BedrockCompatibility {
  platform: string
  arch: string
  native: boolean
  mode: string
  compatibilityRequired: boolean
  state: 'ready' | 'missing' | 'incomplete' | 'update_available' | 'unsupported' | 'native'
  ready: boolean
  installed: boolean
  updateAvailable: boolean
  installedVersion: string
  compatible: boolean
  runtime: BedrockRuntimeInfo
  packageBytes: number
  installedBytes: number
  diskRequirementBytes: number
  licenseUrl: string
  requirements: BedrockRequirement[]
  blockedReasons: string[]
  installPath: string
  wrapperPath: string
  entryPath: string
  dataDir: string
  notice: string
  requiresMicrosoftAccount: boolean
  prepared?: boolean
  setupRequired?: boolean
  setupHint?: string
  alreadyInstalled?: boolean
  verified?: boolean
  downloadedBytes?: number
  updated?: boolean
  checked?: boolean
  previousVersion?: string
  latestVersion?: string
  checkError?: string
  uninstalled?: boolean
  uninstalledVersion?: string
  removedBytes?: number
}

export type BedrockAutoUpdateStatus = 'idle' | 'checking' | 'updating' | 'updated' | 'failed'

export interface AuthorizationStartResult {
  ok: boolean
  message: string
  code?: string
  authorization?: AuthorizationStart
}

export interface InstallSummary {
  id: string
  version: string
  edition: Edition
  directory: string
  libraries: number
  assets: number
  downloadedBytes: number
  verified: boolean
  clientSha1: string
  loader?: string
  loaderVersion?: string
  baseVersion?: string
}

export interface VersionHash {
  edition: Edition
  id: string
  file: string
  sha1: string
  bytes: number
  coreBytes: number
  versionBytes: number
  librariesBytes: number
  assetsBytes: number
  totalBytes: number
  runtimeManaged: boolean
  directInstall: boolean
}

export interface JavaCandidate {
  path: string
  version: string
  major: number
  source?: string
}

export interface JavaDetection {
  path: string
  available: boolean
  version: string
  major: number
  raw: string
  source?: string
  managed?: boolean
  candidates?: JavaCandidate[]
}

export interface JavaRuntimeProgress {
  major: number
  phase: string
  percent: number
  label: string
  downloadedBytes: number
  totalBytes: number
  component: string
  version: string
}

export interface JavaEnsureResult {
  version: string
  major: number
  requiredMajor: number
  executable: string
  source: string
  javaVersion: string
  component: string
  downloaded: boolean
  reused: boolean
  managed: boolean
}

export interface JavaDiagnosisIssue {
  code: string
  severity: 'error' | 'warning' | string
  category: string
  title: string
  detail: string
  suggestion: string
  fixable: boolean
  action: string
  evidence: string[]
  mods?: string[]
}

export interface JavaDiagnosisCheck {
  id: string
  label: string
  status: 'ok' | 'warning' | 'error' | string
  detail: string
}

export interface JavaDiagnosis {
  id: string
  versionId: string
  healthy: boolean
  status: 'ok' | 'warning' | 'error' | string
  score: number
  summary: string
  issueCount: number
  errorCount: number
  warningCount: number
  fixableCount: number
  requiredJavaMajor: number
  effectiveMemoryMb: number
  memoryAuto: boolean
  memoryTotalMb: number
  memoryRecommendedMb: number
  checks: JavaDiagnosisCheck[]
  issues: JavaDiagnosisIssue[]
  reasoning?: string[]
  versionDir?: string
  modsDir?: string
  logDir?: string
}

export interface JavaRepairResult {
  id: string
  repaired: boolean
  healthy: boolean
  actions: string[]
  failedActions: string[]
  before: JavaDiagnosis
  after: JavaDiagnosis
  issues: JavaDiagnosisIssue[]
  summary: string
}

export interface RemoveResult {
  edition: Edition
  id: string
  removed: boolean
  config: AclConfig
}

export type LobbyCategory = 'vanilla' | 'modded' | 'resourcepack'

export interface LobbyRoom {
  id: string
  name: string
  description: string
  roomCode: string
  versionId: string
  mcVersion: string
  edition?: Edition
  loader: string
  modCount: number
  hasResourcePack: boolean
  category: LobbyCategory
  maxPlayers: number
  premiumOnly?: boolean
  players: number
  host: string
  hostAclId: string
  createdAt: number
  updatedAt: number
}

export interface LobbyServer {
  id: string
  name: string
  description: string
  address: string
  port: number
  versionId: string
  edition?: Edition
  maxPlayers: number
  category: LobbyCategory
  host: string
  hostAclId: string
  official: boolean
  createdAt: number
  updatedAt: number
}

export interface LobbyOverview {
  rooms: LobbyRoom[]
  servers: LobbyServer[]
  loggedIn: boolean
  account: { aclId: string; username: string } | null
}

export interface LobbyRoomInput {
  id?: string
  name: string
  description: string
  roomCode: string
  versionId: string
  mcVersion: string
  edition?: Edition
  loader: string
  modCount: number
  hasResourcePack: boolean
  maxPlayers: number
  category: LobbyCategory
  premiumOnly?: boolean
}

export interface LobbyServerInput {
  id?: string
  name: string
  description: string
  address: string
  port: number
  versionId: string
  edition?: Edition
  maxPlayers: number
  category: LobbyCategory
}

export interface GameExitPayload {
  edition: string
  version: string
  pid: number
  exitCode: number
  crashed: boolean
}

export interface GameCrashReport {
  version: string
  exitCode: number
  at: number
}

export interface LoginStartResult {
  ok: boolean
  message: string
  code?: string
  device?: DeviceCodeInfo
}


export type RoomEdition = 'java' | 'bedrock'
export type RoomVisibility = 'public' | 'friends' | 'invite'

export interface MultiplayerCapability {
  available: boolean
  label: string
  detail: string
}

export interface MultiplayerRoom {
  id: string
  name: string
  edition: RoomEdition
  source: 'local' | 'lan'
  host: string
  address: string
  port: number
  visibility: RoomVisibility | 'lan'
  note: string
  createdAt: number
  updatedAt: number
}

export interface MultiplayerFriend {
  id: string
  name: string
  note: string
  addedAt: number
}

export interface MultiplayerOverview {
  rooms: MultiplayerRoom[]
  friends: MultiplayerFriend[]
  capabilities: {
    lanDiscovery: MultiplayerCapability
    stun: MultiplayerCapability
    ceramic: MultiplayerCapability
    turnRelay: MultiplayerCapability
    protocolBridge: MultiplayerCapability
  }
  localAddress: string
  lanPort: number
}

export interface LanScanResult {
  rooms: MultiplayerRoom[]
  port: number
  timeoutMs: number
  multicastJoined: boolean
  localAddress: string
}

export interface StunProbeResult {
  server: string
  mappedAddress: string
  mappedPort: number
  localAddress: string
  localPort: number
  latencyMs: number
}

export type ServerKind = 'vanilla' | 'fabric' | 'forge' | 'neoforge' | 'quilt' | 'paper' | 'purpur' | 'folia' | 'velocity' | 'waterfall'

export interface ServerProperties {
  port: number
  motd: string
  maxPlayers: number
  viewDistance: number
  simulationDistance: number
  difficulty: 'peaceful' | 'easy' | 'normal' | 'hard'
  gamemode: 'survival' | 'creative' | 'adventure' | 'spectator'
  onlineMode: boolean
  pvp: boolean
  allowNether: boolean
  whiteList: boolean
  levelName: string
}

export interface ServerBackup {
  name: string
  bytes: number
  path?: string
  files?: number
  createdAt?: number
}

export interface ServerStatus {
  id: string
  kind: ServerKind
  supported: boolean
  directory: string
  jarInstalled: boolean
  downloaded?: boolean
  jarPath: string
  jarBytes: number
  eulaAccepted: boolean
  configPath: string
  eulaPath: string
  running: boolean
  pid: number | null
  startedAt: number | null
  port: number
  localAddress: string
  address: string
  properties: ServerProperties
  logPath: string
  logTail: string
  backups: ServerBackup[]
  requiredJavaMajor: number
  backupRetention: number
}

export interface ServerCoreInfo {
  id: string
  name: string
  group: string
  description: string
  mods: boolean
  plugins: boolean
  loader: boolean
}

export interface ServerVersionEntry {
  version: string
  label: string
  stable: boolean
}

export interface ServerReleaseInfo {
  id: string
  core: string
  coreName: string
  mcVersion: string
  version: string
  kind: string
  javaMajor: number
  fileName: string
  downloadUrl: string
  downloadSha1: string
  downloadSha256: string
  downloadSize: number
  installerUrl: string
  installerAlternateUrl?: string
  installerSize: number
  installerFileName: string
  installerOnly?: boolean
  launchArgsFile: string
}

export interface ServerInspectResult {
  info: ServerReleaseInfo
  id: string
  installed: boolean
  eulaAccepted: boolean
  directory: string
}

export interface DedicatedServerStatus extends ServerStatus {
  core?: string
  coreName?: string
  mcVersion?: string
  loaderVersion?: string
  directoryBytes?: number
  serverDirectory?: string
  info?: ServerReleaseInfo
}

export interface ServerBackupResult {
  id: string
  created: boolean
  backup: ServerBackup | null
  backups: ServerBackup[]
  reason?: string
}

export interface JavaVerifyIssue {
  path: string
  kind: 'missing' | 'corrupt' | string
}

export interface JavaVerifyResult {
  id: string
  healthy: boolean
  checked: boolean
  missing: number
  corrupt: number
  issues: JavaVerifyIssue[]
}

export interface VersionRepairResult {
  id: string
  repaired: boolean
  healthy: boolean
  checked: number
  repairedFiles: number
  issues: JavaVerifyIssue[]
  summary?: Record<string, unknown>
}

export interface ModScanEntry {
  file: string
  key: string
  enabled: boolean
  bytes: number
}

export interface ModConflict {
  type: 'duplicate' | 'renderer' | 'overlap' | string
  severity: 'warning' | 'error' | string
  files: string[]
  message: string
}

export interface ModScanResult {
  directory: string
  exists: boolean
  mods: ModScanEntry[]
  conflicts: ModConflict[]
  healthy: boolean
}

export interface WorldBackupEntry {
  name: string
  bytes: number
  createdAt: number
}

export interface WorldBackupWorld {
  name: string
  backups: WorldBackupEntry[]
}

export interface WorldBackupsResult {
  directory: string
  exists: boolean
  worlds: WorldBackupWorld[]
  backupRetention: number
}

export interface WorldBackupCreateResult {
  world: string
  created: boolean
  backup: WorldBackupEntry | null
  backups: WorldBackupEntry[]
}

export interface WorldRestoreResult {
  world: string
  backup: string
  restored: boolean
}

export interface MultiplayerRoomInput {
  id?: string
  name: string
  edition: RoomEdition
  host?: string
  address?: string
  port?: number
  visibility?: RoomVisibility
  note?: string
}

export interface ServerConfigureInput {
  id: string
  acceptEula?: boolean
  port?: number
  autoPort?: boolean
  motd?: string
  maxPlayers?: number
  viewDistance?: number
  simulationDistance?: number
  difficulty?: ServerProperties['difficulty']
  gamemode?: ServerProperties['gamemode']
  onlineMode?: boolean
  pvp?: boolean
  allowNether?: boolean
  whiteList?: boolean
  levelName?: string
}

export class CoreCallError extends Error {
  code: string

  constructor(code: string, message: string) {
    super(message)
    this.code = code
  }
}

export const DEFAULT_OAUTH_CLIENT_ID = 'ff17b208-0c8f-4003-9070-5a2e102caf62'
const RETIRED_LEGACY_OAUTH_CLIENT_ID = '00000000402b5328'
const PREVIEW_ROOT = '/home/user/.local/share/com.crsstudio.acl'

const defaultConfig: AclConfig = {
  edition: 'java',
  startupEdition: 'last',
  lastEdition: 'java',
  versionIsolationMode: 'all',
  skinId: 'steve',
  bedrockSkinId: '',
  capeId: '',
  bedrockCapeId: '',
  selectedJavaVersion: '',
  selectedBedrockVersion: '',
  offlineUsername: 'Player',
  memoryMb: 2048,
  memoryAuto: true,
  javaPath: '',
  javaDir: '',
  bedrockDir: '',
  bedrockDataDir: '',
  runtimeDir: '',
  jvmArgs: '',
  gameArgs: '',
  autoDownloadJava: true,
  disableJavaLaunchWrapper: false,
  disableLwjglUnsafeAgent: false,
  useHighPerformanceGpu: true,
  gameLanguage: 'zh_cn',
  versionIsolation: true,
  processPriority: 'normal',
  downloadSpeedLimitKbps: 0,
  showSnapshots: false,
  minimizeOnLaunch: false,
  minimizeOnClose: true,
  windowMode: 'default',
  windowWidth: 854,
  windowHeight: 480,
  bedrockWindowMode: 'default',
  bedrockWindowWidth: 1280,
  bedrockWindowHeight: 720,
  verifyBeforeLaunch: false,
  showAprilFools: true,
  showLegacyVersions: true,
  autoSelectAfterInstall: true,
  downloadConcurrency: 64,
  downloadSource: 'auto',
  animationsEnabled: true,
  transparencyEnabled: true,
  updateChannel: 'stable',
  autoCheckUpdates: true,
  backupRetention: 5,
  offlineLaunchCount: 0,
  offlineLaunchPromptMuted: false,
  oauthClientId: DEFAULT_OAUTH_CLIENT_ID,
  theme: 'white',
  backgroundImage: '',
  iconTheme: 'fluent',
}

const PREVIEW_MEMORY_TOTAL_MB = 8192
const PREVIEW_MEMORY_RECOMMENDED_MB = 4096

function previewEffectiveMemory(config: AclConfig): number {
  return config.memoryAuto ? PREVIEW_MEMORY_RECOMMENDED_MB : config.memoryMb
}

const fallbackSkins: SkinInfo[] = [
  { id: 'steve', name: '史蒂夫', model: 'wide', face: '/skins/steve-face.png', texture: '/skins/steve.png' },
  { id: 'alex', name: '艾莉克斯', model: 'slim', face: '/skins/alex-face.png', texture: '/skins/alex.png' },
  { id: 'ari', name: '阿里', model: 'wide', face: '/skins/ari-face.png', texture: '/skins/ari.png' },
  { id: 'kai', name: '凯', model: 'wide', face: '/skins/kai-face.png', texture: '/skins/kai.png' },
  { id: 'noor', name: '努尔', model: 'slim', face: '/skins/noor-face.png', texture: '/skins/noor.png' },
  { id: 'sunny', name: '桑尼', model: 'wide', face: '/skins/sunny-face.png', texture: '/skins/sunny.png' },
  { id: 'zuri', name: '祖里', model: 'wide', face: '/skins/zuri-face.png', texture: '/skins/zuri.png' },
  { id: 'efe', name: '埃菲', model: 'slim', face: '/skins/efe-face.png', texture: '/skins/efe.png' },
  { id: 'makena', name: '马肯娜', model: 'slim', face: '/skins/makena-face.png', texture: '/skins/makena.png' },
]

const defaultAccounts: AccountsStatus = {
  microsoft: {
    linked: false,
    loginAvailable: false,
    oauthConfigured: false,
    reason: '在系统浏览器中登录微软账号',
    account: {},
    profile: { linked: false, skin: null, capes: [], activeCapeId: '' },
  },
  official: [],
  offline: [],
}

const PREVIEW_CONFIG_KEY = 'acl.preview.config.v1'
const PREVIEW_VERSIONS_KEY = 'acl.preview.versions.v1'
const PREVIEW_CATALOG_KEY = 'acl.preview.catalog.v1'
const PREVIEW_ACCOUNTS_KEY = 'acl.preview.accounts.v2'
const PREVIEW_SAVED_ACCOUNTS_KEY = 'acl.preview.savedAccounts.v1'
const PREVIEW_MULTIPLAYER_KEY = 'acl.preview.multiplayer.v1'
const PREVIEW_SERVERS_KEY = 'acl.preview.servers.v1'
const PREVIEW_PLATFORM_KEY = 'acl.preview.platform.v1'
const PREVIEW_COMPAT_KEY = 'acl.preview.compat.v1'
const PREVIEW_COMPAT_VERSION_KEY = 'acl.preview.compatVersion.v1'
const PREVIEW_COMPAT_FAIL_KEY = 'acl.preview.compatFailUpdate.v1'
const PREVIEW_SKINS_KEY = 'acl.preview.skins.v1'
const PREVIEW_CAPES_KEY = 'acl.preview.capes.v1'
const PREVIEW_MS_PROFILE_KEY = 'acl.preview.microsoftProfile.v1'
const PREVIEW_BEDROCK_CATALOG_KEY = 'acl.preview.bedrockCatalog.v1'
const PREVIEW_LOADER_KEY = 'acl.preview.loaderCatalog.v1'
const PREVIEW_TERRACOTTA_KEY = 'acl.preview.terracotta.v1'
const PREVIEW_WORLD_BACKUPS_KEY = 'acl.preview.worldBackups.v1'
const previewJavaFallback = [{"id":"26.4.1","type":"release","releaseTime":"2026-12-17T14:36:40+00:00","iconKind":"release","image":"https://launchercontent.mojang.com/v2/images/26.4.1540x540.jpg"},{"id":"26.4.1-rc-4","type":"snapshot","releaseTime":"2026-12-16T13:12:00+00:00","iconKind":"snapshot","image":"https://launchercontent.mojang.com/v2/images/26.4.1rc4540x540.jpg"},{"id":"26.4.1-rc-3","type":"snapshot","releaseTime":"2026-12-15T14:17:22+00:00","iconKind":"snapshot","image":"https://launchercontent.mojang.com/v2/images/26.4.1rc3540x540.jpg"},{"id":"26.4.1-rc-2","type":"snapshot","releaseTime":"2026-12-14T14:09:59+00:00","iconKind":"snapshot","image":""},{"id":"26.4.1-rc-1","type":"snapshot","releaseTime":"2026-12-10T10:08:56+00:00","iconKind":"snapshot","image":"https://launchercontent.mojang.com/v2/images/26.4.1rc1540x540.jpg"},{"id":"26.4","type":"release","releaseTime":"2026-12-08T09:55:40+00:00","iconKind":"release","image":"https://launchercontent.mojang.com/v2/images/header540x540.jpg"},{"id":"26.4-rc-2","type":"snapshot","releaseTime":"2026-12-07T15:21:27+00:00","iconKind":"snapshot","image":"https://launchercontent.mojang.com/v2/images/26.4rc2540x540.jpg"},{"id":"26.4-rc-1","type":"snapshot","releaseTime":"2026-12-03T12:29:10+00:00","iconKind":"snapshot","image":"https://launchercontent.mojang.com/v2/images/26.4rc1540x540.jpg"},{"id":"26.4-pre-3","type":"snapshot","releaseTime":"2026-12-01T13:01:32+00:00","iconKind":"snapshot","image":"https://launchercontent.mojang.com/v2/images/540x540.jpg"},{"id":"26.4-pre-2","type":"snapshot","releaseTime":"2026-11-27T10:00:38+00:00","iconKind":"snapshot","image":"https://launchercontent.mojang.com/v2/images/26.4pre2540x540.jpg"},{"id":"26.4-pre-1","type":"snapshot","releaseTime":"2026-11-24T12:48:31+00:00","iconKind":"snapshot","image":"https://launchercontent.mojang.com/v2/images/26.4pre1540x540.jpg"},{"id":"26.4-snapshot-10","type":"snapshot","releaseTime":"2026-11-17T16:02:02+00:00","iconKind":"snapshot","image":"https://launchercontent.mojang.com/v2/images/26.4snapshot10540x540.jpg"},{"id":"26.4-snapshot-9","type":"snapshot","releaseTime":"2026-11-17T12:58:45+00:00","iconKind":"snapshot","image":"https://launchercontent.mojang.com/v2/images/26.4Snapshot9540x540.jpg"},{"id":"26.4-snapshot-8","type":"snapshot","releaseTime":"2026-11-10T14:20:05+00:00","iconKind":"snapshot","image":"https://launchercontent.mojang.com/v2/images/26.4snapshot8540x540.jpg"},{"id":"26.4-snapshot-7","type":"snapshot","releaseTime":"2026-11-03T13:08:56+00:00","iconKind":"snapshot","image":"https://launchercontent.mojang.com/v2/images/26.4snapshot7540x540.jpg"},{"id":"26.4-snapshot-6","type":"snapshot","releaseTime":"2026-10-27T13:40:29+00:00","iconKind":"snapshot","image":"https://launchercontent.mojang.com/v2/images/26.4snapshot6540x540.jpg"},{"id":"26.4-snapshot-5","type":"snapshot","releaseTime":"2026-10-20T12:15:06+00:00","iconKind":"snapshot","image":"https://launchercontent.mojang.com/v2/images/264snapshot5540x540.jpg"},{"id":"26.4-snapshot-4","type":"snapshot","releaseTime":"2026-10-13T12:05:46+00:00","iconKind":"snapshot","image":"https://launchercontent.mojang.com/v2/images/2026101313.44.02540x540.jpg"},{"id":"26.4-snapshot-3","type":"snapshot","releaseTime":"2026-10-06T12:54:26+00:00","iconKind":"snapshot","image":"https://launchercontent.mojang.com/v2/images/264snapshot3540x540.jpg"},{"id":"26.4-snapshot-2","type":"snapshot","releaseTime":"2026-09-29T11:32:57+00:00","iconKind":"snapshot","image":"https://launchercontent.mojang.com/v2/images/26.4snapshot2540x540.jpg"},{"id":"26.4-snapshot-1","type":"snapshot","releaseTime":"2026-09-22T13:38:53+00:00","iconKind":"snapshot","image":"https://launchercontent.mojang.com/v2/images/2026092216.02.58540x540.jpg"},{"id":"26.3","type":"release","releaseTime":"2026-09-15T11:23:02+00:00","iconKind":"release","image":"https://launchercontent.mojang.com/v2/images/dappledcamp540x540.jpg"},{"id":"26.3-rc-3","type":"snapshot","releaseTime":"2026-09-14T12:58:38+00:00","iconKind":"snapshot","image":"https://launchercontent.mojang.com/v2/images/26.3rc3540x540.jpg"},{"id":"26.3-rc-2","type":"snapshot","releaseTime":"2026-09-11T10:34:40+00:00","iconKind":"snapshot","image":"https://launchercontent.mojang.com/v2/images/26.3rc2540x540.jpg"}]
const previewBedrockFallback = [{"id":"26.70","type":"release","channel":"retail","releaseTime":"2026-12-08","title":"26.70 - The Deep Freeze","image":"https://launchercontent.mojang.com/v2/images/deepfreezebedrock540x540.jpg","iconKind":"bedrock"},{"id":"26.60","type":"release","channel":"retail","releaseTime":"2026-10-27","title":"Minecraft: Bedrock Edition 26.60 Changelog","image":"https://launchercontent.mojang.com/v2/images/26.60.jpg","iconKind":"bedrock"},{"id":"26.50","type":"release","channel":"retail","releaseTime":"2026-09-15","title":"26.50 - Wilderness Bound","image":"https://launchercontent.mojang.com/v2/images/26.50.jpg","iconKind":"bedrock"},{"id":"26.40","type":"release","channel":"retail","releaseTime":"2026-08-04","title":"Minecraft: Bedrock Edition 26.40 Changelog","image":"https://launchercontent.mojang.com/v2/images/26.40.jpg","iconKind":"bedrock"},{"id":"26.30","type":"release","channel":"retail","releaseTime":"2026-06-16","title":"26.30 - Chaos Cubed","image":"https://launchercontent.mojang.com/v2/images/26.30.jpg","iconKind":"bedrock"},{"id":"26.20","type":"release","channel":"retail","releaseTime":"2026-05-05","title":"Minecraft: Bedrock Edition 26.20 Changelog","image":"https://launchercontent.mojang.com/v2/images/26.20.jpg","iconKind":"bedrock"},{"id":"26.10","type":"release","channel":"retail","releaseTime":"2026-03-24","title":"26.10 - Tiny Takeover","image":"https://launchercontent.mojang.com/v2/images/26.10.png","iconKind":"bedrock"},{"id":"26.0","type":"release","channel":"retail","releaseTime":"2026-02-10","title":"26.0 Update","image":"https://launchercontent.mojang.com/v2/images/26.0.jpg","iconKind":"bedrock"},{"id":"1.21.130","type":"release","channel":"retail","releaseTime":"2025-12-09","title":"1.21.130 - Mounts of Mayhem","image":"https://launchercontent.mojang.com/v2/images/1.21.130.png","iconKind":"bedrock"},{"id":"1.21.120","type":"release","channel":"retail","releaseTime":"2025-10-28","title":"1.21.120 Update","image":"https://launchercontent.mojang.com/v2/images/1.21.120.png","iconKind":"bedrock"},{"id":"1.21.111","type":"release","channel":"retail","releaseTime":"2025-09-30","title":"1.21.111 - The Copper Age","image":"https://launchercontent.mojang.com/v2/images/1.21.111.jpg","iconKind":"bedrock"},{"id":"1.21.100","type":"release","channel":"retail","releaseTime":"2025-08-05","title":"1.21.100 Update","image":"https://launchercontent.mojang.com/v2/images/1.21.100540.jpg","iconKind":"bedrock"},{"id":"1.21.90","type":"release","channel":"retail","releaseTime":"2025-06-17","title":"1.21.90 - Chase the Skies","image":"https://launchercontent.mojang.com/v2/images/1.21.90.jpg","iconKind":"bedrock"},{"id":"1.21.80","type":"release","channel":"retail","releaseTime":"2025-05-06","title":"1.21.80 Update","image":"https://launchercontent.mojang.com/v2/images/1.21.80.jpg","iconKind":"bedrock"},{"id":"1.21.70","type":"release","channel":"retail","releaseTime":"2025-03-25","title":"1.21.70 Update","image":"https://launchercontent.mojang.com/v2/images/1.21.70.jpg","iconKind":"bedrock"},{"id":"1.21.60","type":"release","channel":"retail","releaseTime":"2025-02-11","title":"1.21.60 Update","image":"https://launchercontent.mojang.com/v2/images/1.21.60.jpg","iconKind":"bedrock"},{"id":"1.21.50","type":"release","channel":"retail","releaseTime":"2024-12-03","title":"1.21.50 Update","image":"https://launchercontent.mojang.com/v2/images/1.21.50.png","iconKind":"bedrock"},{"id":"1.21.40","type":"release","channel":"retail","releaseTime":"2024-10-22","title":"Minecraft 1.21.40 Bedrock Changelog","image":"https://launchercontent.mojang.com/v2/images/1.21.40launcher.jpg","iconKind":"bedrock"}]
const previewBedrockDirect: Record<string, { gdk: string; build: string; bytes: number }> = {
  '26.70': { gdk: '1.26.70.3', build: '1.26.7003.0', bytes: 2080051200 },
  '26.60': { gdk: '1.26.60.5', build: '1.26.6005.0', bytes: 2076613120 },
  '26.50': { gdk: '1.26.50.4', build: '1.26.5004.0', bytes: 2064289792 },
  '26.40': { gdk: '1.26.40.5', build: '1.26.4005.0', bytes: 2052915200 },
  '26.30': { gdk: '1.26.30.5', build: '1.26.3005.0', bytes: 2041204736 },
  '26.20': { gdk: '1.26.20.4', build: '1.26.2004.0', bytes: 2029383680 },
  '26.10': { gdk: '1.26.10.4', build: '1.26.1004.0', bytes: 2017984512 },
  '26.0': { gdk: '1.26.0.2', build: '1.26.0002.0', bytes: 2006126592 },
  '1.21.130': { gdk: '1.21.130.4', build: '1.21.13004.0', bytes: 1994199040 },
  '1.21.120': { gdk: '1.21.120.4', build: '1.21.12004.0', bytes: 1978658816 },
}

function previewBedrockPackage(version: BedrockCatalogVersion): Partial<BedrockCatalogVersion> {
  const direct = previewBedrockDirect[version.id]
  if (!direct) {
    return { directInstall: false }
  }
  return {
    directInstall: true,
    gdkVersion: direct.gdk,
    packageName: `Microsoft.MinecraftUWP_${direct.build}_x64__8wekyb3d8bbwe.msixvc`,
    packageFamilyName: 'Microsoft.MinecraftUWP_8wekyb3d8bbwe',
    directChannel: 'release',
  }
}

function previewNormalizeBedrockCatalog(data: BedrockCatalog): BedrockCatalog {
  const versions = data.versions.map((item) => ({ ...item, ...previewBedrockPackage(item) }))
  return { ...data, versions, directInstallAvailable: versions.some((item) => item.directInstall === true) }
}

let previewIdCounter = 1
let previewAuthorizationPolls = 0

export const config = ref<AclConfig>({ ...defaultConfig })
export const skins = ref<SkinInfo[]>(fallbackSkins)
export const versions = ref<{ java: VersionEntry[]; bedrock: VersionEntry[] }>({ java: [], bedrock: [] })
export const accounts = ref<AccountsStatus>(defaultAccounts)
export const offlineCapes = ref<OfflineCape[]>([])
export const offlineCapeSelected = ref('')
export const catalog = ref<JavaCatalog | null>(null)
export const catalogLoading = ref(false)
export const catalogError = ref<string | null>(null)
export const downloadSourceProbe = ref<DownloadSourceProbe | null>(null)
export const downloadSourceProbing = ref(false)
export const javaDetection = ref<JavaDetection | null>(null)
export const javaRuntimeProgress = ref<JavaRuntimeProgress | null>(null)
export interface ResourceInstallProgress {
  projectId: string
  versionId: string
  kind: string
  phase: string
  percent: number
  downloadedBytes: number
  totalBytes: number
  speedBytesPerSecond: number
  label: string
}
export const resourceInstallProgress = ref<Record<string, ResourceInstallProgress>>({})
export const resourceInstallBusy = ref(false)
export const resourceInstallDialogOpen = ref(false)
export const resourceInstallTask = ref<{ title: string; progressKey: string } | null>(null)
const progressSpeedSamples = new Map<string, { at: number; speed: number; phase: string }>()

// Progress bytes stay live, but the displayed speed switches only once every
// 2 seconds so the number is readable and the page does not re-render a new
// speed string on every core tick.
function stableProgressSpeed(key: string, incoming: number, phase: string): number {
  const now = typeof performance !== 'undefined' ? performance.now() : Date.now()
  const previous = progressSpeedSamples.get(key)
  if (!previous || previous.phase !== phase) {
    progressSpeedSamples.set(key, { at: now, speed: incoming, phase })
    return incoming
  }
  if (now - previous.at >= 2000) {
    progressSpeedSamples.set(key, { at: now, speed: incoming, phase })
    return incoming
  }
  return previous.speed
}

function resetProgressSpeed(key: string): void {
  progressSpeedSamples.delete(key)
}

export const javaInstallProgress = ref<Record<string, JavaInstallProgress>>({})
export const javaInstallTask = ref<JavaInstallTask | null>(null)
export const javaInstallDialogOpen = ref(false)
export const downloadQuitPrompt = ref(false)
export const downloadCompleteNotice = ref<DownloadCompleteNotice | null>(null)
export const appToast = ref<AppToastMessage | null>(null)
let appToastSequence = 0
let appToastTimer: ReturnType<typeof setTimeout> | undefined
let downloadNoticeTimer: ReturnType<typeof setTimeout> | undefined
const cancelledJavaInstallRequests = new Set<string>()
let pendingJavaInstallCancel: Promise<void> | null = null
let pendingBedrockInstallCancel: Promise<void> | null = null
let activeBedrockInstallCall: { done: boolean } | null = null

export function showAppToast(text: string, duration = 2600): void {
  appToastSequence += 1
  appToast.value = { id: appToastSequence, text }
  if (appToastTimer !== undefined) {
    clearTimeout(appToastTimer)
  }
  appToastTimer = setTimeout(() => {
    appToast.value = null
    appToastTimer = undefined
  }, duration)
}

export function showDownloadCompleteNotice(title: string, detail: string): void {
  appToastSequence += 1
  downloadCompleteNotice.value = { id: appToastSequence, title, detail }
  if (downloadNoticeTimer !== undefined) {
    clearTimeout(downloadNoticeTimer)
  }
  downloadNoticeTimer = setTimeout(() => {
    downloadCompleteNotice.value = null
    downloadNoticeTimer = undefined
  }, 6000)
}

export function dismissDownloadCompleteNotice(): void {
  if (downloadNoticeTimer !== undefined) {
    clearTimeout(downloadNoticeTimer)
    downloadNoticeTimer = undefined
  }
  downloadCompleteNotice.value = null
}

export function formatDownloadBytes(bytes: number): string {
  if (!Number.isFinite(bytes) || bytes <= 0) {
    return '0 KB'
  }
  if (bytes >= 1024 * 1024 * 1024) {
    return `${(bytes / (1024 * 1024 * 1024)).toFixed(2)} GB`
  }
  if (bytes >= 1024 * 1024) {
    return `${(bytes / (1024 * 1024)).toFixed(1)} MB`
  }
  const kilobytes = bytes / 1024
  return `${kilobytes >= 100 ? Math.round(kilobytes) : kilobytes.toFixed(1)} KB`
}

export function formatDownloadSpeed(bytesPerSecond: number): string {
  if (!Number.isFinite(bytesPerSecond) || bytesPerSecond <= 0) {
    return ''
  }
  return `${formatDownloadBytes(bytesPerSecond)}/s`
}
export const isOnline = ref(isTauriRuntime() ? true : typeof navigator === 'undefined' ? true : navigator.onLine)
export const offlineLaunchReminder = ref<{ count: number } | null>(null)
export const MINECRAFT_STORE_URL = 'https://www.minecraft.net/zh-hans/store/minecraft-java-bedrock-edition'

function shouldRemindOfflineLaunch(count: number): boolean {
  return count === 5 || count === 10 || count === 20
}

export function dismissOfflineLaunchReminder(): void {
  offlineLaunchReminder.value = null
}

async function recordOfflineLaunch(): Promise<void> {
  if (accounts.value.microsoft.linked) {
    return
  }
  const next = Math.min((config.value.offlineLaunchCount ?? 0) + 1, 1000000)
  try {
    const result = await callCore<{ config: AclConfig }>('config_update', { offlineLaunchCount: next })
    config.value = result.config
  } catch {
    config.value = { ...config.value, offlineLaunchCount: next }
  }
  if (!accounts.value.microsoft.linked && shouldRemindOfflineLaunch(next)) {
    offlineLaunchReminder.value = { count: next }
  }
}

let networkProbeTask: Promise<boolean> | null = null
let lastNetworkProbeAt = 0
const NETWORK_PROBE_COOLDOWN_MS = 30_000
const NETWORK_FOCUS_PROBE_MS = 4_000
const NETWORK_CONFIRM_DELAY_MS = 600
const NETWORK_OFFLINE_RETRY_MS = 8_000
let lastFocusProbeAt = 0
let offlineRetryTimer: number | undefined

function clearOfflineRetry(): void {
  if (offlineRetryTimer !== undefined && typeof window !== 'undefined') {
    window.clearTimeout(offlineRetryTimer)
  }
  offlineRetryTimer = undefined
}

function scheduleOfflineRetry(): void {
  if (!isTauriRuntime() || typeof window === 'undefined') {
    return
  }
  clearOfflineRetry()
  offlineRetryTimer = window.setTimeout(() => {
    offlineRetryTimer = undefined
    if (isOnline.value || !isTauriRuntime()) {
      return
    }
    if (typeof document !== 'undefined' && document.visibilityState !== 'visible') {
      return
    }
    void refreshNetworkStatus(true)
  }, NETWORK_OFFLINE_RETRY_MS)
}

async function probeNetworkOnce(): Promise<boolean | null> {
  try {
    const envelope = await invoke<CoreEnvelope<{ online: boolean }>>('network_status', { request: {} })
    if (envelope.ok && envelope.data && typeof envelope.data.online === 'boolean') {
      return envelope.data.online
    }
  } catch {
    return null
  }
  return null
}

export async function refreshNetworkStatus(force = false): Promise<boolean> {
  if (!isTauriRuntime()) {
    if (typeof navigator !== 'undefined') {
      isOnline.value = navigator.onLine
    }
    return isOnline.value
  }
  if (networkProbeTask) {
    return networkProbeTask
  }
  if (!force && Date.now() - lastNetworkProbeAt < NETWORK_PROBE_COOLDOWN_MS) {
    return isOnline.value
  }
  lastNetworkProbeAt = Date.now()
  networkProbeTask = (async () => {
    try {
      let online = await probeNetworkOnce()
      if (online === null) {
        return isOnline.value
      }
      if (!online && isOnline.value) {
        await new Promise<void>((resolve) => {
          window.setTimeout(resolve, NETWORK_CONFIRM_DELAY_MS)
        })
        const confirmed = await probeNetworkOnce()
        if (confirmed !== null) {
          online = confirmed
        }
      }
      isOnline.value = online
      if (online) {
        clearOfflineRetry()
      } else {
        scheduleOfflineRetry()
      }
    } finally {
      networkProbeTask = null
    }
    return isOnline.value
  })()
  return networkProbeTask
}
export const appUpdate = ref<AppUpdateResult | null>(null)
export const appUpdateChecking = ref(false)
export const updateDialogOpen = ref(false)
export const updateDialogReason = ref<'available' | 'feedback'>('available')
export const appUpdatePhase = ref<'idle' | 'downloading' | 'installing' | 'error'>('idle')
export const appUpdateError = ref('')
let appUpdateCheckTask: Promise<AppUpdateResult> | null = null
let appUpdateCheckChannel: UpdateChannel | null = null
let appUpdateInstallTask: Promise<boolean> | null = null

export function showUpdateDialog(reason: 'available' | 'feedback' = 'available'): void {
  if (!appUpdate.value || appUpdate.value.status !== 'update-available') {
    return
  }
  updateDialogReason.value = reason
  appUpdatePhase.value = 'idle'
  appUpdateError.value = ''
  updateDialogOpen.value = true
}

export function dismissUpdateDialog(): void {
  if (appUpdatePhase.value === 'downloading' || appUpdatePhase.value === 'installing') {
    return
  }
  updateDialogOpen.value = false
  appUpdateError.value = ''
  appUpdatePhase.value = 'idle'
}

export async function openUpdateDownloadPage(): Promise<boolean> {
  const url = appUpdate.value?.downloadUrl || ''
  return openExternalUrl(url)
}

export async function installAppUpdate(): Promise<boolean> {
  const update = appUpdate.value
  if (!update || update.status !== 'update-available' || !update.downloadUrl) {
    return false
  }
  if (!isTauriRuntime()) {
    const opened = await openExternalUrl(update.downloadUrl)
    if (opened) {
      updateDialogOpen.value = false
    }
    return opened
  }
  if (appUpdateInstallTask) {
    return appUpdateInstallTask
  }
  appUpdatePhase.value = 'downloading'
  appUpdateError.value = ''
  const task = (async () => {
    try {
      const path = await invoke<string>('download_app_update', {
        url: update.downloadUrl,
        version: update.latestVersion,
        sha256: update.sha256 || null,
      })
      appUpdatePhase.value = 'installing'
      await invoke('install_app_update', { path })
      return true
    } catch (cause) {
      appUpdatePhase.value = 'error'
      appUpdateError.value = cause instanceof Error ? cause.message : String(cause)
      return false
    } finally {
      appUpdateInstallTask = null
    }
  })()
  appUpdateInstallTask = task
  return task
}
if (typeof window !== 'undefined') {
  window.addEventListener('online', () => {
    if (isTauriRuntime()) {
      void refreshNetworkStatus(true)
    } else {
      isOnline.value = true
    }
  })
  window.addEventListener('offline', () => {
    isOnline.value = false
    if (isTauriRuntime()) {
      scheduleOfflineRetry()
    }
  })
  window.addEventListener('focus', () => {
    if (!isTauriRuntime()) {
      return
    }
    const now = Date.now()
    if (now - lastFocusProbeAt < NETWORK_FOCUS_PROBE_MS) {
      return
    }
    lastFocusProbeAt = now
    void refreshNetworkStatus(true)
  })
}
export const ready = ref(false)
export const bootstrapInfo = ref<BootstrapData | null>(null)
export const initError = ref<string | null>(null)
export const bridgeMode = ref<'tauri' | 'browser'>('browser')
export const activeNav = ref<NavId>('launch')
export const navHistory = ref<NavId[]>([])
export const canGoBack = computed(() => navHistory.value.length > 0)
export const accountGroup = ref<AccountGroup>('official')
export const accountPanelOpen = ref(false)
export const bedrockCompatibility = ref<BedrockCompatibility | null>(null)
export const bedrockAutoUpdateStatus = ref<BedrockAutoUpdateStatus>('idle')
export const bedrockAutoUpdateNotice = ref('')
export interface BedrockAddonPack {
  id: string
  name: string
  description: string
  version: string
  kind: 'resource' | 'behavior' | 'skin'
  folder: string
  bytes: number
  icon: string
}
export interface BedrockAddonPayload {
  packs: BedrockAddonPack[]
  directories: Record<string, string>
  imported?: number
}
export interface BedrockResourceDownload {
  href: string
  label: string
  meta: string
  internal: boolean
}

export interface BedrockResourceItem {
  id: string
  remoteId: string
  title: string
  description: string
  author: string
  icon: string
  cover: string
  url: string
  category: 'mods' | 'textures' | 'maps' | 'shaders'
  categoryLabel: string
  likes: number
  downloads: number
  follows: number
  dateModified: string
  dateCreated: string
  tags?: string[]
  versions?: string[]
  downloadsList?: BedrockResourceDownload[]
}

export interface BedrockResourceDetail {
  cover: string
  description: string
  tags: string[]
  versions: string[]
  downloadsList: BedrockResourceDownload[]
}

export interface BedrockResourceSearchResult {
  items: BedrockResourceItem[]
  page: number
  pages: number
  total: number
  category: string
  query: string
}

export const bedrockAddons = ref<BedrockAddonPayload>({ packs: [], directories: {} })
export const bedrockAddonsLoading = ref(false)
export const bedrockAddonsError = ref<string | null>(null)
export const bedrockCatalog = ref<BedrockCatalog | null>(null)
export const bedrockCatalogLoading = ref(false)
export const bedrockCatalogError = ref<string | null>(null)
export const bedrockInstallProgress = ref<Record<string, BedrockInstallProgress>>({})
export const activeBedrockInstallId = ref('')
export const bedrockInstallDialogOpen = ref(false)
export const bedrockInstallLastProgress = ref<BedrockInstallProgress | null>(null)
export const bedrockInstallLastSummary = ref<BedrockInstallSummary | null>(null)
export const downloadRequestedTab = ref<Edition | ''>('')
export const loaderVersions = ref<LoaderVersion[]>([])
export const loaderLoading = ref(false)
export const loaderError = ref<string | null>(null)
export const terracotta = ref<TerracottaStatus | null>(null)
export const terracottaInstallProgress = ref<TerracottaInstallProgress | null>(null)
export const friendsOverview = ref<FriendsOverview>(emptyFriendsOverview())
export const friendsLoading = ref(false)
export const friendsError = ref('')
export const lobbyOverview = ref<LobbyOverview>({ rooms: [], servers: [], loggedIn: false, account: null })
export const lobbyLoading = ref(false)
export const lobbyLoaded = ref(false)
export const lastServerStatus = ref<ServerStatus | null>(null)
function previewLoadCrash(): GameCrashReport | null {
  try {
    const raw = window.localStorage.getItem('acl.preview.crash.v1')
    if (!raw) return null
    window.localStorage.removeItem('acl.preview.crash.v1')
    const parsed = JSON.parse(raw) as Partial<GameCrashReport>
    if (!parsed || typeof parsed !== 'object') return null
    return {
      version: String(parsed.version ?? ''),
      exitCode: Number(parsed.exitCode ?? 1),
      at: Number(parsed.at ?? Math.floor(Date.now() / 1000)),
    }
  } catch {
    return null
  }
}
export const gameCrash = ref<GameCrashReport | null>(isTauriRuntime() ? null : previewLoadCrash())
const cancelledLaunchPids = new Set<number>()
export const trayQuitPrompt = ref(false)
export const hostedLobbyRoomId = ref('')
export const hostedLobbyServerId = ref('')

export const hasActiveNetworking = computed(() => {
  return terracottaIsActive(terracotta.value) || Boolean(lastServerStatus.value?.running)
})

export const quitPromptTitle = computed(() => {
  const roomActive = terracottaIsActive(terracotta.value)
  const serverRunning = Boolean(lastServerStatus.value?.running)
  if (roomActive && serverRunning) {
    return '当前正在联机并运行服务器'
  }
  if (serverRunning) {
    return '当前正在运行服务器'
  }
  return '当前正在联机游戏'
})
let bedrockAutoUpdateTask: Promise<BedrockCompatibility | null> | null = null
let bedrockEventBridgeStarted = false
let lobbyRefreshBusy = false
let lanAliveBusy = false
let lanAliveMisses = 0
let lanAliveRoomKey = ''

async function expireHostedLobbyRoom(): Promise<void> {
  const id = hostedLobbyRoomId.value
  hostedLobbyRoomId.value = ''
  if (id) {
    await removeLobbyRoom(id).catch(() => undefined)
  }
  await stopTerracotta().catch(() => undefined)
  showAppToast('该房间已失效', 3200)
}

function ensureBedrockEventBridge(): void {
  if (bedrockEventBridgeStarted || !isTauriRuntime()) {
    return
  }
  bedrockEventBridgeStarted = true
  window.setInterval(() => {
    if (lobbyRefreshBusy || (!hostedLobbyRoomId.value && !hostedLobbyServerId.value)) {
      return
    }
    lobbyRefreshBusy = true
    void callCore('lobby_refresh', {})
      .then(() => loadLobbyOverview())
      .catch(() => undefined)
      .finally(() => {
        lobbyRefreshBusy = false
      })
  }, 30000)
  window.setInterval(() => {
    if (lanAliveBusy || document.visibilityState === 'hidden') {
      return
    }
    const status = terracotta.value
    if (!hostedLobbyRoomId.value || terracottaPhase(status) !== 'host-ok' || !status?.running) {
      lanAliveMisses = 0
      lanAliveRoomKey = ''
      return
    }
    const key = `${hostedLobbyRoomId.value}:${terracottaRoomCode(status)}`
    if (lanAliveRoomKey !== key) {
      lanAliveRoomKey = key
      lanAliveMisses = 0
    }
    lanAliveBusy = true
    void callCore<{ known: boolean; alive: boolean }>('multiplayer_lan_alive', {})
      .then(async (result) => {
        if (!hostedLobbyRoomId.value || !result?.known) {
          lanAliveMisses = 0
          return
        }
        if (result.alive) {
          lanAliveMisses = 0
          return
        }
        lanAliveMisses += 1
        if (lanAliveMisses >= 2) {
          lanAliveMisses = 0
          await expireHostedLobbyRoom()
        }
      })
      .catch(() => undefined)
      .finally(() => {
        lanAliveBusy = false
      })
  }, 2500)
  const handleExternalQuit = async (): Promise<void> => {
    if (javaInstallTask.value?.status === 'running' || activeBedrockInstallId.value) {
      if (isTauriRuntime()) {
        await invoke('present_main_window').catch(() => undefined)
      }
      downloadQuitPrompt.value = true
      return
    }
    if (!hasActiveNetworking.value) {
      await quitApplication().catch(() => undefined)
      return
    }
    if (isTauriRuntime()) {
      await invoke('present_main_window').catch(() => undefined)
    }
    trayQuitPrompt.value = true
  }
  void listen('acl://tray-quit', () => {
    void handleExternalQuit()
  })
  void listen('acl://close-requested', () => {
    void handleExternalQuit()
  })
  void listen<{ type?: string; payload?: Record<string, unknown> } | string>('acl://event', (event) => {
    let parsed: { type?: string; payload?: Record<string, unknown> } | null = null
    if (typeof event.payload === 'string') {
      try {
        parsed = JSON.parse(event.payload) as { type?: string; payload?: Record<string, unknown> }
      } catch {
        parsed = null
      }
    } else {
      parsed = event.payload
    }
    if (!parsed || !parsed.payload) {
      return
    }
    if (parsed.type === 'game.exited') {
      const payload = parsed.payload
      const exitedPid = Number(payload.pid ?? 0)
      if (exitedPid > 0 && cancelledLaunchPids.has(exitedPid)) {
        cancelledLaunchPids.delete(exitedPid)
        return
      }
      if (String(payload.edition ?? 'java') === 'java' && Boolean(payload.crashed)) {
        gameCrash.value = {
          version: String(payload.version ?? ''),
          exitCode: Number(payload.exitCode ?? 0),
          at: Math.floor(Date.now() / 1000),
        }
      }
      return
    }
    if (parsed.type === 'bedrock.game.progress') {
      const payload = parsed.payload
      const id = String(payload.id ?? '')
      if (id) {
        const phase = String(payload.phase ?? 'downloading')
        const progress: BedrockInstallProgress = {
          id,
          gdkVersion: String(payload.gdkVersion ?? ''),
          phase,
          percent: Number(payload.percent ?? 0),
          downloadedBytes: Number(payload.downloadedBytes ?? 0),
          totalBytes: Number(payload.totalBytes ?? 0),
          speedBytesPerSecond: stableProgressSpeed(`bedrock:${id}`, Number(payload.speedBytesPerSecond ?? 0), phase),
          mirror: String(payload.mirror ?? ''),
          ...(typeof payload.label === 'string' ? { label: payload.label } : {}),
          ...(typeof payload.message === 'string' ? { message: payload.message } : {}),
          ...(typeof payload.source === 'string' ? { source: payload.source } : {}),
        }
        bedrockInstallProgress.value = {
          ...bedrockInstallProgress.value,
          [id]: progress,
        }
        if (activeBedrockInstallId.value === id) {
          bedrockInstallLastProgress.value = progress
        }
      }
      return
    }
    if (parsed.type === 'java.install.progress') {
      const payload = parsed.payload
      const id = String(payload.id ?? '')
      if (id) {
        const phase = String(payload.phase ?? 'downloading')
        const progress: JavaInstallProgress = {
          id,
          phase,
          percent: Number(payload.percent ?? 0),
          downloadedBytes: Number(payload.downloadedBytes ?? 0),
          totalBytes: Number(payload.totalBytes ?? 0),
          speedBytesPerSecond: stableProgressSpeed(`java:${id}`, Number(payload.speedBytesPerSecond ?? 0), phase),
          label: localizeProgressLabel(String(payload.label ?? ''), phase),
        }
        javaInstallProgress.value = {
          ...javaInstallProgress.value,
          [id]: progress,
        }
        const task = javaInstallTask.value
        if (task && task.status === 'running' && task.id === id) {
          javaInstallTask.value = {
            ...task,
            phase: progress.phase,
            percent: progress.percent,
            downloadedBytes: progress.downloadedBytes,
            totalBytes: progress.totalBytes,
            speedBytesPerSecond: progress.speedBytesPerSecond,
            label: progress.label,
          }
        }
      }
      return
    }
    if (parsed.type === 'java.runtime.progress') {
      const payload = parsed.payload
      javaRuntimeProgress.value = {
        major: Number(payload.major ?? 0),
        phase: String(payload.phase ?? ''),
        percent: Number(payload.percent ?? 0),
        label: localizeProgressLabel(String(payload.label ?? '正在准备 Java 运行时'), String(payload.phase ?? 'preparing')),
        downloadedBytes: Number(payload.downloadedBytes ?? 0),
        totalBytes: Number(payload.totalBytes ?? 0),
        component: String(payload.component ?? ''),
        version: String(payload.version ?? ''),
      }
      return
    }
    if (parsed.type === 'resource.install.progress') {
      const payload = parsed.payload
      const projectId = String(payload.projectId ?? '')
      const versionId = String(payload.versionId ?? '')
      const key = `${projectId}:${versionId}`
      const phase = String(payload.phase ?? 'downloading')
      const entry: ResourceInstallProgress = {
        projectId,
        versionId,
        kind: String(payload.kind ?? ''),
        phase,
        percent: Math.max(0, Math.min(100, Number(payload.percent ?? 0))),
        downloadedBytes: Number(payload.downloadedBytes ?? 0),
        totalBytes: Number(payload.totalBytes ?? 0),
        speedBytesPerSecond: stableProgressSpeed(`resource:${key}`, Number(payload.speedBytesPerSecond ?? 0), phase),
        label: localizeProgressLabel(String(payload.label ?? ''), phase),
      }
      resourceInstallProgress.value = { ...resourceInstallProgress.value, [key]: entry }
      return
    }
    if (parsed.type === 'terracotta.install.progress') {
      const payload = parsed.payload
      terracottaInstallProgress.value = {
        phase: String(payload.phase ?? 'checking'),
        percent: Math.max(0, Math.min(100, Number(payload.percent ?? 0))),
        downloadedBytes: Number(payload.downloadedBytes ?? 0),
        totalBytes: Number(payload.totalBytes ?? 0),
        speedBytesPerSecond: Number(payload.speedBytesPerSecond ?? 0),
        label: String(payload.label ?? '正在准备陶瓦联机组件'),
      }
      return
    }
    if (parsed.type !== 'bedrock.runtime.progress') {
      return
    }
    const phase = String(parsed.payload.phase ?? '')
    if (phase === 'checking') {
      if (bedrockAutoUpdateStatus.value !== 'updating') {
        bedrockAutoUpdateStatus.value = 'checking'
        bedrockAutoUpdateNotice.value = '正在检查更新'
      }
    } else if (phase === 'updating') {
      const name = String(parsed.payload.runtimeName ?? '兼容层')
      const fromVersion = String(parsed.payload.fromVersion ?? '')
      const toVersion = String(parsed.payload.toVersion ?? '')
      bedrockAutoUpdateStatus.value = 'updating'
      bedrockAutoUpdateNotice.value = `正在更新 ${name}`
    }
  }).catch(() => {
    bedrockEventBridgeStarted = false
  })
}

export const microsoftProfile = computed<MicrosoftProfile>(() => {
  const profile = accounts.value.microsoft.profile
  if (!accounts.value.microsoft.linked || !profile) {
    return { linked: false, skin: null, capes: [], activeCapeId: '' }
  }
  return profile
})
export const offlineSkin = computed<SkinInfo>(() => {
  return (skins.value.find((skin) => skin.id === config.value.skinId) ?? skins.value[0] ?? fallbackSkins[0])!
})
export const currentSkin = computed<SkinInfo>(() => {
  const profileSkin = microsoftProfile.value.skin
  if (accountGroup.value === 'official' && accounts.value.microsoft.linked && profileSkin?.texture) {
    return profileSkin
  }
  return offlineSkin.value
})
export const activeMicrosoftCape = computed<MicrosoftCape | null>(() => {
  const profile = microsoftProfile.value
  if (!accounts.value.microsoft.linked || !profile.activeCapeId) {
    return null
  }
  return profile.capes.find((cape) => cape.id === profile.activeCapeId) ?? null
})
export const selectedOfflineCape = computed<OfflineCape | null>(() => {
  if (!config.value.capeId) {
    return null
  }
  return offlineCapes.value.find((cape) => cape.id === config.value.capeId) ?? null
})
export const activeCape = computed<{ id: string; name: string; url: string } | null>(() => {
  if (accountGroup.value === 'official' && accounts.value.microsoft.linked) {
    const microsoftCape = activeMicrosoftCape.value
    if (microsoftCape) {
      return { id: microsoftCape.id, name: microsoftCape.alias || '正版披风', url: microsoftCape.url }
    }
  }
  const cape = selectedOfflineCape.value
  return cape ? { id: cape.id, name: cape.name, url: cape.url } : null
})
export const currentEdition = computed(() => config.value.edition)
export const microsoftAccount = computed<Partial<MicrosoftAccount> | null>(() =>
  accountGroup.value === 'official' && accounts.value.microsoft.linked ? accounts.value.microsoft.account : null,
)
export const selectedVersion = computed(() =>
  config.value.edition === 'java' ? config.value.selectedJavaVersion : config.value.selectedBedrockVersion,
)
export const selectedVersionLabel = computed(() => {
  const id = selectedVersion.value
  if (!id || config.value.edition !== 'bedrock') return id
  const compat = bedrockCompatibility.value
  if (!compat || compat.native || !compat.installedVersion) return id
  const entry = versions.value.bedrock.find((item) => item.id === id)
  const compatEntry = entry ? entry.type === 'compat' || entry.runtimeManaged === true : id === 'release'
  return compatEntry ? compat.installedVersion : id
})
export const editionVersions = computed(() => versions.value[config.value.edition])

export function isTauriRuntime(): boolean {
  return typeof window !== 'undefined' && '__TAURI_INTERNALS__' in window
}

function canUseStorage(): boolean {
  return typeof window !== 'undefined' && typeof window.localStorage !== 'undefined'
}

function errorMessage(cause: unknown): string {
  return cause instanceof Error ? cause.message : String(cause)
}

const previewBuiltinCapes: OfflineCape[] = [
  { id: 'builtin-redstone', name: '红石披风', url: '/capes/builtin-redstone.png', builtin: true, editable: false },
  { id: 'builtin-diamond', name: '钻石披风', url: '/capes/builtin-diamond.png', builtin: true, editable: false },
  { id: 'builtin-gold', name: '黄金披风', url: '/capes/builtin-gold.png', builtin: true, editable: false },
  { id: 'builtin-emerald', name: '翡翠披风', url: '/capes/builtin-emerald.png', builtin: true, editable: false },
  { id: 'builtin-amethyst', name: '紫晶披风', url: '/capes/builtin-amethyst.png', builtin: true, editable: false },
  { id: 'builtin-sakura', name: '樱花披风', url: '/capes/builtin-sakura.png', builtin: true, editable: false },
  { id: 'builtin-official-migrator', name: 'Migrator 披风', url: "/capes/official-migrator.png", builtin: true, editable: false },
  { id: 'builtin-official-pan', name: 'Pan 披风', url: "/capes/official-pan.png", builtin: true, editable: false },
  { id: 'builtin-official-anniversary15', name: '15 周年披风', url: "/capes/official-anniversary15.png", builtin: true, editable: false },
  { id: 'builtin-official-founder', name: '创始人披风', url: "/capes/official-founder.png", builtin: true, editable: false },
  { id: 'builtin-official-menace', name: 'Menace 披风', url: "/capes/official-menace.png", builtin: true, editable: false },
  { id: 'builtin-official-common', name: 'Common 披风', url: "/capes/official-common.png", builtin: true, editable: false },
  { id: 'builtin-official-follower', name: 'Follower 披风', url: "/capes/official-follower.png", builtin: true, editable: false },
  { id: 'builtin-official-home', name: 'Home 披风', url: "/capes/official-home.png", builtin: true, editable: false },
  { id: 'builtin-official-copper', name: 'Copper 披风', url: "/capes/official-copper.png", builtin: true, editable: false },
  { id: 'builtin-official-zombie_horse', name: '僵尸马披风', url: "/capes/official-zombie_horse.png", builtin: true, editable: false },
  { id: 'builtin-official-cherry', name: 'Mojang 樱花披风', url: "/capes/official-cherry.png", builtin: true, editable: false },
  { id: 'builtin-official-purple_heart', name: '紫心披风', url: "/capes/official-purple_heart.png", builtin: true, editable: false },
  { id: 'builtin-official-yearn', name: 'Yearn 披风', url: "/capes/official-yearn.png", builtin: true, editable: false },
  { id: 'builtin-official-vanilla', name: 'Vanilla 披风', url: "/capes/official-vanilla.png", builtin: true, editable: false },
  { id: 'builtin-official-mojang_office', name: 'Mojang Office 披风', url: "/capes/official-mojang_office.png", builtin: true, editable: false },
  { id: 'builtin-official-builder', name: 'Builder 披风', url: "/capes/official-builder.png", builtin: true, editable: false },
  { id: 'builtin-official-experience', name: 'Minecraft Experience 披风', url: "/capes/official-experience.png", builtin: true, editable: false },
  { id: 'builtin-official-crafter', name: 'Crafter 披风', url: "/capes/official-crafter.png", builtin: true, editable: false },
  { id: 'builtin-official-minecon2011', name: 'MINECON 2011 披风', url: "/capes/official-minecon2011.png", builtin: true, editable: false },
  { id: 'builtin-official-minecon2016', name: 'MINECON 2016 披风', url: "/capes/official-minecon2016.png", builtin: true, editable: false },
  { id: 'builtin-official-moonlight', name: 'Moonlight Trail 披风', url: "/capes/official-moonlight.png", builtin: true, editable: false },
  { id: 'builtin-official-mcc15', name: 'MCC 15 周年披风', url: "/capes/official-mcc15.png", builtin: true, editable: false },
  { id: 'builtin-official-minecon2015', name: 'MINECON 2015 披风', url: "/capes/official-minecon2015.png", builtin: true, editable: false },
  { id: 'builtin-official-minecon2012', name: 'MINECON 2012 披风', url: "/capes/official-minecon2012.png", builtin: true, editable: false },
]

function previewLoadCustomCapes(): OfflineCape[] {
  if (!canUseStorage()) {
    return []
  }
  try {
    const raw = window.localStorage.getItem(PREVIEW_CAPES_KEY)
    const parsed = raw ? JSON.parse(raw) : []
    return Array.isArray(parsed) ? (parsed as OfflineCape[]) : []
  } catch {
    return []
  }
}

function previewSaveCustomCapes(list: OfflineCape[]): void {
  if (canUseStorage()) {
    window.localStorage.setItem(PREVIEW_CAPES_KEY, JSON.stringify(list))
  }
}

function previewOfflineCapeState(current: AclConfig): OfflineCapeState {
  const capes = [...previewBuiltinCapes, ...previewLoadCustomCapes()]
  const selected = capes.some((cape) => cape.id === current.capeId) ? current.capeId : ''
  return { capes, selected }
}

function previewDefaultMicrosoftProfile(): MicrosoftProfile {
  return {
    linked: true,
    skin: {
      id: 'microsoft',
      name: 'Steve',
      model: 'wide',
      face: '/skins/steve-face.png',
      texture: '/skins/steve.png',
      source: 'microsoft',
      sourceLabel: '微软账号',
      editable: false,
    },
    capes: [
      { id: 'mock-cape-migrator', alias: 'Migrator 披风', url: '/capes/official-migrator.png', active: true },
      { id: 'mock-cape-cherry', alias: '樱花披风', url: '/capes/official-cherry.png', active: false },
      { id: 'mock-cape-vanilla', alias: '原版披风', url: '/capes/official-vanilla.png', active: false },
    ],
    activeCapeId: 'mock-cape-migrator',
  }
}

function previewLoadMicrosoftProfile(): MicrosoftProfile | null {
  if (!canUseStorage()) {
    return null
  }
  try {
    const raw = window.localStorage.getItem(PREVIEW_MS_PROFILE_KEY)
    if (!raw) {
      return null
    }
    const parsed = JSON.parse(raw) as MicrosoftProfile
    if (parsed && Array.isArray(parsed.capes) && typeof parsed.activeCapeId === 'string') {
      return parsed
    }
    return null
  } catch {
    return null
  }
}

function previewSaveMicrosoftProfile(profile: MicrosoftProfile | null): void {
  if (!canUseStorage()) {
    return
  }
  if (profile === null) {
    window.localStorage.removeItem(PREVIEW_MS_PROFILE_KEY)
  } else {
    window.localStorage.setItem(PREVIEW_MS_PROFILE_KEY, JSON.stringify(profile))
  }
}

function previewActiveMicrosoftProfile(account: Partial<MicrosoftAccount> | null): MicrosoftProfile {
  if (!account) {
    return { linked: false, skin: null, capes: [], activeCapeId: '' }
  }
  const stored = previewLoadMicrosoftProfile()
  if (stored) {
    return { ...stored, linked: true, skin: stored.skin ? { ...stored.skin, name: account.name ?? stored.skin.name } : null }
  }
  const created = previewDefaultMicrosoftProfile()
  if (account.name) {
    created.skin = created.skin ? { ...created.skin, name: account.name } : null
  }
  previewSaveMicrosoftProfile(created)
  return created
}

function previewValidBackground(value: unknown): boolean {
  return (
    value === '' ||
    (typeof value === 'string' &&
      value.length <= 2 * 1024 * 1024 &&
      /^data:image\/(png|jpeg|webp);base64,[A-Za-z0-9+/=]+$/.test(value))
  )
}

function previewLoadCustomSkins(): SkinInfo[] {
  if (!canUseStorage()) {
    return []
  }
  try {
    const raw = window.localStorage.getItem(PREVIEW_SKINS_KEY)
    const parsed = raw ? JSON.parse(raw) : []
    return Array.isArray(parsed) ? (parsed as SkinInfo[]) : []
  } catch {
    return []
  }
}

function previewSaveCustomSkins(list: SkinInfo[]): void {
  if (canUseStorage()) {
    window.localStorage.setItem(PREVIEW_SKINS_KEY, JSON.stringify(list))
  }
}

function previewLoadConfig(): AclConfig {
  if (!canUseStorage()) {
    return { ...defaultConfig }
  }
  try {
    const raw = window.localStorage.getItem(PREVIEW_CONFIG_KEY)
    if (!raw) {
      return { ...defaultConfig }
    }
    const parsed = JSON.parse(raw) as Partial<AclConfig>
    const customCapes = previewLoadCustomCapes()
    const builtinCapeIds = ['builtin-redstone', 'builtin-diamond', 'builtin-gold', 'builtin-emerald', 'builtin-amethyst', 'builtin-sakura']
    const validCape = typeof parsed.capeId === 'string' && (builtinCapeIds.includes(parsed.capeId) || customCapes.some((cape) => cape.id === parsed.capeId)) ? parsed.capeId : ''
    const validBedrockCape = typeof parsed.bedrockCapeId === 'string' && (builtinCapeIds.includes(parsed.bedrockCapeId) || customCapes.some((cape) => cape.id === parsed.bedrockCapeId)) ? parsed.bedrockCapeId : ''
    return {
      edition: parsed.edition === 'bedrock' ? 'bedrock' : 'java',
      startupEdition: parsed.startupEdition === 'java' || parsed.startupEdition === 'bedrock' ? parsed.startupEdition : 'last',
      lastEdition: parsed.lastEdition === 'bedrock' ? 'bedrock' : parsed.edition === 'bedrock' ? 'bedrock' : 'java',
      skinId: [...fallbackSkins, ...previewLoadCustomSkins()].some((skin) => skin.id === parsed.skinId) ? (parsed.skinId as string) : 'steve',
      bedrockSkinId: typeof parsed.bedrockSkinId === 'string' && [...fallbackSkins, ...previewLoadCustomSkins()].some((skin) => skin.id === parsed.bedrockSkinId) ? parsed.bedrockSkinId : '',
      capeId: validCape,
      bedrockCapeId: validBedrockCape,
      selectedJavaVersion: typeof parsed.selectedJavaVersion === 'string' ? parsed.selectedJavaVersion : '',
      selectedBedrockVersion: typeof parsed.selectedBedrockVersion === 'string' ? parsed.selectedBedrockVersion : '',
      offlineUsername:
        typeof parsed.offlineUsername === 'string' && /^[A-Za-z0-9_\u3400-\u4dbf\u4e00-\u9fff]{3,16}$/.test(parsed.offlineUsername)
          ? parsed.offlineUsername
          : 'Player',
      memoryMb: typeof parsed.memoryMb === 'number' ? parsed.memoryMb : 2048,
      memoryAuto: typeof parsed.memoryAuto === 'boolean' ? parsed.memoryAuto : true,
      javaPath: typeof parsed.javaPath === 'string' ? parsed.javaPath : '',
      javaDir: typeof parsed.javaDir === 'string' ? parsed.javaDir : '',
      bedrockDir: typeof parsed.bedrockDir === 'string' ? parsed.bedrockDir : '',
      bedrockDataDir: typeof parsed.bedrockDataDir === 'string' ? parsed.bedrockDataDir : '',
      runtimeDir: typeof parsed.runtimeDir === 'string' ? parsed.runtimeDir : '',
      jvmArgs: typeof parsed.jvmArgs === 'string' && parsed.jvmArgs.length <= 512 ? parsed.jvmArgs : '',
      gameArgs: typeof parsed.gameArgs === 'string' && parsed.gameArgs.length <= 512 ? parsed.gameArgs : '',
      autoDownloadJava: typeof parsed.autoDownloadJava === 'boolean' ? parsed.autoDownloadJava : true,
      disableJavaLaunchWrapper: typeof parsed.disableJavaLaunchWrapper === 'boolean' ? parsed.disableJavaLaunchWrapper : false,
      disableLwjglUnsafeAgent: typeof parsed.disableLwjglUnsafeAgent === 'boolean' ? parsed.disableLwjglUnsafeAgent : false,
      useHighPerformanceGpu: typeof parsed.useHighPerformanceGpu === 'boolean' ? parsed.useHighPerformanceGpu : true,
      gameLanguage:
        parsed.gameLanguage === 'zh_tw' || parsed.gameLanguage === 'en_us' ? parsed.gameLanguage : 'zh_cn',
      versionIsolation: typeof parsed.versionIsolation === 'boolean' ? parsed.versionIsolation : true,
      versionIsolationMode:
        parsed.versionIsolationMode === 'off' ||
        parsed.versionIsolationMode === 'moddable' ||
        parsed.versionIsolationMode === 'non_release' ||
        parsed.versionIsolationMode === 'moddable_non_release' ||
        parsed.versionIsolationMode === 'all'
          ? parsed.versionIsolationMode
          : parsed.versionIsolation === false
            ? 'off'
            : 'all',
      processPriority:
        parsed.processPriority === 'low' ||
        parsed.processPriority === 'below_normal' ||
        parsed.processPriority === 'above_normal' ||
        parsed.processPriority === 'high'
          ? parsed.processPriority
          : 'normal',
      downloadSpeedLimitKbps:
        typeof parsed.downloadSpeedLimitKbps === 'number' &&
        parsed.downloadSpeedLimitKbps >= 0 &&
        parsed.downloadSpeedLimitKbps <= 102400
          ? Math.round(parsed.downloadSpeedLimitKbps)
          : 0,
      showSnapshots: Boolean(parsed.showSnapshots),
      minimizeOnLaunch: Boolean(parsed.minimizeOnLaunch),
      minimizeOnClose: typeof parsed.minimizeOnClose === 'boolean' ? parsed.minimizeOnClose : true,
      windowMode:
        parsed.windowMode === 'custom' || parsed.windowMode === 'fullscreen' ? parsed.windowMode : 'default',
      windowWidth:
        typeof parsed.windowWidth === 'number' && parsed.windowWidth >= 320 && parsed.windowWidth <= 7680
          ? Math.round(parsed.windowWidth)
          : 854,
      windowHeight:
        typeof parsed.windowHeight === 'number' && parsed.windowHeight >= 240 && parsed.windowHeight <= 4320
          ? Math.round(parsed.windowHeight)
          : 480,
      bedrockWindowMode:
        parsed.bedrockWindowMode === 'custom' || parsed.bedrockWindowMode === 'fullscreen' ? parsed.bedrockWindowMode : 'default',
      bedrockWindowWidth:
        typeof parsed.bedrockWindowWidth === 'number' && parsed.bedrockWindowWidth >= 320 && parsed.bedrockWindowWidth <= 7680
          ? Math.round(parsed.bedrockWindowWidth)
          : 1280,
      bedrockWindowHeight:
        typeof parsed.bedrockWindowHeight === 'number' && parsed.bedrockWindowHeight >= 240 && parsed.bedrockWindowHeight <= 4320
          ? Math.round(parsed.bedrockWindowHeight)
          : 720,
      verifyBeforeLaunch: typeof parsed.verifyBeforeLaunch === 'boolean' ? parsed.verifyBeforeLaunch : false,
      showAprilFools: typeof parsed.showAprilFools === 'boolean' ? parsed.showAprilFools : true,
      showLegacyVersions: typeof parsed.showLegacyVersions === 'boolean' ? parsed.showLegacyVersions : true,
      autoSelectAfterInstall: typeof parsed.autoSelectAfterInstall === 'boolean' ? parsed.autoSelectAfterInstall : true,
      downloadConcurrency:
        typeof parsed.downloadConcurrency === 'number' && parsed.downloadConcurrency >= 1 && parsed.downloadConcurrency <= 128
          ? Math.round(parsed.downloadConcurrency)
          : 12,
      downloadSource:
        KNOWN_DOWNLOAD_SOURCES.includes(parsed.downloadSource as string) ? parsed.downloadSource as DownloadSourceId : 'auto',
      animationsEnabled: typeof parsed.animationsEnabled === 'boolean' ? parsed.animationsEnabled : true,
      transparencyEnabled: typeof parsed.transparencyEnabled === 'boolean' ? parsed.transparencyEnabled : true,
      updateChannel: parsed.updateChannel === 'beta' ? 'beta' : 'stable',
      autoCheckUpdates: typeof parsed.autoCheckUpdates === 'boolean' ? parsed.autoCheckUpdates : true,
      backupRetention:
        typeof parsed.backupRetention === 'number' && parsed.backupRetention >= 0 && parsed.backupRetention <= 20
          ? Math.round(parsed.backupRetention)
          : 5,
      offlineLaunchCount:
        typeof parsed.offlineLaunchCount === 'number' &&
        Number.isInteger(parsed.offlineLaunchCount) &&
        parsed.offlineLaunchCount >= 0 &&
        parsed.offlineLaunchCount <= 1000000
          ? parsed.offlineLaunchCount
          : 0,
      offlineLaunchPromptMuted:
        typeof parsed.offlineLaunchPromptMuted === 'boolean' ? parsed.offlineLaunchPromptMuted : false,
      oauthClientId:
        typeof parsed.oauthClientId === 'string' &&
        parsed.oauthClientId.length > 0 &&
        parsed.oauthClientId !== RETIRED_LEGACY_OAUTH_CLIENT_ID
          ? parsed.oauthClientId
          : DEFAULT_OAUTH_CLIENT_ID,
      theme: isThemeId(parsed.theme) ? parsed.theme : 'white',
      backgroundImage: previewValidBackground(parsed.backgroundImage) ? (parsed.backgroundImage as string) : '',
      iconTheme: isIconThemeId(parsed.iconTheme) ? parsed.iconTheme : 'fluent',
    }
  } catch {
    return { ...defaultConfig }
  }
}

function previewSaveConfig(next: AclConfig): void {
  config.value = { ...next }
  if (canUseStorage()) {
    window.localStorage.setItem(PREVIEW_CONFIG_KEY, JSON.stringify(next))
  }
}

function previewLoadVersions(): { java: VersionEntry[]; bedrock: VersionEntry[] } {
  if (!canUseStorage()) {
    return { java: [], bedrock: [] }
  }
  try {
    const raw = window.localStorage.getItem(PREVIEW_VERSIONS_KEY)
    if (!raw) {
      return { java: [], bedrock: [] }
    }
    const parsed = JSON.parse(raw) as Partial<{ java: VersionEntry[]; bedrock: VersionEntry[] }>
    return {
      java: Array.isArray(parsed.java) ? parsed.java : [],
      bedrock: Array.isArray(parsed.bedrock) ? parsed.bedrock : [],
    }
  } catch {
    return { java: [], bedrock: [] }
  }
}

function previewSaveVersions(next: { java: VersionEntry[]; bedrock: VersionEntry[] }): void {
  versions.value = next
  if (canUseStorage()) {
    window.localStorage.setItem(PREVIEW_VERSIONS_KEY, JSON.stringify(next))
  }
}

function previewLoadCatalog(): JavaCatalog {
  if (canUseStorage()) {
    try {
      const raw = window.localStorage.getItem(PREVIEW_CATALOG_KEY)
      if (raw) {
        const parsed = JSON.parse(raw) as JavaCatalog
        if (parsed && parsed.latest && Array.isArray(parsed.versions)) {
          return parsed
        }
      }
    } catch {
      catalogError.value = '版本目录数据格式无效'
    }
  }
  return {
    latest: { release: previewJavaFallback[0]?.id ?? '', snapshot: previewJavaFallback.find((item) => item.iconKind === 'snapshot')?.id ?? '' },
    versions: previewJavaFallback.map((item) => ({ ...item })),
    source: 'official',
  }
}

function previewLoadBedrockCatalog(): BedrockCatalog {
  if (canUseStorage()) {
    try {
      const raw = window.localStorage.getItem(PREVIEW_BEDROCK_CATALOG_KEY)
      if (raw) {
        const parsed = JSON.parse(raw) as BedrockCatalog
        if (parsed && Array.isArray(parsed.versions)) {
          return previewNormalizeBedrockCatalog(parsed)
        }
      }
    } catch {
      bedrockCatalogError.value = '基岩目录数据格式无效'
    }
  }
  return previewNormalizeBedrockCatalog({
    latest: previewBedrockFallback[0]?.id ?? '',
    versions: previewBedrockFallback.map((item) => ({ ...item })),
    source: 'official',
  })
}

function previewLoaderCatalog(loader: JavaLoader, minecraft: string): LoaderVersion[] {
  const key = `${loader}:${minecraft}`
  let store: Record<string, LoaderVersion[]> = {}
  if (canUseStorage()) {
    try {
      store = JSON.parse(window.localStorage.getItem(PREVIEW_LOADER_KEY) ?? '{}') as Record<string, LoaderVersion[]>
    } catch {
      store = {}
    }
  }
  if (Array.isArray(store[key]) && store[key].length > 0) {
    return store[key]
  }
  const generated: LoaderVersion[] = loader === 'forge'
    ? [{ version: `${minecraft}-47.3.0`, stable: true }, { version: `${minecraft}-47.4.0`, stable: true }]
    : loader === 'neoforge'
      ? [{ version: `21.1.${Math.max(1, Number(minecraft.split('.')[1] ?? 1) * 10)}`, stable: true }]
      : [{ version: loader === 'fabric' ? '0.16.10' : '0.27.1', stable: true }, { version: loader === 'fabric' ? '0.17.0-beta.1' : '0.28.0-beta.1', stable: false }]
  store[key] = generated
  if (canUseStorage()) {
    window.localStorage.setItem(PREVIEW_LOADER_KEY, JSON.stringify(store))
  }
  return generated
}

type PreviewMicrosoftAccount = Partial<MicrosoftAccount> & { skinFace?: string }

function previewLoadAccount(): PreviewMicrosoftAccount | null {
  if (!canUseStorage()) {
    return null
  }
  try {
    const raw = window.localStorage.getItem(PREVIEW_ACCOUNTS_KEY)
    if (!raw) {
      return null
    }
    const parsed = JSON.parse(raw) as PreviewMicrosoftAccount
    if (parsed && typeof parsed.id === 'string' && typeof parsed.name === 'string') {
      return parsed
    }
    return null
  } catch {
    return null
  }
}

function previewLoadSavedAccounts(): PreviewMicrosoftAccount[] {
  if (!canUseStorage()) {
    return []
  }
  try {
    const raw = window.localStorage.getItem(PREVIEW_SAVED_ACCOUNTS_KEY)
    const parsed = raw ? (JSON.parse(raw) as PreviewMicrosoftAccount[]) : []
    if (!Array.isArray(parsed)) {
      return []
    }
    return parsed.filter((item) => item && typeof item.id === 'string' && typeof item.name === 'string')
  } catch {
    return []
  }
}

function previewWriteSavedAccounts(accounts: PreviewMicrosoftAccount[]): void {
  if (!canUseStorage()) {
    return
  }
  window.localStorage.setItem(PREVIEW_SAVED_ACCOUNTS_KEY, JSON.stringify(accounts.slice(0, 10)))
}

function previewSaveAccount(account: PreviewMicrosoftAccount | null): void {
  if (!canUseStorage()) {
    return
  }
  if (account === null) {
    window.localStorage.removeItem(PREVIEW_ACCOUNTS_KEY)
    return
  }
  const saved = previewLoadSavedAccounts()
  const index = saved.findIndex((item) => item.id === account.id)
  if (index >= 0) {
    saved[index] = { ...saved[index], ...account }
  } else {
    saved.unshift(account)
  }
  previewWriteSavedAccounts(saved)
  window.localStorage.setItem(PREVIEW_ACCOUNTS_KEY, JSON.stringify(account))
}

function previewAccountsStatus(current: AclConfig): AccountsStatus {
  const account = previewLoadAccount()
  const linked = account !== null
  const saved = previewLoadSavedAccounts()
  const oauthConfigured = current.oauthClientId.length > 0
  let reason = '在浏览器中登录微软账号'
  if (linked) {
    reason = '微软账号'
  } else if (!oauthConfigured) {
    reason = '微软登录不可用'
  }
  const profiles = saved.map((item) => ({
    id: item.id ?? '',
    name: item.name ?? '',
    active: linked && account?.id === item.id,
    bedrockOwned: item.bedrockOwned,
    skinFace: item.skinFace ?? '',
  }))
  return {
    microsoft: {
      linked,
      loginAvailable: oauthConfigured,
      oauthConfigured,
      reason,
      account: linked ? account : {},
      profile: previewActiveMicrosoftProfile(account),
      profiles,
    },
    official: linked ? [{ id: account.id, name: account.name, type: 'microsoft' }] : [],
    offline: [],
  }
}

function previewVersionExists(list: { java: VersionEntry[]; bedrock: VersionEntry[] }, edition: Edition, id: string): boolean {
  return list[edition].some((item) => item.id === id)
}


interface PreviewLobbyStore {
  rooms: LobbyRoom[]
  servers: LobbyServer[]
}

const PREVIEW_LOBBY_KEY = 'acl.preview.lobby.v1'

function previewLobbyDefaultServers(): LobbyServer[] {
  const seeded = 1766332800
  return [
    {
      id: 'server-hypixel', name: 'Hypixel', description: '起床战争 空岛战争',
      address: 'mc.hypixel.net', port: 25565, versionId: '1.8 至 26.x', edition: 'java', maxPlayers: 100000, category: 'vanilla',
      host: 'Hypixel', hostAclId: '', official: true, createdAt: seeded, updatedAt: seeded,
    },
    {
      id: 'server-wynncraft', name: 'Wynncraft', description: 'MMORPG',
      address: 'play.wynncraft.com', port: 25565, versionId: '1.20+', edition: 'java', maxPlayers: 60000, category: 'resourcepack',
      host: 'Wynncraft', hostAclId: '', official: true, createdAt: seeded - 60, updatedAt: seeded - 60,
    },
    {
      id: 'server-2b2t', name: '2B2T', description: '无政府生存',
      address: 'connect.2b2t.org', port: 25565, versionId: '最新版', edition: 'java', maxPlayers: 2000, category: 'vanilla',
      host: '2B2T', hostAclId: '', official: true, createdAt: seeded - 120, updatedAt: seeded - 120,
    },
  ]
}

function previewLobbyNormalize(store: PreviewLobbyStore): PreviewLobbyStore {
  store.rooms = store.rooms.map((room) => ({ ...room, edition: room.edition === 'bedrock' ? 'bedrock' : 'java' }))
  store.servers = store.servers.map((server) => ({
    ...server,
    edition: server.edition === 'bedrock' ? 'bedrock' : 'java',
    versionId: server.id === 'server-hypixel' && (server.versionId === '1.8–1.21' || server.versionId === '1.8 / 26.x') ? '1.8 至 26.x' : server.versionId,
  }))
  return store
}

function previewLobbyLoad(): PreviewLobbyStore {
  if (canUseStorage()) {
    try {
      const raw = window.localStorage.getItem(PREVIEW_LOBBY_KEY)
      if (raw) {
        const parsed = JSON.parse(raw) as Partial<PreviewLobbyStore>
        return previewLobbyNormalize({
          rooms: Array.isArray(parsed.rooms) ? parsed.rooms : [],
          servers: Array.isArray(parsed.servers) && parsed.servers.length > 0 ? parsed.servers : previewLobbyDefaultServers(),
        })
      }
    } catch {
      void 0
    }
  }
  return { rooms: [], servers: previewLobbyDefaultServers() }
}

function previewLobbySave(store: PreviewLobbyStore): void {
  if (canUseStorage()) {
    window.localStorage.setItem(PREVIEW_LOBBY_KEY, JSON.stringify(store))
  }
}

const previewBannedTerms = [
  '色情', '裸聊', '裸照', '约炮', '招嫖', '卖淫', '嫖娼', '黄片', '看黄', '成人视频', '成人电影', '黄色网站',
  '赌博', '赌场', '博彩', '下注', '赌球', '六合彩', '时时彩', '百家乐', '老虎机',
  '吸毒', '贩毒', '冰毒', '海洛因', '大麻', '摇头丸', '可卡因', '毒品', '制毒',
]
const previewBannedWords = new Set([
  'porn', 'porno', 'nsfw', 'sex', 'sexy', 'nude', 'nudes', 'escort', 'onlyfans', 'adult',
  'casino', 'gambling', 'gamble', 'betting', 'sportsbook',
  'drug', 'drugs', 'cocaine', 'heroin', 'meth', 'weed', 'marijuana', 'cannabis',
])

function previewLobbyRejected(text: string): boolean {
  const lower = text.toLowerCase()
  if (previewBannedTerms.some((term) => lower.includes(term))) {
    return true
  }
  const tokens = lower.split(/[^a-z0-9]+/).filter(Boolean)
  return tokens.some((token) => previewBannedWords.has(token))
}

async function previewLobbyCommand(command: string, request: Record<string, unknown>, context: Parameters<typeof previewFriendCommand>[2]): Promise<unknown> {
  const store = previewLobbyLoad()
  const overview = await previewFriendCommand<FriendsOverview>('friend_overview', {}, context)
  const account = overview.account
  const requireLogin = () => {
    if (!account) {
      throw new CoreCallError('FRIEND_NOT_LOGGED_IN', '请先登录 ACL 账户')
    }
    return account
  }
  const now = Math.floor(Date.now() / 1000)
  if (command === 'lobby_overview' || command === 'lobby_refresh') {
    return {
      rooms: store.rooms,
      servers: store.servers,
      loggedIn: Boolean(account),
      account: account ? { aclId: account.aclId, username: account.username } : null,
    } satisfies LobbyOverview
  }
  if (command === 'lobby_room_publish') {
    const me = requireLogin()
    const name = String(request.name ?? '').trim()
    const description = String(request.description ?? '').trim()
    const roomCode = String(request.roomCode ?? '').trim()
    if (!name || !roomCode) {
      throw new CoreCallError('INVALID_ARGUMENT', '房间信息无效')
    }
    if (previewLobbyRejected(name) || previewLobbyRejected(description)) {
      throw new CoreCallError('CONTENT_REJECTED', '房间名称或描述包含违规内容')
    }
    const maxPlayers = Number(request.maxPlayers ?? 8)
    if (!Number.isInteger(maxPlayers) || maxPlayers < 2 || maxPlayers > 8) {
      throw new CoreCallError('INVALID_ARGUMENT', '房间人数需为 2 到 8 人')
    }
    const edition: Edition = request.edition === 'bedrock' ? 'bedrock' : 'java'
    const loader = edition === 'bedrock' ? 'vanilla' : String(request.loader ?? 'vanilla')
    let category = String(request.category ?? 'vanilla') as LobbyCategory
    if (!['vanilla', 'modded', 'resourcepack'].includes(category)) category = 'vanilla'
    if (category === 'vanilla' && ['fabric', 'forge', 'neoforge', 'quilt'].includes(loader)) category = 'modded'
    if (category === 'vanilla' && Boolean(request.hasResourcePack)) category = 'resourcepack'
    const existing = store.rooms.find((room) => room.hostAclId === me.aclId && typeof request.id === 'string' && room.id === request.id)
    const room: LobbyRoom = {
      id: existing?.id ?? `room-${Date.now()}`,
      name,
      description,
      roomCode,
      versionId: String(request.versionId ?? ''),
      mcVersion: String(request.mcVersion ?? request.versionId ?? ''),
      edition,
      loader,
      modCount: Math.max(0, Math.min(1000, Number(request.modCount ?? 0))),
      hasResourcePack: Boolean(request.hasResourcePack),
      category,
      maxPlayers: Math.max(2, Math.min(8, Number.isFinite(maxPlayers) ? maxPlayers : 8)),
      players: 1,
      host: me.username,
      hostAclId: me.aclId,
      createdAt: existing?.createdAt ?? now,
      updatedAt: now,
    }
    store.rooms = [...store.rooms.filter((item) => item.id !== room.id && item.hostAclId !== me.aclId), room]
    previewLobbySave(store)
    return { room, rooms: store.rooms, shared: true }
  }
  if (command === 'lobby_room_remove') {
    const me = requireLogin()
    const id = String(request.id ?? '')
    const before = store.rooms.length
    store.rooms = store.rooms.filter((room) => !(room.id === id && room.hostAclId === me.aclId))
    if (store.rooms.length === before) {
      throw new CoreCallError('ROOM_NOT_FOUND', '房间不存在或已被删除')
    }
    previewLobbySave(store)
    return { id, removed: true, rooms: store.rooms }
  }
  if (command === 'lobby_server_publish') {
    const me = requireLogin()
    const name = String(request.name ?? '').trim()
    const description = String(request.description ?? '').trim()
    const address = String(request.address ?? '').trim()
    if (!name || !address || !/^[A-Za-z0-9._:-]+$/.test(address)) {
      throw new CoreCallError('INVALID_ARGUMENT', '服务器信息无效')
    }
    if (previewLobbyRejected(name) || previewLobbyRejected(description)) {
      throw new CoreCallError('CONTENT_REJECTED', '服务器名称或描述包含违规内容')
    }
    const port = Number(request.port ?? 25565)
    if (!Number.isInteger(port) || port < 1 || port > 65535) {
      throw new CoreCallError('INVALID_ARGUMENT', 'port must be between 1 and 65535')
    }
    const existing = store.servers.find((server) => server.hostAclId === me.aclId && typeof request.id === 'string' && server.id === request.id)
    const category = ['vanilla', 'modded', 'resourcepack'].includes(String(request.category ?? '')) ? String(request.category) as LobbyCategory : 'vanilla'
    const edition: Edition = request.edition === 'bedrock' ? 'bedrock' : 'java'
    const server: LobbyServer = {
      id: existing?.id ?? `server-${Date.now()}`,
      name,
      description,
      address,
      port,
      versionId: String(request.versionId ?? ''),
      edition,
      maxPlayers: Math.max(1, Math.min(100000, Number(request.maxPlayers ?? 20) || 20)),
      category,
      host: me.username,
      hostAclId: me.aclId,
      official: false,
      createdAt: existing?.createdAt ?? now,
      updatedAt: now,
    }
    store.servers = [...store.servers.filter((item) => item.id !== server.id && !(item.hostAclId === me.aclId && !item.official && item.id === server.id)), server]
    previewLobbySave(store)
    return { server, servers: store.servers }
  }
  if (command === 'lobby_server_remove') {
    const me = requireLogin()
    const id = String(request.id ?? '')
    const before = store.servers.length
    store.servers = store.servers.filter((server) => !(server.id === id && server.hostAclId === me.aclId))
    if (store.servers.length === before) {
      throw new CoreCallError('ROOM_NOT_FOUND', '服务器不存在或已被删除')
    }
    previewLobbySave(store)
    return { id, removed: true, servers: store.servers }
  }
  throw new CoreCallError('UNKNOWN_METHOD', `Unknown method: ${command}`)
}

interface PreviewMultiplayerStore {
  rooms: MultiplayerRoom[]
  friends: MultiplayerFriend[]
}

interface PreviewServerRecord {
  jarInstalled: boolean
  eulaAccepted: boolean
  properties: ServerProperties
  running: boolean
  pid: number | null
  startedAt: number | null
  logTail: string
  backups: ServerBackup[]
}

function previewLoadMultiplayer(): PreviewMultiplayerStore {
  if (!canUseStorage()) {
    return { rooms: [], friends: [] }
  }
  try {
    const raw = window.localStorage.getItem(PREVIEW_MULTIPLAYER_KEY)
    if (!raw) {
      return { rooms: [], friends: [] }
    }
    const parsed = JSON.parse(raw) as Partial<PreviewMultiplayerStore>
    return {
      rooms: Array.isArray(parsed.rooms) ? parsed.rooms : [],
      friends: Array.isArray(parsed.friends) ? parsed.friends : [],
    }
  } catch {
    return { rooms: [], friends: [] }
  }
}

function previewSaveMultiplayer(store: PreviewMultiplayerStore): void {
  if (canUseStorage()) {
    window.localStorage.setItem(PREVIEW_MULTIPLAYER_KEY, JSON.stringify(store))
  }
}

function previewMultiplayerOverview(): MultiplayerOverview {
  const store = previewLoadMultiplayer()
  return {
    rooms: store.rooms,
    friends: store.friends,
    capabilities: {
      lanDiscovery: { available: true, label: '局域网发现', detail: '' },
      stun: { available: true, label: 'STUN', detail: '' },
      ceramic: { available: true, label: '陶瓦联机', detail: '' },
      turnRelay: { available: false, label: 'TURN 中继', detail: '' },
      protocolBridge: { available: false, label: 'Java 与基岩协议桥', detail: '' },
    },
    localAddress: '192.168.1.24',
    lanPort: 4445,
  }
}

function previewRoomSave(request: MultiplayerRoomInput): { room: MultiplayerRoom; rooms: MultiplayerRoom[] } {
  const store = previewLoadMultiplayer()
  const name = String(request.name ?? '').trim()
  if (!name || name.length > 64) {
    throw new CoreCallError('INVALID_ARGUMENT', '房间名称需为 1 到 64 个字符')
  }
  if (request.edition !== 'java' && request.edition !== 'bedrock') {
    throw new CoreCallError('INVALID_ARGUMENT', 'edition must be java or bedrock')
  }
  const port = request.port === undefined ? 25565 : Number(request.port)
  if (!Number.isInteger(port) || port < 1 || port > 65535) {
    throw new CoreCallError('INVALID_ARGUMENT', '端口需在 1 到 65535 之间')
  }
  const address = String(request.address ?? '192.168.1.24').trim()
  if (!/^[A-Za-z0-9.:_-]{1,255}$/.test(address)) {
    throw new CoreCallError('INVALID_ARGUMENT', '房间地址格式无效')
  }
  const visibility: RoomVisibility = request.visibility ?? (store.rooms.find((room) => room.id === request.id)?.visibility as RoomVisibility) ?? 'invite'
  if (!['public', 'friends', 'invite'].includes(visibility)) {
    throw new CoreCallError('INVALID_ARGUMENT', '房间可见范围无效')
  }
  const now = Date.now()
  const existing = request.id ? store.rooms.find((room) => room.id === request.id) : undefined
  if (request.id && !existing) {
    throw new CoreCallError('ROOM_NOT_FOUND', '找不到要更新的房间')
  }
  const room: MultiplayerRoom = {
    id: existing?.id ?? `room-preview-${now}-${previewIdCounter++}`,
    name,
    edition: request.edition,
    source: 'local',
    host: request.host ?? existing?.host ?? '本地玩家',
    address,
    port,
    visibility,
    note: request.note ?? existing?.note ?? '',
    createdAt: existing?.createdAt ?? now,
    updatedAt: now,
  }
  store.rooms = existing ? store.rooms.map((item) => (item.id === room.id ? room : item)) : [room, ...store.rooms].slice(0, 30)
  previewSaveMultiplayer(store)
  return { room, rooms: store.rooms }
}

function previewRoomRemove(id: string): { id: string; removed: boolean; rooms: MultiplayerRoom[] } {
  const store = previewLoadMultiplayer()
  if (!store.rooms.some((room) => room.id === id)) {
    throw new CoreCallError('ROOM_NOT_FOUND', '找不到要移除的房间')
  }
  store.rooms = store.rooms.filter((room) => room.id !== id)
  previewSaveMultiplayer(store)
  return { id, removed: true, rooms: store.rooms }
}

function previewFriendSave(name: string, note: string): { friend: MultiplayerFriend; friends: MultiplayerFriend[] } {
  const cleanName = name.trim()
  const cleanNote = note.trim()
  if (!cleanName || cleanName.length > 48) {
    throw new CoreCallError('INVALID_ARGUMENT', '好友名称需为 1 到 48 个字符')
  }
  if (cleanNote.length > 120) {
    throw new CoreCallError('INVALID_ARGUMENT', '备注不能超过 120 个字符')
  }
  const store = previewLoadMultiplayer()
  const existing = store.friends.find((friend) => friend.name.toLowerCase() === cleanName.toLowerCase())
  const friend: MultiplayerFriend = {
    id: existing?.id ?? `friend-preview-${Date.now()}-${previewIdCounter++}`,
    name: cleanName,
    note: cleanNote,
    addedAt: existing?.addedAt ?? Date.now(),
  }
  store.friends = existing ? store.friends.map((item) => (item.id === friend.id ? friend : item)) : [friend, ...store.friends].slice(0, 50)
  previewSaveMultiplayer(store)
  return { friend, friends: store.friends }
}

function previewFriendRemove(name: string): { name: string; removed: boolean; friends: MultiplayerFriend[] } {
  const store = previewLoadMultiplayer()
  const existing = store.friends.find((friend) => friend.name.toLowerCase() === name.toLowerCase())
  if (!existing) {
    throw new CoreCallError('FRIEND_NOT_FOUND', '好友名单中没有这个名字')
  }
  store.friends = store.friends.filter((friend) => friend.id !== existing.id)
  previewSaveMultiplayer(store)
  return { name, removed: true, friends: store.friends }
}

function previewServerKind(id: string): ServerKind {
  const lower = id.toLowerCase()
  if (lower.includes('neoforge')) {
    return 'neoforge'
  }
  if (lower.includes('fabric')) {
    return 'fabric'
  }
  if (lower.includes('quilt')) {
    return 'quilt'
  }
  if (lower.includes('forge')) {
    return 'forge'
  }
  return 'vanilla'
}

function previewDefaultServerProperties(): ServerProperties {
  return {
    port: 25565,
    motd: 'A Minecraft Server',
    maxPlayers: 20,
    viewDistance: 10,
    simulationDistance: 10,
    difficulty: 'easy',
    gamemode: 'survival',
    onlineMode: true,
    pvp: true,
    allowNether: true,
    whiteList: false,
    levelName: 'world',
  }
}

function previewLoadServers(): Record<string, PreviewServerRecord> {
  if (!canUseStorage()) {
    return {}
  }
  try {
    const raw = window.localStorage.getItem(PREVIEW_SERVERS_KEY)
    if (!raw) {
      return {}
    }
    const parsed = JSON.parse(raw) as Record<string, PreviewServerRecord>
    return parsed && typeof parsed === 'object' ? parsed : {}
  } catch {
    return {}
  }
}

function previewSaveServers(servers: Record<string, PreviewServerRecord>): void {
  if (canUseStorage()) {
    window.localStorage.setItem(PREVIEW_SERVERS_KEY, JSON.stringify(servers))
  }
}

function previewServerRecord(servers: Record<string, PreviewServerRecord>, id: string): PreviewServerRecord {
  if (!servers[id]) {
    servers[id] = {
      jarInstalled: false,
      eulaAccepted: false,
      properties: previewDefaultServerProperties(),
      running: false,
      pid: null,
      startedAt: null,
      logTail: '',
      backups: [],
    }
  }
  return servers[id]
}

function previewBuildServerStatus(id: string, record: PreviewServerRecord): ServerStatus {
  const kind = previewServerKind(id)
  return {
    id,
    kind,
    supported: kind === 'vanilla',
    directory: `ACL/.minecraft-Java/servers/${id}`,
    jarInstalled: record.jarInstalled,
    jarPath: `ACL/.minecraft-Java/servers/${id}/server.jar`,
    jarBytes: record.jarInstalled ? 52428800 : 0,
    eulaAccepted: record.eulaAccepted,
    configPath: `ACL/.minecraft-Java/servers/${id}/server.properties`,
    eulaPath: `ACL/.minecraft-Java/servers/${id}/eula.txt`,
    running: record.running,
    pid: record.pid,
    startedAt: record.startedAt,
    port: record.properties.port,
    localAddress: '192.168.1.24',
    address: `192.168.1.24:${record.properties.port}`,
    properties: { ...record.properties },
    logPath: `ACL/.minecraft-Java/servers/${id}/logs/acl-console.log`,
    logTail: record.logTail,
    backups: record.backups,
    requiredJavaMajor: 21,
    backupRetention: 5,
  }
}

function previewRequireJavaVersion(id: string): void {
  const list = previewLoadVersions().java
  if (!list.some((item) => item.id === id)) {
    throw new CoreCallError('VERSION_NOT_FOUND', '服务端版本未安装 请先安装对应 Java 版本')
  }
}

function previewServerStatus(id: string): ServerStatus {
  previewRequireJavaVersion(id)
  const servers = previewLoadServers()
  return previewBuildServerStatus(id, previewServerRecord(servers, id))
}

function previewServerConfigure(request: ServerConfigureInput): ServerStatus {
  previewRequireJavaVersion(request.id)
  if (previewServerKind(request.id) !== 'vanilla') {
    throw new CoreCallError('SERVER_LOADER_UNSUPPORTED', 'Fabric、Forge、NeoForge 与 Quilt 服务端将在后续版本接入')
  }
  const servers = previewLoadServers()
  const record = previewServerRecord(servers, request.id)
  const next = { ...record.properties }
  if (request.port !== undefined) {
    if (!Number.isInteger(request.port) || request.port < 1024 || request.port > 65535) {
      throw new CoreCallError('INVALID_ARGUMENT', '端口需在 1024 到 65535 之间')
    }
    next.port = request.port
  }
  if (request.autoPort) {
    next.port = 25565
  }
  if (request.motd !== undefined) {
    if (request.motd.length > 128) {
      throw new CoreCallError('INVALID_ARGUMENT', 'MOTD 不能超过 128 个字符')
    }
    next.motd = request.motd
  }
  if (request.maxPlayers !== undefined) {
    if (!Number.isInteger(request.maxPlayers) || request.maxPlayers < 1 || request.maxPlayers > 200) {
      throw new CoreCallError('INVALID_ARGUMENT', '最大玩家数需在 1 到 200 之间')
    }
    next.maxPlayers = request.maxPlayers
  }
  for (const [key, min, max, label] of [
    ['viewDistance', 2, 32, '视距'],
    ['simulationDistance', 2, 32, '模拟距离'],
  ] as const) {
    const value = request[key]
    if (value !== undefined) {
      if (!Number.isInteger(value) || value < min || value > max) {
        throw new CoreCallError('INVALID_ARGUMENT', `${label}需在 ${min} 到 ${max} 之间`)
      }
      next[key] = value
    }
  }
  if (request.difficulty !== undefined) {
    if (!['peaceful', 'easy', 'normal', 'hard'].includes(request.difficulty)) {
      throw new CoreCallError('INVALID_ARGUMENT', '难度选项无效')
    }
    next.difficulty = request.difficulty
  }
  if (request.gamemode !== undefined) {
    if (!['survival', 'creative', 'adventure', 'spectator'].includes(request.gamemode)) {
      throw new CoreCallError('INVALID_ARGUMENT', '游戏模式无效')
    }
    next.gamemode = request.gamemode
  }
  for (const key of ['onlineMode', 'pvp', 'allowNether', 'whiteList'] as const) {
    const value = request[key]
    if (value !== undefined) {
      next[key] = Boolean(value)
    }
  }
  if (request.levelName !== undefined) {
    if (!/^[A-Za-z0-9_-]{1,32}$/.test(request.levelName)) {
      throw new CoreCallError('INVALID_ARGUMENT', '世界名称仅支持字母数字下划线和连字符 最多 32 个字符')
    }
    next.levelName = request.levelName
  }
  if (request.acceptEula) {
    record.eulaAccepted = true
  }
  record.properties = next
  servers[request.id] = record
  previewSaveServers(servers)
  return previewBuildServerStatus(request.id, record)
}

function previewPlatform(): BedrockPlatform {
  if (!canUseStorage()) {
    return 'windows'
  }
  const value = window.localStorage.getItem(PREVIEW_PLATFORM_KEY)
  return value === 'linux' || value === 'macos' ? value : 'windows'
}

function previewCompatInstalled(): Record<string, boolean> {
  if (!canUseStorage()) {
    return {}
  }
  try {
    const parsed = JSON.parse(window.localStorage.getItem(PREVIEW_COMPAT_KEY) ?? '{}') as Record<string, unknown>
    return { linux: parsed.linux === true, macos: parsed.macos === true }
  } catch {
    return { linux: false, macos: false }
  }
}

function previewSaveCompatInstalled(next: Record<string, boolean>): void {
  if (canUseStorage()) {
    window.localStorage.setItem(PREVIEW_COMPAT_KEY, JSON.stringify(next))
  }
}

function previewCompatVersions(): Record<string, string> {
  if (!canUseStorage()) {
    return {}
  }
  try {
    const parsed = JSON.parse(window.localStorage.getItem(PREVIEW_COMPAT_VERSION_KEY) ?? '{}') as Record<string, unknown>
    const versions: Record<string, string> = {}
    for (const platform of ['linux', 'macos']) {
      if (typeof parsed[platform] === 'string' && parsed[platform].length > 0) {
        versions[platform] = parsed[platform] as string
      }
    }
    return versions
  } catch {
    return {}
  }
}

function previewSaveCompatVersion(platform: string, version: string): void {
  if (!canUseStorage()) {
    return
  }
  window.localStorage.setItem(PREVIEW_COMPAT_VERSION_KEY, JSON.stringify({ ...previewCompatVersions(), [platform]: version }))
}

function previewCompatibility(): BedrockCompatibility {
  const platform = previewPlatform()
  if (platform === 'windows') {
    return {
      platform: 'windows',
      arch: 'x86_64',
      native: true,
      mode: 'native',
      compatibilityRequired: false,
      state: 'native',
      ready: true,
      installed: true,
      updateAvailable: false,
      installedVersion: '',
      compatible: true,
      runtime: {
        id: 'windows-native-gdk',
        name: 'Windows GDK',
        displayName: 'Windows 原生',
        modeLabel: '原生',
        version: '1.21',
        source: 'https://www.minecraft.net/store/minecraft-java-bedrock-edition',
        license: 'Microsoft 服务条款',
        licenseUrl: 'https://www.minecraft.net/terms',
        summary: '',
        notes: '',
        packageBytes: 0,
        installedBytes: 0,
        diskRequirementBytes: 0,
        archiveType: 'none',
        entryRelPath: 'Minecraft.Windows.exe',
      },
      packageBytes: 0,
      installedBytes: 0,
      diskRequirementBytes: 0,
      licenseUrl: 'https://www.minecraft.net/terms',
      requirements: [
        { id: 'arch', label: '架构', detail: 'x86_64', satisfied: true, required: true },
      ],
      blockedReasons: [],
      installPath: '',
      wrapperPath: '',
      entryPath: '',
      dataDir: '',
      notice: '',
      requiresMicrosoftAccount: false,
    }
  }
  const linux = platform === 'linux'
  const installed = previewCompatInstalled()[platform] === true
  const latestVersion = linux ? '3.0.2' : '1.2.0-beta.7'
  const storedVersion = previewCompatVersions()[platform]
  const installedVersion = installed ? storedVersion || latestVersion : ''
  const updateAvailable = installed && installedVersion !== latestVersion
  const runtime: BedrockRuntimeInfo = linux
    ? {
        id: 'bedrock-on-linux',
        name: 'BedrockOnLinux',
        displayName: 'BedrockOnLinux',
        modeLabel: 'WineGDK',
        version: '3.0.2',
        source: 'https://github.com/Wyze3306/BedrockOnLinux',
        license: 'MIT',
        licenseUrl: 'https://github.com/Wyze3306/BedrockOnLinux/blob/main/LICENSE',
        summary: '',
        notes: '',
        packageBytes: 176294392,
        installedBytes: 512000000,
        diskRequirementBytes: 8 * 1024 * 1024 * 1024,
        archiveType: 'file',
        entryRelPath: 'BedrockOnLinux-3.0.2-x86_64.AppImage',
      }
    : {
        id: 'levilauncher-macos',
        name: 'LeviLauncher',
        displayName: 'LeviLauncher',
        modeLabel: 'Wine',
        version: '1.2.0-beta.7',
        source: 'https://github.com/LiteLDev/LeviLauncher',
        license: 'GPL-3.0-only',
        licenseUrl: 'https://github.com/LiteLDev/LeviLauncher/blob/main/COPYING',
        summary: '',
        notes: '',
        packageBytes: 26976240,
        installedBytes: 160000000,
        diskRequirementBytes: 8 * 1024 * 1024 * 1024,
        archiveType: 'dmg',
        entryRelPath: 'LeviLauncher.app/Contents/MacOS/LeviLauncher',
      }
  const requirements: BedrockRequirement[] = linux
    ? [
        { id: 'arch', label: '架构', detail: 'x86_64', satisfied: true, required: true },
        { id: 'vulkan', label: 'Vulkan', detail: 'libvulkan.so.1', satisfied: true, required: true },
        { id: 'disk', label: '磁盘空间', detail: '20.0 GB', satisfied: true, required: true },
      ]
    : [
        { id: 'arch', label: '架构', detail: 'arm64', satisfied: true, required: true },
        { id: 'system', label: '系统', detail: 'macOS 15.2', satisfied: true, required: true },
        { id: 'rosetta', label: 'Rosetta 2', detail: '已安装', satisfied: true, required: true },
        { id: 'disk', label: '磁盘空间', detail: '20.0 GB', satisfied: true, required: true },
      ]
  return {
    platform,
    arch: linux ? 'x86_64' : 'arm64',
    native: false,
    mode: linux ? 'wine-gdk' : 'metal-wine',
    compatibilityRequired: true,
    state: updateAvailable ? 'update_available' : installed ? 'ready' : 'missing',
    ready: installed && !updateAvailable,
    installed,
    updateAvailable,
    installedVersion,
    compatible: true,
    runtime,
    packageBytes: runtime.packageBytes,
    installedBytes: runtime.installedBytes,
    diskRequirementBytes: runtime.diskRequirementBytes,
    licenseUrl: runtime.licenseUrl,
    requirements,
    blockedReasons: [],
    installPath: `${previewLoadConfig().runtimeDir || `${PREVIEW_ROOT}/ACL/runtimes`}/${linux ? `linux-x86_64/bedrock-on-linux-${latestVersion}` : `macos-arm64/levilauncher-${latestVersion}`}`,
    wrapperPath: `${previewLoadConfig().runtimeDir || `${PREVIEW_ROOT}/ACL/runtimes`}/${linux ? 'linux-x86_64/acl-bedrock-launch.sh' : 'macos-arm64/acl-bedrock-launch.command'}`,
    entryPath: '',
    dataDir: '',
    notice: '',
    requiresMicrosoftAccount: false,
  }
}

function previewInstallCompatibility(force: boolean): BedrockCompatibility {
  const status = previewCompatibility()
  if (status.native) {
    return { ...status, alreadyInstalled: true, verified: true, downloadedBytes: 0 }
  }
  if (status.ready && !force) {
    return { ...status, alreadyInstalled: true, verified: true, downloadedBytes: 0 }
  }
  const installed = { ...previewCompatInstalled(), [status.platform]: true }
  previewSaveCompatInstalled(installed)
  previewSaveCompatVersion(status.platform, status.runtime.version)
  const list = previewLoadVersions()
  if (!list.bedrock.some((item) => item.id === 'release')) {
    list.bedrock.unshift({
      id: 'release',
      edition: 'bedrock',
      type: 'compat',
      releaseTime: '',
      hasExecutable: true,
      runtimeManaged: true,
    })
    previewSaveVersions(list)
  }
  const current = previewLoadConfig()
  if (!current.selectedBedrockVersion) {
    previewSaveConfig({ ...current, selectedBedrockVersion: 'release' })
  }
  const next = previewCompatibility()
  const result: BedrockCompatibility = {
    ...next,
    alreadyInstalled: false,
    verified: true,
    downloadedBytes: next.packageBytes,
  }
  if (status.installedVersion) {
    result.previousVersion = status.installedVersion
  }
  return result
}

function previewUninstallCompatibility(): BedrockCompatibility {
  const status = previewCompatibility()
  if (status.native) {
    throw new CoreCallError('INVALID_ARGUMENT', '当前平台无需安装兼容层')
  }
  previewSaveCompatInstalled({ ...previewCompatInstalled(), [status.platform]: false })
  const list = previewLoadVersions()
  list.bedrock = list.bedrock.filter((item) => item.id !== 'release' || !item.runtimeManaged)
  previewSaveVersions(list)
  const current = previewLoadConfig()
  if (current.selectedBedrockVersion === 'release') {
    previewSaveConfig({ ...current, selectedBedrockVersion: '' })
  }
  const next = previewCompatibility()
  return {
    ...next,
    uninstalled: status.installed,
    uninstalledVersion: status.installedVersion,
    removedBytes: status.installedBytes,
  }
}

function previewAutoUpdateCompatibility(force: boolean): BedrockCompatibility {
  const before = previewCompatibility()
  if (before.native) {
    return { ...before, updated: false, checked: false, previousVersion: '', latestVersion: before.runtime.version }
  }
  if (!before.compatible) {
    return {
      ...before,
      updated: false,
      checked: false,
      previousVersion: before.installedVersion,
      latestVersion: before.runtime.version,
    }
  }
  if (before.updateAvailable) {
    const installed = previewInstallCompatibility(true)
    return {
      ...installed,
      updated: true,
      checked: true,
      previousVersion: before.installedVersion,
      latestVersion: before.runtime.version,
    }
  }
  return {
    ...before,
    updated: false,
    checked: force,
    previousVersion: before.installedVersion,
    latestVersion: before.runtime.version,
  }
}

function previewLoadWorldBackups(): WorldBackupWorld[] {
  if (canUseStorage()) {
    const raw = window.localStorage.getItem(PREVIEW_WORLD_BACKUPS_KEY)
    if (raw) {
      try {
        const parsed = JSON.parse(raw) as WorldBackupWorld[]
        if (Array.isArray(parsed)) {
          return parsed
        }
      } catch {
        return [{ name: '新的世界', backups: [] }]
      }
    }
  }
  return [{ name: '新的世界', backups: [] }]
}

function previewSaveWorldBackups(worlds: WorldBackupWorld[]): void {
  if (canUseStorage()) {
    window.localStorage.setItem(PREVIEW_WORLD_BACKUPS_KEY, JSON.stringify(worlds))
  }
}

function previewModsScan(): ModScanResult {
  const mods: ModScanEntry[] = [
    { file: 'sodium-fabric-0.6.0+mc1.21.jar', key: 'sodium', enabled: true, bytes: 1814528 },
    { file: 'optifine-1.21-HD.jar', key: 'optifine', enabled: true, bytes: 5242880 },
    { file: 'lithium-fabric-0.14.jar', key: 'lithium', enabled: true, bytes: 1310720 },
    { file: 'iris-fabric-1.8.0.jar.disabled', key: 'iris', enabled: false, bytes: 1048576 },
  ]
  const conflicts: ModConflict[] = [
    {
      type: 'renderer',
      severity: 'error',
      files: ['sodium-fabric-0.6.0+mc1.21.jar', 'optifine-1.21-HD.jar'],
      message: '渲染冲突 optifine-1.21-HD.jar 与 sodium-fabric-0.6.0+mc1.21.jar 不能同时启用',
    },
  ]
  return {
    directory: 'ACL/.minecraft-Java/mods',
    exists: true,
    mods,
    conflicts,
    healthy: conflicts.length === 0,
  }
}

function previewBuildDiagnosis(current: AclConfig, id?: string, exitCode = 0): JavaDiagnosis {
  const versionId = id || current.selectedJavaVersion || '1.21.4'
  const checks: JavaDiagnosisCheck[] = []
  const issues: JavaDiagnosisIssue[] = []
  const totalMb = PREVIEW_MEMORY_TOTAL_MB
  const recommendedMb = PREVIEW_MEMORY_RECOMMENDED_MB
  const effectiveMb = previewEffectiveMemory(current)
  const versionBroken = versionId.includes('broken')
  if (versionBroken) {
    issues.push({
      code: 'FILES_MISSING',
      severity: 'error',
      category: 'files',
      title: '游戏文件缺失',
      detail: '3 个文件缺失',
      suggestion: '重新下载缺失文件',
      fixable: true,
      action: 'repair_files',
      evidence: ['versions/1.21.4/1.21.4.jar', 'libraries/com/mojang/logging/1.1.1/logging-1.1.1.jar'],
    })
    checks.push({ id: 'version', label: '版本文件', status: 'error', detail: '缺失 3 个文件 损坏 0 个文件' })
  } else {
    checks.push({ id: 'version', label: '版本文件', status: 'ok', detail: '版本文件完整' })
  }
  if (current.javaPath.includes('missing')) {
    issues.push({
      code: 'JAVA_RUNTIME_MISSING',
      severity: 'error',
      category: 'java',
      title: '缺少 Java 21 运行环境',
      detail: '未检测到 Java 21',
      suggestion: '安装 Java 21',
      fixable: true,
      action: 'install_java',
      evidence: [current.javaPath],
    })
    checks.push({ id: 'java', label: 'Java 运行时', status: 'error', detail: '需要 Java 21 未检测到' })
  } else {
    checks.push({
      id: 'java',
      label: 'Java 运行时',
      status: 'ok',
      detail: `${current.javaPath ? '自定义路径' : '启动器 Java'} 21.0.8 需要 Java 21`,
    })
  }
  if (!current.memoryAuto && effectiveMb > (totalMb * 60) / 100) {
    issues.push({
      code: 'MEMORY_TOO_HIGH',
      severity: 'error',
      category: 'memory',
      title: '游戏内存分配过高',
      detail: `已分配 ${effectiveMb} MB 本机 ${totalMb} MB`,
      suggestion: `改为自动分配 推荐 ${recommendedMb} MB`,
      fixable: true,
      action: 'auto_memory',
      evidence: [],
    })
    checks.push({ id: 'memory', label: '游戏内存', status: 'error', detail: `手动分配 ${effectiveMb} MB 本机 ${totalMb} MB` })
  } else if (!current.memoryAuto && totalMb >= 4096 && effectiveMb < 1024) {
    issues.push({
      code: 'MEMORY_TOO_LOW',
      severity: 'warning',
      category: 'memory',
      title: '游戏内存分配偏低',
      detail: `已分配 ${effectiveMb} MB 本机 ${totalMb} MB`,
      suggestion: `改为自动分配 推荐 ${recommendedMb} MB`,
      fixable: true,
      action: 'auto_memory',
      evidence: [],
    })
    checks.push({ id: 'memory', label: '游戏内存', status: 'warning', detail: `手动分配 ${effectiveMb} MB 本机 ${totalMb} MB` })
  } else {
    checks.push({
      id: 'memory',
      label: '游戏内存',
      status: 'ok',
      detail: current.memoryAuto
        ? `自动分配 ${effectiveMb} MB 本机内存 ${totalMb} MB`
        : `手动分配 ${effectiveMb} MB 本机内存 ${totalMb} MB`,
    })
  }
  const hasMemoryOverride = /(?:^|\s)-Xm[sx](?:\s|$|[0-9])/.test(current.jvmArgs)
  if (hasMemoryOverride) {
    issues.push({
      code: 'JVM_MEMORY_OVERRIDE',
      severity: 'warning',
      category: 'config',
      title: 'JVM 参数覆盖内存设置',
      detail: '高级参数包含 -Xmx -Xms',
      suggestion: '移除内存参数',
      fixable: true,
      action: 'strip_memory_args',
      evidence: [current.jvmArgs],
    })
    checks.push({ id: 'config', label: 'JVM 参数', status: 'warning', detail: '包含会覆盖内存设置的高级参数' })
  } else {
    checks.push({
      id: 'config',
      label: 'JVM 参数',
      status: 'ok',
      detail: current.jvmArgs.trim() ? '已设置自定义高级参数' : '未设置额外高级参数',
    })
  }
  checks.push({ id: 'disk', label: '磁盘与权限', status: 'ok', detail: '游戏目录所在磁盘剩余 48 GB' })
  const mods = previewModsScan()
  if (mods.conflicts.length > 0) {
    issues.push({
      code: 'MOD_CONFLICT',
      severity: 'warning',
      category: 'mods',
      title: '模组冲突',
      detail: `${mods.conflicts.map((item) => item.message).join(' ')}`,
      suggestion: '在工具检测中停用其中一个模组',
      fixable: false,
      action: '',
      evidence: mods.conflicts.map((item) => item.message),
    })
    checks.push({ id: 'mods', label: '模组', status: 'warning', detail: `${mods.mods.length} 个模组 ${mods.conflicts.length} 项冲突` })
  } else {
    checks.push({ id: 'mods', label: '模组', status: 'ok', detail: '未发现冲突' })
  }
  checks.push({ id: 'logs', label: '最近日志', status: 'ok', detail: '未发现异常' })
  if (exitCode !== 0) {
    checks.push({ id: 'process', label: '进程状态', status: 'error', detail: `退出代码 ${exitCode}` })
    if (issues.length === 0) {
      const evidence = [`退出代码 ${exitCode}`]
      const isSignal = exitCode > 128 && exitCode <= 160
      const code = exitCode === 127 ? 'EXIT_COMMAND_NOT_FOUND' : exitCode === 126 ? 'EXIT_PERMISSION_DENIED' : isSignal ? 'EXIT_SIGNAL_CRASH' : 'EXIT_NONZERO'
      const title = exitCode === 127 || exitCode === 126 ? '游戏进程未能启动' : isSignal ? '游戏进程异常终止' : '游戏进程异常退出'
      const detail = exitCode === 127 ? 'Java 无法运行'
        : exitCode === 126 ? 'Java 或游戏目录没有执行权限'
        : isSignal ? '进程收到系统终止信号'
        : '日志没有明确原因'
      const suggestion = exitCode === 127 ? '检查 Java 路径或重新安装'
        : exitCode === 126 ? '检查执行权限'
        : isSignal ? '检查显卡驱动和模组兼容性'
        : '检查 Java 和模组版本'
      issues.push({ code, severity: 'error', category: 'runtime', title, detail, suggestion, fixable: false, action: '', evidence })
    }
  }
  const errorCount = issues.filter((item) => item.severity === 'error').length
  const warningCount = issues.filter((item) => item.severity === 'warning').length
  const fixableCount = issues.filter((item) => item.fixable).length
  const healthy = issues.length === 0
  const score = Math.max(0, 100 - errorCount * 25 - warningCount * 8)
  const summary = healthy
    ? '未发现问题'
    : `${issues.length} 个问题 ${fixableCount > 0 ? `${fixableCount} 个可修复` : '需手动处理'}`
  const reasoning = checks.map((item) => `${item.label}：${item.detail}`)
  if (mods.conflicts.length > 0) {
    reasoning.push('模组冲突：启用列表里存在功能重叠的模组，渲染层冲突会导致启动后崩溃')
  }
  if (exitCode !== 0) {
    reasoning.push(`结论：退出代码 ${exitCode}，结合文件、运行环境、内存、参数、模组与日志逐项排查`)
  } else {
    reasoning.push('结论：没有异常退出代码，优先检查模组兼容性与游戏日志')
  }
  return {
    id: versionId,
    versionId,
    healthy,
    status: healthy ? 'ok' : errorCount > 0 ? 'error' : 'warning',
    score,
    summary,
    issueCount: issues.length,
    errorCount,
    warningCount,
    fixableCount,
    requiredJavaMajor: 21,
    effectiveMemoryMb: effectiveMb,
    memoryAuto: current.memoryAuto,
    memoryTotalMb: totalMb,
    memoryRecommendedMb: recommendedMb,
    checks,
    issues,
    reasoning,
  }
}

function previewStripMemoryArgs(jvmArgs: string): string {
  const tokens = jvmArgs.split(/\s+/).filter(Boolean)
  const kept: string[] = []
  for (let index = 0; index < tokens.length; index += 1) {
    const token = tokens[index]
    if (token === '-Xmx' || token === '-Xms') {
      index += 1
      continue
    }
    if (token.startsWith('-Xmx') || token.startsWith('-Xms')) {
      continue
    }
    kept.push(token)
  }
  return kept.join(' ')
}

function previewRepairJava(current: AclConfig, id?: string, exitCode = 0): JavaRepairResult {
  const before = previewBuildDiagnosis(current, id, exitCode)
  const next = { ...current }
  const actions: string[] = []
  const actionSet = new Set(before.issues.map((item) => item.action))
  if (actionSet.has('repair_files')) {
    actions.push('已重新下载游戏文件')
  }
  if (actionSet.has('install_java')) {
    next.javaPath = ''
    actions.push('已安装 Java 21')
  }
  if (actionSet.has('auto_memory')) {
    next.memoryAuto = true
    actions.push('已启用自动内存分配')
  }
  if (actionSet.has('strip_memory_args')) {
    next.jvmArgs = previewStripMemoryArgs(current.jvmArgs)
    actions.push('已移除 JVM 内存参数')
  }
  if (actions.length > 0) {
    previewSaveConfig(next)
  }
  const after = previewBuildDiagnosis(next, id, exitCode)
  return {
    id: after.id,
    repaired: actions.length > 0,
    healthy: after.healthy,
    actions,
    failedActions: [],
    before,
    after,
    issues: after.issues,
    summary: after.summary,
  }
}

const PREVIEW_RESOURCES_KEY = 'acl.preview.resources.v1'

const previewResourceCatalog: Record<ResourceKind, ResourceItem[]> = {
  mod: [
    { id: 'P7dR8mSH', slug: 'fabric-api', title: 'Fabric API', description: 'Fabric 核心 API', icon: '', author: 'FabricMC', downloads: 15600000, follows: 41000, rating: 41000, categories: ['fabric', 'quilt', 'library'], versions: ['26.4.1', '26.4', '1.21.4'], projectType: 'mod', dateCreated: '2018-10-25T00:00:00Z', dateModified: '2026-12-22T00:00:00Z' },
    { id: 'AANobbMI', slug: 'sodium', title: 'Sodium', description: 'Sodium 渲染优化', icon: '', author: 'CaffeineMC', downloads: 12800000, follows: 25000, rating: 25000, categories: ['fabric', 'quilt', 'optimization'], versions: ['26.4.1', '26.4', '1.21.4'], projectType: 'mod', dateCreated: '2020-04-01T00:00:00Z', dateModified: '2026-12-20T00:00:00Z' },
    { id: 'gvQqBUqZ', slug: 'lithium', title: 'Lithium', description: 'Lithium 性能优化', icon: '', author: 'CaffeineMC', downloads: 8200000, follows: 32000, rating: 32000, categories: ['fabric', 'quilt', 'neoforge', 'optimization'], versions: ['26.4.1', '26.4', '1.21.4'], projectType: 'mod', dateCreated: '2020-08-15T00:00:00Z', dateModified: '2026-12-18T00:00:00Z' },
    { id: 'YL57xq9U', slug: 'iris', title: 'Iris Shaders', description: 'Iris 光影加载器', icon: '', author: 'IrisShaders', downloads: 6500000, follows: 14000, rating: 14000, categories: ['fabric', 'quilt', 'neoforge'], versions: ['26.4.1', '26.4'], projectType: 'mod', dateCreated: '2021-03-10T00:00:00Z', dateModified: '2026-12-22T00:00:00Z' },
  ],
  shader: [
    { id: 'HVnmMxH1', slug: 'complementary', title: 'Complementary Shaders', description: 'Complementary 光影包', icon: '', author: 'EminGT', downloads: 9200000, follows: 30000, rating: 30000, categories: ['iris', 'optifine'], versions: ['26.4.1', '26.4', '1.21.4'], projectType: 'shader', dateCreated: '2020-02-10T00:00:00Z', dateModified: '2026-12-21T00:00:00Z' },
    { id: 'Q1vvjJYV', slug: 'bsl', title: 'BSL Shaders', description: 'BSL 光影包', icon: '', author: 'CaptTatsu', downloads: 7400000, follows: 20000, rating: 20000, categories: ['iris', 'optifine'], versions: ['26.4.1', '1.21.4'], projectType: 'shader', dateCreated: '2021-05-20T00:00:00Z', dateModified: '2026-12-17T00:00:00Z' },
  ],
  resourcepack: [
    { id: '50dBAZmf', slug: 'faithful', title: 'Faithful 32x', description: 'Faithful 32x 材质包', icon: '', author: 'Faithful Team', downloads: 8800000, follows: 28000, rating: 28000, categories: ['32x', 'vanilla-like'], versions: ['26.4.1', '26.4', '1.21.4'], projectType: 'resourcepack', dateCreated: '2019-09-01T00:00:00Z', dateModified: '2026-12-19T00:00:00Z' },
    { id: '4YRTnil9', slug: 'fresh-animations', title: 'Fresh Animations', description: 'Fresh Animations 材质包', icon: '', author: 'FreshLX', downloads: 6100000, follows: 19000, rating: 19000, categories: ['16x', 'entities'], versions: ['26.4.1', '1.21.4'], projectType: 'resourcepack', dateCreated: '2021-11-05T00:00:00Z', dateModified: '2026-12-23T00:00:00Z' },
  ],
  modpack: [
    { id: '1KVo5zza', slug: 'fabulously-optimized', title: 'Fabulously Optimized', description: 'Fabulously Optimized 整合包', icon: '', author: 'Robotkoer', downloads: 5200000, follows: 26000, rating: 26000, categories: ['fabric', 'quilt', 'optimization'], versions: ['26.4.1', '26.4'], projectType: 'modpack', dateCreated: '2021-01-10T00:00:00Z', dateModified: '2026-12-21T00:00:00Z' },
    { id: 'hEOCdOgW', slug: 'simply-optimized', title: 'Simply Optimized', description: 'Simply Optimized 整合包', icon: '', author: 'HyperSoop', downloads: 3100000, follows: 15000, rating: 15000, categories: ['fabric', 'quilt', 'optimization'], versions: ['26.4.1'], projectType: 'modpack', dateCreated: '2022-06-18T00:00:00Z', dateModified: '2026-12-15T00:00:00Z' },
  ],
}

const previewResourceSorts: ResourceSort[] = ['relevance', 'downloads', 'follows', 'updated', 'newest']

function previewResourceTime(value?: string): number {
  const time = value ? Date.parse(value) : Number.NaN
  return Number.isFinite(time) ? time : 0
}

function previewResourceRelevance(item: ResourceItem, query: string): number {
  if (!query) return 0
  const title = item.title.toLowerCase()
  if (title === query) return 3
  if (title.startsWith(query)) return 2
  if (title.includes(query)) return 1
  if (item.author.toLowerCase().includes(query) || item.description.toLowerCase().includes(query)) return 0.5
  return 0
}

function sortPreviewResources(items: ResourceItem[], sort: ResourceSort, query: string): ResourceItem[] {
  return [...items].sort((left, right) => {
    if (sort === 'follows') {
      return right.follows - left.follows || right.downloads - left.downloads
    }
    if (sort === 'updated') {
      return previewResourceTime(right.dateModified) - previewResourceTime(left.dateModified) || right.downloads - left.downloads
    }
    if (sort === 'newest') {
      return previewResourceTime(right.dateCreated) - previewResourceTime(left.dateCreated) || right.downloads - left.downloads
    }
    if (sort === 'relevance') {
      const scoreDiff = previewResourceRelevance(right, query) - previewResourceRelevance(left, query)
      if (scoreDiff !== 0) return scoreDiff
    }
    return right.downloads - left.downloads || right.follows - left.follows
  })
}

function previewLoadResources(): LibraryResource[] {
  if (!canUseStorage()) return []
  try {
    const raw = window.localStorage.getItem(PREVIEW_RESOURCES_KEY)
    const parsed = raw ? JSON.parse(raw) : []
    return Array.isArray(parsed) ? (parsed as LibraryResource[]) : []
  } catch {
    return []
  }
}

function previewSaveResources(items: LibraryResource[]): void {
  if (canUseStorage()) {
    window.localStorage.setItem(PREVIEW_RESOURCES_KEY, JSON.stringify(items))
  }
}

let previewJavaInstallAbort: (() => void) | null = null
let previewBedrockInstallAbort: (() => void) | null = null
let previewLaunchVisibleAt = 0

function previewWait(ms: number): Promise<void> {
  return new Promise((resolve) => {
    setTimeout(resolve, ms)
  })
}

function previewEmitJavaProgress(
  id: string,
  phase: string,
  percent: number,
  label: string,
  downloadedBytes: number,
  totalBytes: number,
  speedBytesPerSecond: number,
): void {
  const progress: JavaInstallProgress = { id, phase, percent, downloadedBytes, totalBytes, speedBytesPerSecond, label }
  javaInstallProgress.value = { ...javaInstallProgress.value, [id]: progress }
  const task = javaInstallTask.value
  if (task && task.status === 'running' && task.id === id) {
    javaInstallTask.value = {
      ...task,
      phase,
      percent,
      downloadedBytes,
      totalBytes,
      speedBytesPerSecond,
      label,
    }
  }
}

const PREVIEW_BEDROCK_ADDONS_KEY = 'acl.preview.bedrockAddons.v1'

function previewBedrockAddonDirectories(): Record<string, string> {
  return {
    resource: `${PREVIEW_ROOT}/.minecraft-Bedrock/development_resource_packs`,
    behavior: `${PREVIEW_ROOT}/.minecraft-Bedrock/development_behavior_packs`,
    skin: `${PREVIEW_ROOT}/.minecraft-Bedrock/development_skin_packs`,
  }
}

function previewBedrockDefaultAddons(): BedrockAddonPack[] {
  return [
    { id: 'preview-resource-faithful', name: 'Faithful 32x', description: '经典像素风格材质包', version: '1.2.0', kind: 'resource', folder: 'Faithful_32x', bytes: 18432000, icon: '' },
    { id: 'preview-behavior-more-mobs', name: 'More Mobs Addon', description: '添加更多生物与行为', version: '2.4.1', kind: 'behavior', folder: 'More_Mobs_Addon', bytes: 5242880, icon: '' },
    { id: 'preview-skin-winter', name: 'Winter Skin Pack', description: '冬季主题皮肤合集', version: '1.0.3', kind: 'skin', folder: 'Winter_Skin_Pack', bytes: 1572864, icon: '' },
  ]
}

function previewBedrockAddonPayload(): BedrockAddonPayload {
  let packs = previewBedrockDefaultAddons()
  if (canUseStorage()) {
    try {
      const raw = window.localStorage.getItem(PREVIEW_BEDROCK_ADDONS_KEY)
      if (raw) {
        const parsed = JSON.parse(raw)
        if (Array.isArray(parsed)) {
          packs = parsed.filter((item) => item && typeof item.folder === 'string' && typeof item.kind === 'string') as BedrockAddonPack[]
        }
      } else {
        window.localStorage.setItem(PREVIEW_BEDROCK_ADDONS_KEY, JSON.stringify(packs))
      }
    } catch {
      packs = previewBedrockDefaultAddons()
    }
  }
  return { packs, directories: previewBedrockAddonDirectories() }
}

function previewBedrockAddonRemove(kind: string, folder: string): BedrockAddonPayload {
  const payload = previewBedrockAddonPayload()
  if (kind !== 'resource' && kind !== 'behavior' && kind !== 'skin') {
    throw new CoreCallError('INVALID_ARGUMENT', 'kind is invalid')
  }
  const packs = payload.packs.filter((pack) => !(pack.kind === kind && pack.folder === folder))
  if (canUseStorage()) {
    try {
      window.localStorage.setItem(PREVIEW_BEDROCK_ADDONS_KEY, JSON.stringify(packs))
    } catch {
      throw new CoreCallError('CORE_ERROR', '无法保存资源包列表')
    }
  }
  return { packs, directories: payload.directories }
}

async function previewCall<T>(command: string, request: Record<string, unknown>): Promise<T> {
  const current = previewLoadConfig()
  if (command === 'network_status') {
    if (Object.keys(request).length) {
      throw new CoreCallError('INVALID_ARGUMENT', 'unknown argument')
    }
    return { online: typeof navigator === 'undefined' ? true : navigator.onLine !== false } as T
  }
  if (command === 'app_bootstrap') {
    return {
      config: current,
      dirs: [
        { id: 'acl', path: `${PREVIEW_ROOT}/ACL/data` },
        { id: 'aclLogs', path: `${PREVIEW_ROOT}/ACL/logs` },
        { id: 'javaHome', path: current.javaDir || `${PREVIEW_ROOT}/.minecraft-Java` },
        { id: 'javaVersions', path: `${current.javaDir || `${PREVIEW_ROOT}/.minecraft-Java`}/versions` },
        { id: 'javaServers', path: `${current.javaDir || `${PREVIEW_ROOT}/.minecraft-Java`}/servers` },
        { id: 'javaLogs', path: `${current.javaDir || `${PREVIEW_ROOT}/.minecraft-Java`}/logs` },
        { id: 'bedrockHome', path: current.bedrockDir || `${PREVIEW_ROOT}/.minecraft-Bedrock` },
        { id: 'bedrockVersions', path: `${current.bedrockDir || `${PREVIEW_ROOT}/.minecraft-Bedrock`}/versions` },
        { id: 'bedrockData', path: current.bedrockDataDir || `${PREVIEW_ROOT}/.minecraft-Bedrock/com.mojang` },
        { id: 'bedrockWorlds', path: `${current.bedrockDataDir || `${PREVIEW_ROOT}/.minecraft-Bedrock/com.mojang`}/minecraftWorlds` },
        { id: 'bedrockBehaviorPacks', path: `${current.bedrockDataDir || `${PREVIEW_ROOT}/.minecraft-Bedrock/com.mojang`}/behavior_packs` },
        { id: 'bedrockResourcePacks', path: `${current.bedrockDataDir || `${PREVIEW_ROOT}/.minecraft-Bedrock/com.mojang`}/resource_packs` },
        { id: 'bedrockSkinPacks', path: `${current.bedrockDataDir || `${PREVIEW_ROOT}/.minecraft-Bedrock/com.mojang`}/skin_packs` },
        { id: 'bedrockLogs', path: `${current.bedrockDir || `${PREVIEW_ROOT}/.minecraft-Bedrock`}/logs` },
        { id: 'runtimeHome', path: current.runtimeDir || `${PREVIEW_ROOT}/ACL/runtimes` },
      ],
      bedrockDataDefault: `${PREVIEW_ROOT}/.minecraft-Bedrock/com.mojang`,
      root: PREVIEW_ROOT,
      platform: previewPlatform(),
      arch: 'wasm',
      core: 'acl_core',
      version: '0.1.0',
      abiVersion: 1,
      memoryTotalMb: PREVIEW_MEMORY_TOTAL_MB,
      memoryAvailableMb: 5120,
      memoryRecommendedMb: PREVIEW_MEMORY_RECOMMENDED_MB,
    } as T
  }
  if (command === 'bedrock_compatibility') {
    return previewCompatibility() as T
  }
  if (command === 'bedrock_addon_list') {
    return previewBedrockAddonPayload() as T
  }
  if (command === 'bedrock_addon_remove') {
    return previewBedrockAddonRemove(String(request.kind ?? ''), String(request.folder ?? '')) as T
  }
  if (command === 'bedrock_runtime_install') {
    if (request.force !== undefined && typeof request.force !== 'boolean') {
      throw new CoreCallError('INVALID_ARGUMENT', 'force must be a boolean')
    }
    for (const key of Object.keys(request)) {
      if (key !== 'force') {
        throw new CoreCallError('INVALID_ARGUMENT', 'unknown argument')
      }
    }
    return previewInstallCompatibility(request.force === true) as T
  }
  if (command === 'bedrock_runtime_uninstall') {
    for (const key of Object.keys(request)) {
      if (key.length > 0) {
        throw new CoreCallError('INVALID_ARGUMENT', 'unknown argument')
      }
    }
    return previewUninstallCompatibility() as T
  }
  if (command === 'bedrock_runtime_auto_update') {
    if (request.force !== undefined && typeof request.force !== 'boolean') {
      throw new CoreCallError('INVALID_ARGUMENT', 'force must be a boolean')
    }
    for (const key of Object.keys(request)) {
      if (key !== 'force') {
        throw new CoreCallError('INVALID_ARGUMENT', 'unknown argument')
      }
    }
    if (previewCompatibility().updateAvailable) {
      if (canUseStorage() && window.localStorage.getItem(PREVIEW_COMPAT_FAIL_KEY) === '1') {
        window.localStorage.removeItem(PREVIEW_COMPAT_FAIL_KEY)
        await new Promise((resolve) => window.setTimeout(resolve, 80))
        throw new CoreCallError('DOWNLOAD_FAILED', '兼容层下载失败 网络中断')
      }
      await new Promise((resolve) => window.setTimeout(resolve, 900))
    }
    return previewAutoUpdateCompatibility(request.force === true) as T
  }
  if (command === 'config_update') {
    const next = { ...current }
    if (request.edition !== undefined) {
      if (request.edition !== 'java' && request.edition !== 'bedrock') {
        throw new CoreCallError('INVALID_ARGUMENT', 'edition must be java or bedrock')
      }
      next.edition = request.edition
    }
    if (request.startupEdition !== undefined) {
      if (request.startupEdition !== 'last' && request.startupEdition !== 'java' && request.startupEdition !== 'bedrock') {
        throw new CoreCallError('INVALID_ARGUMENT', 'startupEdition must be last, java or bedrock')
      }
      next.startupEdition = request.startupEdition
    }
    if (request.lastEdition !== undefined) {
      if (request.lastEdition !== 'java' && request.lastEdition !== 'bedrock') {
        throw new CoreCallError('INVALID_ARGUMENT', 'lastEdition must be java or bedrock')
      }
      next.lastEdition = request.lastEdition
    }
    if (request.offlineUsername !== undefined) {
      if (typeof request.offlineUsername !== 'string' || !/^[A-Za-z0-9_\u3400-\u4dbf\u4e00-\u9fff]{3,16}$/.test(request.offlineUsername)) {
        throw new CoreCallError('INVALID_ARGUMENT', '离线用户名需为 3 至 16 位中文、字母、数字或下划线')
      }
      next.offlineUsername = request.offlineUsername
    }
    if (request.memoryMb !== undefined) {
      if (typeof request.memoryMb !== 'number' || request.memoryMb < 512 || request.memoryMb > 65536) {
        throw new CoreCallError('INVALID_ARGUMENT', 'memoryMb must be between 512 and 65536')
      }
      next.memoryMb = request.memoryMb
    }
    if (request.memoryAuto !== undefined) {
      if (typeof request.memoryAuto !== 'boolean') {
        throw new CoreCallError('INVALID_ARGUMENT', 'memoryAuto must be a boolean')
      }
      next.memoryAuto = request.memoryAuto
    }
    if (request.javaPath !== undefined) {
      next.javaPath = String(request.javaPath)
    }
    if (request.jvmArgs !== undefined) {
      if (typeof request.jvmArgs !== 'string' || request.jvmArgs.length > 512 || /[\r\n\0]/.test(request.jvmArgs)) {
        throw new CoreCallError('INVALID_ARGUMENT', 'jvmArgs must be at most 512 printable characters')
      }
      let quote = ''
      for (const char of request.jvmArgs) {
        if (quote) {
          if (char === quote) {
            quote = ''
          }
        } else if (char === '"' || char === "'") {
          quote = char
        }
      }
      if (quote) {
        throw new CoreCallError('INVALID_ARGUMENT', 'jvmArgs quotes must be closed')
      }
      next.jvmArgs = request.jvmArgs
    }
    if (request.gameArgs !== undefined) {
      if (typeof request.gameArgs !== 'string' || request.gameArgs.length > 512 || /[\r\n\0]/.test(request.gameArgs)) {
        throw new CoreCallError('INVALID_ARGUMENT', 'gameArgs must be at most 512 printable characters')
      }
      let quote = ''
      for (const char of request.gameArgs) {
        if (quote) {
          if (char === quote) {
            quote = ''
          }
        } else if (char === '"' || char === "'") {
          quote = char
        }
      }
      if (quote) {
        throw new CoreCallError('INVALID_ARGUMENT', 'gameArgs quotes must be closed')
      }
      next.gameArgs = request.gameArgs
    }
    if (request.autoDownloadJava !== undefined) {
      if (typeof request.autoDownloadJava !== 'boolean') {
        throw new CoreCallError('INVALID_ARGUMENT', 'autoDownloadJava must be a boolean')
      }
      next.autoDownloadJava = request.autoDownloadJava
    }
    if (request.gameLanguage !== undefined) {
      if (request.gameLanguage !== 'zh_cn' && request.gameLanguage !== 'zh_tw' && request.gameLanguage !== 'en_us') {
        throw new CoreCallError('INVALID_ARGUMENT', 'gameLanguage must be zh_cn, zh_tw or en_us')
      }
      next.gameLanguage = request.gameLanguage
    }
    if (request.disableJavaLaunchWrapper !== undefined) {
      if (typeof request.disableJavaLaunchWrapper !== 'boolean') {
        throw new CoreCallError('INVALID_ARGUMENT', 'disableJavaLaunchWrapper must be a boolean')
      }
      next.disableJavaLaunchWrapper = request.disableJavaLaunchWrapper
    }
    if (request.disableLwjglUnsafeAgent !== undefined) {
      if (typeof request.disableLwjglUnsafeAgent !== 'boolean') {
        throw new CoreCallError('INVALID_ARGUMENT', 'disableLwjglUnsafeAgent must be a boolean')
      }
      next.disableLwjglUnsafeAgent = request.disableLwjglUnsafeAgent
    }
    if (request.useHighPerformanceGpu !== undefined) {
      if (typeof request.useHighPerformanceGpu !== 'boolean') {
        throw new CoreCallError('INVALID_ARGUMENT', 'useHighPerformanceGpu must be a boolean')
      }
      next.useHighPerformanceGpu = request.useHighPerformanceGpu
    }
    if (request.versionIsolation !== undefined) {
      if (typeof request.versionIsolation !== 'boolean') {
        throw new CoreCallError('INVALID_ARGUMENT', 'versionIsolation must be a boolean')
      }
      next.versionIsolation = request.versionIsolation
    }
    if (request.versionIsolationMode !== undefined) {
      if (
        request.versionIsolationMode !== 'off' &&
        request.versionIsolationMode !== 'moddable' &&
        request.versionIsolationMode !== 'non_release' &&
        request.versionIsolationMode !== 'moddable_non_release' &&
        request.versionIsolationMode !== 'all'
      ) {
        throw new CoreCallError('INVALID_ARGUMENT', 'versionIsolationMode is invalid')
      }
      next.versionIsolationMode = request.versionIsolationMode
      next.versionIsolation = request.versionIsolationMode !== 'off'
    }
    if (request.processPriority !== undefined) {
      if (
        request.processPriority !== 'low' &&
        request.processPriority !== 'below_normal' &&
        request.processPriority !== 'normal' &&
        request.processPriority !== 'above_normal' &&
        request.processPriority !== 'high'
      ) {
        throw new CoreCallError('INVALID_ARGUMENT', 'processPriority is not supported')
      }
      next.processPriority = request.processPriority
    }
    if (request.downloadSpeedLimitKbps !== undefined) {
      if (
        typeof request.downloadSpeedLimitKbps !== 'number' ||
        request.downloadSpeedLimitKbps < 0 ||
        request.downloadSpeedLimitKbps > 102400
      ) {
        throw new CoreCallError('INVALID_ARGUMENT', 'downloadSpeedLimitKbps must be between 0 and 102400')
      }
      next.downloadSpeedLimitKbps = Math.round(request.downloadSpeedLimitKbps)
    }
    if (request.showSnapshots !== undefined) {
      next.showSnapshots = Boolean(request.showSnapshots)
    }
    if (request.minimizeOnLaunch !== undefined) {
      if (typeof request.minimizeOnLaunch !== 'boolean') {
        throw new CoreCallError('INVALID_ARGUMENT', 'minimizeOnLaunch must be a boolean')
      }
      next.minimizeOnLaunch = request.minimizeOnLaunch
    }
    if (request.minimizeOnClose !== undefined) {
      if (typeof request.minimizeOnClose !== 'boolean') {
        throw new CoreCallError('INVALID_ARGUMENT', 'minimizeOnClose must be a boolean')
      }
      next.minimizeOnClose = request.minimizeOnClose
    }
    if (request.windowMode !== undefined) {
      if (request.windowMode !== 'default' && request.windowMode !== 'custom' && request.windowMode !== 'fullscreen') {
        throw new CoreCallError('INVALID_ARGUMENT', 'windowMode must be default, custom or fullscreen')
      }
      next.windowMode = request.windowMode
    }
    if (request.windowWidth !== undefined) {
      if (typeof request.windowWidth !== 'number' || request.windowWidth < 320 || request.windowWidth > 7680) {
        throw new CoreCallError('INVALID_ARGUMENT', 'windowWidth must be between 320 and 7680')
      }
      next.windowWidth = Math.round(request.windowWidth)
    }
    if (request.windowHeight !== undefined) {
      if (typeof request.windowHeight !== 'number' || request.windowHeight < 240 || request.windowHeight > 4320) {
        throw new CoreCallError('INVALID_ARGUMENT', 'windowHeight must be between 240 and 4320')
      }
      next.windowHeight = Math.round(request.windowHeight)
    }
    if (request.bedrockWindowMode !== undefined) {
      if (request.bedrockWindowMode !== 'default' && request.bedrockWindowMode !== 'custom' && request.bedrockWindowMode !== 'fullscreen') {
        throw new CoreCallError('INVALID_ARGUMENT', 'bedrockWindowMode must be default, custom or fullscreen')
      }
      next.bedrockWindowMode = request.bedrockWindowMode
    }
    if (request.bedrockWindowWidth !== undefined) {
      if (typeof request.bedrockWindowWidth !== 'number' || request.bedrockWindowWidth < 320 || request.bedrockWindowWidth > 7680) {
        throw new CoreCallError('INVALID_ARGUMENT', 'bedrockWindowWidth must be between 320 and 7680')
      }
      next.bedrockWindowWidth = Math.round(request.bedrockWindowWidth)
    }
    if (request.bedrockWindowHeight !== undefined) {
      if (typeof request.bedrockWindowHeight !== 'number' || request.bedrockWindowHeight < 240 || request.bedrockWindowHeight > 4320) {
        throw new CoreCallError('INVALID_ARGUMENT', 'bedrockWindowHeight must be between 240 and 4320')
      }
      next.bedrockWindowHeight = Math.round(request.bedrockWindowHeight)
    }
    const booleanFields = [
      'verifyBeforeLaunch',
      'showAprilFools',
      'showLegacyVersions',
      'autoSelectAfterInstall',
      'animationsEnabled',
      'transparencyEnabled',
      'autoCheckUpdates',
    ] as const
    for (const field of booleanFields) {
      if (request[field] !== undefined) {
        if (typeof request[field] !== 'boolean') {
          throw new CoreCallError('INVALID_ARGUMENT', `${field} must be a boolean`)
        }
        next[field] = request[field]
      }
    }
    if (request.downloadConcurrency !== undefined) {
      if (
        typeof request.downloadConcurrency !== 'number' ||
        request.downloadConcurrency < 1 ||
        request.downloadConcurrency > 128
      ) {
        throw new CoreCallError('INVALID_ARGUMENT', 'downloadConcurrency must be between 1 and 128')
      }
      next.downloadConcurrency = Math.round(request.downloadConcurrency)
    }
    if (request.downloadSource !== undefined) {
      if (typeof request.downloadSource !== 'string' || (request.downloadSource !== 'auto' && !KNOWN_DOWNLOAD_SOURCES.includes(request.downloadSource))) {
        throw new CoreCallError('INVALID_ARGUMENT', 'downloadSource must be auto or a known mirror id')
      }
      next.downloadSource = request.downloadSource as DownloadSourceId
    }
    if (request.updateChannel !== undefined) {
      if (request.updateChannel !== 'stable' && request.updateChannel !== 'beta') {
        throw new CoreCallError('INVALID_ARGUMENT', 'updateChannel must be stable or beta')
      }
      next.updateChannel = request.updateChannel
    }
    if (request.backupRetention !== undefined) {
      if (typeof request.backupRetention !== 'number' || request.backupRetention < 0 || request.backupRetention > 20) {
        throw new CoreCallError('INVALID_ARGUMENT', 'backupRetention must be between 0 and 20')
      }
      next.backupRetention = Math.round(request.backupRetention)
    }
    if (request.offlineLaunchCount !== undefined) {
      if (
        typeof request.offlineLaunchCount !== 'number' ||
        !Number.isInteger(request.offlineLaunchCount) ||
        request.offlineLaunchCount < 0 ||
        request.offlineLaunchCount > 1000000
      ) {
        throw new CoreCallError('INVALID_ARGUMENT', 'offlineLaunchCount must be between 0 and 1000000')
      }
      next.offlineLaunchCount = request.offlineLaunchCount
    }
    if (request.offlineLaunchPromptMuted !== undefined) {
      if (typeof request.offlineLaunchPromptMuted !== 'boolean') {
        throw new CoreCallError('INVALID_ARGUMENT', 'offlineLaunchPromptMuted must be a boolean')
      }
      next.offlineLaunchPromptMuted = request.offlineLaunchPromptMuted
    }
    if (request.oauthClientId !== undefined) {
      if (typeof request.oauthClientId !== 'string' || request.oauthClientId.length > 128) {
        throw new CoreCallError('INVALID_ARGUMENT', 'oauthClientId must be up to 128 characters')
      }
      if (!/^[A-Za-z0-9._-]*$/.test(request.oauthClientId)) {
        throw new CoreCallError('INVALID_ARGUMENT', 'oauthClientId contains invalid characters')
      }
      next.oauthClientId = request.oauthClientId.length > 0 ? request.oauthClientId : DEFAULT_OAUTH_CLIENT_ID
    }
    if (request.theme !== undefined) {
      if (!isThemeId(request.theme)) {
        throw new CoreCallError('INVALID_ARGUMENT', 'theme must be white, red, amber, ink, green, violet or sky')
      }
      next.theme = request.theme
    }
    if (request.backgroundImage !== undefined) {
      if (!previewValidBackground(request.backgroundImage)) {
        throw new CoreCallError(
          'INVALID_ARGUMENT',
          'backgroundImage must be an empty or PNG, JPEG or WebP data URL up to 2 MB',
        )
      }
      next.backgroundImage = String(request.backgroundImage)
    }
    if (request.iconTheme !== undefined) {
      if (!isIconThemeId(request.iconTheme)) {
        throw new CoreCallError('INVALID_ARGUMENT', 'iconTheme must be fluent or color')
      }
      next.iconTheme = request.iconTheme
    }
    for (const field of ['javaDir', 'bedrockDir', 'bedrockDataDir', 'runtimeDir'] as const) {
      if (request[field] !== undefined) {
        if (typeof request[field] !== 'string') {
          throw new CoreCallError('INVALID_ARGUMENT', `${field} must be a string`)
        }
        const raw = request[field].trim()
        if (raw && !raw.startsWith('/') && !raw.startsWith('\\\\') && !/^[A-Za-z]:[\\/]/.test(raw)) {
          throw new CoreCallError('INVALID_ARGUMENT', '必须填写绝对路径')
        }
        next[field] = raw
      }
    }
    previewSaveConfig(next)
    return { config: next } as T
  }
  if (command === 'skins_list') {
    return { skins: [...fallbackSkins, ...previewLoadCustomSkins()], selected: current.skinId } as T
  }
  if (command === 'skin_select') {
    const id = String(request.id ?? '')
    const skin = [...fallbackSkins, ...previewLoadCustomSkins()].find((item) => item.id === id)
    if (!skin) {
      throw new CoreCallError('SKIN_NOT_FOUND', '皮肤不存在')
    }
    const next = { ...current, skinId: id }
    previewSaveConfig(next)
    return { config: next, skin } as T
  }
  if (command === 'skin_import') {
    const name = String(request.name ?? '').trim()
    const model = String(request.model ?? 'wide')
    const dataUrl = String(request.dataUrl ?? '')
    if (!name || name.length > 16) {
      throw new CoreCallError('INVALID_ARGUMENT', '皮肤名称需为 1 到 16 个字符')
    }
    if (model !== 'wide' && model !== 'slim') {
      throw new CoreCallError('INVALID_ARGUMENT', 'model must be wide or slim')
    }
    if (!/^data:image\/png;base64,[A-Za-z0-9+/=]+$/.test(dataUrl) || dataUrl.length > 1024 * 1024) {
      throw new CoreCallError('INVALID_ARGUMENT', '仅支持不超过 512 KB 的 64x64 或 64x32 PNG 皮肤')
    }
    let width = 0
    let height = 0
    try {
      const binary = atob(dataUrl.slice('data:image/png;base64,'.length))
      if (binary.slice(1, 4) !== 'PNG') {
        throw new Error('png')
      }
      const bytes = new Uint8Array(binary.length)
      for (let index = 0; index < binary.length; index += 1) {
        bytes[index] = binary.charCodeAt(index)
      }
      width = (bytes[16] << 24) | (bytes[17] << 16) | (bytes[18] << 8) | bytes[19]
      height = (bytes[20] << 24) | (bytes[21] << 16) | (bytes[22] << 8) | bytes[23]
    } catch {
      throw new CoreCallError('INVALID_ARGUMENT', '仅支持不超过 512 KB 的 64x64 或 64x32 PNG 皮肤')
    }
    if (width !== 64 || (height !== 64 && height !== 32)) {
      throw new CoreCallError('INVALID_ARGUMENT', '仅支持不超过 512 KB 的 64x64 或 64x32 PNG 皮肤')
    }
    const source = request.source === undefined ? 'offline' : String(request.source)
    if (source !== 'offline' && source !== 'library') {
      throw new CoreCallError('INVALID_ARGUMENT', 'source must be offline or library')
    }
    const sourceUrl = request.sourceUrl === undefined ? '' : String(request.sourceUrl)
    if (sourceUrl && !sourceUrl.startsWith('https://')) {
      throw new CoreCallError('INVALID_ARGUMENT', 'sourceUrl must start with https://')
    }
    const sourceLabel = request.sourceLabel === undefined ? '' : String(request.sourceLabel).slice(0, 48)
    const author = request.author === undefined ? '' : String(request.author).slice(0, 48)
    const remoteId = request.remoteId === undefined ? '' : String(request.remoteId).slice(0, 64)
    const id = `offline-${Date.now().toString(16)}-${previewIdCounter++}`
    const skin: SkinInfo = {
      id,
      name,
      model,
      face: dataUrl,
      texture: dataUrl,
      source,
      sourceLabel: sourceLabel || (source === 'library' ? '皮肤站' : '自定义导入'),
      sourceUrl,
      author,
      remoteId,
      editable: true,
    }
    previewSaveCustomSkins([...previewLoadCustomSkins(), skin])
    const next = { ...current, skinId: id }
    previewSaveConfig(next)
    return { config: next, skin } as T
  }
  if (command === 'skin_update') {
    const id = String(request.id ?? '')
    const custom = previewLoadCustomSkins()
    const target = custom.find((item) => item.id === id)
    if (!target) {
      throw new CoreCallError('SKIN_NOT_FOUND', '只能编辑本地离线皮肤')
    }
    const model = String(request.model ?? target.model)
    if (model !== 'wide' && model !== 'slim') {
      throw new CoreCallError('INVALID_ARGUMENT', 'model must be wide or slim')
    }
    const name = request.name === undefined ? target.name : String(request.name).trim()
    if (!name || name.length > 16) {
      throw new CoreCallError('INVALID_ARGUMENT', '皮肤名称需为 1 到 16 个字符')
    }
    const updated: SkinInfo = { ...target, name, model }
    previewSaveCustomSkins(custom.map((item) => (item.id === id ? updated : item)))
    return { config: current, skin: updated } as T
  }
  if (command === 'skin_remove') {
    const id = String(request.id ?? '')
    const custom = previewLoadCustomSkins()
    if (!custom.some((item) => item.id === id)) {
      throw new CoreCallError('SKIN_NOT_FOUND', '只能删除本地离线皮肤')
    }
    const remaining = custom.filter((item) => item.id !== id)
    previewSaveCustomSkins(remaining)
    const next = { ...current }
    if (next.skinId === id) {
      next.skinId = 'steve'
      previewSaveConfig(next)
    }
    return { config: next, skins: [...fallbackSkins, ...remaining], selected: next.skinId } as T
  }
  if (command === 'capes_list') {
    offlineCapes.value = [...previewBuiltinCapes, ...previewLoadCustomCapes()]
    offlineCapeSelected.value = previewOfflineCapeState(current).selected
    return previewOfflineCapeState(current) as T
  }
  if (command === 'cape_select') {
    const id = String(request.id ?? '')
    const state = previewOfflineCapeState(current)
    if (id && !state.capes.some((cape) => cape.id === id)) {
      throw new CoreCallError('CAPE_NOT_FOUND', '披风不存在')
    }
    const next = { ...current, capeId: id, bedrockCapeId: id }
    previewSaveConfig(next)
    offlineCapeSelected.value = id
    return { ...state, selected: id, config: next } as T
  }
  if (command === 'cape_import') {
    const name = String(request.name ?? '').trim()
    const dataUrl = String(request.dataUrl ?? '')
    if (!name || name.length > 32) {
      throw new CoreCallError('INVALID_ARGUMENT', '披风名称不能为空且不能超过 32 个字符')
    }
    if (!/^data:image\/png;base64,[A-Za-z0-9+/=]+$/.test(dataUrl) || dataUrl.length > 24 * 1024 * 1024) {
      throw new CoreCallError('INVALID_ARGUMENT', '仅支持不超过 16 MB 的 2:1 PNG 披风')
    }
    try {
      const binary = atob(dataUrl.slice('data:image/png;base64,'.length))
      const bytes = new Uint8Array(binary.length)
      for (let index = 0; index < binary.length; index += 1) bytes[index] = binary.charCodeAt(index)
      if (bytes.length > 16 * 1024 * 1024 || bytes[0] !== 0x89 || bytes[1] !== 0x50 || bytes[2] !== 0x4e || bytes[3] !== 0x47) throw new Error('png')
      const width = (bytes[16] << 24) | (bytes[17] << 16) | (bytes[18] << 8) | bytes[19]
      const height = (bytes[20] << 24) | (bytes[21] << 16) | (bytes[22] << 8) | bytes[23]
      if (width < 64 || width > 2048 || width % 64 !== 0 || width !== height * 2) throw new Error('size')
    } catch {
      throw new CoreCallError('INVALID_ARGUMENT', '仅支持不超过 16 MB 的 2:1 PNG 披风')
    }
    const id = `offline-${Date.now().toString(16)}-${previewIdCounter++}`
    const cape: OfflineCape = { id, name, url: dataUrl, builtin: false, editable: true }
    const custom = [...previewLoadCustomCapes(), cape]
    previewSaveCustomCapes(custom)
    const next = { ...current, capeId: id, bedrockCapeId: id }
    previewSaveConfig(next)
    const state = previewOfflineCapeState(next)
    offlineCapeSelected.value = id
    return { ...state, config: next, imported: id } as T
  }
  if (command === 'cape_remove') {
    const id = String(request.id ?? '')
    const custom = previewLoadCustomCapes()
    if (!custom.some((cape) => cape.id === id)) {
      throw new CoreCallError('CAPE_NOT_FOUND', '只能删除本地离线披风')
    }
    previewSaveCustomCapes(custom.filter((cape) => cape.id !== id))
    const next = {
      ...current,
      capeId: current.capeId === id ? '' : current.capeId,
      bedrockCapeId: current.bedrockCapeId === id ? '' : current.bedrockCapeId,
    }
    if (next.capeId !== current.capeId || next.bedrockCapeId !== current.bedrockCapeId) previewSaveConfig(next)
    const state = previewOfflineCapeState(next)
    offlineCapeSelected.value = state.selected
    return { ...state, config: next } as T
  }
  if (command === 'versions_list') {
    const edition = String(request.edition ?? '') as Edition
    if (edition !== 'java' && edition !== 'bedrock') {
      throw new CoreCallError('INVALID_ARGUMENT', 'edition must be java or bedrock')
    }
    const list = previewLoadVersions()
    if (edition === 'java' && current.javaDir) {
      list.java = []
    }
    let selected = edition === 'java' ? current.selectedJavaVersion : current.selectedBedrockVersion
    if (selected && !previewVersionExists(list, edition, selected)) {
      selected = list[edition][0]?.id ?? ''
      previewSaveConfig({
        ...current,
        ...(edition === 'java' ? { selectedJavaVersion: selected } : { selectedBedrockVersion: selected }),
      })
    }
    return { edition, versions: list[edition], selected } as T
  }
  if (command === 'version_select') {
    const edition = String(request.edition ?? '') as Edition
    const id = String(request.id ?? '')
    if (edition !== 'java' && edition !== 'bedrock') {
      throw new CoreCallError('INVALID_ARGUMENT', 'edition must be java or bedrock')
    }
    const list = previewLoadVersions()
    if (!previewVersionExists(list, edition, id)) {
      throw new CoreCallError('VERSION_NOT_FOUND', '该版本不属于当前游戏版本类型')
    }
    const next = { ...current }
    if (edition === 'java') {
      next.selectedJavaVersion = id
    } else {
      next.selectedBedrockVersion = id
    }
    previewSaveConfig(next)
    return { edition, id, config: next } as T
  }
  if (command === 'download_source_probe') {
    if (request.refresh !== undefined && typeof request.refresh !== 'boolean') {
      throw new CoreCallError('INVALID_ARGUMENT', 'refresh must be a boolean')
    }
    const mode = current.downloadSource
    const resolved = mode === 'auto' ? 'bmclapi' : mode
    const sources = [
      { id: 'official', label: '官方源', available: true, latencyMs: 38, speedBytesPerSecond: 4200000 },
      { id: 'bmclapi', label: 'BMCLAPI', available: true, latencyMs: 64, speedBytesPerSecond: 18600000 },
    ]
    const active = sources.find((item) => item.id === resolved) ?? sources[0]
    return {
      mode,
      resolved,
      fallback: false,
      latencyMs: active.latencyMs,
      speedBytesPerSecond: active.speedBytesPerSecond,
      sources,
    } as T
  }
  if (command === 'catalog_java') {
    const data = previewLoadCatalog()
    const limit = typeof request.limit === 'number' ? request.limit : 0
    return { ...data, versions: limit > 0 ? data.versions.slice(0, limit) : data.versions } as T
  }
  if (command === 'catalog_bedrock') {
    const data = previewLoadBedrockCatalog()
    const limit = typeof request.limit === 'number' ? request.limit : 0
    return { ...data, versions: limit > 0 ? data.versions.slice(0, limit) : data.versions } as T
  }
  if (command === 'bedrock_install_cancel') {
    const active = previewBedrockInstallAbort !== null
    previewBedrockInstallAbort?.()
    previewBedrockInstallAbort = null
    return { cancelled: active, finished: true } as T
  }
  if (command === 'bedrock_game_install') {
    const id = String(request.id ?? '').trim()
    const catalog = previewLoadBedrockCatalog()
    const item = catalog.versions.find((entry) => entry.id === id)
    if (!item || item.directInstall !== true) {
      throw new CoreCallError('BEDROCK_PACKAGE_NOT_FOUND', '当前版本暂无可直装的官方安装包')
    }
    const direct = previewBedrockDirect[id]
    const totalBytes = direct?.bytes ?? 2000000000
    const gdkVersion = item.gdkVersion ?? ''
    const packageName = item.packageName ?? ''
    const packageFamilyName = item.packageFamilyName ?? 'Microsoft.MinecraftUWP_8wekyb3d8bbwe'
    const mirror = 'd1.xboxlive.cn'
    let cancelled = false
    previewBedrockInstallAbort = () => {
      cancelled = true
    }
    try {
      const steps = [0, 0.18, 0.41, 0.66, 0.89, 1]
      for (let index = 0; index < steps.length; index += 1) {
        if (cancelled) {
          throw new CoreCallError('CANCELLED', 'download cancelled')
        }
        const ratio = steps[index]
        bedrockInstallProgress.value = {
          ...bedrockInstallProgress.value,
          [id]: {
            id,
            gdkVersion,
            phase: index === 0 ? 'probing' : 'downloading',
            percent: Math.round(ratio * 1000) / 10,
            downloadedBytes: Math.round(totalBytes * ratio),
            totalBytes,
            speedBytesPerSecond: index === 0 ? 0 : 18874368 + index * 1048576,
            mirror,
          },
        }
        await new Promise((resolve) => window.setTimeout(resolve, 180))
      }
      if (cancelled) {
        throw new CoreCallError('CANCELLED', 'download cancelled')
      }
    } finally {
      previewBedrockInstallAbort = null
    }
    const list = previewLoadVersions()
    const entry: VersionEntry = {
      id,
      edition: 'bedrock',
      type: item.type || 'release',
      releaseTime: item.releaseTime || '',
      hasExecutable: true,
      directInstall: true,
      gdkVersion,
      packageName,
      packageBytes: totalBytes,
      packageFamilyName,
      applicationId: 'App',
    }
    const nextVersions = { ...list, bedrock: [...list.bedrock.filter((entryItem) => entryItem.id !== id), entry] }
    previewSaveVersions(nextVersions)
    const nextConfig = { ...current, edition: 'bedrock' as Edition, selectedBedrockVersion: id }
    previewSaveConfig(nextConfig)
    bedrockInstallProgress.value = {
      ...bedrockInstallProgress.value,
      [id]: {
        id,
        gdkVersion,
        phase: 'installed',
        percent: 100,
        downloadedBytes: totalBytes,
        totalBytes,
        speedBytesPerSecond: 0,
        mirror,
      },
    }
    return {
      id,
      gdkVersion,
      packageName,
      packageFamilyName,
      applicationId: 'App',
      packageBytes: totalBytes,
      downloadedBytes: totalBytes,
      alreadyInstalled: false,
      installed: true,
      path: `ACL/.minecraft-Bedrock/versions/${id}/${packageName}`,
      versionDir: `ACL/.minecraft-Bedrock/versions/${id}`,
      mirror,
      source: 'microsoft-cdn',
    } as T
  }
  if (command === 'java_loader_versions') {
    const loader = String(request.loader ?? '') as JavaLoader
    const minecraft = String(request.minecraft ?? '')
    if (!['fabric', 'quilt', 'forge', 'neoforge'].includes(loader) || !minecraft) {
      throw new CoreCallError('INVALID_ARGUMENT', 'loader or minecraft is invalid')
    }
    return { loader, minecraft, versions: previewLoaderCatalog(loader, minecraft), source: 'official' } as T
  }
  if (command === 'resource_search') {
    if (!isOnline.value) {
      throw new CoreCallError('NETWORK_UNAVAILABLE', '当前无网络')
    }
    const kind = String(request.kind ?? '') as ResourceKind
    if (!['mod', 'shader', 'resourcepack', 'modpack'].includes(kind)) {
      throw new CoreCallError('INVALID_ARGUMENT', 'kind is invalid')
    }
    const query = String(request.query ?? '').trim().toLowerCase()
    const gameVersion = String(request.gameVersion ?? '')
    const loader = String(request.loader ?? '')
    const rawSort = request.sort === undefined ? 'downloads' : String(request.sort)
    if (!previewResourceSorts.includes(rawSort as ResourceSort)) {
      throw new CoreCallError('INVALID_ARGUMENT', 'sort is invalid')
    }
    const sort = rawSort as ResourceSort
    const limit = Number(request.limit ?? 20)
    const offset = Number(request.offset ?? 0)
    const matched = sortPreviewResources(
      previewResourceCatalog[kind]
        .filter((item) => !query || item.title.toLowerCase().includes(query) || item.description.toLowerCase().includes(query))
        .filter((item) => !gameVersion || item.versions.includes(gameVersion))
        .filter((item) => !(kind === 'mod' || kind === 'modpack') || !loader || loader === 'vanilla' || item.categories.includes(loader)),
      sort,
      query,
    )
    return { kind, query, sort, total: matched.length, limit, offset, source: 'modrinth', items: matched.slice(offset, offset + limit) } as T
  }
  if (command === 'resource_versions') {
    if (!isOnline.value) {
      throw new CoreCallError('NETWORK_UNAVAILABLE', '当前无网络')
    }
    const projectId = String(request.projectId ?? '')
    const kind = String(request.kind ?? '') as ResourceKind
    const gameVersion = String(request.gameVersion ?? '')
    const loader = String(request.loader ?? 'vanilla').toLowerCase()
    const project = previewResourceCatalog[kind]?.find((item) => item.id === projectId)
    if (!project) {
      throw new CoreCallError('NETWORK_ERROR', '资源不存在')
    }
    if ((kind === 'mod' || kind === 'modpack') && loader === 'vanilla') {
      return { projectId, kind, gameVersion, loader, source: 'modrinth', versions: [] } as T
    }
    const versionName = kind === 'resourcepack' ? `${gameVersion}` : `v1.0.0-${loader}`
    const fileName = `${project.slug}-${gameVersion}-${loader}${kind === 'modpack' ? '.mrpack' : '.zip'}`
    return {
      projectId, kind, gameVersion, loader, source: 'modrinth',
      versions: [{
        id: `${projectId}-v1`, projectId, name: `${project.title} ${versionName}`, versionNumber: '1.0.0', versionType: 'release',
        datePublished: '2026-12-20T00:00:00+00:00', downloads: 12000, gameVersions: [gameVersion], loaders: [loader],
        file: { filename: fileName, url: 'https://cdn.modrinth.com/data/preview/file', size: 1048576, sha1: '' },
      }],
    } as T
  }
  if (command === 'resource_install') {
    const projectId = String(request.projectId ?? '')
    const versionId = String(request.versionId ?? '')
    const kind = String(request.kind ?? '') as ResourceKind
    if (!projectId || !versionId || !['mod', 'shader', 'resourcepack', 'modpack'].includes(kind)) {
      throw new CoreCallError('INVALID_ARGUMENT', 'resource request is invalid')
    }
    const targetVersion = String(request.targetVersion ?? '')
    const gameVersion = String(request.gameVersion ?? '')
    const installedEntry = previewLoadVersions().java.find((item) => item.id === targetVersion)
    const loader = String(installedEntry?.loader || 'vanilla').toLowerCase()
    const project = previewResourceCatalog[kind]?.find((item) => item.id === projectId)
    const fileName = `${project?.slug ?? projectId}-${gameVersion}-${loader}${kind === 'modpack' ? '.mrpack' : '.zip'}`
    const entry: LibraryResource = {
      projectId, versionId, title: String(request.projectTitle ?? projectId), versionName: String(request.versionName ?? versionId),
      fileName, kind, gameVersion, targetVersion,
      iconUrl: String(request.projectIcon ?? ''), installedAt: Math.floor(Date.now() / 1000), size: 1048576, sha1: '',
      path: `browser-preview/.minecraft-Java/${kind === 'mod' ? 'mods' : kind === 'shader' ? 'shaderpacks' : kind === 'resourcepack' ? 'resourcepacks' : 'modpacks'}/${fileName}`,
    }
    const items = previewLoadResources().filter(
      (item) => !(item.kind === kind && (item.projectId === projectId || item.title === entry.title) && item.fileName !== fileName),
    ).filter((item) => !(item.kind === kind && item.fileName === fileName))
    previewSaveResources([entry, ...items])
    return { item: entry, path: entry.path } as T
  }
  if (command === 'resource_library') {
    const items = previewLoadResources().sort((left, right) => right.installedAt - left.installedAt)
    const counts = { mod: 0, shader: 0, resourcepack: 0, modpack: 0 }
    for (const item of items) counts[item.kind] += 1
    return { items, counts } as T
  }
  if (command === 'resource_remove') {
    const kind = String(request.kind ?? '')
    const fileName = String(request.fileName ?? '')
    const before = previewLoadResources()
    const after = before.filter((item) => !(item.kind === kind && item.fileName === fileName))
    if (after.length === before.length) {
      throw new CoreCallError('INVALID_ARGUMENT', '资源不存在')
    }
    previewSaveResources(after)
    return { removed: true, kind, fileName } as T
  }
  if (command === 'bedrock_cape_select') {
    const id = String(request.id ?? '')
    const custom = previewLoadCustomCapes()
    const builtinCapeIds = ['builtin-redstone', 'builtin-diamond', 'builtin-gold', 'builtin-emerald', 'builtin-amethyst', 'builtin-sakura']
    if (id && !builtinCapeIds.includes(id) && !custom.some((cape) => cape.id === id)) {
      throw new CoreCallError('CAPE_NOT_FOUND', '披风不存在')
    }
    const next = { ...current, capeId: id, bedrockCapeId: id }
    previewSaveConfig(next)
    return { config: next, bedrockCapeId: id, synced: true } as T
  }
  if (command === 'bedrock_skin_save') {
    const id = String(request.id ?? '').trim()
    if (!id) {
      const next = { ...current, bedrockSkinId: '' }
      previewSaveConfig(next)
      return { config: next, saved: false, cleared: true, synced: false } as T
    }
    const skin = [...fallbackSkins, ...previewLoadCustomSkins()].find((item) => item.id === id)
    if (!skin) {
      throw new CoreCallError('SKIN_NOT_FOUND', '皮肤不存在')
    }
    const next = { ...current, bedrockSkinId: id }
    previewSaveConfig(next)
    return { config: next, saved: true, synced: true, bedrockSkinId: id } as T
  }
  if (command === 'bedrock_addon_import') {
    throw new CoreCallError('NOT_SUPPORTED', '浏览器预览不支持导入本地附加包')
  }
  if (command === 'resource_import_files') {
    const paths = Array.isArray(request.paths) ? request.paths.map((item) => String(item)) : []
    if (paths.length === 0) throw new CoreCallError('INVALID_ARGUMENT', '请选择要导入的资源文件')
    const requested = String(request.kind ?? 'auto')
    const items = paths.map((raw, index) => {
      const fileName = raw.split(/[\\/]/).pop() || `file-${index}`
      const lower = fileName.toLowerCase()
      const kind: ResourceKind = requested !== 'auto' && ['mod', 'shader', 'resourcepack', 'modpack'].includes(requested)
        ? requested as ResourceKind
        : lower.endsWith('.jar') ? 'mod' : lower.endsWith('.mrpack') ? 'modpack' : lower.includes('shader') ? 'shader' : 'resourcepack'
      return { kind, fileName, title: fileName }
    })
    const existing = previewLoadResources()
    const entries = items.map((item) => ({
      projectId: '', versionId: '', title: item.title, versionName: '', fileName: item.fileName, kind: item.kind,
      gameVersion: '', targetVersion: current.selectedJavaVersion, iconUrl: '', installedAt: Math.floor(Date.now() / 1000), size: 0, sha1: '',
      path: `browser-preview/${item.kind}/${item.fileName}`,
    }))
    previewSaveResources([...entries, ...existing])
    return { imported: entries.length, items } as T
  }
  if (command.startsWith('lobby_')) {
    return (await previewLobbyCommand(command, request, {
      selectedVersionId: current.selectedJavaVersion,
      versions: previewLoadVersions().java,
    })) as T
  }
  if (command.startsWith('friend_')) {
    const versionList = previewLoadVersions().java
    try {
      return (await previewFriendCommand(command, request, {
        selectedVersionId: current.selectedJavaVersion,
        versions: versionList,
      })) as T
    } catch (cause) {
      throw new CoreCallError('FRIEND_ERROR', errorMessage(cause))
    }
  }
  if (command === 'terracotta_cancel') {
    return { cancelled: true } as T
  }
  if (command === 'terracotta_status') {
    const stored = canUseStorage() ? window.localStorage.getItem(PREVIEW_TERRACOTTA_KEY) : null
    if (stored) {
      return JSON.parse(stored) as T
    }
    return { installed: false, version: '0.4.2', running: false, port: 0, profile: '', room: '', phase: 'idle', profiles: [], license: 'AGPL-3.0-or-later', source: 'https://github.com/burningtnt/Terracotta' } as T
  }
  if (command === 'terracotta_install' || command === 'terracotta_start' || command === 'terracotta_join' || command === 'terracotta_reset' || command === 'terracotta_stop') {
    const previousRaw = canUseStorage() ? window.localStorage.getItem(PREVIEW_TERRACOTTA_KEY) : null
    const previous = previousRaw
      ? (JSON.parse(previousRaw) as TerracottaStatus)
      : { installed: false, version: '0.4.2', running: false, port: 0, profile: '', room: '', phase: 'idle', profiles: [], license: 'AGPL-3.0-or-later', source: 'https://github.com/burningtnt/Terracotta' }
    const next: TerracottaStatus = { ...previous }
    if (command === 'terracotta_install') {
      next.installed = true
      next.phase = next.running ? next.phase : 'waiting'
    } else if (!next.installed) {
      throw new CoreCallError('TERRACOTTA_START_FAILED', '陶瓦运行包尚未安装')
    } else if (command === 'terracotta_start' || command === 'terracotta_join') {
      const player = String(request.player ?? '').trim()
      const room = String(request.room ?? '').trim()
      if (!player || (command === 'terracotta_join' && !room)) {
        throw new CoreCallError('INVALID_ARGUMENT', 'player or room is invalid')
      }
      const roomCode = room || 'U/7K2M-9Q4X-W6RT-1D8P'
      next.running = true
      next.port = 38521
      next.profile = player
      next.room = roomCode
      next.phase = command === 'terracotta_join' ? 'guest-ok' : 'host-ok'
      next.url = command === 'terracotta_join' ? '127.0.0.1' : undefined
      next.type = command === 'terracotta_join' ? 2 : 1
      next.profiles = [{ name: player, kind: command === 'terracotta_join' ? 'LOCAL' : 'HOST', machine_id: 'preview' }]
      next.state = { room: { id: roomCode }, url: next.url, type: next.type }
    } else if (command === 'terracotta_reset') {
      next.running = true
      next.phase = 'waiting'
      next.room = ''
      next.profiles = []
      delete next.url
      delete next.type
      delete next.state
    } else if (command === 'terracotta_stop') {
      next.running = false
      next.phase = 'idle'
      next.port = 0
      next.room = ''
      next.profiles = []
      delete next.url
      delete next.type
      delete next.state
    }
    if (canUseStorage()) {
      window.localStorage.setItem(PREVIEW_TERRACOTTA_KEY, JSON.stringify(next))
    }
    return next as T
  }
  if (command === 'accounts_status') {
    return previewAccountsStatus(current) as T
  }
  if (command === 'microsoft_profile') {
    const status = previewAccountsStatus(current)
    return { profile: status.microsoft.profile, accounts: status } as T
  }
  if (command === 'microsoft_skin_apply') {
    const account = previewLoadAccount()
    if (!account) {
      throw new CoreCallError('MICROSOFT_ACCOUNT_REQUIRED', '请先登录微软账号')
    }
    const dataUrl = String(request.dataUrl ?? '')
    const model = String(request.model ?? 'wide')
    if (!/^data:image\/png;base64,[A-Za-z0-9+/=]+$/.test(dataUrl) || dataUrl.length > 1024 * 1024) {
      throw new CoreCallError('INVALID_ARGUMENT', '仅支持不超过 512 KB 的 64x64 或 64x32 PNG 皮肤')
    }
    if (model !== 'wide' && model !== 'slim') {
      throw new CoreCallError('INVALID_ARGUMENT', 'model must be wide or slim')
    }
    let profile = previewActiveMicrosoftProfile(account)
    profile = {
      ...profile,
      skin: {
        id: 'microsoft',
        name: account.name ?? 'Steve',
        model,
        face: dataUrl,
        texture: dataUrl,
        source: 'microsoft',
        sourceLabel: '微软账号',
        editable: false,
      },
    }
    previewSaveMicrosoftProfile(profile)
    return {
      profile,
      accounts: previewAccountsStatus(current),
      message: '已同步',
    } as T
  }
  if (command === 'microsoft_cape_apply') {
    const account = previewLoadAccount()
    if (!account) {
      throw new CoreCallError('MICROSOFT_ACCOUNT_REQUIRED', '请先登录微软账号')
    }
    const capeId = String(request.capeId ?? '')
    let profile = previewActiveMicrosoftProfile(account)
    if (capeId && !profile.capes.some((cape) => cape.id === capeId)) {
      throw new CoreCallError('MICROSOFT_CAPE_FAILED', '该正版披风不存在')
    }
    profile = {
      ...profile,
      activeCapeId: capeId,
      capes: profile.capes.map((cape) => ({ ...cape, active: cape.id === capeId })),
    }
    previewSaveMicrosoftProfile(profile)
    return {
      profile,
      accounts: previewAccountsStatus(current),
      message: capeId ? '已切换披风' : '已隐藏披风',
    } as T
  }
  if (command === 'account_begin_authorization') {
    if (!current.oauthClientId) {
      throw new CoreCallError('OAUTH_NOT_CONFIGURED', '微软登录不可用')
    }
    previewAuthorizationPolls = 0
    const redirect = 'http://localhost:53682'
    const authUrl =
      `https://login.microsoftonline.com/consumers/oauth2/v2.0/authorize?client_id=${encodeURIComponent(current.oauthClientId)}` +
      `&response_type=code&redirect_uri=${encodeURIComponent(redirect)}&response_mode=query` +
      `&scope=${encodeURIComponent('XboxLive.signin offline_access')}&state=preview-state` +
      `&code_challenge=preview-pkce-challenge&code_challenge_method=S256&prompt=select_account`
    return { authUrl, redirectUri: redirect, expiresIn: 300, browserOpened: true } as T
  }
  if (command === 'account_poll_authorization') {
    if (!current.oauthClientId) {
      throw new CoreCallError('OAUTH_NOT_CONFIGURED', '微软登录不可用')
    }
    previewAuthorizationPolls += 1
    if (previewAuthorizationPolls < 2) {
      return { status: 'pending' } as T
    }
    const saved = previewLoadSavedAccounts()
    const account: PreviewMicrosoftAccount = {
      id: `000000000000000000000000000000${String(saved.length + 1).padStart(2, '0')}`,
      name: saved.length === 0 ? 'Steve' : `Player${saved.length + 1}`,
      expiresAt: Math.floor(Date.now() / 1000) + 86400,
      skinUrl: '',
      xuid: '2535',
      skinFace: saved.length === 0 ? '' : `/skins/${['alex', 'ari', 'efe', 'kai', 'makena', 'noor', 'sunny', 'zuri'][(saved.length - 1) % 8]}.png`,
    }
    if (saved.length >= 10 && !saved.some((item) => item.id === account.id)) {
      throw new CoreCallError('MAX_ACCOUNTS', '最多支持10个账户管理')
    }
    previewSaveAccount(account)
    return { status: 'linked', account, accounts: previewAccountsStatus(current) } as T
  }
  if (command === 'account_cancel_authorization') {
    previewAuthorizationPolls = 0
    return { cancelled: true } as T
  }
  if (command === 'account_begin_microsoft') {
    if (!current.oauthClientId) {
      throw new CoreCallError('OAUTH_NOT_CONFIGURED', '微软登录不可用')
    }
    return {
      deviceCode: 'preview-device',
      userCode: 'ABCD-EFGH',
      verificationUri: 'https://microsoft.com/devicelogin',
      expiresIn: 900,
      interval: 1,
      message: '',
    } as T
  }
  if (command === 'account_poll_microsoft') {
    if (String(request.deviceCode ?? '') !== 'preview-device') {
      return { status: 'failed', message: '设备码已失效' } as T
    }
    if (!current.oauthClientId) {
      throw new CoreCallError('OAUTH_NOT_CONFIGURED', '微软登录不可用')
    }
    const account: MicrosoftAccount = {
      id: '00000000000000000000000000000001',
      name: 'Steve',
      expiresAt: Math.floor(Date.now() / 1000) + 86400,
      skinUrl: '',
      xuid: '2535',
    }
    previewSaveAccount(account)
    return { status: 'linked', account, accounts: previewAccountsStatus(current) } as T
  }
  if (command === 'account_signout') {
    previewSaveAccount(null)
    previewSaveMicrosoftProfile(null)
    return previewAccountsStatus(current) as T
  }
  if (command === 'account_switch') {
    const id = String(request.id ?? '')
    const target = previewLoadSavedAccounts().find((item) => item.id === id)
    if (!target) {
      throw new CoreCallError('ACCOUNT_NOT_FOUND', '账号不存在')
    }
    previewSaveAccount(target)
    previewSaveMicrosoftProfile(null)
    return { status: 'linked', account: target, accounts: previewAccountsStatus(current) } as T
  }
  if (command === 'account_remove') {
    const id = String(request.id ?? '')
    const saved = previewLoadSavedAccounts().filter((item) => item.id !== id)
    previewWriteSavedAccounts(saved)
    if (previewLoadAccount()?.id === id) {
      previewSaveAccount(null)
      previewSaveMicrosoftProfile(null)
    }
    return previewAccountsStatus(current) as T
  }
  if (command === 'java_install') {
    const baseId = String(request.id ?? '')
    const loader = String(request.loader ?? 'vanilla')
    let loaderVersion = String(request.loaderVersion ?? '')
    if (!baseId) {
      throw new CoreCallError('INVALID_ARGUMENT', 'id is invalid')
    }
    if (previewJavaInstallAbort) {
      throw new CoreCallError('INSTALL_BUSY', '已有安装任务正在进行')
    }
    if (loader !== 'vanilla' && !loaderVersion && ['fabric', 'quilt', 'forge', 'neoforge'].includes(loader)) {
      const catalog = previewLoaderCatalog(loader as JavaLoader, baseId)
      loaderVersion = catalog.find((item) => item.stable)?.version ?? catalog[0]?.version ?? ''
    }
    let aborted = false
    previewJavaInstallAbort = () => {
      aborted = true
    }
    try {
      const steps: Array<[string, number, string, number, number, number, number]> = [
        ['probing', 12, '获取版本清单', 12 * 1024 * 1024, 40 * 1024 * 1024, 0, 140],
        ['downloading', 34, '下载客户端', 40 * 1024 * 1024, 120 * 1024 * 1024, 2200 * 1024, 140],
        ['downloading', 66, '下载依赖库', 80 * 1024 * 1024, 120 * 1024 * 1024, 1800 * 1024, 140],
        ['checking', 86, '校验游戏文件', 120 * 1024 * 1024, 120 * 1024 * 1024, 0, 120],
        ['java', 95, '准备运行环境', 120 * 1024 * 1024, 120 * 1024 * 1024, 0, 120],
      ]
      for (const [phase, percent, label, downloaded, total, speed, delay] of steps) {
        await previewWait(delay)
        if (aborted) {
          throw new CoreCallError('CANCELLED', 'download cancelled')
        }
        previewEmitJavaProgress(baseId, phase, percent, label, downloaded, total, speed)
      }
      await previewWait(90)
      if (aborted) {
        throw new CoreCallError('CANCELLED', 'download cancelled')
      }
      previewEmitJavaProgress(baseId, 'done', 100, '安装完成', 120 * 1024 * 1024, 120 * 1024 * 1024, 0)
      const loaderTitles: Record<string, string> = { fabric: 'Fabric', quilt: 'Quilt', forge: 'Forge', neoforge: 'NeoForge' }
      const loaderTitle = loaderTitles[loader] ?? ''
      const id = loaderTitle && loaderVersion
        ? (loader === 'fabric' || loader === 'quilt' ? `${baseId}-${loaderTitle} ${loaderVersion}` : `${baseId}-${loaderTitle}_${loaderVersion}`)
        : baseId
      const list = previewLoadVersions()
      if (!previewVersionExists(list, 'java', id)) {
        list.java.unshift({
          id,
          edition: 'java',
          type: 'release',
          releaseTime: new Date().toISOString(),
          hasJar: true,
          loader,
          loaderVersion,
          mcVersion: baseId,
          modCount: 0,
        })
        previewSaveVersions(list)
      }
      return {
        id,
        version: id,
        edition: 'java',
        directory: `browser-preview/.minecraft-Java/versions/${id}`,
        libraries: 115,
        assets: 1,
        downloadedBytes: 120 * 1024 * 1024,
        verified: true,
        clientSha1: 'a'.repeat(40),
        loader,
        loaderVersion,
      } as T
    } finally {
      previewJavaInstallAbort = null
    }
  }
  if (command === 'java_install_cancel') {
    const active = previewJavaInstallAbort !== null
    if (previewJavaInstallAbort) {
      previewJavaInstallAbort()
    }
    return { cancelled: active, finished: true } as T
  }
  if (command === 'version_remove') {
    const edition = String(request.edition ?? '') as Edition
    const id = String(request.id ?? '')
    if (edition !== 'java' && edition !== 'bedrock') {
      throw new CoreCallError('INVALID_ARGUMENT', 'edition must be java or bedrock')
    }
    const list = previewLoadVersions()
    if (!previewVersionExists(list, edition, id)) {
      throw new CoreCallError('VERSION_NOT_FOUND', '所选版本已不存在')
    }
    list[edition] = list[edition].filter((item) => item.id !== id)
    previewSaveVersions(list)
    const next = { ...current }
    if (edition === 'java' && next.selectedJavaVersion === id) {
      next.selectedJavaVersion = ''
    }
    if (edition === 'bedrock' && next.selectedBedrockVersion === id) {
      next.selectedBedrockVersion = ''
    }
    previewSaveConfig(next)
    return { edition, id, removed: true, config: next } as T
  }
  if (command === 'version_hash') {
    const edition = String(request.edition ?? '') as Edition
    const id = String(request.id ?? '')
    const list = previewLoadVersions()
    if ((edition !== 'java' && edition !== 'bedrock') || !previewVersionExists(list, edition, id)) {
      throw new CoreCallError('VERSION_NOT_FOUND', '所选版本已不存在')
    }
    const entry = list[edition].find((item) => item.id === id)
    const runtimeManaged = edition === 'bedrock' && entry?.runtimeManaged === true
    const directInstall = edition === 'bedrock' && entry?.directInstall === true
    const javaSizes = {
      coreBytes: 48234496,
      versionBytes: 120748073,
      librariesBytes: 85232006,
      assetsBytes: 487086261,
      totalBytes: 693066340,
    }
    const bedrockSizes = runtimeManaged
      ? { coreBytes: 0, versionBytes: 0, librariesBytes: 0, assetsBytes: 0, totalBytes: 0 }
      : { coreBytes: 1288490188, versionBytes: 1288490188, librariesBytes: 0, assetsBytes: 0, totalBytes: 1288490188 }
    return {
      edition,
      id,
      file: `browser-preview/.minecraft-${edition === 'java' ? 'Java' : 'Bedrock'}/versions/${id}`,
      sha1: 'a'.repeat(40),
      bytes: 48234496,
      ...(edition === 'java' ? javaSizes : bedrockSizes),
      runtimeManaged,
      directInstall,
    } as T
  }
  if (command === 'java_detect') {
    const candidates = [
      { path: 'C:\\Users\\Administrator\\AppData\\Roaming\\.minecraft\\runtime\\java-runtime-epsilon\\bin\\java.exe', version: '25.0.1', major: 25 },
      { path: 'C:\\Users\\Administrator\\AppData\\Roaming\\.minecraft\\runtime\\jre-legacy\\bin\\java.exe', version: '1.8.0_51', major: 8 },
    ]
    const picked = candidates.find((item) => item.path.toLowerCase() === current.javaPath.trim().toLowerCase())
    const unavailable = current.javaPath.includes('missing')
    return {
      path: picked ? picked.path : current.javaPath || 'java',
      available: !unavailable,
      version: unavailable ? '' : picked ? picked.version : '21.0.8',
      major: unavailable ? 0 : picked ? picked.major : 21,
      raw: unavailable ? '' : `openjdk version "${picked ? picked.version : '21.0.8'}"`,
      source: unavailable ? 'none' : current.javaPath ? 'configured' : 'system',
      managed: false,
      candidates,
    } as T
  }
  if (command === 'java_skin_pack_save') {
    return { saved: true, model: String(request.model ?? 'wide') } as T
  }
  if (command === 'launch_cancel') {
    return { cancelled: true, pid: Number(request.pid ?? 0) } as T
  }
  if (command === 'launch_window_status') {
    return {
      pid: Number(request.pid ?? 0),
      edition: String(request.edition ?? 'java'),
      running: true,
      visible: previewLaunchVisibleAt > 0 && Date.now() >= previewLaunchVisibleAt,
      exited: false,
      title: '',
    } as T
  }
  if (command === 'launch_prepare') {
    const edition = String(request.edition ?? 'java') as Edition
    const selected = edition === 'java' ? current.selectedJavaVersion : current.selectedBedrockVersion
    if (!selected) {
      throw new CoreCallError('VERSION_NOT_SELECTED', '请先选择游戏版本')
    }
    const list = previewLoadVersions()
    if (!previewVersionExists(list, edition, selected)) {
      throw new CoreCallError('VERSION_NOT_FOUND', '所选版本已不存在')
    }
    if (edition === 'bedrock') {
      const status = previewAccountsStatus(current)
      if (!status.microsoft.linked) {
        throw new CoreCallError('MICROSOFT_ACCOUNT_REQUIRED', '请先登录微软账号')
      }
      let compatibility = previewCompatibility()
      if (!compatibility.compatible) {
        throw new CoreCallError('COMPATIBILITY_UNSUPPORTED', '当前设备不满足兼容层要求')
      }
      if (!compatibility.native && compatibility.updateAvailable) {
        previewAutoUpdateCompatibility(false)
        compatibility = previewCompatibility()
      }
      if (!compatibility.ready) {
        throw new CoreCallError('COMPATIBILITY_LAYER_REQUIRED', `需要先安装兼容层 ${compatibility.runtime.displayName}`)
      }
      return {
        edition: 'bedrock',
        version: selected,
        ready: true,
        launchable: true,
        requiresMicrosoftAccount: true,
        requiresCompatibilityLayer: compatibility.compatibilityRequired,
        compatibilityLayer: compatibility.runtime.displayName,
        compatibility,
        account: status.microsoft.account,
      } as T
    }
    return {
      edition: 'java',
      version: selected,
      ready: true,
      launchable: true,
      requiresMicrosoftAccount: false,
      javaReady: true,
      javaMajor: 21,
      requiredJavaMajor: 21,
      javaSource: current.javaPath ? 'configured' : 'managed',
      javaDownloaded: false,
      memoryMb: previewEffectiveMemory(current),
      memoryAuto: current.memoryAuto,
    } as T
  }
  if (command === 'java_prepare') {
    const selected = current.selectedJavaVersion
    if (!selected) {
      throw new CoreCallError('VERSION_NOT_SELECTED', '请先选择 Java 版本')
    }
    const customArgs = current.jvmArgs
      .match(/(?:[^\s"']+|"[^"]*"|'[^']*')+/g)
      ?.map((part) => part.replace(/^["']|["']$/g, ''))
      .filter(Boolean) ?? []
    const effectiveMemory = previewEffectiveMemory(current)
    return {
      executable: current.javaPath || 'ACL/runtimes/java/java-21/bin/java',
      args: ['-Xmx' + effectiveMemory + 'm', '-cp', `${selected}.jar`, ...customArgs, 'net.minecraft.client.main.Main'],
      workingDirectory: 'browser-preview/.minecraft-Java',
      version: selected,
      memoryMb: effectiveMemory,
      memoryAuto: current.memoryAuto,
      javaMajor: 21,
      requiredJavaMajor: 21,
      javaSource: current.javaPath ? 'configured' : 'managed',
      javaComponent: 'java-runtime-delta',
      javaDownloaded: false,
      classpath: [`${selected}.jar`],
    } as T
  }
  if (command === 'java_launch') {
    const selected = current.selectedJavaVersion
    if (!selected) {
      throw new CoreCallError('VERSION_NOT_SELECTED', '请先选择 Java 版本')
    }
    const quickPlayMultiplayer = typeof request.quickPlayMultiplayer === 'string' ? request.quickPlayMultiplayer : ''
    if (quickPlayMultiplayer && !/^(127\.0\.0\.1|localhost)(:\d{1,5})?$/.test(quickPlayMultiplayer)) {
      throw new CoreCallError('INVALID_ARGUMENT', '快捷加入地址无效')
    }
    if (canUseStorage()) {
      window.localStorage.setItem(
        'acl.preview.java-launch.v1',
        JSON.stringify({ version: selected, quickPlayMultiplayer, at: Date.now() }),
      )
    }
    previewRecordJavaLaunch(selected, previewLoadVersions().java)
    previewLaunchVisibleAt = Date.now() + 3600
    return { edition: 'java', version: selected, pid: 4242 } as T
  }
  if (command === 'bedrock_launch') {
    const selected = current.selectedBedrockVersion
    if (!selected) {
      throw new CoreCallError('VERSION_NOT_SELECTED', '请先选择基岩版版本')
    }
    if (!previewAccountsStatus(current).microsoft.linked) {
      throw new CoreCallError('MICROSOFT_ACCOUNT_REQUIRED', '请先登录微软账号')
    }
    const compatibility = previewCompatibility()
    if (!compatibility.compatible) {
      throw new CoreCallError('COMPATIBILITY_UNSUPPORTED', '当前设备不满足兼容层要求')
    }
    if (!compatibility.ready) {
      throw new CoreCallError('COMPATIBILITY_LAYER_REQUIRED', `需要先安装兼容层 ${compatibility.runtime.displayName}`)
    }
    previewRecordBedrockLaunch(selected)
    previewLaunchVisibleAt = Date.now() + 3600
    return {
      edition: 'bedrock',
      version: selected,
      pid: 4343,
      compatibilityMode: compatibility.mode,
      requiresCompatibilityLayer: compatibility.compatibilityRequired,
    } as T
  }
  if (command === 'version_export_modpack') {
    const edition = String(request.edition ?? 'java') as Edition
    const id = String(request.id ?? '')
    if (!id || !previewVersionExists(previewLoadVersions(), edition, id)) {
      throw new CoreCallError('VERSION_NOT_FOUND', '所选版本已不存在')
    }
    const clean = (value: unknown, fallback: string): string => {
      const text = typeof value === 'string' ? value.trim() : ''
      return text || fallback
    }
    const name = clean(request.name, id)
    const version = clean(request.version, '1.0.0')
    const safeName = name.replace(/[<>:"/\\|?*]/g, '_').replace(/[ .]+$/g, '') || 'modpack'
    const safeVersion = version.replace(/[<>:"/\\|?*]/g, '_').replace(/[ .]+$/g, '') || '1.0.0'
    const filename = `${safeName}-${safeVersion}.zip`
    return {
      path: `browser-preview/exports/${filename}`,
      filename,
      files: 14,
      bytes: 2864127,
    } as T
  }
  if (command === 'multiplayer_overview') {
    return previewMultiplayerOverview() as T
  }
  if (command === 'multiplayer_room_save') {
    return previewRoomSave(request as unknown as MultiplayerRoomInput) as T
  }
  if (command === 'multiplayer_room_remove') {
    return previewRoomRemove(String(request.id ?? '')) as T
  }
  if (command === 'multiplayer_friend_save') {
    return previewFriendSave(String(request.name ?? ''), String(request.note ?? '')) as T
  }
  if (command === 'multiplayer_friend_remove') {
    return previewFriendRemove(String(request.name ?? '')) as T
  }
  if (command === 'multiplayer_scan_lan') {
    const port = typeof request.port === 'number' ? request.port : 4445
    const timeoutMs = typeof request.timeoutMs === 'number' ? request.timeoutMs : 1200
    if (!Number.isInteger(port) || port < 1 || port > 65535) {
      throw new CoreCallError('INVALID_ARGUMENT', '端口需在 1 到 65535 之间')
    }
    if (!Number.isInteger(timeoutMs) || timeoutMs < 100 || timeoutMs > 5000) {
      throw new CoreCallError('INVALID_ARGUMENT', '扫描时长需在 100 到 5000 毫秒之间')
    }
    await new Promise((resolve) => window.setTimeout(resolve, 260))
    return {
      rooms: [
        {
          id: 'lan-127.0.0.1-54321',
          name: '小满的生存世界',
          motd: '小满的生存世界',
          edition: 'java',
          source: 'lan',
          host: '127.0.0.1',
          address: '127.0.0.1',
          port: 54321,
          visibility: 'lan',
          note: '',
          createdAt: 0,
          updatedAt: 0,
        },
      ],
      port,
      timeoutMs,
      multicastJoined: true,
      localAddress: '192.168.1.24',
    } as T
  }
  if (command === 'multiplayer_probe_stun') {
    const server = typeof request.server === 'string' && request.server ? request.server : 'stun.miwifi.com:3478'
    const timeoutMs = typeof request.timeoutMs === 'number' ? request.timeoutMs : 2500
    if (!/^[A-Za-z0-9.\-]+:\d{1,5}$/.test(server)) {
      throw new CoreCallError('INVALID_ARGUMENT', 'STUN 服务器地址格式应为 主机:端口')
    }
    if (!Number.isInteger(timeoutMs) || timeoutMs < 200 || timeoutMs > 8000) {
      throw new CoreCallError('INVALID_ARGUMENT', '探测超时需在 200 到 8000 毫秒之间')
    }
    await new Promise((resolve) => window.setTimeout(resolve, 220))
    return {
      server,
      mappedAddress: '203.0.113.24',
      mappedPort: 51234,
      localAddress: '192.168.1.24',
      localPort: 51234,
      latencyMs: 24,
    } as T
  }
  if (command === 'server_cores') {
    return {
      cores: [
        { id: 'vanilla', name: '原版 Vanilla', group: '原版与插件服', description: 'Mojang 官方服务端，最接近原版的生存体验', mods: false, plugins: false, loader: false },
        { id: 'paper', name: 'Paper', group: '原版与插件服', description: '高兼容插件服务端，性能优化完善', mods: false, plugins: true, loader: false },
        { id: 'fabric', name: 'Fabric', group: '模组服（加载器）', description: '轻量模组加载器，启动快、更新快', mods: true, plugins: false, loader: true },
        { id: 'forge', name: 'Forge', group: '模组服（加载器）', description: '经典模组加载器，模组生态最大', mods: true, plugins: false, loader: true },
        { id: 'neoforge', name: 'NeoForge', group: '模组服（加载器）', description: 'Forge 社区继任者，适合新版模组服', mods: true, plugins: false, loader: true },
        { id: 'velocity', name: 'Velocity', group: '群组代理', description: 'PaperMC 现代群组代理，连接多个子服', mods: false, plugins: true, loader: false },
      ],
    } as T
  }
  if (command === 'server_versions') {
    const coreId = String(request.core ?? 'vanilla')
    const mcVersion = String(request.mcVersion ?? '')
    if (coreId === 'fabric' || coreId === 'forge' || coreId === 'neoforge') {
      if (!mcVersion) return { core: coreId, mcVersion, loaderCore: true, versions: [] } as T
      return {
        core: coreId,
        mcVersion,
        loaderCore: true,
        versions: coreId === 'fabric'
          ? [{ version: '0.20.1', label: '0.20.1', stable: true }]
          : coreId === 'forge'
            ? [{ version: '68.0.4', label: `${mcVersion}-68.0.4`, stable: true }]
            : [{ version: '26.4.1.7-beta', label: '26.4.1.7-beta', stable: true }],
      } as T
    }
    return {
      core: coreId,
      mcVersion,
      loaderCore: false,
      versions: [
        { version: '26.4.1', label: '26.4.1', stable: true },
        { version: '1.21.11', label: '1.21.11', stable: true },
        { version: '1.21.4', label: '1.21.4', stable: true },
        { version: '1.20.6', label: '1.20.6', stable: true },
        { version: '1.20.1', label: '1.20.1', stable: true },
      ],
    } as T
  }
  if (command === 'server_inspect') {
    const coreId = String(request.core ?? 'vanilla')
    const mcVersion = String(request.mcVersion ?? '26.4.1')
    const version = String(request.version ?? '') || (coreId === 'fabric' ? '0.20.1' : coreId === 'forge' ? '68.0.4' : coreId === 'neoforge' ? '26.4.1.7-beta' : mcVersion)
    const loader = coreId === 'fabric' || coreId === 'forge' || coreId === 'neoforge'
    const id = loader ? `${coreId}-${mcVersion}-${version}` : `${coreId}-${mcVersion}`
    const kind = loader ? coreId : 'jar'
    return {
      id,
      installed: false,
      eulaAccepted: false,
      directory: `.minecraft-Java/servers/${id}`,
      info: {
        id, core: coreId, coreName: coreId === 'vanilla' ? 'Vanilla' : coreId, mcVersion, version, kind,
        javaMajor: mcVersion.startsWith('26.') ? 25 : 21, fileName: 'server.jar',
        downloadUrl: '', downloadSha1: '', downloadSha256: '',
        downloadSize: kind === 'jar' ? 55765464 : 0,
        installerUrl: loader ? 'https://example.invalid/installer.jar' : '',
        installerSize: loader ? 5508164 : 0, installerFileName: loader ? `${coreId}-installer.jar` : '', launchArgsFile: '',
      },
    } as T
  }
  if (command === 'server_install') {
    const inspected = await previewCall<ServerInspectResult>('server_inspect', request)
    await new Promise((resolve) => window.setTimeout(resolve, 500))
    const id = inspected.id
    return {
      id, kind: inspected.info.kind === 'jar' ? 'vanilla' : inspected.info.kind, core: inspected.info.core,
      coreName: inspected.info.coreName, mcVersion: inspected.info.mcVersion, loaderVersion: inspected.info.version,
      supported: true, directory: inspected.directory, jarInstalled: true, downloaded: true, jarPath: `${inspected.directory}/server.jar`,
      jarBytes: inspected.info.downloadSize || 55765464, eulaAccepted: inspected.eulaAccepted, configPath: `${inspected.directory}/server.properties`,
      eulaPath: `${inspected.directory}/eula.txt`, running: false, pid: null, startedAt: null, port: 25565,
      localAddress: '127.0.0.1', address: '127.0.0.1:25565',
      properties: { port: 25565, motd: 'A Minecraft Server', maxPlayers: 20, viewDistance: 10, simulationDistance: 10, difficulty: 'easy', gamemode: 'survival', onlineMode: true, pvp: true, allowNether: true, whiteList: false, levelName: 'world' },
      logPath: `${inspected.directory}/logs/acl-console.log`, logTail: '', backups: [], requiredJavaMajor: inspected.info.javaMajor,
      backupRetention: 5, directoryBytes: inspected.info.downloadSize, serverDirectory: inspected.directory, info: inspected.info,
    } as T
  }
  if (command === 'server_list') {
    return { servers: [] } as T
  }
  if (command === 'server_status') {
    return previewServerStatus(String(request.id ?? '')) as T
  }
  if (command === 'server_prepare') {
    const id = String(request.id ?? '')
    previewRequireJavaVersion(id)
    if (previewServerKind(id) !== 'vanilla') {
      throw new CoreCallError('SERVER_LOADER_UNSUPPORTED', 'Fabric、Forge、NeoForge 与 Quilt 服务端将在后续版本接入')
    }
    await new Promise((resolve) => window.setTimeout(resolve, 220))
    const servers = previewLoadServers()
    const record = previewServerRecord(servers, id)
    const downloaded = !record.jarInstalled
    record.jarInstalled = true
    servers[id] = record
    previewSaveServers(servers)
    return { ...previewBuildServerStatus(id, record), downloaded } as T
  }
  if (command === 'server_configure') {
    return previewServerConfigure(request as unknown as ServerConfigureInput) as T
  }
  if (command === 'server_start') {
    const id = String(request.id ?? '')
    previewRequireJavaVersion(id)
    if (previewServerKind(id) !== 'vanilla') {
      throw new CoreCallError('SERVER_LOADER_UNSUPPORTED', 'Fabric、Forge、NeoForge 与 Quilt 服务端将在后续版本接入')
    }
    const servers = previewLoadServers()
    const record = previewServerRecord(servers, id)
    if (record.running) {
      throw new CoreCallError('SERVER_ALREADY_RUNNING', '服务端已经在运行中')
    }
    if (!record.eulaAccepted && !request.acceptEula) {
      throw new CoreCallError('EULA_NOT_ACCEPTED', '需要先同意 Minecraft EULA 并保存配置')
    }
    record.eulaAccepted = true
    record.jarInstalled = true
    await new Promise((resolve) => window.setTimeout(resolve, 200))
    record.running = true
    record.pid = 4400 + previewIdCounter++
    record.startedAt = Math.floor(Date.now() / 1000)
    record.logTail = [
      `[12:00:00] [Server thread/INFO]: Starting minecraft server version ${id}`,
      '[12:00:00] [Server thread/INFO]: Loading properties',
      `[12:00:00] [Server thread/INFO]: Starting Minecraft server on *:${record.properties.port}`,
      '[12:00:01] [Server thread/INFO]: Preparing level "' + record.properties.levelName + '"',
      '[12:00:01] [Server thread/INFO]: Done (0.842s)! For help, type "help"',
    ].join('\n')
    servers[id] = record
    previewSaveServers(servers)
    return { ...previewBuildServerStatus(id, record), backup: null } as T
  }
  if (command === 'server_stop') {
    const id = String(request.id ?? '')
    previewRequireJavaVersion(id)
    const servers = previewLoadServers()
    const record = previewServerRecord(servers, id)
    if (!record.running) {
      throw new CoreCallError('SERVER_NOT_RUNNING', '服务端当前没有运行')
    }
    const pid = record.pid
    record.running = false
    record.pid = null
    record.logTail = `${record.logTail}\n[12:05:00] [Server thread/INFO]: Stopping the server`.trim()
    servers[id] = record
    previewSaveServers(servers)
    return { id, pid, stopped: true } as T
  }
  if (command === 'server_backup') {
    const id = String(request.id ?? '')
    previewRequireJavaVersion(id)
    const servers = previewLoadServers()
    const record = previewServerRecord(servers, id)
    const now = Date.now()
    const seconds = Math.floor(now / 1000)
    const backup: ServerBackup = {
      name: `backup-${seconds}-${previewIdCounter++}.tar`,
      bytes: 7340032,
      path: `ACL/.minecraft-Java/servers/${id}/backups/backup-${seconds}.tar`,
      files: 12,
      createdAt: seconds,
    }
    record.backups = [backup, ...record.backups].slice(0, 5)
    servers[id] = record
    previewSaveServers(servers)
    return { id, created: true, backup, backups: record.backups } as T
  }
  if (command === 'java_verify') {
    const id = String(request.id ?? '')
    return {
      id,
      healthy: true,
      checked: true,
      missing: 0,
      corrupt: 0,
      issues: [],
    } as T
  }
  if (command === 'version_repair') {
    const id = String(request.id ?? '')
    return {
      id,
      repaired: false,
      healthy: true,
      checked: 0,
      repairedFiles: 0,
      issues: [],
      summary: { id, verified: true },
    } as T
  }
  if (command === 'java_ensure') {
    const version = String(request.id ?? current.selectedJavaVersion ?? '')
    if (!version) {
      throw new CoreCallError('VERSION_NOT_SELECTED', '请先选择 Java 版本')
    }
    return {
      version,
      major: 21,
      requiredMajor: 21,
      executable: 'ACL/runtimes/java/java-21/bin/java',
      source: 'managed',
      javaVersion: '21.0.8',
      component: 'java-runtime-delta',
      downloaded: false,
      reused: true,
      managed: true,
    } as T
  }
  if (command === 'java_diagnose') {
    return previewBuildDiagnosis(
      current,
      typeof request.id === 'string' ? request.id : undefined,
      typeof request.exitCode === 'number' ? request.exitCode : 0,
    ) as T
  }
  if (command === 'java_repair') {
    return previewRepairJava(
      current,
      typeof request.id === 'string' ? request.id : undefined,
      typeof request.exitCode === 'number' ? request.exitCode : 0,
    ) as T
  }
  if (command === 'mods_scan') {
    return previewModsScan() as T
  }
  if (command === 'world_backups') {
    return {
      directory: 'ACL/.minecraft-Java/saves',
      exists: true,
      worlds: previewLoadWorldBackups(),
      backupRetention: 5,
    } as T
  }
  if (command === 'world_backup') {
    const world = String(request.world ?? '')
    const worlds = previewLoadWorldBackups()
    const found = worlds.find((item) => item.name === world)
    if (!found) {
      throw new CoreCallError('WORLD_NOT_FOUND', '存档不存在')
    }
    const seconds = Math.floor(Date.now() / 1000)
    const backup: WorldBackupEntry = {
      name: `backup-${seconds}-${previewIdCounter++}.tar`,
      bytes: 7340032,
      createdAt: seconds,
    }
    found.backups = [backup, ...found.backups].slice(0, 5)
    previewSaveWorldBackups(worlds)
    return { world, created: true, backup, backups: found.backups } as T
  }
  if (command === 'world_restore') {
    const world = String(request.world ?? '')
    const backup = String(request.backup ?? '')
    const worlds = previewLoadWorldBackups()
    const found = worlds.find((item) => item.name === world)
    if (!found || !found.backups.some((item) => item.name === backup)) {
      throw new CoreCallError('WORLD_RESTORE_FAILED', '备份文件不存在')
    }
    return { world, backup, restored: true } as T
  }
  throw new CoreCallError('UNKNOWN_METHOD', `未知请求 ${command}`)
}

const coreErrorMessageMap: Record<string, string> = {
  'core is not initialized': '核心尚未初始化',
  'targetVersion is invalid': '目标版本无效',
  'projectId is invalid': '资源标识无效',
  'versionId is invalid': '资源版本无效',
  'kind is invalid': '资源类型无效',
  'gameVersion is invalid': '游戏版本无效',
  'id must be a valid version id': '版本标识无效',
  'download URL is not allowed': '下载地址不受支持',
  'failed to create download directory': '无法创建下载目录',
  'Java runtime is not available': '未找到可用的 Java 运行环境',
}

const coreErrorCodeMessages: Record<string, string> = {
  NOT_INITIALIZED: '核心尚未初始化',
  INVALID_ARGUMENT: '请求参数无效',
  NETWORK_ERROR: '网络请求失败，请检查网络或切换下载源',
  NETWORK_UNAVAILABLE: '当前无网络',
  DOWNLOAD_FAILED: '下载失败，请检查网络或切换下载源',
  HASH_MISMATCH: '文件校验失败，请重试',
  DIRECTORY_CREATE_FAILED: '无法创建目录',
  FILE_ERROR: '文件读写失败',
  CANCELLED: '已取消',
  INSTALL_BUSY: '已有安装任务正在进行',
  JAVA_NOT_FOUND: '未找到可用的 Java 运行环境',
  VERSION_NOT_SELECTED: '请先选择游戏版本',
  VERSION_METADATA_INVALID: '版本文件缺失或损坏，请在工具检测中修复',
  FILES_INCOMPLETE: '版本文件不完整，请在工具检测中修复',
  COMPATIBILITY_LAYER_REQUIRED: '需要先安装兼容层',
  BEDROCK_INSTALL_FAILED: '基岩版安装失败，请根据错误提示处理后重试',
  BEDROCK_PACKAGE_NOT_FOUND: '当前版本暂无可用的安装包下载地址',
}

const corePhaseLabelsEn: Record<string, string> = {
  preparing: 'Preparing',
  checking: 'Checking',
  resolving: 'Resolving files',
  downloading: 'Downloading',
  extracting: 'Extracting',
  installing: 'Installing',
  verifying: 'Verifying files',
  repairing: 'Repairing files',
  launching: 'Launching',
  updated: 'Updated',
  failed: 'Update failed',
}

function localizeProgressLabel(label: string, phase: string): string {
  if (launcherLanguage.value === 'en_us') {
    const trimmed = label.trim()
    if (trimmed) {
      const translated = translateText(trimmed, 'en_us')
      if (!/[\u4e00-\u9fff]/.test(translated)) {
        return translated
      }
    }
    return corePhaseLabelsEn[phase] ?? 'Working'
  }
  const trimmed = label.trim()
  if (launcherLanguage.value === 'zh_tw' && trimmed) {
    return translateText(trimmed, 'zh_tw')
  }
  return trimmed
}

const coreErrorCodeMessagesEn: Record<string, string> = {
  NOT_INITIALIZED: 'The launcher core is not ready yet',
  INVALID_ARGUMENT: 'Invalid request',
  NETWORK_ERROR: 'Network request failed. Check your connection or switch download source.',
  NETWORK_UNAVAILABLE: 'No network connection',
  DOWNLOAD_FAILED: 'Download failed. Check your connection or switch download source.',
  HASH_MISMATCH: 'File verification failed. Please try again.',
  DIRECTORY_CREATE_FAILED: 'Could not create the folder',
  FILE_ERROR: 'Could not read or write the file',
  CANCELLED: 'Cancelled',
  INSTALL_BUSY: 'Another install task is already running',
  JAVA_NOT_FOUND: 'No usable Java runtime was found',
  VERSION_NOT_SELECTED: 'Select a game version first',
  VERSION_METADATA_INVALID: 'Version files are missing or damaged. Repair them in Tools.',
  FILES_INCOMPLETE: 'Version files are incomplete. Repair them in Tools.',
  COMPATIBILITY_LAYER_REQUIRED: 'Install the compatibility layer first',
  CONTENT_REJECTED: 'The content contains prohibited words',
  FRIEND_NOT_LOGGED_IN: 'Sign in to your ACL account first',
  ROOM_NOT_FOUND: 'The room or server no longer exists',
  FRIEND_NOT_FOUND: 'That friend could not be found',
  FRIEND_ERROR: 'Friend operation failed',
  SKIN_NOT_FOUND: 'The skin could not be found',
  CAPE_NOT_FOUND: 'The cape could not be found',
  VERSION_NOT_FOUND: 'The game version is not installed',
  MICROSOFT_ACCOUNT_REQUIRED: 'Sign in with your Microsoft account first',
  BEDROCK_PACKAGE_NOT_FOUND: 'No official installer is available for this version',
  BEDROCK_INSTALL_FAILED: 'Bedrock installation failed. Follow the message shown and try again.',
  RESOURCE_STORAGE_FAILED: 'Could not save resource records',
  FILES_CORRUPT: 'Game files are damaged. Repair them in Tools.',
  FILES_MISSING: 'Game files are missing. Repair them in Tools.',
  METADATA_CORRUPT: 'Version metadata is damaged. Repair it in Tools.',
  METADATA_MISSING: 'Version metadata is missing. Repair it in Tools.',
  CONFIG_INVALID: 'The configuration file is invalid',
  CONFIG_WRITE_FAILED: 'Could not save settings',
  DIR_CREATE_FAILED: 'Could not create the folder',
  DISK_SPACE_LOW: 'Not enough disk space',
  DISK_SPACE_TIGHT: 'Disk space is running low',
  EULA_NOT_ACCEPTED: 'Accept the Minecraft EULA to continue',
  LAUNCH_FAILED: 'The game failed to start. Check the crash report for details.',
  LOADER_INSTALL_FAILED: 'Loader installation failed. Check your network and try again.',
  MEMORY_TOO_HIGH: 'Allocated memory is too high for this computer',
  MEMORY_TOO_LOW: 'Allocated memory is too low to start the game',
  MICROSOFT_AUTH_FAILED: 'Microsoft sign-in failed. Please try again.',
  OAUTH_NOT_CONFIGURED: 'Microsoft sign-in is unavailable in this build',
  PORT_UNAVAILABLE: 'The required network port is already in use',
  BEDROCK_NOT_INSTALLED: 'Bedrock Edition is not installed',
  COMPATIBILITY_INSTALL_FAILED: 'Could not install the compatibility layer',
  COMPATIBILITY_UNSUPPORTED: 'This computer does not support Bedrock compatibility mode',
  JAVA_RUNTIME_DOWNLOAD_FAILED: 'Could not download the Java runtime',
  JAVA_RUNTIME_METADATA_INVALID: 'Java runtime information is invalid',
  JAVA_RUNTIME_MISSING: 'The Java runtime is missing',
  JAVA_RUNTIME_UNAVAILABLE: 'No compatible Java runtime is available',
  JAVA_RUNTIME_VERIFY_FAILED: 'Java runtime verification failed',
  JAVA_PATH_MISMATCH: 'The selected Java does not match this game version',
  FRIEND_AUTH_FAILED: 'ACL account verification failed. Sign in again.',
  FRIEND_ACCOUNT_NOT_FOUND: 'That ACL account does not exist',
  FRIEND_ALREADY_ADDED: 'That user is already your friend',
  FRIEND_GAME_NOT_RUNNING: 'The game is not running yet',
  FRIEND_INVITE_NOT_FOUND: 'The invitation has expired or does not exist',
  FRIEND_JOIN_REQUEST_NOT_FOUND: 'The join request no longer exists',
  FRIEND_NOT_FRIEND: 'That user is not your friend',
  FRIEND_REQUEST_EXISTS: 'A friend request is already pending',
  FRIEND_REQUEST_NOT_FOUND: 'The friend request no longer exists',
  FRIEND_ROOM_REQUIRED: 'Create or join a room first',
  FRIEND_SELF: 'You cannot add yourself',
  FRIEND_STORAGE_FAILED: 'Could not save friend data',
  LOBBY_STORAGE_FAILED: 'Could not save lobby data',
  MULTIPLAYER_STORAGE_FAILED: 'Could not save multiplayer data',
  INTERNAL_ERROR: 'Internal error. Please restart the launcher and try again.',
  CORE_ERROR: 'Operation failed. Please try again.',
}

function localizeCoreMessage(code: string, message: string): string {
  const trimmed = message.trim()
  if (launcherLanguage.value === 'en_us') {
    if (!trimmed) {
      return coreErrorCodeMessagesEn[code] ?? 'Operation failed. Please try again.'
    }
    if (!/[\u4e00-\u9fff]/.test(trimmed)) {
      return trimmed
    }
    const translated = translateText(trimmed, 'en_us')
    if (!/[\u4e00-\u9fff]/.test(translated)) {
      return translated
    }
    return coreErrorCodeMessagesEn[code] ?? 'Operation failed. Please try again.'
  }
  if (!trimmed) {
    return coreErrorCodeMessages[code] ?? '操作失败，请稍后重试'
  }
  if (/[\u4e00-\u9fff]/.test(trimmed)) {
    if (launcherLanguage.value === 'zh_tw') {
      return translateText(trimmed, 'zh_tw')
    }
    return trimmed
  }
  const direct = coreErrorMessageMap[trimmed]
  if (direct) {
    return direct
  }
  if (trimmed.toLowerCase().includes('curl') || trimmed.toLowerCase().includes('network')) {
    return '网络请求失败，请检查网络或切换下载源'
  }
  const fallback = coreErrorCodeMessages[code] ?? '操作失败，请稍后重试'
  if (trimmed && trimmed !== code) {
    return `${fallback}（${trimmed}）`
  }
  return fallback
}

async function callCore<T>(command: string, request: Record<string, unknown> = {}): Promise<T> {
  if (!isTauriRuntime()) {
    bridgeMode.value = 'browser'
    return previewCall<T>(command, request)
  }
  bridgeMode.value = 'tauri'
  let envelope: CoreEnvelope<T>
  try {
    envelope = await invoke<CoreEnvelope<T>>(command, { request })
  } catch (cause) {
    if (!isOnline.value) {
      throw new CoreCallError('NETWORK_UNAVAILABLE', '当前无网络')
    }
    const rawMessage = cause instanceof Error ? cause.message : String(cause ?? '')
    throw new CoreCallError('CORE_ERROR', localizeCoreMessage('CORE_ERROR', rawMessage))
  }
  if (!envelope.ok || envelope.data === null) {
    const code = envelope.error?.code ?? 'CORE_ERROR'
    throw new CoreCallError(code, localizeCoreMessage(code, envelope.error?.message ?? ''))
  }
  return envelope.data
}

export interface RemoteTextResult {
  url: string
  status: number
  body: string
}

export async function fetchRemoteText(url: string): Promise<RemoteTextResult> {
  if (!isTauriRuntime()) {
    const response = await fetch(url, { cache: 'no-store' })
    if (!response.ok) {
      throw new CoreCallError(`WEB_FETCH_HTTP_${response.status}`, `来源返回状态 ${response.status}`)
    }
    return { url: response.url || url, status: response.status, body: await response.text() }
  }
  return callCore<RemoteTextResult>('web_fetch', { url })
}

export async function refreshVersions(edition: Edition = config.value.edition): Promise<void> {
  const result = await callCore<{ edition: Edition; versions: VersionEntry[]; selected: string }>('versions_list', { edition })
  versions.value = { ...versions.value, [edition]: result.versions }
  if (edition === 'java') {
    config.value.selectedJavaVersion = result.selected
  } else {
    config.value.selectedBedrockVersion = result.selected
  }
  if (!result.selected && result.versions.length > 0) {
    try {
      await selectVersion(edition, result.versions[0].id)
    } catch {
      return
    }
  }
}

export async function refreshAccounts(): Promise<void> {
  accounts.value = await callCore<AccountsStatus>('accounts_status')
}

function previewUpdateResult(channel: UpdateChannel): AppUpdateResult {
  const currentVersion = bootstrapInfo.value?.version ?? ''
  const offline = !isOnline.value
  if (offline) {
    return updateResult('offline', channel, currentVersion, { message: '当前无网络' })
  }
  let available = false
  if (canUseStorage()) {
    available = window.localStorage.getItem('acl.preview.updateAvailable') === '1'
  }
  if (available) {
    return updateResult('update-available', channel, currentVersion, {
      latestVersion: channel === 'beta' ? '0.1.0-beta.1' : '0.1.0',
      notes: channel === 'beta' ? '测试通道预览' : '问题修复',
      publishedAt: '2026-12-20',
      message: channel === 'beta' ? '发现新版本 0.1.0-beta.1' : '发现新版本 0.1.0',
    })
  }
  return updateResult('up-to-date', channel, currentVersion, {
    latestVersion: currentVersion,
    publishedAt: '2026-12-20',
    message: '当前已是最新版本',
  })
}

export async function checkAppUpdate(
  channel?: UpdateChannel,
  options: { openDialog?: boolean; reason?: 'available' | 'feedback' } = {},
): Promise<AppUpdateResult> {
  const target = channel ?? config.value.updateChannel ?? 'stable'
  if (appUpdateCheckTask) {
    if (appUpdateCheckChannel === target) {
      const existing = await appUpdateCheckTask.catch(() => null)
      if (existing && existing.channel === target) {
        if (existing.status === 'update-available' && options.openDialog !== false) {
          updateDialogReason.value = options.reason ?? 'available'
          updateDialogOpen.value = true
        }
        return existing
      }
    } else {
      await appUpdateCheckTask.catch(() => null)
    }
  }
  if (appUpdateCheckTask) {
    if (appUpdateCheckChannel === target) {
      return appUpdate.value ?? previewUpdateResult(target)
    }
    await appUpdateCheckTask.catch(() => null)
  }
  appUpdateChecking.value = true
  appUpdateCheckChannel = target
  const checking = updateResult('checking', target, bootstrapInfo.value?.version ?? '', {
    message: '正在检查更新',
  })
  appUpdate.value = checking
  const task = (async (): Promise<AppUpdateResult> => {
    try {
      if (isTauriRuntime() && !isOnline.value) {
        await refreshNetworkStatus(true)
      }
      if (!isOnline.value) {
        const offline = updateResult('offline', target, bootstrapInfo.value?.version ?? '', { message: '当前无网络' })
        appUpdate.value = offline
        return offline
      }
      const result = isTauriRuntime()
        ? await runUpdateCheck(
            target,
            bootstrapInfo.value?.version ?? '',
            bootstrapInfo.value?.platform ?? '',
            async (url: string) => {
              const response = await invoke<{ status: number; body: string }>('http_get_text', { url })
              const status = Number(response?.status) || 0
              return {
                status,
                ok: status >= 200 && status < 300,
                async json() {
                  return JSON.parse(String(response?.body ?? ''))
                },
              }
            },
          )
        : previewUpdateResult(target)
      appUpdate.value = result
      if (result.status === 'update-available' && options.openDialog !== false) {
        updateDialogReason.value = options.reason ?? 'available'
        updateDialogOpen.value = true
      }
      return result
    } finally {
      appUpdateChecking.value = false
      appUpdateCheckTask = null
      appUpdateCheckChannel = null
    }
  })()
  appUpdateCheckTask = task
  return task
}

async function hydrateSecondaryState(): Promise<void> {
  const [compatResult, friendResult] = await Promise.all([
    callCore<BedrockCompatibility>('bedrock_compatibility').catch((): BedrockCompatibility | null => null),
    callCore<FriendsOverview>('friend_overview').catch((): FriendsOverview => emptyFriendsOverview()),
  ])
  bedrockCompatibility.value = compatResult
  friendsOverview.value = friendResult
  if (compatResult && compatResult.compatible && compatResult.installed && !compatResult.native) {
    void autoUpdateBedrockRuntime(false)
  }
}

export async function refreshSystemMemory(): Promise<void> {
  if (!isTauriRuntime()) {
    return
  }
  try {
    const info = await callCore<{ memoryTotalMb?: number; memoryAvailableMb?: number; memoryRecommendedMb?: number }>('system_info')
    if (!bootstrapInfo.value) {
      return
    }
    bootstrapInfo.value = {
      ...bootstrapInfo.value,
      memoryTotalMb: info.memoryTotalMb ?? bootstrapInfo.value.memoryTotalMb,
      memoryAvailableMb: info.memoryAvailableMb ?? bootstrapInfo.value.memoryAvailableMb,
      memoryRecommendedMb: info.memoryRecommendedMb ?? bootstrapInfo.value.memoryRecommendedMb,
    }
  } catch {
    return
  }
}

export async function initAcl(): Promise<void> {
  initError.value = null
  try {
    if (!isTauriRuntime()) {
      bridgeMode.value = 'browser'
    } else {
      ensureBedrockEventBridge()
    }
    const boot = await callCore<BootstrapData>('app_bootstrap')
    bootstrapInfo.value = boot
    config.value = { ...defaultConfig, ...boot.config }
    config.value.edition = resolveStartupEdition(config.value)
    if (isTauriRuntime()) {
      void refreshNetworkStatus(true)
      void syncWindowBehavior(config.value.minimizeOnClose)
    }
    const [skinResult, capeResult, accountResult, javaList, bedrockList] = await Promise.all([
      callCore<{ skins: SkinInfo[]; selected: string }>('skins_list'),
      callCore<OfflineCapeState>('capes_list'),
      callCore<AccountsStatus>('accounts_status'),
      callCore<{ versions: VersionEntry[]; selected: string }>('versions_list', { edition: 'java' }),
      callCore<{ versions: VersionEntry[]; selected: string }>('versions_list', { edition: 'bedrock' }),
    ])
    skins.value = skinResult.skins.length > 0 ? skinResult.skins : fallbackSkins
    config.value.skinId = skinResult.selected
    const initialSkin = skins.value.find((skin) => skin.id === skinResult.selected)
    if (initialSkin) {
      void saveJavaSkinPackForSkin(initialSkin)
    }
    offlineCapes.value = capeResult.capes
    offlineCapeSelected.value = capeResult.selected
    config.value.capeId = capeResult.selected
    accounts.value = accountResult
    if (!accountResult.microsoft.linked) {
      accountGroup.value = 'offline'
    }
    versions.value = { java: javaList.versions, bedrock: bedrockList.versions }
    config.value.selectedJavaVersion = javaList.selected
    config.value.selectedBedrockVersion = bedrockList.selected
    if (!config.value.selectedJavaVersion && javaList.versions.length > 0) {
      try {
        await selectVersion('java', javaList.versions[0].id)
      } catch {
        config.value.selectedJavaVersion = ''
      }
    }
    if (!config.value.selectedBedrockVersion && bedrockList.versions.length > 0) {
      try {
        await selectVersion('bedrock', bedrockList.versions[0].id)
      } catch {
        config.value.selectedBedrockVersion = ''
      }
    }
    await Promise.race([
      Promise.allSettled([
        hydrateSecondaryState(),
        detectJava(),
        (async () => {
          const online = await refreshNetworkStatus(true)
          if (online) {
            await beginSkinLibraryPrefetch()
          }
        })(),
      ]),
      new Promise<void>((resolve) => {
        window.setTimeout(resolve, 4000)
      }),
    ])
    ready.value = true
    if (config.value.autoCheckUpdates) {
      void checkAppUpdate()
    }
  } catch (cause) {
    initError.value = errorMessage(cause)
    ready.value = true
  }
}

export async function notifyAppReady(): Promise<void> {
  if (!isTauriRuntime()) {
    return
  }
  await invoke('app_ready').catch(() => undefined)
}

const PREVIEW_WALLPAPER_KEY = 'acl.preview.customWallpaper'
export const customWallpaper = ref('')

function previewWallpaperValid(value: unknown): value is string {
  return typeof value === 'string' && (value === '' || previewValidBackground(value))
}

export async function loadCustomWallpaper(): Promise<string> {
  let wall = ''
  if (!isTauriRuntime()) {
    try {
      const parsed = JSON.parse(window.localStorage.getItem(PREVIEW_WALLPAPER_KEY) || '""')
      if (previewWallpaperValid(parsed)) wall = parsed
    } catch {
      wall = ''
    }
  } else {
    try {
      const loaded = await invoke<string | null>('wallpaper_load')
      if (previewWallpaperValid(loaded)) wall = loaded
    } catch {
      wall = ''
    }
    // Migrate an old wallpaper stored inside core config to the standalone file.
    if (!wall && config.value.backgroundImage && previewValidBackground(config.value.backgroundImage)) {
      const legacy = config.value.backgroundImage
      try {
        await invoke<boolean>('wallpaper_save', { data: legacy })
        wall = legacy
        void updateConfig({ backgroundImage: '' }).catch(() => undefined)
      } catch {
        wall = legacy
      }
    }
  }
  customWallpaper.value = wall
  return wall
}

export async function saveCustomWallpaper(data: string): Promise<void> {
  if (!previewValidBackground(data) && data !== '') {
    throw new CoreCallError('INVALID_ARGUMENT', 'backgroundImage must be a PNG, JPEG or WebP data URL up to 2 MB')
  }
  if (!isTauriRuntime()) {
    if (data) {
      window.localStorage.setItem(PREVIEW_WALLPAPER_KEY, JSON.stringify(data))
    } else {
      window.localStorage.removeItem(PREVIEW_WALLPAPER_KEY)
    }
    customWallpaper.value = data
    return
  }
  if (!data) {
    await invoke<boolean>('wallpaper_clear')
    customWallpaper.value = ''
    return
  }
  await invoke<boolean>('wallpaper_save', { data })
  customWallpaper.value = data
}

export async function clearCustomWallpaper(): Promise<void> {
  await saveCustomWallpaper('')
}

export async function getLobbyRoomPolicy(roomCode: string): Promise<{ roomCode: string; premiumOnly: boolean; shared: boolean }> {
  return callCore<{ roomCode: string; premiumOnly: boolean; shared: boolean }>('lobby_room_policy_get', { roomCode })
}

export async function setLobbyRoomPolicy(roomCode: string, premiumOnly: boolean): Promise<{ roomCode: string; premiumOnly: boolean; shared: boolean }> {
  return callCore<{ roomCode: string; premiumOnly: boolean; shared: boolean }>('lobby_room_policy_set', { roomCode, premiumOnly })
}

export async function updateConfig(
  patch: Partial<
    Pick<
      AclConfig,
      | 'offlineUsername'
      | 'memoryMb'
      | 'memoryAuto'
      | 'javaPath'
      | 'jvmArgs'
      | 'gameArgs'
      | 'autoDownloadJava'
      | 'disableJavaLaunchWrapper'
      | 'disableLwjglUnsafeAgent'
      | 'useHighPerformanceGpu'
      | 'gameLanguage'
      | 'versionIsolation'
      | 'versionIsolationMode'
      | 'processPriority'
      | 'downloadSpeedLimitKbps'
      | 'showSnapshots'
      | 'minimizeOnLaunch'
      | 'minimizeOnClose'
      | 'windowMode'
      | 'windowWidth'
      | 'windowHeight'
      | 'bedrockWindowMode'
      | 'bedrockWindowWidth'
      | 'bedrockWindowHeight'
      | 'verifyBeforeLaunch'
      | 'edition'
      | 'startupEdition'
      | 'lastEdition'
      | 'showAprilFools'
      | 'showLegacyVersions'
      | 'autoSelectAfterInstall'
      | 'downloadConcurrency'
      | 'downloadSource'
      | 'animationsEnabled'
      | 'transparencyEnabled'
      | 'updateChannel'
      | 'autoCheckUpdates'
      | 'backupRetention'
      | 'offlineLaunchCount'
      | 'offlineLaunchPromptMuted'
      | 'oauthClientId'
      | 'javaDir'
      | 'bedrockDir'
      | 'bedrockDataDir'
      | 'runtimeDir'
      | 'theme'
      | 'backgroundImage'
      | 'iconTheme'
    >
  >,
): Promise<void> {
  const result = await callCore<{ config: AclConfig }>('config_update', patch)
  config.value = result.config
  if (patch.minimizeOnClose !== undefined) {
    await syncWindowBehavior(result.config.minimizeOnClose)
  }
  if (patch.javaDir !== undefined || patch.bedrockDir !== undefined || patch.bedrockDataDir !== undefined || patch.runtimeDir !== undefined) {
    bootstrapInfo.value = await callCore<BootstrapData>('app_bootstrap')
    await Promise.all([refreshVersions('java'), refreshVersions('bedrock'), refreshBedrockCompatibility()])
  } else if (patch.versionIsolation !== undefined || patch.versionIsolationMode !== undefined) {
    bootstrapInfo.value = await callCore<BootstrapData>('app_bootstrap')
  }
}

export function resolveStartupEdition(config: Pick<AclConfig, 'startupEdition' | 'lastEdition'>): Edition {
  if (config.startupEdition === 'java' || config.startupEdition === 'bedrock') {
    return config.startupEdition
  }
  return config.lastEdition === 'bedrock' ? 'bedrock' : 'java'
}

export async function setEdition(edition: Edition): Promise<void> {
  if (config.value.edition === edition && config.value.lastEdition === edition) {
    return
  }
  const result = await callCore<{ config: AclConfig }>('config_update', { edition, lastEdition: edition })
  config.value = result.config
  try {
    await refreshVersions(edition)
  } catch {
    versions.value = { ...versions.value, [edition]: [] }
  }
}

async function saveJavaSkinPackForSkin(skin: SkinInfo): Promise<void> {
  try {
    const dataUrl = await loadSkinTextureDataUrl(skin.texture)
    await callCore('java_skin_pack_save', { dataUrl, model: skin.model === 'slim' ? 'slim' : 'wide' })
  } catch {
    return
  }
}

export async function selectSkin(id: string): Promise<void> {
  const result = await callCore<{ config: AclConfig; skin: SkinInfo }>('skin_select', { id })
  config.value = result.config
  if (result.skin) {
    await saveJavaSkinPackForSkin(result.skin)
  }
}

export async function selectVersion(edition: Edition, id: string): Promise<void> {
  const result = await callCore<{ config: AclConfig }>('version_select', { edition, id })
  config.value = result.config
  if (bootstrapInfo.value) {
    bootstrapInfo.value = await callCore<BootstrapData>('app_bootstrap')
  }
}

export async function loadJavaCatalog(refresh = false): Promise<void> {
  catalogLoading.value = true
  catalogError.value = null
  try {
    catalog.value = await callCore<JavaCatalog>('catalog_java', { refresh, limit: 0 })
  } catch (cause) {
    catalogError.value = errorMessage(cause)
  } finally {
    catalogLoading.value = false
  }
}

let downloadSourceProbeSequence = 0

export async function probeDownloadSource(refresh = false): Promise<void> {
  const sequence = ++downloadSourceProbeSequence
  downloadSourceProbing.value = true
  try {
    const result = await callCore<DownloadSourceProbe>('download_source_probe', { refresh })
    if (sequence === downloadSourceProbeSequence) {
      downloadSourceProbe.value = result
    }
  } catch {
    if (sequence === downloadSourceProbeSequence) {
      downloadSourceProbe.value = null
    }
  } finally {
    if (sequence === downloadSourceProbeSequence) {
      downloadSourceProbing.value = false
    }
  }
}

export async function installJavaVersion(
  id: string,
  options?: { loader?: JavaLoader | 'vanilla'; loaderVersion?: string; refreshLoader?: boolean; select?: boolean },
): Promise<InstallSummary> {
  const request: Record<string, unknown> = { id }
  if (options?.loader && options.loader !== 'vanilla') {
    request.loader = options.loader
    if (options.loaderVersion) {
      request.loaderVersion = options.loaderVersion
    }
    if (options.refreshLoader !== undefined) {
      request.refreshLoader = options.refreshLoader
    }
  }
  delete javaInstallProgress.value[id]
  resetProgressSpeed(`java:${id}`)
  if (!isTauriRuntime()) {
    javaInstallProgress.value = {
      ...javaInstallProgress.value,
      [id]: { id, phase: 'preparing', percent: 5, downloadedBytes: 0, totalBytes: 0, speedBytesPerSecond: 0, label: '读取版本信息' },
    }
  }
  const summary = await callCore<InstallSummary>('java_install', request)
  if (!isTauriRuntime()) {
    javaInstallProgress.value = {
      ...javaInstallProgress.value,
      [id]: { id, phase: 'done', percent: 100, downloadedBytes: 123456789, totalBytes: 123456789, speedBytesPerSecond: 0, label: '安装完成' },
    }
  }
  const installedId = typeof (summary as unknown as { id?: string }).id === 'string' ? String((summary as unknown as { id: string }).id) : id
  await refreshVersions('java')
  if (options?.select !== false && config.value.autoSelectAfterInstall && versions.value.java.some((item) => item.id === installedId)) {
    await selectVersion('java', installedId)
  }
  return summary
}

let javaInstallRequestSequence = 0

function javaLoaderDisplayName(loader: JavaLoader | 'vanilla'): string {
  if (loader === 'vanilla') return '原版'
  if (loader === 'fabric') return 'Fabric'
  if (loader === 'quilt') return 'Quilt'
  if (loader === 'forge') return 'Forge'
  return 'NeoForge'
}

export function javaInstallTaskTitle(task: Pick<JavaInstallTask, 'id' | 'loader' | 'loaderVersion'>): string {
  return task.loader === 'vanilla'
    ? `Minecraft Java ${task.id}`
    : `Minecraft Java ${task.id} · ${javaLoaderDisplayName(task.loader)}`
}

const DOWNLOAD_BUSY_MESSAGE = '当前已有下载任务进行中，请等待完成或取消后再试'

function ensureDownloadSlot(allowed: 'java' | 'bedrock' | 'resource' | 'terracotta'): void {
  const busy =
    (allowed !== 'java' && (javaInstallTask.value?.status === 'running' || Boolean(pendingJavaInstallCancel))) ||
    (allowed !== 'bedrock' && (Boolean(activeBedrockInstallId.value) || Boolean(pendingBedrockInstallCancel))) ||
    (allowed !== 'resource' && Boolean(resourceInstallTask.value)) ||
    (allowed !== 'terracotta' && Boolean(terracottaInstallProgress.value))
  if (busy) {
    throw new CoreCallError('INSTALL_BUSY', DOWNLOAD_BUSY_MESSAGE)
  }
}

export async function startJavaInstall(
  id: string,
  options?: { loader?: JavaLoader | 'vanilla'; loaderVersion?: string; refreshLoader?: boolean },
): Promise<InstallSummary> {
  if (pendingJavaInstallCancel) {
    await pendingJavaInstallCancel
  }
  ensureDownloadSlot('java')
  if (javaInstallTask.value?.status === 'running') {
    throw new CoreCallError('INSTALL_BUSY', DOWNLOAD_BUSY_MESSAGE)
  }
  javaInstallRequestSequence += 1
  const requestId = `java-install-${javaInstallRequestSequence}`
  const loader = options?.loader ?? 'vanilla'
  const loaderVersion = options?.loaderVersion ?? ''
  javaInstallTask.value = {
    requestId,
    id,
    loader,
    loaderVersion,
    phase: 'preparing',
    percent: 0,
    downloadedBytes: 0,
    totalBytes: 0,
    speedBytesPerSecond: 0,
    label: '准备安装',
    status: 'running',
    errorMessage: '',
  }
  const wasInstalled = versions.value.java.some((item) => item.id === id)
  javaInstallDialogOpen.value = true
  try {
    const summary = await installJavaVersion(id, options)
    const cancelled = cancelledJavaInstallRequests.delete(requestId)
    if (javaInstallTask.value?.requestId === requestId) {
      javaInstallTask.value = null
    }
    if (cancelled) {
      const installedId = typeof (summary as unknown as { id?: string }).id === 'string' ? String((summary as unknown as { id: string }).id) : id
      if (!wasInstalled) {
        await callCore('version_remove', { edition: 'java', id: installedId }).catch(() => undefined)
        await refreshVersions('java').catch(() => undefined)
      }
      throw new CoreCallError('CANCELLED', 'download cancelled')
    }
    javaInstallDialogOpen.value = false
    const installedId = typeof (summary as unknown as { id?: string }).id === 'string' ? String((summary as unknown as { id: string }).id) : id
    const installedLoader = String((summary as unknown as { loader?: string }).loader ?? loader)
    const installedLoaderVersion = String((summary as unknown as { loaderVersion?: string }).loaderVersion ?? loaderVersion)
    const detail = installedLoader === 'vanilla'
      ? `Minecraft Java ${installedId}`
      : `Minecraft Java ${installedId} · ${javaLoaderDisplayName(installedLoader as JavaLoader)} ${installedLoaderVersion}`.trim()
    showDownloadCompleteNotice('下载完成', detail)
    return summary
  } catch (cause) {
    const message = cause instanceof Error ? cause.message : String(cause)
    const explicitlyCancelled = cancelledJavaInstallRequests.delete(requestId)
    const cancelled = explicitlyCancelled || (cause instanceof CoreCallError && cause.code === 'CANCELLED') || message === 'download cancelled'
    if (javaInstallTask.value?.requestId === requestId) {
      javaInstallTask.value = null
    }
    await refreshVersions('java').catch(() => undefined)
    if (cancelled) {
      throw cause instanceof Error ? cause : new CoreCallError('CANCELLED', 'download cancelled')
    }
    javaInstallTask.value = {
      requestId,
      id,
      loader,
      loaderVersion,
      phase: 'error',
      percent: javaInstallProgress.value[id]?.percent ?? 0,
      downloadedBytes: javaInstallProgress.value[id]?.downloadedBytes ?? 0,
      totalBytes: javaInstallProgress.value[id]?.totalBytes ?? 0,
      speedBytesPerSecond: 0,
      label: '安装失败',
      status: 'error',
      errorMessage: message,
    }
    javaInstallDialogOpen.value = true
    throw cause instanceof Error ? cause : new Error(message)
  }
}

export function cancelJavaInstall(): void {
  const task = javaInstallTask.value
  javaInstallDialogOpen.value = false
  if (!task || task.status !== 'running') {
    return
  }
  cancelledJavaInstallRequests.add(task.requestId)
  javaInstallTask.value = null
  showAppToast('正在取消并清理本次下载的全部文件')
  const cancelledId = task.id
  const wait = (async () => {
    // The core kills the installer process tree, removes every version created
    // by this task and every file this task downloaded.  Keep the slot locked
    // until that cleanup actually reports finished instead of letting the next
    // install hit a stale busy flag.
    for (let attempt = 0; attempt < 4; attempt += 1) {
      try {
        const result = await callCore<{ cancelled: boolean; finished: boolean }>('java_install_cancel', {})
        if (result.finished) break
      } catch {
        break
      }
    }
    resetProgressSpeed(`java:${cancelledId}`)
    if (javaInstallProgress.value[cancelledId]) {
      const next = { ...javaInstallProgress.value }
      delete next[cancelledId]
      javaInstallProgress.value = next
    }
    await refreshVersions('java').catch(() => undefined)
  })()
  pendingJavaInstallCancel = wait
  void wait.finally(() => {
    if (pendingJavaInstallCancel === wait) {
      pendingJavaInstallCancel = null
    }
  })
}

export async function confirmQuitDuringDownload(): Promise<void> {
  const task = javaInstallTask.value
  downloadQuitPrompt.value = false
  if (task && task.status === 'running') {
    cancelledJavaInstallRequests.add(task.requestId)
    javaInstallTask.value = null
    javaInstallDialogOpen.value = false
    await callCore<{ cancelled: boolean; finished: boolean }>('java_install_cancel', {}).catch(() => undefined)
  }
  if (activeBedrockInstallId.value) {
    const bedrockId = activeBedrockInstallId.value
    if (bedrockInstallProgress.value[bedrockId]) {
      const nextProgress = { ...bedrockInstallProgress.value }
      delete nextProgress[bedrockId]
      bedrockInstallProgress.value = nextProgress
    }
    bedrockInstallLastProgress.value = null
    bedrockInstallLastSummary.value = null
    bedrockInstallDialogOpen.value = false
    activeBedrockInstallId.value = ''
    await callCore<{ cancelled: boolean; finished: boolean }>('bedrock_install_cancel', {}).catch(() => undefined)
  }
  await quitApplication()
}

export async function searchResources(
  kind: ResourceKind,
  query = '',
  options?: { gameVersion?: string; loader?: string; sort?: ResourceSort; limit?: number; offset?: number },
): Promise<ResourceSearchResult> {
  return callCore<ResourceSearchResult>('resource_search', {
    kind,
    query,
    ...(options?.gameVersion ? { gameVersion: options.gameVersion } : {}),
    ...(options?.loader && options.loader !== 'vanilla' ? { loader: options.loader } : {}),
    ...(options?.sort ? { sort: options.sort } : {}),
    ...(options?.limit !== undefined ? { limit: options.limit } : {}),
    ...(options?.offset !== undefined ? { offset: options.offset } : {}),
  })
}

export async function loadResourceVersions(
  projectId: string,
  kind: ResourceKind,
  gameVersion: string,
  loader = 'vanilla',
): Promise<ResourceVersionResult> {
  return callCore<ResourceVersionResult>('resource_versions', { projectId, kind, gameVersion, loader })
}

export async function installResource(input: {
  projectId: string
  versionId: string
  kind: ResourceKind
  gameVersion: string
  targetVersion: string
  projectTitle?: string
  projectIcon?: string
  versionName?: string
}): Promise<{ item: LibraryResource; path: string }> {
  ensureDownloadSlot('resource')
  return callCore<{ item: LibraryResource; path: string }>('resource_install', input)
}

export async function cancelResourceInstall(): Promise<{ cancelled: boolean; finished: boolean }> {
  return callCore<{ cancelled: boolean; finished: boolean }>('resource_install_cancel')
}

export async function loadResourceLibrary(options: { quick?: boolean } = {}): Promise<ResourceLibrary> {
  return callCore<ResourceLibrary>('resource_library', options.quick ? { quick: true } : {})
}

export async function removeResource(kind: ResourceKind, fileName: string): Promise<{ removed: boolean }> {
  return callCore<{ removed: boolean }>('resource_remove', { kind, fileName })
}

export async function importResourceFiles(paths: string[], kind: 'auto' | ResourceKind = 'auto'): Promise<{ imported: number; items: Array<{ kind: ResourceKind; fileName: string; title: string }> }> {
  return callCore<{ imported: number; items: Array<{ kind: ResourceKind; fileName: string; title: string }> }>('resource_import_files', { paths, kind })
}

export async function pickFiles(options: { title?: string; extensions?: string[]; multiple?: boolean } = {}): Promise<string[]> {
  if (!isTauriRuntime()) {
    return []
  }
  return invoke<string[]>('pick_files', {
    title: options.title ?? '选择文件',
    extensions: options.extensions ?? [],
    multiple: options.multiple ?? true,
  })
}

export async function bedrockCapeSelect(id: string): Promise<{ config: AclConfig; bedrockCapeId: string; synced: boolean }> {
  const result = await callCore<{ config: AclConfig; bedrockCapeId: string; synced: boolean }>('bedrock_cape_select', { id })
  config.value = { ...config.value, ...result.config }
  return result
}

export async function saveBedrockSkin(skin: SkinInfo): Promise<{ synced: boolean; message: string }> {
  const dataUrl = await loadSkinTextureDataUrl(skin.texture)
  const result = await callCore<{ config: AclConfig; saved: boolean; synced: boolean }>('bedrock_skin_save', {
    id: skin.id,
    dataUrl,
    model: skin.model === 'slim' ? 'slim' : 'wide',
  })
  config.value = { ...config.value, ...result.config }
  return { synced: Boolean(result.synced), message: result.synced ? '基岩版皮肤包已生成，启动基岩版后可在更衣室选择 ACL Local Skin' : '已保存基岩版皮肤，启动基岩版时自动生成皮肤包' }
}

export async function clearBedrockSkin(): Promise<void> {
  const result = await callCore<{ config: AclConfig }>('bedrock_skin_save', {})
  config.value = { ...config.value, ...result.config }
}

export async function selectBedrockSkin(skin: SkinInfo): Promise<{ synced: boolean; message: string }> {
  const result = await saveBedrockSkin(skin)
  if (result.message) {
    // 让调用方决定是否展示提示
  }
  return result
}

const previewLittlePageCache = new Map<string, number>()

async function previewLittleFetch(kind: 'skin' | 'cape', q: string, apiSort: string, page: number): Promise<{ data?: Array<Record<string, unknown>>; current_page?: number; next_page_url?: string | null }> {
  const search = new URLSearchParams({ page: String(page), filter: kind })
  if (apiSort) search.set('sort', apiSort)
  if (q) search.set('keyword', q)
  for (let attempt = 0; attempt < 5; attempt += 1) {
    const response = await fetch(`https://littleskin.cn/skinlib/list?${search.toString()}`, {
      headers: { Accept: 'application/json', 'X-Requested-With': 'XMLHttpRequest' },
    })
    if (response.ok) return response.json()
    if ((response.status === 429 || response.status >= 500) && attempt < 4) {
      await new Promise((resolve) => window.setTimeout(resolve, 300 * (attempt + 1)))
      continue
    }
    throw new CoreCallError('NETWORK_ERROR', `皮肤站返回 HTTP ${response.status}`)
  }
  throw new CoreCallError('NETWORK_ERROR', '皮肤站返回 HTTP 429')
}

async function previewLittleLastPage(kind: 'skin' | 'cape', q: string): Promise<number> {
  const key = `${kind}|${q}`
  const cached = previewLittlePageCache.get(key)
  if (cached) return cached
  const storageKey = `acl.preview.little.lastPage.v2:${key}`
  try {
    const stored = JSON.parse(window.localStorage.getItem(storageKey) ?? 'null') as { value?: number; at?: number } | null
    if (stored && typeof stored.value === 'number' && stored.value > 0 && Date.now() - Number(stored.at ?? 0) < 86400000) {
      previewLittlePageCache.set(key, stored.value)
      return stored.value
    }
  } catch {
  }
  const nonempty = (raw: { data?: Array<Record<string, unknown>> }) => Array.isArray(raw.data) && raw.data.length > 0
  const remember = (value: number) => {
    previewLittlePageCache.set(key, value)
    try {
      window.localStorage.setItem(storageKey, JSON.stringify({ value, at: Date.now() }))
    } catch {
    }
    return value
  }
  const seed = q ? 0 : kind === 'cape' ? 1363 : 14274
  if (seed > 0) {
    const [atSeed, afterSeed] = await Promise.all([
      previewLittleFetch(kind, q, 'likes', seed),
      previewLittleFetch(kind, q, 'likes', seed + 1),
    ])
    if (nonempty(atSeed) && !nonempty(afterSeed)) {
      return remember(seed)
    }
  }
  let lo = 1
  let hi = 200000
  if (seed > 0) {
    const atSeed = nonempty(await previewLittleFetch(kind, q, 'likes', seed))
    if (atSeed) lo = seed + 1
    else hi = seed - 1
  } else {
    let bound = 16
    while (bound < 200000 && nonempty(await previewLittleFetch(kind, q, 'likes', bound))) {
      lo = bound + 1
      bound *= 2
    }
    hi = Math.min(bound, 200000)
  }
  let last = 1
  while (lo <= hi) {
    const mid = lo + Math.floor((hi - lo) / 2)
    const raw = await previewLittleFetch(kind, q, 'likes', mid)
    if (nonempty(raw)) {
      last = mid
      lo = mid + 1
    } else {
      hi = mid - 1
    }
  }
  return remember(last)
}

function previewLittleSeedShuffle<T>(items: T[], seed: number): T[] {
  const output = [...items]
  let state = (seed || 1) >>> 0
  const next = () => {
    state = (state + 0x6D2B79F5) >>> 0
    let t = state
    t = Math.imul(t ^ (t >>> 15), t | 1)
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61)
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296
  }
  for (let index = output.length - 1; index > 0; index -= 1) {
    const swap = Math.floor(next() * (index + 1))
    const value = output[index]!
    output[index] = output[swap]!
    output[swap] = value
  }
  return output
}

function gcdNumber(a: number, b: number): number {
  while (b !== 0) {
    const t = a % b
    a = b
    b = t
  }
  return a
}

export const SKIN_LIBRARY_PAGE_SIZE = 20
export const SKIN_LIBRARY_MAX_SKINS = 5000
export const SKIN_LIBRARY_MAX_CAPES = 5000
export const SKIN_LIBRARY_MAX_SKIN_PAGES = Math.ceil(SKIN_LIBRARY_MAX_SKINS / SKIN_LIBRARY_PAGE_SIZE)
export const SKIN_LIBRARY_MAX_CAPE_PAGES = Math.ceil(SKIN_LIBRARY_MAX_CAPES / SKIN_LIBRARY_PAGE_SIZE)

export async function searchSkinLibrary(params: { page?: number; sort?: SkinLibrarySort | string; q?: string; kind?: 'skin' | 'cape'; seed?: number }): Promise<SkinLibrarySearchResult> {
  const requestedPage = Math.max(1, Math.floor(Number(params.page ?? 1)))
  const allowedSorts = new Set(['', 'likes', 'likes_asc', 'time', 'time_asc', 'random'])
  const sort = (allowedSorts.has(String(params.sort ?? '')) ? String(params.sort ?? '') : '') as SkinLibrarySort
  const kind = params.kind === 'cape' ? 'cape' : 'skin'
  const q = String(params.q ?? '').trim()
  const seed = Math.max(1, Math.floor(Number(params.seed ?? 7919)))
  const ascending = sort === 'likes_asc' || sort === 'time_asc'
  const randomSort = sort === 'random'
  const apiSort = sort === 'likes' || sort === 'likes_asc' || randomSort ? 'likes' : (sort === 'time' || sort === 'time_asc' ? 'time' : '')
  const maxPages = kind === 'cape' ? SKIN_LIBRARY_MAX_CAPE_PAGES : SKIN_LIBRARY_MAX_SKIN_PAGES
  const page = Math.min(maxPages, requestedPage)
  if (!isTauriRuntime()) {
    let poolPages = maxPages
    let total = maxPages * SKIN_LIBRARY_PAGE_SIZE
    if (q) {
      const searchPages = await previewLittleLastPage(kind, q)
      poolPages = Math.max(1, Math.min(searchPages, maxPages))
      total = poolPages * SKIN_LIBRARY_PAGE_SIZE
    }
    let apiPage = page
    if (ascending) {
      apiPage = poolPages - page + 1
    } else if (randomSort) {
      const offset = seed % poolPages
      let step = (seed * 2 + 1) % poolPages
      if (step === 0) step = 1
      while (gcdNumber(step, poolPages) !== 1) {
        step = (step + 1) % poolPages
        if (step === 0) step = 1
      }
      apiPage = ((step * (page - 1) + offset) % poolPages) + 1
    }
    let raw: { data?: Array<Record<string, unknown>>; current_page?: number; next_page_url?: string | null } = { data: [] }
    const hasMore = page < poolPages
    if (apiPage >= 1 && apiPage <= poolPages) {
      raw = await previewLittleFetch(kind, q, apiSort, apiPage)
    }
    let skins: RemoteSkinSummary[] = (raw.data ?? []).flatMap((item) => {
      const tid = Number(item.tid ?? 0)
      const type = String(item.type ?? '')
      if (!tid || (kind === 'cape' ? type !== 'cape' : type !== 'steve' && type !== 'alex')) {
        return []
      }
      const id = String(tid)
      return [{
        id,
        slug: id,
        name: String(item.name ?? ''),
        model: kind === 'cape' ? 'cape' : type === 'alex' ? 'slim' : 'classic',
        author: { username: String(item.nickname ?? '') },
        hd: Boolean(item.hd),
        likes: Number(item.likes ?? 0),
        skin_png_url: `https://littleskin.cn/raw/${id}`,
        render_url: `https://littleskin.cn/preview/${id}`,
        page_url: `https://littleskin.cn/skinlib/show/${id}`,
      }]
    })
    if (ascending) {
      skins = skins.reverse()
    } else if (randomSort) {
      skins = previewLittleSeedShuffle(skins, seed ^ (apiPage * 2654435761))
    }
    return {
      skins,
      total,
      totalPages: poolPages,
      page,
      pages: poolPages,
      hasMore,
      source: 'littleskin',
    }
  }
  return callCore<SkinLibrarySearchResult>('skin_library_search', { page, kind, ...(sort ? { sort } : {}), ...(q ? { q } : {}), ...(seed !== 7919 ? { seed } : {}) })
}

interface SkinLibraryPrefetch {
  task: Promise<SkinLibrarySearchResult | null>
  startedAt: number
}

let skinLibraryPrefetch: SkinLibraryPrefetch | null = null
const SKIN_LIBRARY_PREFETCH_TTL_MS = 45_000

function beginSkinLibraryPrefetch(): Promise<SkinLibrarySearchResult | null> {
  if (!isTauriRuntime() || !isOnline.value) {
    return Promise.resolve(null)
  }
  if (skinLibraryPrefetch) {
    return skinLibraryPrefetch.task
  }
  const pending: SkinLibraryPrefetch = {
    startedAt: Date.now(),
    task: searchSkinLibrary({ page: 1, sort: 'likes' })
      .then((result) => (result.skins.length > 0 ? result : null))
      .catch(() => null),
  }
  skinLibraryPrefetch = pending
  return pending.task
}

export async function consumeSkinLibraryPrefetch(): Promise<SkinLibrarySearchResult | null> {
  const pending = skinLibraryPrefetch
  if (!pending) {
    return null
  }
  skinLibraryPrefetch = null
  const result = await pending.task
  if (!result || Date.now() - pending.startedAt > SKIN_LIBRARY_PREFETCH_TTL_MS) {
    return null
  }
  return result
}

export async function loadRemoteSkinImage(url: string): Promise<string> {
  if (!isTauriRuntime()) {
    let response: Response | null = null
    for (let attempt = 0; attempt < 4; attempt += 1) {
      response = await fetch(url, { headers: { Accept: 'image/png,image/webp' } })
      if (response.ok) break
      if ((response.status === 429 || response.status >= 500) && attempt < 3) {
        await new Promise((resolve) => window.setTimeout(resolve, 350 * (attempt + 1)))
        continue
      }
      break
    }
    if (!response || !response.ok) {
      throw new CoreCallError('SKIN_LIBRARY_HTTP_ERROR', `皮肤站图片下载失败 HTTP ${response?.status ?? 0}`)
    }
    const blob = await response.blob()
    if (blob.type !== 'image/png' && blob.type !== 'image/webp') {
      throw new CoreCallError('SKIN_LIBRARY_INVALID_DATA', '皮肤站图片格式无效')
    }
    return await new Promise<string>((resolve, reject) => {
      const reader = new FileReader()
      reader.onload = () => resolve(String(reader.result ?? ''))
      reader.onerror = () => reject(new CoreCallError('SKIN_LIBRARY_IMAGE_ERROR', '皮肤站图片读取失败'))
      reader.readAsDataURL(blob)
    })
  }
  const result = await callCore<{ dataUrl: string }>('skin_library_texture', { url })
  if (!result.dataUrl.startsWith('data:image/png;base64,') && !result.dataUrl.startsWith('data:image/webp;base64,')) {
    throw new CoreCallError('SKIN_LIBRARY_INVALID_DATA', '皮肤站图片格式无效')
  }
  return result.dataUrl
}

export async function loadRemoteImage(url: string): Promise<string> {
  if (!isTauriRuntime()) {
    const response = await fetch(url)
    if (!response.ok) {
      throw new CoreCallError('IMAGE_HTTP_ERROR', `图片下载失败 HTTP ${response.status}`)
    }
    const blob = await response.blob()
    if (!blob.type.startsWith('image/')) {
      throw new CoreCallError('IMAGE_INVALID_DATA', '图片格式无效')
    }
    return await new Promise<string>((resolve, reject) => {
      const reader = new FileReader()
      reader.onload = () => resolve(String(reader.result ?? ''))
      reader.onerror = () => reject(new CoreCallError('IMAGE_READ_ERROR', '图片读取失败'))
      reader.readAsDataURL(blob)
    })
  }
  const result = await callCore<{ dataUrl: string }>('skin_library_texture', { url })
  if (
    !result.dataUrl.startsWith('data:image/png;base64,') &&
    !result.dataUrl.startsWith('data:image/webp;base64,') &&
    !result.dataUrl.startsWith('data:image/jpeg;base64,')
  ) {
    throw new CoreCallError('IMAGE_INVALID_DATA', '图片格式无效')
  }
  return result.dataUrl
}

export async function loadRemoteSkinTexture(url: string): Promise<string> {
  if (!isTauriRuntime()) {
    return fetchRemoteSkinTexture(url)
  }
  const result = await callCore<{ dataUrl: string }>('skin_library_texture', { url })
  if (!result.dataUrl.startsWith('data:image/png;base64,')) {
    throw new CoreCallError('SKIN_LIBRARY_INVALID_DATA', '皮肤站贴图格式无效')
  }
  const image = await loadSkinImage(result.dataUrl)
  return normalizeSkinImage(image)
}

export async function loadBedrockCatalog(refresh = false): Promise<void> {
  bedrockCatalogLoading.value = true
  bedrockCatalogError.value = null
  try {
    bedrockCatalog.value = await callCore<BedrockCatalog>('catalog_bedrock', { refresh, limit: 0 })
  } catch (cause) {
    bedrockCatalogError.value = errorMessage(cause)
  } finally {
    bedrockCatalogLoading.value = false
  }
}

export async function loadBedrockAddons(): Promise<void> {
  bedrockAddonsLoading.value = true
  bedrockAddonsError.value = null
  try {
    bedrockAddons.value = await callCore<BedrockAddonPayload>('bedrock_addon_list', {})
  } catch (cause) {
    bedrockAddonsError.value = errorMessage(cause)
  } finally {
    bedrockAddonsLoading.value = false
  }
}

export async function importBedrockAddon(url: string): Promise<number> {
  const payload = await callCore<BedrockAddonPayload>('bedrock_addon_import', { url })
  bedrockAddons.value = payload
  return payload.imported ?? 0
}

export async function importBedrockAddonLocal(path: string): Promise<number> {
  const payload = await callCore<BedrockAddonPayload>('bedrock_addon_import', { path })
  bedrockAddons.value = payload
  return payload.imported ?? 0
}

export async function removeBedrockAddon(kind: BedrockAddonPack['kind'], folder: string): Promise<void> {
  bedrockAddons.value = await callCore<BedrockAddonPayload>('bedrock_addon_remove', { kind, folder })
}

function previewModbayStatNumber(block: string, iconClass: string): number {
  const icon = block.indexOf(iconClass)
  if (icon < 0) return 0
  const marker = block.indexOf('post-card__stat-item-text', icon)
  if (marker < 0 || marker > icon + 900) return 0
  const open = block.indexOf('>', marker)
  const close = open < 0 ? -1 : block.indexOf('<', open + 1)
  if (open < 0 || close < 0) return 0
  const digits = (block.slice(open + 1, close).match(/\d+/g) ?? []).join('')
  return digits ? Number(digits) : 0
}

function sortBedrockResourceItems(items: BedrockResourceItem[], sort: ResourceSort): BedrockResourceItem[] {
  if (sort === 'relevance') return items
  return [...items].sort((left, right) => {
    if (sort === 'downloads') return right.downloads - left.downloads
    if (sort === 'follows') return right.follows - left.follows
    const leftTime = Date.parse(left.dateCreated || '') || 0
    const rightTime = Date.parse(right.dateCreated || '') || 0
    return rightTime - leftTime
  })
}

function previewBedrockCardCover(card: Element, base: string): string {
  const image = card.querySelector<HTMLImageElement>('.post-card__link-img img')
  const raw = image?.getAttribute('data-src')
    || image?.getAttribute('data-srcset')?.split(' ')[0]
    || image?.getAttribute('srcset')?.split(' ')[0]
    || image?.getAttribute('src')
    || ''
  if (!raw || raw.includes('circle.svg')) return ''
  try {
    return new URL(raw, base).href
  } catch {
    return ''
  }
}

async function previewBedrockResources(params: { category?: 'mods' | 'textures' | 'maps' | 'shaders'; page?: number; q?: string; sort?: ResourceSort }): Promise<BedrockResourceSearchResult> {
  const category = params.category ?? 'mods'
  const page = Math.max(1, Math.floor(Number(params.page ?? 1)))
  const query = String(params.q ?? '').trim()
  const sort = params.sort ?? 'downloads'
  const base = 'https://modbay.org'
  const labelMap: Record<string, string> = { mods: '模组', textures: '材质', maps: '地图', shaders: '光影' }
  const searchMode = query.length > 0 || category === 'shaders'
  const story = category === 'shaders' ? (query ? `shader ${query}` : 'shader pack') : query
  let url = searchMode
    ? `${base}/index.php?do=search&full_search=1&subaction=search&story=${encodeURIComponent(story)}`
    : `${base}/${category}/`
  if (page > 1) url += searchMode ? `&search_start=${(page - 1) * 10}&result_from=${(page - 1) * 10 + 1}` : `page/${page}/`
  const response = await fetch(url)
  if (!response.ok) throw new CoreCallError('NETWORK_ERROR', '当前无网络')
  const html = await response.text()
  const doc = new DOMParser().parseFromString(html, 'text/html')
  const cards = Array.from(doc.querySelectorAll('article.post-card'))
  const items: BedrockResourceItem[] = []
  for (const card of cards) {
    const link = card.querySelector<HTMLAnchorElement>('.post-card__title a')
    const detailUrl = link?.getAttribute('href') || ''
    const title = (link?.textContent || '').trim()
    if (!detailUrl || !title) continue
    const remoteId = (detailUrl.match(/\/(\d+)-/) || [])[1] || detailUrl
    const cardHtml = card.outerHTML
    const likeMatch = cardHtml.match(/ratingtypeplus[^>]*>\s*(\d+)/)
    items.push({
      id: `${category}-${remoteId}`,
      remoteId,
      title,
      description: (card.querySelector('.post-card__descr')?.textContent || '').replace(/\s+/g, ' ').trim().slice(0, 240),
      author: (card.querySelector('.post-card__name')?.textContent || '').trim(),
      icon: '',
      cover: previewBedrockCardCover(card, base),
      url: detailUrl,
      category,
      categoryLabel: labelMap[category] || '资源',
      likes: likeMatch ? Number(likeMatch[1]) : 0,
      downloads: previewModbayStatNumber(cardHtml, 'icon--eye'),
      follows: previewModbayStatNumber(cardHtml, 'icon--comment'),
      dateModified: (card.querySelector('.post-card__time time')?.getAttribute('datetime') || '').trim(),
      dateCreated: (card.querySelector('.post-card__time time')?.getAttribute('datetime') || '').trim(),
      tags: [],
      versions: [],
      downloadsList: [],
    })
  }
  if (searchMode && category === 'shaders') {
    const withTags = await Promise.all(items.map(async (item) => {
      try {
        const detailResponse = await fetch(item.url)
        if (!detailResponse.ok) return item
        const detailDoc = new DOMParser().parseFromString(await detailResponse.text(), 'text/html')
        const tags = Array.from(detailDoc.querySelectorAll('#tags a')).map((el) => (el.textContent || '').trim()).filter(Boolean).slice(0, 8)
        return { ...item, tags }
      } catch {
        return item
      }
    }))
    const filtered = withTags.filter((item) => /shader|光影/i.test(`${item.title} ${item.description} ${(item.tags ?? []).join(' ')}`))
    items.splice(0, items.length, ...filtered)
  }
  const sorted = sortBedrockResourceItems(items, sort)
  const pageNumbers = Array.from(html.matchAll(/page\/(\d+)\//g)).map((match) => Number(match[1])).filter((value) => Number.isFinite(value) && value > 0)
  const parsedPages = Math.max(1, ...pageNumbers)
  const pages = parsedPages > 1 ? parsedPages : page + 1
  const total = parsedPages > 1 ? (pages - 1) * 10 + sorted.length : sorted.length
  return { items: sorted, page, pages, total, category, query }
}

async function previewBedrockResourceDetail(detailUrl: string): Promise<BedrockResourceDetail> {
  const base = 'https://modbay.org'
  if (!detailUrl.startsWith(`${base}/`)) throw new CoreCallError('INVALID_ARGUMENT', '资源链接无效')
  const response = await fetch(detailUrl)
  if (!response.ok) throw new CoreCallError('NETWORK_ERROR', '当前无网络')
  const detailDoc = new DOMParser().parseFromString(await response.text(), 'text/html')
  const downloadLinks = Array.from(detailDoc.querySelectorAll<HTMLAnchorElement>('a.article__downloads-link'))
  const downloadsList: BedrockResourceDownload[] = []
  const seen = new Set<string>()
  for (const anchor of downloadLinks) {
    const href = anchor.getAttribute('href') || ''
    const internal = href.startsWith(`${base}/download/id`)
    const external = href.startsWith(`${base}/download/mirror/`)
    if ((!internal && !external) || seen.has(href)) continue
    seen.add(href)
    const label = anchor.querySelector('.article__downloads-text-primary')?.textContent?.trim() || ''
    const meta = anchor.querySelector('.article__downloads-text-secondary')?.textContent?.trim() || ''
    downloadsList.push({ href, label, meta, internal })
  }
  const coverImg = detailDoc.querySelector<HTMLImageElement>('img.article__cover')
  const rawCover = coverImg?.getAttribute('src') || ''
  const cover = rawCover ? new URL(rawCover, base).href : ''
  const descEl = detailDoc.querySelector('.article__row--content .article__section .full_art') || detailDoc.querySelector('.article__row--content .article__section')
  const description = (descEl?.textContent || '').replace(/\s+/g, ' ').trim().slice(0, 240)
  const tags = Array.from(detailDoc.querySelectorAll('#tags a')).map((el) => (el.textContent || '').trim()).filter(Boolean).slice(0, 8)
  const versions = Array.from(detailDoc.querySelectorAll('#supported-versions a')).map((el) => (el.textContent || '').trim()).filter(Boolean).slice(0, 24)
  return { cover, description, tags, versions, downloadsList }
}

const bedrockResourceSearchCache = new Map<string, BedrockResourceSearchResult>()
const bedrockResourceSearchPending = new Map<string, Promise<BedrockResourceSearchResult>>()
const bedrockResourceDetailCache = new Map<string, BedrockResourceDetail>()
const bedrockResourceDetailPending = new Map<string, Promise<BedrockResourceDetail>>()
const BEDROCK_RESOURCE_SEARCH_CACHE_LIMIT = 128
const BEDROCK_RESOURCE_DETAIL_CACHE_LIMIT = 128
const BEDROCK_MODBAY_PAGE_SIZE = 10
export const BEDROCK_RESOURCE_PAGE_SIZE = 6

function cacheBedrockResourceEntry<T>(cache: Map<string, T>, key: string, value: T, limit: number): void {
  if (cache.has(key)) {
    cache.delete(key)
  } else if (cache.size >= limit) {
    const oldest = cache.keys().next().value
    if (oldest !== undefined) {
      cache.delete(oldest)
    }
  }
  cache.set(key, value)
}

async function fetchBedrockResourceSourcePage(params: {
  category?: 'mods' | 'textures' | 'maps' | 'shaders'
  page?: number
  q?: string
  sort?: ResourceSort
}): Promise<BedrockResourceSearchResult> {
  const category = params.category ?? 'mods'
  const page = Math.max(1, Math.floor(Number(params.page ?? 1)))
  const query = params.q?.trim() ?? ''
  const sort = params.sort ?? 'downloads'
  const cacheKey = `${category}|${page}|${sort}|${query}`
  const cached = bedrockResourceSearchCache.get(cacheKey)
  if (cached && cached.items.length > 0) {
    return cached
  }
  const pending = bedrockResourceSearchPending.get(cacheKey)
  if (pending) {
    return pending
  }
  const request = (async () => {
    const result = !isTauriRuntime()
      ? await previewBedrockResources({ category, page, q: query, sort })
      : await callCore<BedrockResourceSearchResult>('bedrock_resource_search', {
          category,
          page,
          sort,
          ...(query ? { q: query } : {}),
        })
    const normalized: BedrockResourceSearchResult = {
      ...result,
      items: Array.isArray(result.items) ? result.items.filter((item) => Boolean(item && item.id && item.url)) : [],
    }
    if (normalized.items.length > 0) {
      cacheBedrockResourceEntry(bedrockResourceSearchCache, cacheKey, normalized, BEDROCK_RESOURCE_SEARCH_CACHE_LIMIT)
    } else {
      bedrockResourceSearchCache.delete(cacheKey)
    }
    return normalized
  })()
  bedrockResourceSearchPending.set(cacheKey, request)
  try {
    return await request
  } finally {
    bedrockResourceSearchPending.delete(cacheKey)
  }
}

type BedrockShaderBuffer = {
  items: BedrockResourceItem[]
  seen: Set<string>
  nextSourcePage: number
  sourcePages: number
  total: number
  exhausted: boolean
}
const bedrockShaderPageBuffers = new Map<string, BedrockShaderBuffer>()

async function loadBedrockShaderDisplayPage(page: number, query: string, sort: ResourceSort): Promise<BedrockResourceSearchResult> {
  const key = `shaders|${sort}|${query}`
  let buffer = bedrockShaderPageBuffers.get(key)
  if (!buffer) {
    buffer = { items: [], seen: new Set<string>(), nextSourcePage: 1, sourcePages: 1, total: 0, exhausted: false }
    bedrockShaderPageBuffers.set(key, buffer)
    if (bedrockShaderPageBuffers.size > 24) {
      const oldest = bedrockShaderPageBuffers.keys().next().value
      if (oldest !== undefined && oldest !== key) {
        bedrockShaderPageBuffers.delete(oldest)
      }
    }
  }
  const targetLength = page * BEDROCK_RESOURCE_PAGE_SIZE
  while (buffer.items.length < targetLength && !buffer.exhausted && buffer.nextSourcePage <= 500) {
    const source = await fetchBedrockResourceSourcePage({ category: 'shaders', page: buffer.nextSourcePage, q: query, sort })
    buffer.nextSourcePage += 1
    buffer.sourcePages = Math.max(buffer.sourcePages, Number(source.pages) || 1)
    buffer.total = Math.max(buffer.total, Number(source.total) || 0)
    if (source.items.length === 0) {
      buffer.exhausted = true
      break
    }
    for (const item of source.items) {
      if (buffer.seen.has(item.id)) continue
      buffer.seen.add(item.id)
      buffer.items.push(item)
    }
    if (buffer.nextSourcePage > buffer.sourcePages) {
      buffer.exhausted = true
    }
  }
  if (buffer.items.length === 0) {
    bedrockShaderPageBuffers.delete(key)
  }
  const start = (page - 1) * BEDROCK_RESOURCE_PAGE_SIZE
  const items = buffer.items.slice(start, start + BEDROCK_RESOURCE_PAGE_SIZE)
  const total = buffer.exhausted ? buffer.items.length : Math.max(buffer.total, buffer.items.length)
  const pages = Math.max(1, Math.min(833, Math.ceil(total / BEDROCK_RESOURCE_PAGE_SIZE)))
  return { items, page, pages: Math.max(pages, page), total, category: 'shaders', query }
}

export async function searchBedrockResources(params: {
  category?: 'mods' | 'textures' | 'maps' | 'shaders'
  page?: number
  q?: string
  sort?: ResourceSort
}): Promise<BedrockResourceSearchResult> {
  const category = params.category ?? 'mods'
  const page = Math.max(1, Math.floor(Number(params.page ?? 1)))
  const query = params.q?.trim() ?? ''
  const sort = params.sort ?? 'downloads'
  if (category === 'shaders') {
    return loadBedrockShaderDisplayPage(page, query, sort)
  }
  if (query) {
    return fetchBedrockResourceSourcePage({ category, page, q: query, sort })
  }
  const start = (page - 1) * BEDROCK_RESOURCE_PAGE_SIZE
  const firstSourcePage = Math.floor(start / BEDROCK_MODBAY_PAGE_SIZE) + 1
  const lastSourcePage = Math.floor((start + BEDROCK_RESOURCE_PAGE_SIZE - 1) / BEDROCK_MODBAY_PAGE_SIZE) + 1
  const sourcePages = lastSourcePage > firstSourcePage ? [firstSourcePage, lastSourcePage] : [firstSourcePage]
  const settled = await Promise.allSettled(sourcePages.map((sourcePage) => fetchBedrockResourceSourcePage({ category, page: sourcePage, sort, q: '' })))
  const results = settled.map((entry) => (entry.status === 'fulfilled' ? entry.value : null))
  const first = results[0]
  if (!first) {
    const rejected = settled[0]
    throw rejected && rejected.status === 'rejected' ? rejected.reason : new CoreCallError('NETWORK_ERROR', '当前无网络')
  }
  if (first.items.length === 0) {
    return { items: [], page, pages: Math.max(1, Number(first.pages) || 1), total: 0, category, query }
  }
  const combined = results.flatMap((result) => (result ? result.items : []))
  const localStart = start % BEDROCK_MODBAY_PAGE_SIZE
  const seen = new Set<string>()
  const items: BedrockResourceItem[] = []
  for (const item of combined.slice(localStart, localStart + BEDROCK_RESOURCE_PAGE_SIZE)) {
    if (seen.has(item.id)) continue
    seen.add(item.id)
    items.push(item)
  }
  const total = Math.max(Number(first.total) || 0, start + items.length)
  const pages = Math.max(1, Math.min(833, Math.ceil(total / BEDROCK_RESOURCE_PAGE_SIZE)))
  return { items, page: Math.min(page, pages), pages: Math.max(pages, page), total, category, query }
}

export async function loadBedrockResourceDetail(url: string): Promise<BedrockResourceDetail> {
  const detailUrl = url.trim()
  if (!detailUrl) {
    throw new CoreCallError('INVALID_ARGUMENT', '资源链接无效')
  }
  const cached = bedrockResourceDetailCache.get(detailUrl)
  if (cached) {
    return cached
  }
  const pending = bedrockResourceDetailPending.get(detailUrl)
  if (pending) {
    return pending
  }
  const request = (async () => {
    const result = !isTauriRuntime()
      ? await previewBedrockResourceDetail(detailUrl)
      : await callCore<BedrockResourceDetail>('bedrock_resource_detail', { url: detailUrl })
    const normalized: BedrockResourceDetail = {
      cover: result.cover || '',
      description: result.description || '',
      tags: Array.isArray(result.tags) ? result.tags : [],
      versions: Array.isArray(result.versions) ? result.versions : [],
      downloadsList: Array.isArray(result.downloadsList) ? result.downloadsList : [],
    }
    cacheBedrockResourceEntry(bedrockResourceDetailCache, detailUrl, normalized, BEDROCK_RESOURCE_DETAIL_CACHE_LIMIT)
    return normalized
  })()
  bedrockResourceDetailPending.set(detailUrl, request)
  try {
    return await request
  } finally {
    bedrockResourceDetailPending.delete(detailUrl)
  }
}

export async function installBedrockResource(item: Pick<BedrockResourceItem, 'url' | 'title'> & { href?: string }): Promise<number> {
  const payload = await callCore<BedrockAddonPayload>('bedrock_resource_install', {
    url: item.url,
    title: item.title,
    ...(item.href ? { href: item.href } : {}),
  })
  bedrockAddons.value = payload
  return payload.imported ?? 0
}

export async function installBedrockGame(
  id: string,
  refresh = false,
  source: 'auto' | 'official' | 'xbox-cn' = 'auto',
): Promise<BedrockInstallSummary> {
  ensureDownloadSlot('bedrock')
  if (activeBedrockInstallId.value) {
    throw new CoreCallError('INSTALL_BUSY', DOWNLOAD_BUSY_MESSAGE)
  }
  if (pendingBedrockInstallCancel) {
    await pendingBedrockInstallCancel
  }
  activeBedrockInstallId.value = id
  bedrockInstallDialogOpen.value = true
  bedrockInstallLastSummary.value = null
  const initialProgress: BedrockInstallProgress = {
    id,
    gdkVersion: '',
    phase: 'downloading',
    percent: 0,
    downloadedBytes: 0,
    totalBytes: 0,
    speedBytesPerSecond: 0,
    mirror: '',
    label: '正在准备下载游戏文件',
  }
  bedrockInstallLastProgress.value = initialProgress
  bedrockInstallProgress.value = {
    ...bedrockInstallProgress.value,
    [id]: initialProgress,
  }
  try {
    const installCall = { done: false }
    activeBedrockInstallCall = installCall
    const summary = await callCore<BedrockInstallSummary>('bedrock_game_install', { id, refresh, source }).finally(() => {
      installCall.done = true
      if (activeBedrockInstallCall === installCall) {
        activeBedrockInstallCall = null
      }
    })
    await refreshVersions('bedrock')
    if (summary.installed && config.value.autoSelectAfterInstall && versions.value.bedrock.some((item) => item.id === id)) {
      await selectVersion('bedrock', id)
    }
    if (summary.installed) {
      const doneProgress: BedrockInstallProgress = {
        id,
        gdkVersion: summary.gdkVersion || '',
        phase: 'completed',
        percent: 100,
        downloadedBytes: summary.downloadedBytes || 0,
        totalBytes: summary.packageBytes || 0,
        speedBytesPerSecond: 0,
        mirror: summary.mirror || '',
        label: '安装完成',
        ...(summary.source ? { source: summary.source } : {}),
      }
      bedrockInstallProgress.value = {
        ...bedrockInstallProgress.value,
        [id]: doneProgress,
      }
      bedrockInstallLastProgress.value = doneProgress
    }
    bedrockInstallLastSummary.value = summary
    return summary
  } catch (cause) {
    const cancelled =
      (cause instanceof CoreCallError && cause.code === 'CANCELLED') ||
      (cause instanceof Error && cause.message === 'download cancelled')
    const userCancelled = cancelled && !bedrockInstallDialogOpen.value
    const previous = bedrockInstallLastProgress.value ?? initialProgress
    const message = cause instanceof Error ? cause.message : String(cause)
    if (!userCancelled) {
      bedrockInstallLastProgress.value = {
        ...previous,
        phase: cancelled ? 'cancelled' : 'error',
        speedBytesPerSecond: 0,
        label: cancelled ? '已取消安装' : '安装失败',
        message: cancelled ? undefined : message,
      }
    } else {
      bedrockInstallLastProgress.value = null
      bedrockInstallLastSummary.value = null
    }
    if (bedrockInstallProgress.value[id]) {
      const nextProgress = { ...bedrockInstallProgress.value }
      delete nextProgress[id]
      bedrockInstallProgress.value = nextProgress
    }
    if (cancelled) {
      await refreshVersions('bedrock').catch(() => undefined)
    }
    throw cause
  } finally {
    if (activeBedrockInstallId.value === id) {
      activeBedrockInstallId.value = ''
    }
    if (bedrockInstallProgress.value[id]) {
      const nextProgress = { ...bedrockInstallProgress.value }
      delete nextProgress[id]
      bedrockInstallProgress.value = nextProgress
    }
  }
}

export async function cancelBedrockGameInstall(id: string): Promise<boolean> {
  const cancelId = id || activeBedrockInstallId.value
  if (!cancelId || !activeBedrockInstallId.value) {
    return false
  }
  const pendingCall = activeBedrockInstallCall
  if (bedrockInstallProgress.value[cancelId]) {
    const nextProgress = { ...bedrockInstallProgress.value }
    delete nextProgress[cancelId]
    bedrockInstallProgress.value = nextProgress
  }
  bedrockInstallLastProgress.value = null
  bedrockInstallLastSummary.value = null
  bedrockInstallDialogOpen.value = false
  activeBedrockInstallId.value = ''
  showAppToast('已取消下载')
  const wait = (async () => {
    await callCore<{ cancelled: boolean; finished: boolean }>('bedrock_install_cancel', {}).catch(() => undefined)
    // The core clears its cancel flag when an install job starts. If cancel lands just
    // before that, keep signalling until the in-flight job actually exits.
    for (let attempt = 0; attempt < 80 && pendingCall && !pendingCall.done; attempt += 1) {
      await new Promise<void>((resolve) => window.setTimeout(resolve, 120))
      await callCore<{ cancelled: boolean; finished: boolean }>('bedrock_install_cancel', {}).catch(() => undefined)
    }
    await refreshVersions('bedrock').catch(() => undefined)
  })()
  pendingBedrockInstallCancel = wait
  void wait.finally(() => {
    if (pendingBedrockInstallCancel === wait) {
      pendingBedrockInstallCancel = null
    }
  })
  await wait
  return true
}

export async function loadJavaLoaderVersions(
  loader: JavaLoader,
  minecraft: string,
  refresh = false,
): Promise<LoaderVersion[]> {
  loaderLoading.value = true
  loaderError.value = null
  try {
    const result = await callCore<{ versions: LoaderVersion[]; loaderUnavailable?: boolean }>('java_loader_versions', { loader, minecraft, refresh })
    if (loaderVersions.value.some((item) => item.version === '')) {
      loaderVersions.value = []
    }
    loaderVersions.value = result.versions
    if (result.loaderUnavailable || result.versions.length === 0) {
      loaderError.value = '此版本无对应的模组加载器'
    }
    return result.versions
  } catch (cause) {
    loaderError.value = errorMessage(cause)
    loaderVersions.value = []
    return []
  } finally {
    loaderLoading.value = false
  }
}

export interface OfficialSkinLookup {
  id: string
  name: string
  model: 'CLASSIC' | 'SLIM'
  dataUrl: string
  sourceUrl: string
}

export async function lookupOfficialSkin(username: string): Promise<OfficialSkinLookup> {
  return callCore<OfficialSkinLookup>('microsoft_skin_lookup', { username })
}

export async function importOfflineSkin(
  name: string,
  model: 'wide' | 'slim',
  dataUrl: string,
  metadata?: SkinImportMetadata,
): Promise<SkinInfo> {
  const request: Record<string, unknown> = { name, model, dataUrl }
  if (metadata?.source) {
    request.source = metadata.source
  }
  if (metadata?.sourceLabel) {
    request.sourceLabel = metadata.sourceLabel
  }
  if (metadata?.sourceUrl) {
    request.sourceUrl = metadata.sourceUrl
  }
  if (metadata?.author) {
    request.author = metadata.author
  }
  if (metadata?.remoteId) {
    request.remoteId = metadata.remoteId
  }
  const result = await callCore<{ config: AclConfig; skin: SkinInfo }>('skin_import', request)
  config.value = result.config
  const listed = await callCore<{ skins: SkinInfo[] }>('skins_list')
  skins.value = listed.skins
  await saveJavaSkinPackForSkin(result.skin)
  return result.skin
}

export async function updateOfflineSkin(id: string, name: string, model: 'wide' | 'slim'): Promise<SkinInfo> {
  const result = await callCore<{ config: AclConfig; skin: SkinInfo }>('skin_update', { id, name, model })
  config.value = result.config
  const listed = await callCore<{ skins: SkinInfo[] }>('skins_list')
  skins.value = listed.skins
  return result.skin
}

export async function removeOfflineSkin(id: string): Promise<void> {
  const result = await callCore<{ config: AclConfig; skins: SkinInfo[]; selected: string }>('skin_remove', { id })
  config.value = result.config
  skins.value = result.skins
}

export async function selectOfflineCape(id: string): Promise<void> {
  const result = await callCore<OfflineCapeState & { config: AclConfig }>('cape_select', { id })
  config.value = result.config
  offlineCapes.value = result.capes
  offlineCapeSelected.value = result.selected
}

export async function importOfflineCape(name: string, dataUrl: string): Promise<OfflineCape> {
  const result = await callCore<OfflineCapeState & { config: AclConfig; imported: string }>('cape_import', { name, dataUrl })
  config.value = result.config
  offlineCapes.value = result.capes
  offlineCapeSelected.value = result.selected
  return result.capes.find((cape) => cape.id === result.imported) ?? result.capes[result.capes.length - 1]
}

export async function removeOfflineCape(id: string): Promise<void> {
  const result = await callCore<OfflineCapeState & { config: AclConfig }>('cape_remove', { id })
  config.value = result.config
  offlineCapes.value = result.capes
  offlineCapeSelected.value = result.selected
}

export async function refreshMicrosoftProfile(): Promise<MicrosoftProfile> {
  const result = await callCore<{ profile: MicrosoftProfile; accounts: AccountsStatus }>('microsoft_profile', { refresh: true })
  accounts.value = result.accounts
  return result.profile
}

export async function applyMicrosoftSkin(skin: SkinInfo): Promise<{ profile: MicrosoftProfile; message: string }> {
  const sourceUrl = await loadSkinTextureDataUrl(skin.texture)
  const image = await loadSkinImage(sourceUrl)
  const dataUrl = normalizeSkinImage(image)
  const model = skin.model === 'slim' ? 'slim' : 'wide'
  const result = await callCore<{ profile: MicrosoftProfile; accounts: AccountsStatus; message: string }>('microsoft_skin_apply', {
    dataUrl,
    model,
  })
  accounts.value = result.accounts
  await callCore('java_skin_pack_save', { dataUrl, model }).catch(() => undefined)
  return { profile: result.profile, message: result.message }
}

export async function applyMicrosoftCape(capeId: string): Promise<{ profile: MicrosoftProfile; message: string }> {
  const result = await callCore<{ profile: MicrosoftProfile; accounts: AccountsStatus; message: string }>('microsoft_cape_apply', { capeId })
  accounts.value = result.accounts
  return { profile: result.profile, message: result.message }
}

export async function refreshTerracotta(): Promise<TerracottaStatus> {
  const result = await callCore<TerracottaStatus>('terracotta_status')
  terracotta.value = result
  return result
}

export async function installTerracotta(): Promise<TerracottaStatus> {
  ensureDownloadSlot('terracotta')
  if (terracottaInstallProgress.value) {
    throw new CoreCallError('INSTALL_BUSY', DOWNLOAD_BUSY_MESSAGE)
  }
  terracottaInstallProgress.value = {
    phase: 'checking',
    percent: 1,
    downloadedBytes: 0,
    totalBytes: 0,
    speedBytesPerSecond: 0,
    label: '正在检查陶瓦联机组件',
  }
  let succeeded = false
  try {
    const result = await callCore<TerracottaStatus>('terracotta_install')
    terracotta.value = result
    succeeded = true
    return result
  } finally {
    window.setTimeout(() => {
      terracottaInstallProgress.value = null
    }, succeeded ? 900 : 250)
  }
}

export async function cancelTerracottaInstall(): Promise<void> {
  try {
    await callCore<{ cancelled: boolean }>('terracotta_cancel')
  } catch {
    // cancel is best-effort; the UI still resets and core cleans partial files when the install task exits
  }
  terracottaInstallProgress.value = null
}

export async function startTerracotta(player: string, room: string): Promise<TerracottaStatus> {
  const result = await callCore<TerracottaStatus>('terracotta_start', { player, room })
  terracotta.value = result
  return result
}

export async function joinTerracotta(player: string, room: string): Promise<TerracottaStatus> {
  const result = await callCore<TerracottaStatus>('terracotta_join', { player, room })
  terracotta.value = result
  return result
}

export async function resetTerracotta(): Promise<TerracottaStatus> {
  const result = await callCore<TerracottaStatus>('terracotta_reset')
  terracotta.value = result
  return result
}

export async function stopTerracotta(): Promise<TerracottaStatus> {
  const result = await callCore<TerracottaStatus>('terracotta_stop')
  terracotta.value = result
  return result
}

export interface BedrockTunnelStatus {
  running: boolean
  role: 'host' | 'guest' | ''
  roomCode: string
  hostVirtualIp: string
  remotePort: number
  localPort: number
  transport: string
  runtimeVersion: string
  license: string
  source: string
  portMappingHint: string
}

export async function startBedrockTunnel(role: 'host' | 'guest', roomCode: string): Promise<BedrockTunnelStatus> {
  return callCore<BedrockTunnelStatus>('bedrock_tunnel_start', { role, roomCode })
}

export async function stopBedrockTunnel(): Promise<BedrockTunnelStatus> {
  return callCore<BedrockTunnelStatus>('bedrock_tunnel_stop')
}

export async function refreshBedrockTunnel(): Promise<BedrockTunnelStatus> {
  return callCore<BedrockTunnelStatus>('bedrock_tunnel_status')
}

function applyFriendsOverview(result: FriendsOverview): FriendsOverview {
  if (JSON.stringify(friendsOverview.value) !== JSON.stringify(result)) {
    friendsOverview.value = result
  }
  friendsError.value = ''
  return friendsOverview.value
}

export async function refreshFriendsOverview(silent = false): Promise<FriendsOverview> {
  if (!silent) {
    friendsLoading.value = true
  }
  try {
    const result = await callCore<FriendsOverview>('friend_overview')
    const hadAccount = Boolean(friendsOverview.value.account)
    applyFriendsOverview(result)
    if (result.sessionExpired && hadAccount) {
      showAppToast('ACL 账户登录已过期，请重新登录')
    }
    return result
  } catch (cause) {
    friendsError.value = errorMessage(cause)
    throw cause
  } finally {
    friendsLoading.value = false
  }
}

export interface EmailCodeResult {
  sent: boolean
  message?: string
  devCode?: string
}

export interface AccountSessionInfo {
  id: string
  current?: boolean
  user_agent?: string
  created_at?: string
  last_seen_at?: string
}

export async function sendFriendEmailCode(email: string, purpose: 'register' = 'register'): Promise<EmailCodeResult> {
  return callCore<EmailCodeResult>('friend_account_send_code', { email, purpose })
}

export async function registerFriendAccount(email: string, username: string, password: string): Promise<FriendsOverview> {
  const result = await callCore<FriendsOverview>('friend_account_register', { email, username, password })
  return applyFriendsOverview(result)
}

export async function verifyFriendEmail(email: string, code: string): Promise<FriendsOverview> {
  const result = await callCore<FriendsOverview>('friend_account_verify_email', { email, code })
  return applyFriendsOverview(result)
}

export async function refreshFriendSession(): Promise<FriendsOverview> {
  const result = await callCore<FriendsOverview>('friend_account_refresh_session')
  return applyFriendsOverview(result)
}

export interface LoginChallenge {
  twoFactorRequired: true
  challengeToken: string
  maskedEmail?: string
  expiresIn?: number
  devCode?: string
  message?: string
}

export function isLoginChallenge(value: unknown): value is LoginChallenge {
  return Boolean(value && typeof value === 'object' && (value as { twoFactorRequired?: unknown }).twoFactorRequired === true)
}

export async function loginFriendAccount(identifier: string, password: string): Promise<FriendsOverview | LoginChallenge> {
  const result = await callCore<FriendsOverview | LoginChallenge>('friend_account_login', { identifier, password })
  if (isLoginChallenge(result)) {
    return result
  }
  return applyFriendsOverview(result)
}

export async function verifyFriendLogin2FA(challengeToken: string, code: string): Promise<FriendsOverview> {
  const result = await callCore<FriendsOverview>('friend_account_login_2fa', { challengeToken, code })
  return applyFriendsOverview(result)
}

export async function resendFriendLogin2FA(challengeToken: string): Promise<LoginChallenge> {
  return callCore<LoginChallenge>('friend_account_login_2fa_resend', { challengeToken })
}

export interface AccountTwoFactorCodeResult {
  ok: boolean
  action: 'enable' | 'disable'
  maskedEmail?: string
  expiresIn?: number
  devCode?: string
  message?: string
}

export async function sendFriend2FACode(action: 'enable' | 'disable'): Promise<AccountTwoFactorCodeResult> {
  return callCore<AccountTwoFactorCodeResult>('friend_account_2fa_code', { action })
}

export async function enableFriend2FA(code: string): Promise<FriendsOverview> {
  const result = await callCore<FriendsOverview>('friend_account_2fa_enable', { code })
  return applyFriendsOverview(result)
}

export async function disableFriend2FA(code: string): Promise<FriendsOverview> {
  const result = await callCore<FriendsOverview>('friend_account_2fa_disable', { code })
  return applyFriendsOverview(result)
}

export interface AccountDeleteCodeResult {
  ok: boolean
  maskedEmail?: string
  expiresIn?: number
  devCode?: string
  message?: string
}

export async function sendDeleteFriendAccountCode(): Promise<AccountDeleteCodeResult> {
  return callCore<AccountDeleteCodeResult>('friend_account_delete_code', {})
}

export async function deleteFriendAccount(password: string, confirmation: string, code: string): Promise<FriendsOverview> {
  const result = await callCore<FriendsOverview>('friend_account_delete', { password, confirmation, code })
  return applyFriendsOverview(result)
}

export async function listFriendSessions(): Promise<AccountSessionInfo[]> {
  const result = await callCore<{ sessions?: AccountSessionInfo[]; items?: AccountSessionInfo[] }>('friend_account_sessions')
  if (Array.isArray(result.items)) return result.items
  return Array.isArray(result.sessions) ? result.sessions : []
}

export async function revokeFriendSession(sessionId: string): Promise<void> {
  await callCore<{ ok: boolean }>('friend_account_session_revoke', { sessionId })
}

export async function changeFriendPassword(currentPassword: string, newPassword: string): Promise<string> {
  const result = await callCore<{ message?: string }>('friend_account_password_change', { currentPassword, newPassword })
  return result.message ?? '密码已更新'
}

export async function resetFriendPassword(token: string, newPassword: string): Promise<string> {
  const result = await callCore<{ message?: string }>('friend_account_password_reset', { token, newPassword })
  return result.message ?? '密码已重置'
}

export async function logoutFriendAccount(): Promise<FriendsOverview> {
  const cleanup: Promise<unknown>[] = []
  if (hostedLobbyRoomId.value) {
    cleanup.push(removeLobbyRoom(hostedLobbyRoomId.value).catch(() => undefined))
  }
  await Promise.all(cleanup)
  if (terracottaIsActive(terracotta.value)) {
    await stopTerracotta().catch(() => undefined)
  }
  if (lastServerStatus.value?.running) {
    await stopServer(lastServerStatus.value.id).catch(() => undefined)
  }
  const result = await callCore<FriendsOverview>('friend_account_logout')
  hostedLobbyRoomId.value = ''
  hostedLobbyServerId.value = ''
  lobbyOverview.value = { ...lobbyOverview.value, loggedIn: false, account: null }
  return applyFriendsOverview(result)
}

export async function renameFriendAccount(username: string): Promise<FriendsOverview> {
  const result = await callCore<FriendsOverview>('friend_account_rename', { username })
  return applyFriendsOverview(result)
}

export async function setFriendAccountAvatar(avatar: string): Promise<FriendsOverview> {
  const result = await callCore<FriendsOverview>('friend_account_set_avatar', { avatar })
  return applyFriendsOverview(result)
}

export async function linkFriendMicrosoft(): Promise<FriendsOverview> {
  const result = await callCore<FriendsOverview>('friend_account_link_microsoft')
  return applyFriendsOverview(result)
}

export async function unlinkFriendMicrosoft(microsoftId?: string): Promise<FriendsOverview> {
  const payload = microsoftId ? { microsoftId } : {}
  const result = await callCore<FriendsOverview>('friend_account_unlink_microsoft', payload)
  return applyFriendsOverview(result)
}

export async function addFriendByAclId(aclId: string): Promise<FriendsOverview> {
  const result = await callCore<FriendsOverview>('friend_add', { aclId })
  return applyFriendsOverview(result)
}

export async function respondFriendRequest(requestId: string, accept: boolean): Promise<FriendsOverview> {
  const result = await callCore<FriendsOverview>('friend_request_respond', { requestId, accept })
  return applyFriendsOverview(result)
}

export async function cancelFriendRequest(requestId: string): Promise<FriendsOverview> {
  const result = await callCore<FriendsOverview>('friend_request_cancel', { requestId })
  return applyFriendsOverview(result)
}

export async function removeFriend(aclId: string): Promise<FriendsOverview> {
  const result = await callCore<FriendsOverview>('friend_remove', { aclId })
  return applyFriendsOverview(result)
}

export async function updateFriendMeta(
  aclId: string,
  patch: { favorite?: boolean; note?: string },
): Promise<FriendsOverview> {
  const result = await callCore<FriendsOverview>('friend_update', { aclId, ...patch })
  return applyFriendsOverview(result)
}

export async function createFriendInvite(aclId: string, room: string): Promise<FriendsOverview> {
  const result = await callCore<FriendsOverview>('friend_invite_create', { aclId, room })
  return applyFriendsOverview(result)
}

export async function respondFriendInvite(
  inviteId: string,
  accept: boolean,
): Promise<{ overview: FriendsOverview; invite: FriendInvite | null }> {
  const result = await callCore<FriendsOverview>('friend_invite_respond', { inviteId, accept })
  const invite = result.resolvedInvite ?? null
  applyFriendsOverview(result)
  return { overview: result, invite }
}

export async function cancelFriendInvite(inviteId: string): Promise<FriendsOverview> {
  const result = await callCore<FriendsOverview>('friend_invite_cancel', { inviteId })
  return applyFriendsOverview(result)
}

export interface FriendJoinRequestInput {
  aclId: string
  edition: Edition
  versionId: string
  mcVersion: string
  loader: string
  loaderVersion: string
  modCount: number
  targetPid?: number
}

export async function createFriendJoinRequest(input: FriendJoinRequestInput): Promise<FriendsOverview> {
  const result = await callCore<FriendsOverview>('friend_join_request_create', { ...input })
  return applyFriendsOverview(result)
}

export async function respondFriendJoinRequest(
  requestId: string,
  accept: boolean,
  room = '',
): Promise<{ overview: FriendsOverview; request: FriendJoinRequest | null }> {
  const result = await callCore<FriendsOverview>('friend_join_request_respond', { requestId, accept, room })
  const request = result.resolvedJoinRequest ?? null
  applyFriendsOverview(result)
  return { overview: result, request }
}

export async function cancelFriendJoinRequest(requestId: string): Promise<FriendsOverview> {
  const result = await callCore<FriendsOverview>('friend_join_request_cancel', { requestId })
  return applyFriendsOverview(result)
}

export async function removeVersion(edition: Edition, id: string): Promise<RemoveResult> {
  const result = await callCore<RemoveResult>('version_remove', { edition, id })
  config.value = result.config
  await refreshVersions(edition)
  return result
}

export async function getVersionHash(edition: Edition, id: string): Promise<VersionHash> {
  return callCore<VersionHash>('version_hash', { edition, id })
}

export async function updateVersionMeta(
  edition: Edition,
  id: string,
  patch: Partial<VersionMeta>,
): Promise<{ meta: VersionMeta; versionId: string }> {
  const result = await callCore<{ meta: VersionMeta; versionId?: string }>('version_meta_update', { edition, id, ...patch })
  await refreshVersions(edition)
  return { meta: result.meta, versionId: result.versionId || id }
}

export async function exportVersionScript(
  edition: Edition,
  id: string,
): Promise<{ path: string; filename: string; format: string }> {
  return callCore<{ path: string; filename: string; format: string }>('version_export_script', { edition, id })
}

export async function exportVersionModpack(
  edition: Edition,
  id: string,
  meta?: { name?: string; description?: string; author?: string; version?: string },
): Promise<{ path: string; filename: string; files: number; bytes: number }> {
  return callCore<{ path: string; filename: string; files: number; bytes: number }>('version_export_modpack', {
    edition,
    id,
    ...(meta?.name ? { name: meta.name } : {}),
    ...(meta?.description ? { description: meta.description } : {}),
    ...(meta?.author ? { author: meta.author } : {}),
    ...(meta?.version ? { version: meta.version } : {}),
  })
}

export async function detectJava(): Promise<JavaDetection> {
  const result = await callCore<JavaDetection>('java_detect')
  javaDetection.value = result
  return result
}

export async function beginMicrosoftAuthorization(): Promise<AuthorizationStartResult> {
  try {
    const authorization = await callCore<AuthorizationStart>('account_begin_authorization')
    return { ok: true, message: '', authorization }
  } catch (cause) {
    const code = cause instanceof CoreCallError ? cause.code : undefined
    return { ok: false, code, message: errorMessage(cause) }
  }
}

export async function pollMicrosoftAuthorization(): Promise<AuthorizationPollResult> {
  try {
    const result = await callCore<AuthorizationPollResult>('account_poll_authorization')
    if (result.status === 'linked') {
      if (result.accounts) {
        accounts.value = result.accounts
      } else {
        await refreshAccounts()
      }
    }
    return result
  } catch (cause) {
    return { status: 'failed', message: errorMessage(cause) }
  }
}

export async function cancelMicrosoftAuthorization(): Promise<void> {
  try {
    await callCore('account_cancel_authorization')
  } catch {
    return
  }
}

export async function beginMicrosoftLogin(): Promise<LoginStartResult> {
  try {
    const device = await callCore<DeviceCodeInfo>('account_begin_microsoft')
    return { ok: true, message: '', device }
  } catch (cause) {
    const code = cause instanceof CoreCallError ? cause.code : undefined
    return { ok: false, code, message: errorMessage(cause) }
  }
}

export async function pollMicrosoftLogin(deviceCode: string): Promise<MicrosoftPollResult> {
  try {
    const result = await callCore<MicrosoftPollResult>('account_poll_microsoft', { deviceCode })
    if (result.status === 'linked') {
      if (result.accounts) {
        accounts.value = result.accounts
      } else {
        await refreshAccounts()
      }
    }
    return result
  } catch (cause) {
    const code = cause instanceof CoreCallError ? cause.code : ''
    if (code === 'OAUTH_NOT_CONFIGURED') {
      return { status: 'failed', message: errorMessage(cause) }
    }
    return { status: 'failed', message: errorMessage(cause) }
  }
}

export async function switchMicrosoftAccount(id: string): Promise<{ ok: boolean; message: string }> {
  try {
    const result = await callCore<{ status: string; accounts: AccountsStatus }>('account_switch', { id })
    accounts.value = result.accounts
    await refreshMicrosoftProfile().catch(() => undefined)
    return { ok: true, message: '已切换微软账号' }
  } catch (cause) {
    return { ok: false, message: errorMessage(cause) }
  }
}

export async function removeMicrosoftAccount(id: string): Promise<{ ok: boolean; message: string }> {
  try {
    accounts.value = await callCore<AccountsStatus>('account_remove', { id })
    return { ok: true, message: '已移除账号' }
  } catch (cause) {
    return { ok: false, message: errorMessage(cause) }
  }
}

export async function signOutMicrosoft(): Promise<{ ok: boolean; message: string }> {
  try {
    accounts.value = await callCore<AccountsStatus>('account_signout')
    return { ok: true, message: '已退出微软账号' }
  } catch (cause) {
    return { ok: false, message: errorMessage(cause) }
  }
}

export async function getBedrockCompatibility(): Promise<BedrockCompatibility> {
  const result = await callCore<BedrockCompatibility>('bedrock_compatibility')
  bedrockCompatibility.value = result
  return result
}

export async function refreshBedrockCompatibility(): Promise<void> {
  try {
    await getBedrockCompatibility()
  } catch {
    bedrockCompatibility.value = null
  }
}

export async function installBedrockRuntime(force = false): Promise<BedrockCompatibility> {
  const result = await callCore<BedrockCompatibility>('bedrock_runtime_install', { force })
  bedrockCompatibility.value = result
  if (result.state === 'ready') {
    bedrockAutoUpdateStatus.value = 'idle'
    bedrockAutoUpdateNotice.value = ''
  }
  if (result.state === 'ready' && !config.value.selectedBedrockVersion) {
    config.value = { ...config.value, selectedBedrockVersion: 'release' }
  }
  try {
    await refreshVersions('bedrock')
  } catch {
    versions.value = { ...versions.value, bedrock: [] }
  }
  return result
}

export async function uninstallBedrockRuntime(): Promise<BedrockCompatibility> {
  const result = await callCore<BedrockCompatibility>('bedrock_runtime_uninstall', {})
  bedrockCompatibility.value = result
  bedrockAutoUpdateStatus.value = 'idle'
  bedrockAutoUpdateNotice.value = ''
  if (config.value.selectedBedrockVersion === 'release') {
    config.value = { ...config.value, selectedBedrockVersion: '' }
  }
  try {
    await refreshVersions('bedrock')
  } catch {
    versions.value = { ...versions.value, bedrock: [] }
  }
  return result
}

export async function openBedrockRuntime(): Promise<BedrockCompatibility> {
  const result = await callCore<BedrockCompatibility>('bedrock_runtime_open', {})
  bedrockCompatibility.value = result
  return result
}

export async function autoUpdateBedrockRuntime(force = false): Promise<BedrockCompatibility | null> {
  if (bedrockAutoUpdateTask) {
    return bedrockAutoUpdateTask
  }
  const task = (async () => {
    const current = bedrockCompatibility.value
    if (!current || current.native || !current.compatible) {
      return current
    }
    const willUpdate = current.updateAvailable || current.state === 'update_available'
    bedrockAutoUpdateStatus.value = willUpdate ? 'updating' : 'checking'
    bedrockAutoUpdateNotice.value = willUpdate
      ? `正在更新 ${current.runtime.name}`
      : '正在检查更新'
    try {
      const result = await callCore<BedrockCompatibility>('bedrock_runtime_auto_update', { force })
      bedrockCompatibility.value = result
      if (result.updated) {
        const from = result.previousVersion || current.installedVersion || ''
        bedrockAutoUpdateStatus.value = 'updated'
        bedrockAutoUpdateNotice.value = `${result.runtime.name} 已更新到 ${result.runtime.version}`
        if (!config.value.selectedBedrockVersion) {
          config.value = { ...config.value, selectedBedrockVersion: 'release' }
        }
        try {
          await refreshVersions('bedrock')
        } catch {
          versions.value = { ...versions.value, bedrock: [] }
        }
      } else {
        bedrockAutoUpdateStatus.value = 'idle'
        bedrockAutoUpdateNotice.value = ''
      }
      return result
    } catch (cause) {
      bedrockAutoUpdateStatus.value = 'failed'
      bedrockAutoUpdateNotice.value = errorMessage(cause)
      try {
        bedrockCompatibility.value = await callCore<BedrockCompatibility>('bedrock_compatibility')
      } catch {
        return bedrockCompatibility.value
      }
      return bedrockCompatibility.value
    }
  })()
  bedrockAutoUpdateTask = task
  try {
    return await task
  } finally {
    if (bedrockAutoUpdateTask === task) {
      bedrockAutoUpdateTask = null
    }
  }
}

export async function prepareLaunch(edition: Edition): Promise<{ ok: boolean; message: string; code?: string }> {
  try {
    if (edition === 'java') {
      javaRuntimeProgress.value = null
    }
    const result = await callCore<{ version: string; compatibility?: BedrockCompatibility }>('launch_prepare', { edition })
    if (edition === 'bedrock' && result.compatibility) {
      const before = bedrockCompatibility.value
      const pending = before?.updateAvailable === true || before?.state === 'update_available'
      const versionChanged = before !== null && result.compatibility.ready && before.runtime.version !== result.compatibility.runtime.version
      bedrockCompatibility.value = result.compatibility
      if (result.compatibility.ready && (pending || versionChanged)) {
        const from = before?.installedVersion || before?.runtime.version || ''
        bedrockAutoUpdateStatus.value = 'updated'
        bedrockAutoUpdateNotice.value = `${result.compatibility.runtime.name} 已更新到 ${result.compatibility.runtime.version}`
      }
    }
    return { ok: true, message: result.version }
  } catch (cause) {
    const message = errorMessage(cause)
    const code = cause instanceof CoreCallError ? cause.code : 'CORE_ERROR'
    if (
      edition === 'bedrock' &&
      ['DOWNLOAD_FAILED', 'HASH_MISMATCH', 'COMPATIBILITY_INSTALL_FAILED'].includes(code)
    ) {
      bedrockAutoUpdateStatus.value = 'failed'
      bedrockAutoUpdateNotice.value = message
      try {
        bedrockCompatibility.value = await callCore<BedrockCompatibility>('bedrock_compatibility')
      } catch {
        bedrockCompatibility.value = bedrockCompatibility.value
      }
    }
    return { ok: false, message, code }
  }
}

export async function launchJava(
  username?: string,
  options?: { quickPlayMultiplayer?: string; quickPlaySingleplayer?: string; autoLanHost?: boolean },
): Promise<{ ok: boolean; message: string; pid?: number; code?: string }> {
  try {
    const request: Record<string, unknown> = {}
    if (username !== undefined) {
      request.username = username
    }
    const quickPlay = options?.quickPlayMultiplayer?.trim()
    if (quickPlay) {
      request.quickPlayMultiplayer = quickPlay
    }
    const quickPlayWorld = options?.quickPlaySingleplayer?.trim()
    if (quickPlayWorld) {
      request.quickPlaySingleplayer = quickPlayWorld
    }
    if (options?.autoLanHost) {
      request.autoLanHost = true
    }
    const result = await callCore<{ version: string; pid: number }>('java_launch', request)
    if (username !== undefined) {
      await recordOfflineLaunch()
    }
    return { ok: true, message: result.version, pid: result.pid }
  } catch (cause) {
    const code = cause instanceof CoreCallError ? cause.code : 'CORE_ERROR'
    return { ok: false, message: errorMessage(cause), code }
  }
}

export async function cancelLaunch(pid: number): Promise<{ cancelled: boolean; pid: number }> {
  if (pid > 0) {
    cancelledLaunchPids.add(pid)
    window.setTimeout(() => {
      cancelledLaunchPids.delete(pid)
    }, 60000)
  }
  try {
    return await callCore<{ cancelled: boolean; pid: number }>('launch_cancel', { pid })
  } catch (cause) {
    cancelledLaunchPids.delete(pid)
    throw cause
  }
}

export async function launchWindowStatus(
  pid: number,
  edition: Edition,
): Promise<{ visible: boolean; running: boolean; exited: boolean; title: string; pid: number }> {
  return callCore('launch_window_status', { pid, edition })
}

export async function getLocalNetworkAddress(): Promise<{ address: string; port: number }> {
  return callCore<{ address: string; port: number }>('network_local_address')
}

export async function launchBedrock(uri?: string): Promise<{ ok: boolean; message: string; pid?: number; code?: string; joinMode?: string; joinServer?: string }> {
  try {
    const result = await callCore<{ version: string; pid: number; joinMode?: string; joinServer?: string }>('bedrock_launch', uri ? { uri } : {})
    return { ok: true, message: result.version, pid: result.pid, joinMode: result.joinMode, joinServer: result.joinServer }
  } catch (cause) {
    const message = errorMessage(cause)
    const code = cause instanceof CoreCallError ? cause.code : 'CORE_ERROR'
    if (['DOWNLOAD_FAILED', 'HASH_MISMATCH', 'COMPATIBILITY_INSTALL_FAILED'].includes(code)) {
      bedrockAutoUpdateStatus.value = 'failed'
      bedrockAutoUpdateNotice.value = message
      try {
        bedrockCompatibility.value = await callCore<BedrockCompatibility>('bedrock_compatibility')
      } catch {
        bedrockCompatibility.value = bedrockCompatibility.value
      }
    }
    return { ok: false, message, code }
  }
}

export async function loadMultiplayerOverview(): Promise<MultiplayerOverview> {
  return callCore<MultiplayerOverview>('multiplayer_overview')
}

export async function saveMultiplayerRoom(input: MultiplayerRoomInput): Promise<{ room: MultiplayerRoom; rooms: MultiplayerRoom[] }> {
  return callCore<{ room: MultiplayerRoom; rooms: MultiplayerRoom[] }>('multiplayer_room_save', { ...input })
}

export async function removeMultiplayerRoom(id: string): Promise<{ id: string; removed: boolean; rooms: MultiplayerRoom[] }> {
  return callCore<{ id: string; removed: boolean; rooms: MultiplayerRoom[] }>('multiplayer_room_remove', { id })
}

export async function saveMultiplayerFriend(name: string, note = ''): Promise<{ friend: MultiplayerFriend; friends: MultiplayerFriend[] }> {
  return callCore<{ friend: MultiplayerFriend; friends: MultiplayerFriend[] }>('multiplayer_friend_save', { name, note })
}

export async function removeMultiplayerFriend(name: string): Promise<{ name: string; removed: boolean; friends: MultiplayerFriend[] }> {
  return callCore<{ name: string; removed: boolean; friends: MultiplayerFriend[] }>('multiplayer_friend_remove', { name })
}

export async function scanLanWorlds(timeoutMs = 1200): Promise<LanScanResult> {
  return callCore<LanScanResult>('multiplayer_scan_lan', { timeoutMs })
}

export async function probeStun(server = ''): Promise<StunProbeResult> {
  const request = server ? { server } : {}
  return callCore<StunProbeResult>('multiplayer_probe_stun', request)
}

export async function fetchServerCores(): Promise<{ cores: ServerCoreInfo[] }> {
  return callCore<{ cores: ServerCoreInfo[] }>('server_cores')
}

export async function fetchServerVersions(core: string, mcVersion = '', refresh = false): Promise<{ core: string; mcVersion: string; loaderCore: boolean; versions: ServerVersionEntry[] }> {
  return callCore<{ core: string; mcVersion: string; loaderCore: boolean; versions: ServerVersionEntry[] }>('server_versions', { core, mcVersion, refresh })
}

export async function inspectDedicatedServer(core: string, mcVersion: string, version = '', refresh = false): Promise<ServerInspectResult> {
  return callCore<ServerInspectResult>('server_inspect', { core, mcVersion, version, refresh })
}

export async function installDedicatedServer(core: string, mcVersion: string, version = '', refresh = false): Promise<DedicatedServerStatus> {
  const result = await callCore<DedicatedServerStatus>('server_install', { core, mcVersion, version, refresh })
  lastServerStatus.value = result
  return result
}

export async function listDedicatedServers(): Promise<{ servers: DedicatedServerStatus[] }> {
  return callCore<{ servers: DedicatedServerStatus[] }>('server_list')
}

export async function fetchServerStatus(id: string): Promise<ServerStatus> {
  const result = await callCore<ServerStatus>('server_status', { id })
  lastServerStatus.value = result
  return result
}

export async function prepareServer(id: string): Promise<ServerStatus> {
  const result = await callCore<ServerStatus>('server_prepare', { id })
  lastServerStatus.value = result
  return result
}

export async function configureServer(input: ServerConfigureInput): Promise<ServerStatus> {
  const result = await callCore<ServerStatus>('server_configure', { ...input })
  lastServerStatus.value = result
  return result
}

export async function startServer(id: string, acceptEula = false): Promise<ServerStatus> {
  const result = await callCore<ServerStatus>('server_start', { id, acceptEula })
  lastServerStatus.value = result
  return result
}

export async function stopServer(id: string): Promise<{ id: string; pid: number | null; stopped: boolean }> {
  const result = await callCore<{ id: string; pid: number | null; stopped: boolean }>('server_stop', { id })
  if (lastServerStatus.value && lastServerStatus.value.id === id) {
    lastServerStatus.value = { ...lastServerStatus.value, running: false, pid: null, startedAt: null }
  }
  return result
}

let lobbyOverviewTask: Promise<LobbyOverview> | null = null

export async function loadLobbyOverview(): Promise<LobbyOverview> {
  if (lobbyOverviewTask) {
    return lobbyOverviewTask
  }
  lobbyLoading.value = true
  lobbyOverviewTask = (async () => {
    const result = await callCore<LobbyOverview>('lobby_overview')
    if (JSON.stringify(lobbyOverview.value) !== JSON.stringify(result)) {
      lobbyOverview.value = result
    }
    lobbyLoaded.value = true
    const me = result.account?.aclId ?? ''
    const ownRoom = me ? result.rooms.find((room) => !room.id.startsWith('net-') && room.hostAclId === me) : undefined
    const ownServers = me
      ? result.servers.filter((server) => !server.id.startsWith('net-') && server.hostAclId === me && !server.official)
      : []
    if (ownRoom) {
      hostedLobbyRoomId.value = ownRoom.id
    } else if (hostedLobbyRoomId.value && !result.rooms.some((room) => room.id === hostedLobbyRoomId.value)) {
      hostedLobbyRoomId.value = ''
    }
    if (ownServers.length > 0) {
      if (!ownServers.some((server) => server.id === hostedLobbyServerId.value)) {
        hostedLobbyServerId.value = ownServers[0].id
      }
    } else {
      hostedLobbyServerId.value = ''
    }
    return result
  })().finally(() => {
    lobbyOverviewTask = null
    lobbyLoading.value = false
  })
  return lobbyOverviewTask
}

export async function publishLobbyRoom(input: LobbyRoomInput): Promise<{ room: LobbyRoom; shared: boolean }> {
  const result = await callCore<{ room: LobbyRoom; rooms: LobbyRoom[]; shared?: boolean }>('lobby_room_publish', { ...input })
  const remoteRooms = lobbyOverview.value.rooms.filter(
    (room) => room.id.startsWith('net-') && !result.rooms.some((local) => local.roomCode === room.roomCode),
  )
  lobbyOverview.value = { ...lobbyOverview.value, rooms: [...result.rooms, ...remoteRooms] }
  hostedLobbyRoomId.value = result.room.id
  return { room: result.room, shared: result.shared !== false }
}

export async function removeLobbyRoom(id: string): Promise<void> {
  const result = await callCore<{ id: string; removed: boolean; rooms: LobbyRoom[] }>('lobby_room_remove', { id })
  const remoteRooms = lobbyOverview.value.rooms.filter(
    (room) => room.id.startsWith('net-') && !result.rooms.some((local) => local.roomCode === room.roomCode),
  )
  lobbyOverview.value = { ...lobbyOverview.value, rooms: [...result.rooms, ...remoteRooms] }
  if (hostedLobbyRoomId.value === id) {
    hostedLobbyRoomId.value = ''
  }
}

export async function publishLobbyServer(input: LobbyServerInput): Promise<{ server: LobbyServer; shared: boolean }> {
  const result = await callCore<{ server: LobbyServer; servers: LobbyServer[]; shared?: boolean }>('lobby_server_publish', { ...input })
  const remoteServers = lobbyOverview.value.servers.filter(
    (server) =>
      server.id.startsWith('net-') &&
      !result.servers.some((local) => local.address === server.address && local.port === server.port),
  )
  lobbyOverview.value = { ...lobbyOverview.value, servers: [...result.servers, ...remoteServers] }
  hostedLobbyServerId.value = result.server.id
  return { server: result.server, shared: result.shared !== false }
}

export async function removeLobbyServer(id: string): Promise<void> {
  const result = await callCore<{ id: string; removed: boolean; servers: LobbyServer[] }>('lobby_server_remove', { id })
  const remoteServers = lobbyOverview.value.servers.filter(
    (server) =>
      server.id.startsWith('net-') &&
      !result.servers.some((local) => local.address === server.address && local.port === server.port),
  )
  const servers = [...result.servers, ...remoteServers]
  lobbyOverview.value = { ...lobbyOverview.value, servers }
  if (hostedLobbyServerId.value === id) {
    const me = lobbyOverview.value.account?.aclId ?? ''
    const remainingOwn = me
      ? servers.find((server) => !server.id.startsWith('net-') && server.hostAclId === me && !server.official)
      : undefined
    hostedLobbyServerId.value = remainingOwn?.id ?? ''
  }
}

export async function syncWindowBehavior(enabled: boolean): Promise<void> {
  if (!isTauriRuntime()) {
    return
  }
  try {
    await invoke('set_minimize_on_close', { enabled })
  } catch {
    void 0
  }
}

export async function quitApplication(): Promise<void> {
  if (isTauriRuntime()) {
    await invoke('force_quit')
  } else {
    window.close()
  }
}

export async function stopNetworkingAndQuit(): Promise<void> {
  try {
    if (hostedLobbyRoomId.value) {
      await removeLobbyRoom(hostedLobbyRoomId.value).catch(() => undefined)
    }
    const status = terracotta.value
    if (terracottaIsActive(status)) {
      await stopTerracotta().catch(() => undefined)
    }
    await stopBedrockTunnel().catch(() => undefined)
    if (lastServerStatus.value?.running) {
      await stopServer(lastServerStatus.value.id).catch(() => undefined)
    }
  } finally {
    trayQuitPrompt.value = false
    await quitApplication()
  }
}

export async function backupServer(id: string): Promise<ServerBackupResult> {
  return callCore<ServerBackupResult>('server_backup', { id })
}

export async function verifyJavaVersion(id: string): Promise<JavaVerifyResult> {
  return callCore<JavaVerifyResult>('java_verify', { id })
}

export async function repairJavaVersion(id: string): Promise<VersionRepairResult> {
  return callCore<VersionRepairResult>('version_repair', { id })
}

export async function repairVersion(edition: 'java' | 'bedrock', id: string, mode: 'missing' | 'full' = 'missing'): Promise<VersionRepairResult> {
  return callCore<VersionRepairResult>('version_repair', { id, edition, mode })
}

export interface VersionImportResult {
  edition: 'java' | 'bedrock'
  kind: 'java' | 'bedrock' | 'modpack'
  id: string
  ids: string[]
  message: string
  warnings: string[]
}

export async function importGame(path: string, name?: string): Promise<VersionImportResult> {
  const request: Record<string, unknown> = { path }
  if (name && name.trim()) request.name = name.trim()
  const result = await callCore<VersionImportResult>('version_import_game', request)
  await Promise.all([refreshVersions('java').catch(() => undefined), refreshVersions('bedrock').catch(() => undefined)])
  return result
}

export async function ensureJavaRuntime(id?: string): Promise<JavaEnsureResult> {
  return callCore<JavaEnsureResult>('java_ensure', id ? { id } : {})
}

export async function diagnoseJava(id?: string, exitCode?: number, includeLogs?: boolean): Promise<JavaDiagnosis> {
  const request: Record<string, unknown> = {}
  if (id) request.id = id
  if (typeof exitCode === 'number') request.exitCode = exitCode
  if (includeLogs) request.includeLogs = true
  return callCore<JavaDiagnosis>('java_diagnose', request)
}

export async function repairJava(id?: string, exitCode?: number, includeLogs?: boolean): Promise<JavaRepairResult> {
  const request: Record<string, unknown> = {}
  if (id) request.id = id
  if (typeof exitCode === 'number') request.exitCode = exitCode
  if (includeLogs) request.includeLogs = true
  return callCore<JavaRepairResult>('java_repair', request)
}

export async function scanMods(): Promise<ModScanResult> {
  return callCore<ModScanResult>('mods_scan')
}

export async function loadWorldBackups(): Promise<WorldBackupsResult> {
  return callCore<WorldBackupsResult>('world_backups')
}

export async function createWorldBackup(world: string): Promise<WorldBackupCreateResult> {
  return callCore<WorldBackupCreateResult>('world_backup', { world })
}

export async function restoreWorldBackup(world: string, backup: string): Promise<WorldRestoreResult> {
  return callCore<WorldRestoreResult>('world_restore', { world, backup })
}

export async function pickDirectory(title = '选择文件夹'): Promise<string | null> {
  if (!isTauriRuntime()) {
    return null
  }
  return invoke<string | null>('pick_directory', { title })
}

export async function openManagedDirectory(path: string): Promise<{ ok: boolean; message: string }> {
  if (!isTauriRuntime()) {
    return { ok: true, message: '已打开目录' }
  }
  try {
    await invoke<boolean>('open_directory', { path })
    return { ok: true, message: '已请求打开目录' }
  } catch (cause) {
    return { ok: false, message: errorMessage(cause) }
  }
}

export async function copyText(text: string): Promise<boolean> {
  if (typeof navigator !== 'undefined' && navigator.clipboard?.writeText) {
    try {
      await navigator.clipboard.writeText(text)
      return true
    } catch {
      void 0
    }
  }
  if (typeof document !== 'undefined') {
    const area = document.createElement('textarea')
    area.value = text
    area.style.position = 'fixed'
    area.style.opacity = '0'
    document.body.appendChild(area)
    area.select()
    let copied = false
    try {
      copied = document.execCommand('copy')
    } catch {
      copied = false
    }
    area.remove()
    return copied
  }
  return false
}

export async function openExternalUrl(url: string): Promise<boolean> {
  let parsed: URL
  try {
    parsed = new URL(url)
  } catch {
    return false
  }
  if (parsed.protocol !== 'https:') {
    return false
  }
  if (isTauriRuntime()) {
    try {
      return await invoke<boolean>('open_external_url', { url })
    } catch {
      return false
    }
  }
  if (typeof window !== 'undefined') {
    window.open(url, '_blank', 'noopener,noreferrer')
    return true
  }
  return false
}

export function navigate(id: NavId): void {
  if (id === activeNav.value) return
  navHistory.value = [...navHistory.value.slice(-29), activeNav.value]
  activeNav.value = id
}

export function goBack(): boolean {
  while (navHistory.value.length > 0) {
    const previous = navHistory.value[navHistory.value.length - 1]
    navHistory.value = navHistory.value.slice(0, -1)
    if (previous !== activeNav.value) {
      activeNav.value = previous
      return true
    }
  }
  return false
}

export function openMicrosoftAccountPanel(): void {
  accountGroup.value = 'official'
  accountPanelOpen.value = true
}

export function useAclClient() {
  return {
    config,
    skins,
    versions,
    accounts,
    catalog,
    catalogLoading,
    catalogError,
    downloadSourceProbe,
    downloadSourceProbing,
    javaDetection,
    javaRuntimeProgress,
    javaInstallProgress,
    javaInstallTask,
    javaInstallDialogOpen,
    downloadQuitPrompt,
    downloadCompleteNotice,
    appToast,
    showAppToast,
    showDownloadCompleteNotice,
    dismissDownloadCompleteNotice,
    formatDownloadBytes,
    formatDownloadSpeed,
    startJavaInstall,
    cancelJavaInstall,
    confirmQuitDuringDownload,
    isOnline,
    offlineLaunchReminder,
    dismissOfflineLaunchReminder,
    MINECRAFT_STORE_URL,
    ready,
    initError,
    bootstrapInfo,
    bridgeMode,
    activeNav,
    navHistory,
    canGoBack,
    accountGroup,
    accountPanelOpen,
    bedrockCompatibility,
    bedrockAutoUpdateStatus,
    bedrockAutoUpdateNotice,
    bedrockCatalog,
    bedrockAddons,
    bedrockAddonsLoading,
    bedrockAddonsError,
    loadBedrockAddons,
    importBedrockAddon,
    importBedrockAddonLocal,
    removeBedrockAddon,
    searchBedrockResources,
    loadBedrockResourceDetail,
    installBedrockResource,
    bedrockCatalogLoading,
    bedrockCatalogError,
    bedrockInstallProgress,
    activeBedrockInstallId,
    bedrockInstallDialogOpen,
    bedrockInstallLastProgress,
    bedrockInstallLastSummary,
    downloadRequestedTab,
    cancelBedrockGameInstall,
    loaderVersions,
    loaderLoading,
    loaderError,
    terracotta,
    terracottaInstallProgress,
    friendsOverview,
    friendsLoading,
    friendsError,
    lobbyOverview,
    lobbyLoading,
    lobbyLoaded,
    lastServerStatus,
    gameCrash,
    trayQuitPrompt,
    hostedLobbyRoomId,
    hostedLobbyServerId,
    hasActiveNetworking,
    quitPromptTitle,
    currentSkin,
    offlineSkin,
    currentEdition,
    microsoftAccount,
    microsoftProfile,
    offlineCapes,
    offlineCapeSelected,
    activeCape,
    activeMicrosoftCape,
    selectedOfflineCape,
    selectedVersion,
    selectedVersionLabel,
    editionVersions,
    appUpdate,
    appUpdateChecking,
    updateDialogOpen,
    updateDialogReason,
    appUpdatePhase,
    appUpdateError,
    showUpdateDialog,
    dismissUpdateDialog,
    openUpdateDownloadPage,
    installAppUpdate,
    checkAppUpdate,
    init: initAcl,
    notifyAppReady,
    updateConfig,
    setEdition,
    selectSkin,
    selectVersion,
    refreshVersions,
    refreshAccounts,
    loadJavaCatalog,
    probeDownloadSource,
    loadBedrockCatalog,
    installBedrockGame,
    loadJavaLoaderVersions,
    installJavaVersion,
    javaInstallTaskTitle,
    searchResources,
    loadResourceVersions,
    cancelResourceInstall,
    installResource,
    resourceInstallProgress,
    resourceInstallBusy,
    resourceInstallDialogOpen,
    resourceInstallTask,
    loadResourceLibrary,
    removeResource,
    importResourceFiles,
    pickFiles,
    searchSkinLibrary,
    consumeSkinLibraryPrefetch,
    loadRemoteImage,
    loadRemoteSkinImage,
    loadRemoteSkinTexture,
    refreshNetworkStatus,
    refreshSystemMemory,
    lookupOfficialSkin,
    importOfflineSkin,
    updateOfflineSkin,
    removeOfflineSkin,
    selectOfflineCape,
    importOfflineCape,
    removeOfflineCape,
    bedrockCapeSelect,
    saveBedrockSkin,
    clearBedrockSkin,
    selectBedrockSkin,
    refreshMicrosoftProfile,
    applyMicrosoftSkin,
    applyMicrosoftCape,
    refreshTerracotta,
    fetchServerCores,
    fetchServerVersions,
    inspectDedicatedServer,
    installDedicatedServer,
    listDedicatedServers,
    fetchServerStatus,
    configureServer,
    startServer,
    stopServer,
    backupServer,
    prepareServer,
    loadMultiplayerOverview,
    installTerracotta,
    cancelTerracottaInstall,
    startTerracotta,
    joinTerracotta,
    resetTerracotta,
    stopTerracotta,
    startBedrockTunnel,
    stopBedrockTunnel,
    refreshBedrockTunnel,
    loadLobbyOverview,
    scanLanWorlds,
    customWallpaper,
    loadCustomWallpaper,
    saveCustomWallpaper,
    clearCustomWallpaper,
    getLobbyRoomPolicy,
    setLobbyRoomPolicy,
    publishLobbyRoom,
    removeLobbyRoom,
    publishLobbyServer,
    removeLobbyServer,
    syncWindowBehavior,
    quitApplication,
    stopNetworkingAndQuit,
    refreshFriendsOverview,
    sendFriendEmailCode,
    registerFriendAccount,
    verifyFriendEmail,
    refreshFriendSession,
    loginFriendAccount,
    verifyFriendLogin2FA,
    resendFriendLogin2FA,
    sendFriend2FACode,
    enableFriend2FA,
    disableFriend2FA,
    sendDeleteFriendAccountCode,
    deleteFriendAccount,
    listFriendSessions,
    revokeFriendSession,
    changeFriendPassword,
    resetFriendPassword,
    logoutFriendAccount,
    renameFriendAccount,
    setFriendAccountAvatar,
    linkFriendMicrosoft,
    unlinkFriendMicrosoft,
    addFriendByAclId,
    respondFriendRequest,
    cancelFriendRequest,
    removeFriend,
    updateFriendMeta,
    createFriendInvite,
    respondFriendInvite,
    cancelFriendInvite,
    createFriendJoinRequest,
    respondFriendJoinRequest,
    cancelFriendJoinRequest,
    removeVersion,
    getVersionHash,
    updateVersionMeta,
    exportVersionScript,
    exportVersionModpack,
    pickDirectory,
    detectJava,
    ensureJavaRuntime,
    diagnoseJava,
    repairJava,
    beginMicrosoftAuthorization,
    pollMicrosoftAuthorization,
    cancelMicrosoftAuthorization,
    beginMicrosoftLogin,
    pollMicrosoftLogin,
    signOutMicrosoft,
    switchMicrosoftAccount,
    removeMicrosoftAccount,
    getBedrockCompatibility,
    refreshBedrockCompatibility,
    installBedrockRuntime,
    uninstallBedrockRuntime,
    openBedrockRuntime,
    autoUpdateBedrockRuntime,
    prepareLaunch,
    launchJava,
    launchBedrock,
    getLocalNetworkAddress,
    cancelLaunch,
    launchWindowStatus,
    openExternalUrl,
    openManagedDirectory,
    verifyJavaVersion,
    repairJavaVersion,
    repairVersion,
    importGame,
    scanMods,
    loadWorldBackups,
    createWorldBackup,
    restoreWorldBackup,
    copyText,
    navigate,
    goBack,
    openMicrosoftAccountPanel,
  }
}