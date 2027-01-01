<script setup lang="ts">
import { computed, ref, watch } from 'vue'
import { CoreCallError, useAclClient, type InstallSummary, type JavaLoader, type LoaderVersion } from '../composables/useAclClient'
import AclDialog from './AclDialog.vue'
import AclIcon from './AclIcon.vue'
import VersionLogo from './VersionLogo.vue'
import LoaderInstallProgress from './LoaderInstallProgress.vue'

type LoaderChoice = JavaLoader | 'vanilla'

interface JavaVersionOption {
  id: string
  type?: string
  iconKind?: string
  image?: string
  releaseTime?: string
}

const props = defineProps<{
  open: boolean
  versions: JavaVersionOption[]
  initialVersion: string
  initialLoader?: LoaderChoice
  installedIds?: string[]
  installedVersions?: Array<{ id: string; loader?: string; loaderVersion?: string; mcVersion?: string }>
}>()

const emit = defineEmits<{
  close: []
  minimize: []
  installed: [summary: InstallSummary, loader: LoaderChoice, loaderVersion: string]
}>()

const client = useAclClient()

const loaderOptions: Array<{ id: LoaderChoice; label: string; logo: string; wordmark?: boolean }> = [
  { id: 'vanilla', label: '原版', logo: '/logos/java-edition-app.png' },
  { id: 'fabric', label: 'Fabric', logo: '/logos/loader-fabric.png' },
  { id: 'quilt', label: 'Quilt', logo: '/logos/loader-quilt.svg' },
  { id: 'forge', label: 'Forge', logo: '/logos/loader-forge-maven.png', wordmark: true },
  { id: 'neoforge', label: 'NeoForge', logo: '/logos/loader-neoforge.png', wordmark: true },
]
const loaderLabels: Record<LoaderChoice, string> = {
  vanilla: '原版',
  fabric: 'Fabric',
  quilt: 'Quilt',
  forge: 'Forge',
  neoforge: 'NeoForge',
}

const selectedGameVersion = ref(props.initialVersion)
const selectedLoader = ref<LoaderChoice>(props.initialLoader ?? 'vanilla')
const versionQuery = ref('')
const loaderVersions = ref<LoaderVersion[]>([])
const selectedLoaderVersion = ref('')
const loading = ref(false)
const error = ref('')
let loaderRequestSeq = 0

const activeTask = computed(() => client.javaInstallTask.value)
const installing = computed(() => activeTask.value?.status === 'running')
const filteredVersions = computed(() => {
  const query = versionQuery.value.trim().toLowerCase()
  return query ? props.versions.filter((item) => item.id.toLowerCase().includes(query)) : props.versions
})
const currentVersion = computed(() => props.versions.find((item) => item.id === selectedGameVersion.value))
const selectedLoaderLabel = computed(() => loaderLabels[selectedLoader.value])
const selectedInstalled = computed(() => {
  const gameVersion = selectedGameVersion.value
  if (!gameVersion) {
    return false
  }
  const installed = props.installedVersions ?? []
  if (selectedLoader.value === 'vanilla') {
    if (installed.length > 0) {
      return installed.some(
        (item) => item.id === gameVersion && (!item.loader || item.loader === 'vanilla'),
      )
    }
    return (props.installedIds ?? []).includes(gameVersion)
  }
  if (!selectedLoaderVersion.value) {
    return false
  }
  return installed.some(
    (item) =>
      item.loader === selectedLoader.value &&
      item.loaderVersion === selectedLoaderVersion.value &&
      (item.mcVersion === gameVersion || item.id === gameVersion),
  )
})
const title = computed(() => {
  if (selectedLoader.value === 'vanilla') {
    return '安装游戏'
  }
  return `安装 ${selectedLoaderLabel.value}`
})
const subtitle = computed(() => (selectedGameVersion.value ? `Minecraft Java ${selectedGameVersion.value}` : '选择游戏版本'))
const displayError = computed(() => (activeTask.value?.status === 'error' ? activeTask.value.errorMessage : error.value))
const needsLoaderVersion = computed(() => selectedLoader.value !== 'vanilla')
const canInstall = computed(
  () =>
    !installing.value &&
    !loading.value &&
    selectedGameVersion.value.length > 0 &&
    !selectedInstalled.value &&
    (!needsLoaderVersion.value || selectedLoaderVersion.value.length > 0),
)

function versionTypeText(version: JavaVersionOption | undefined): string {
  if (!version) {
    return ''
  }
  if (version.iconKind === 'april_fools') {
    return '愚人节'
  }
  if (version.type === 'release') {
    return '正式版'
  }
  if (version.type === 'snapshot') {
    return '快照'
  }
  if (version.type === 'old_beta') {
    return '旧测试版'
  }
  if (version.type === 'old_alpha') {
    return '远古版'
  }
  return version.type ?? ''
}

async function loadLoaderVersions(refresh = false, preserveVersion = ''): Promise<void> {
  const requestId = ++loaderRequestSeq
  if (selectedLoader.value === 'vanilla' || !selectedGameVersion.value) {
    loading.value = false
    loaderVersions.value = []
    selectedLoaderVersion.value = ''
    return
  }
  const loader = selectedLoader.value
  const gameVersion = selectedGameVersion.value
  const loaderLabel = selectedLoaderLabel.value
  loading.value = true
  if (!preserveVersion) {
    error.value = ''
  }
  loaderVersions.value = []
  if (!preserveVersion) {
    selectedLoaderVersion.value = ''
  }
  try {
    const result = await client.loadJavaLoaderVersions(loader, gameVersion, refresh)
    if (requestId !== loaderRequestSeq) {
      return
    }
    loaderVersions.value = result
    if (preserveVersion && result.some((item) => item.version === preserveVersion)) {
      selectedLoaderVersion.value = preserveVersion
    } else {
      selectedLoaderVersion.value = result.find((item) => item.stable)?.version ?? result[0]?.version ?? ''
    }
    if (result.length === 0) {
      error.value = '此版本无对应的模组加载器'
    }
  } catch (cause) {
    if (requestId !== loaderRequestSeq) {
      return
    }
    error.value = cause instanceof Error ? cause.message : String(cause)
  } finally {
    if (requestId === loaderRequestSeq) {
      loading.value = false
    }
  }
}

function clearTaskError(): void {
  if (activeTask.value?.status === 'error') {
    client.javaInstallTask.value = null
  }
}

function chooseLoader(loader: LoaderChoice): void {
  if (installing.value || selectedLoader.value === loader) {
    return
  }
  clearTaskError()
  selectedLoader.value = loader
}

function chooseGameVersion(id: string): void {
  if (installing.value || selectedGameVersion.value === id) {
    return
  }
  clearTaskError()
  selectedGameVersion.value = id
}

function closeDialog(): void {
  if (installing.value) {
    emit('minimize')
    return
  }
  clearTaskError()
  error.value = ''
  emit('close')
}

function cancelAction(): void {
  if (installing.value) {
    client.cancelJavaInstall()
    return
  }
  closeDialog()
}

watch(
  () => props.open,
  (open) => {
    if (!open) {
      return
    }
    const task = activeTask.value
    loaderRequestSeq += 1
    loading.value = false
    error.value = ''
    versionQuery.value = ''
    if (task) {
      selectedGameVersion.value = task.id
      selectedLoader.value = task.loader
      selectedLoaderVersion.value = task.loaderVersion
      loaderVersions.value = []
      if (task.loader !== 'vanilla') {
        void loadLoaderVersions(false, task.loaderVersion)
      }
      return
    }
    selectedGameVersion.value = props.initialVersion
    selectedLoader.value = props.initialLoader ?? 'vanilla'
    loaderVersions.value = []
    selectedLoaderVersion.value = ''
    void loadLoaderVersions(false)
  },
)

watch([selectedLoader, selectedGameVersion], () => {
  if (props.open && !installing.value && activeTask.value?.status !== 'error') {
    void loadLoaderVersions(false)
  }
})

async function confirmInstall(): Promise<void> {
  if (!canInstall.value) {
    return
  }
  error.value = ''
  const loader = selectedLoader.value
  const loaderVersion = loader === 'vanilla' ? '' : selectedLoaderVersion.value
  try {
    const summary = loader === 'vanilla'
      ? await client.startJavaInstall(selectedGameVersion.value)
      : await client.startJavaInstall(selectedGameVersion.value, { loader, loaderVersion, refreshLoader: true })
    emit('installed', summary, loader, loaderVersion)
  } catch (cause) {
    if (cause instanceof CoreCallError && cause.code === 'CANCELLED') {
      return
    }
    if (!client.javaInstallTask.value?.errorMessage) {
      error.value = cause instanceof Error ? cause.message : String(cause)
    }
  }
}
</script>

<template>
  <AclDialog :open="open" :title="title" :subtitle="subtitle" width="760px" @close="closeDialog">
    <div class="installer-dialog">
      <LoaderInstallProgress v-if="installing" :version-id="selectedGameVersion" />
      <div class="installer-columns">
        <section class="installer-section installer-section--versions" aria-label="选择游戏版本">
          <div class="installer-section__head">
            <h4>游戏版本</h4>
            <span>{{ filteredVersions.length }} 个</span>
          </div>
          <label class="installer-search">
            <AclIcon name="search_24_regular" :size="14" />
            <input
              v-model="versionQuery"
              data-install-version-search
              type="search"
              placeholder="搜索版本"
              spellcheck="false"
              :disabled="installing"
            />
          </label>
          <ul class="installer-version-list" role="listbox" aria-label="游戏版本">
            <li v-for="item in filteredVersions" :key="item.id">
              <button
                class="installer-version"
                :class="{ 'is-selected': selectedGameVersion === item.id }"
                type="button"
                role="option"
                :aria-selected="selectedGameVersion === item.id"
                :disabled="installing"
                @click="chooseGameVersion(item.id)"
              >
                <VersionLogo
                  :icon-kind="item.iconKind"
                  :type="item.type"
                  :image="item.image"
                  :alt="`Java ${item.id}`"
                  :size="28"
                />
                <span class="installer-version__name">{{ item.id }}</span>
                <span class="installer-version__type">{{ versionTypeText(item) }}</span>
                <AclIcon class="installer-check" :class="{ 'is-visible': selectedGameVersion === item.id }" name="checkmark_16_regular" :size="13" />
              </button>
            </li>
          </ul>
        </section>

        <section class="installer-section installer-section--loaders" aria-label="选择模组加载器">
          <div class="installer-section__head">
            <h4>模组加载器</h4>
            <span>{{ selectedLoaderLabel }}</span>
          </div>
          <div class="installer-loaders" role="radiogroup" aria-label="模组加载器">
            <button
              v-for="option in loaderOptions"
              :key="option.id"
              class="installer-loader"
              :class="{ 'is-selected': selectedLoader === option.id }"
              type="button"
              role="radio"
              :aria-checked="selectedLoader === option.id"
              :aria-label="option.label"
              :disabled="installing"
              @click="chooseLoader(option.id)"
            >
              <img :src="option.logo" :alt="`${option.label} Logo`" :class="{ 'is-wordmark': option.wordmark }" draggable="false" />
              <span>{{ option.label }}</span>
            </button>
          </div>

          <div class="installer-base">
            <VersionLogo
              :icon-kind="currentVersion?.iconKind"
              :type="currentVersion?.type"
              :image="currentVersion?.image"
              :alt="`Java ${selectedGameVersion}`"
              :size="32"
            />
            <div>
              <span>基础版本</span>
              <strong>{{ selectedGameVersion }}</strong>
            </div>
            <div class="installer-base__loader">
              <span>加载器</span>
              <strong>{{ selectedLoaderLabel }}</strong>
            </div>
          </div>

          <div v-if="needsLoaderVersion" class="installer-loader-versions">
            <div class="installer-section__head">
              <h4>{{ selectedLoaderLabel }} 版本</h4>
              <button type="button" :disabled="loading || installing" @click="loadLoaderVersions(true)">
                <AclIcon name="arrow_clockwise_20_regular" :size="12" />
                <span>{{ loading ? '读取中' : '刷新' }}</span>
              </button>
            </div>
            <div v-if="loading" class="installer-state" role="status">
              <span class="installer-spinner" aria-hidden="true" />
              <span>读取官方版本列表</span>
            </div>
            <ul v-else-if="loaderVersions.length > 0" class="installer-loader-list" role="listbox">
              <li v-for="item in loaderVersions" :key="item.version">
                <button
                  type="button"
                  role="option"
                  :aria-selected="selectedLoaderVersion === item.version"
                  class="installer-lv"
                  :class="{ 'is-selected': selectedLoaderVersion === item.version }"
                  :disabled="installing"
                  @click="selectedLoaderVersion = item.version"
                >
                  <span class="installer-lv__name">{{ item.version }}</span>
                  <small :class="{ 'is-beta': !item.stable }">{{ item.stable ? '稳定版' : '测试版' }}</small>
                  <AclIcon class="installer-check" :class="{ 'is-visible': selectedLoaderVersion === item.version }" name="checkmark_16_regular" :size="12" />
                </button>
              </li>
            </ul>
            <div v-else-if="!error && !loading" class="installer-state">当前版本没有可用的 {{ selectedLoaderLabel }} 构建</div>
          </div>

        </section>
      </div>

      <p v-if="displayError" class="installer-error" role="alert">
        <AclIcon name="info_16_regular" :size="14" />
        <span>{{ displayError }}</span>
      </p>
    </div>

    <template #footer>
      <button class="installer-cancel" type="button" @click="cancelAction">取消</button>
      <button class="installer-confirm" type="button" :disabled="!canInstall" data-autofocus @click="confirmInstall">
        <span v-if="installing" class="installer-spinner installer-spinner--light" aria-hidden="true" />
        <AclIcon v-else :name="selectedInstalled ? 'checkmark_16_regular' : 'arrow_download_24_regular'" :size="15" />
        <span>{{ installing ? '正在安装' : selectedInstalled ? '已安装' : selectedLoader === 'vanilla' ? '下载并安装' : `安装 ${selectedLoaderLabel}` }}</span>
      </button>
    </template>
  </AclDialog>
</template>

<style scoped>
.installer-dialog {
  display: grid;
  gap: 12px;
}

.installer-dialog > .installer-progress {
  position: sticky;
  top: 0;
  z-index: 6;
  box-shadow: 0 8px 18px -16px color-mix(in srgb, var(--text) 42%, transparent);
}

.installer-columns {
  display: grid;
  grid-template-columns: minmax(0, 1.05fr) minmax(0, 0.95fr);
  gap: 12px;
}

.installer-section {
  display: flex;
  flex-direction: column;
  gap: 8px;
  min-width: 0;
  padding: 12px;
  border: 1px solid var(--border);
  border-radius: 13px;
  background: var(--surface);
}

.installer-section__head {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 8px;
}

.installer-section__head h4 {
  margin: 0;
  color: var(--text);
  font-size: 12.5px;
  font-weight: 700;
}

.installer-section__head span {
  color: var(--text-3);
  font-size: 10.5px;
  font-weight: 600;
}

.installer-section__head button {
  display: inline-flex;
  align-items: center;
  gap: 4px;
  height: 24px;
  padding: 0 7px;
  border-radius: 7px;
  color: var(--text-2);
  font-size: 10.5px;
  font-weight: 600;
}

.installer-section__head button:hover:not(:disabled) {
  background: var(--surface-2);
  color: var(--text);
}

.installer-search {
  display: flex;
  align-items: center;
  gap: 6px;
  height: 32px;
  padding: 0 9px;
  border: 1px solid var(--border);
  border-radius: 9px;
  background: var(--surface-inset);
  color: var(--text-3);
}

.installer-search:focus-within {
  border-color: color-mix(in srgb, var(--accent) 45%, var(--border));
  box-shadow: 0 0 0 3px var(--accent-soft);
}

.installer-search input {
  flex: 1;
  min-width: 0;
  border: 0;
  background: transparent;
  color: var(--text);
  font-size: 12px;
  outline: none;
}

.installer-version-list,
.installer-loader-list {
  display: flex;
  flex-direction: column;
  gap: 4px;
  max-height: 224px;
  margin: 0;
  padding: 0;
  overflow-y: auto;
  list-style: none;
  scrollbar-width: thin;
}

.installer-version {
  display: flex;
  align-items: center;
  gap: 8px;
  width: 100%;
  min-height: 36px;
  padding: 4px 8px;
  border: 1px solid transparent;
  border-radius: 9px;
  background: transparent;
  color: var(--text);
  text-align: left;
}

.installer-version:hover:not(:disabled) {
  background: var(--surface-2);
}

.installer-version.is-selected {
  border-color: color-mix(in srgb, var(--accent) 40%, var(--border));
  background: var(--accent-soft);
  color: var(--accent-strong);
}

.installer-version__name {
  flex: 1;
  min-width: 0;
  overflow: hidden;
  font-family: var(--font-display);
  font-size: 12px;
  font-weight: 700;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.installer-version__type {
  flex-shrink: 0;
  color: var(--text-3);
  font-size: 10px;
}

.installer-loaders {
  display: grid;
  grid-template-columns: repeat(5, minmax(0, 1fr));
  gap: 5px;
}

.installer-loader {
  display: flex;
  flex-direction: column;
  align-items: center;
  justify-content: center;
  gap: 4px;
  min-height: 55px;
  padding: 6px 3px;
  border: 1px solid var(--border);
  border-radius: 10px;
  background: var(--surface);
  color: var(--text-2);
  font-size: 10px;
  font-weight: 650;
  transition: border-color 140ms ease, background 140ms ease, transform 120ms ease;
}

.installer-loader img {
  width: 24px;
  height: 24px;
  object-fit: contain;
}

.installer-loader img.is-wordmark {
  width: 38px;
  height: 18px;
}

.installer-loader:hover:not(:disabled) {
  border-color: var(--border-strong);
  transform: translateY(-1px);
}

.installer-loader.is-selected {
  border-color: color-mix(in srgb, var(--accent) 48%, var(--border));
  background: var(--accent-soft);
  color: var(--accent-strong);
}

.installer-base {
  display: flex;
  align-items: center;
  gap: 8px;
  padding: 8px;
  border-radius: 10px;
  background: var(--surface-inset);
}

.installer-base > div {
  display: flex;
  flex-direction: column;
  gap: 1px;
  min-width: 0;
}

.installer-base span {
  color: var(--text-3);
  font-size: 9.5px;
}

.installer-base strong {
  overflow: hidden;
  color: var(--text);
  font-size: 11.5px;
  font-weight: 700;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.installer-base__loader {
  margin-left: auto;
  text-align: right;
}

.installer-loader-versions {
  display: flex;
  flex-direction: column;
  gap: 6px;
  min-height: 0;
}

.installer-loader-list {
  display: grid;
  grid-template-columns: 1fr;
  max-height: 122px;
}

.installer-lv {
  display: grid;
  grid-template-columns: minmax(0, 1fr) 34px 14px;
  align-items: center;
  gap: 6px;
  width: 100%;
  min-height: 28px;
  padding: 4px 7px;
  border: 1px solid var(--border);
  border-radius: 8px;
  background: var(--surface);
  color: var(--text);
  font-size: 11px;
  text-align: left;
}

.installer-lv__name {
  min-width: 0;
  overflow: hidden;
  font-weight: 600;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.installer-lv small {
  justify-self: end;
  color: #b7791f;
  font-size: 9.5px;
  white-space: nowrap;
}

.installer-check {
  justify-self: end;
  visibility: hidden;
}

.installer-check.is-visible {
  visibility: visible;
}

.installer-lv small.is-beta {
  color: var(--text-3);
}

.installer-lv.is-selected {
  border-color: color-mix(in srgb, var(--accent) 42%, var(--border));
  background: var(--accent-soft);
  color: var(--accent-strong);
}

.installer-vanilla-note,
.installer-state {
  display: flex;
  align-items: center;
  gap: 6px;
  min-height: 30px;
  color: var(--text-3);
  font-size: 11px;
}

.installer-spinner {
  width: 12px;
  height: 12px;
  border: 2px solid var(--border);
  border-top-color: var(--accent);
  border-radius: 50%;
  animation: installer-spin 800ms linear infinite;
}

.installer-progress {
  display: grid;
  gap: 5px;
  padding: 10px 11px;
  border: 1px solid color-mix(in srgb, var(--accent) 24%, var(--border));
  border-radius: 11px;
  background: var(--accent-soft);
}

.installer-progress__head,
.installer-progress__meta {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 10px;
}

.installer-progress__head {
  color: var(--text);
  font-size: 11.5px;
  font-weight: 650;
}

.installer-progress__track {
  height: 6px;
  overflow: hidden;
  border-radius: 999px;
  background: color-mix(in srgb, var(--border) 72%, transparent);
}

.installer-progress__track span {
  display: block;
  width: 100%;
  height: 100%;
  border-radius: inherit;
  background: var(--accent);
  transform-origin: left center;
  will-change: transform;
  transition: transform 480ms cubic-bezier(0.22, 0.8, 0.36, 1);
}

.installer-progress__meta {
  color: var(--text-2);
  font-size: 10.5px;
}

.installer-error {
  display: flex;
  align-items: center;
  gap: 6px;
  margin: 0;
  color: #c94a38;
  font-size: 11.5px;
  font-weight: 600;
}

.installer-cancel,
.installer-confirm {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  gap: 6px;
  height: 34px;
  padding: 0 16px;
  border-radius: 10px;
  font-size: 12.5px;
  font-weight: 650;
}

.installer-cancel {
  color: var(--text-2);
}

.installer-confirm {
  background: var(--accent);
  color: #fff;
}

.installer-confirm:disabled {
  opacity: 0.45;
}

.installer-spinner--light {
  border-color: rgb(255 255 255 / 35%);
  border-top-color: #fff;
}

@keyframes installer-spin {
  to {
    transform: rotate(360deg);
  }
}

@media (max-width: 720px) {
  .installer-columns {
    grid-template-columns: 1fr;
  }
}
</style>