<script setup lang="ts">
import { computed, nextTick, onBeforeUnmount, ref, useId, watch } from 'vue'
import AclIcon from './AclIcon.vue'

defineOptions({ inheritAttrs: false })

export interface AclSelectOption {
  value: string
  label: string
  hint?: string
}

const props = withDefaults(
  defineProps<{
    modelValue: string
    options: AclSelectOption[]
    label?: string
    prefix?: string
    auto?: boolean
    disabled?: boolean
    id?: string
  }>(),
  {
    label: '',
    prefix: '',
    auto: false,
    disabled: false,
    id: '',
  },
)

const emit = defineEmits<{
  'update:modelValue': [value: string]
}>()

const root = ref<HTMLElement | null>(null)
const trigger = ref<HTMLButtonElement | null>(null)
const list = ref<HTMLElement | null>(null)
const open = ref(false)
const activeIndex = ref(-1)
const menuTheme = ref('white')
const menuStyle = ref<Record<string, string>>({})
const baseId = useId()
const triggerId = computed(() => props.id || `acl-select-${baseId}`)
const listId = computed(() => `${triggerId.value}-list`)

const selectedIndex = computed(() => props.options.findIndex((option) => option.value === props.modelValue))
const selectedLabel = computed(() => props.options[selectedIndex.value]?.label ?? String(props.modelValue ?? ''))

function optionId(index: number): string {
  return `${triggerId.value}-option-${index}`
}

function syncMenuTheme(): void {
  const shell = document.querySelector('.app-shell')
  menuTheme.value = shell?.getAttribute('data-theme') || 'white'
}

function updateMenuPosition(): void {
  const element = trigger.value
  if (!element) {
    return
  }
  const rect = element.getBoundingClientRect()
  const margin = 8
  const width = Math.min(Math.max(rect.width, 148), window.innerWidth - margin * 2)
  let left = rect.left
  if (left + width > window.innerWidth - margin) {
    left = Math.max(margin, window.innerWidth - width - margin)
  }
  const spaceBelow = window.innerHeight - rect.bottom - 10
  const spaceAbove = rect.top - 10
  const openAbove = spaceBelow < 190 && spaceAbove > spaceBelow
  const maxHeight = Math.max(96, Math.min(260, (openAbove ? spaceAbove : spaceBelow) - 2))
  const style: Record<string, string> = {
    left: `${Math.round(left)}px`,
    width: `${Math.round(width)}px`,
    maxHeight: `${Math.round(maxHeight)}px`,
  }
  if (openAbove) {
    style.top = 'auto'
    style.bottom = `${Math.round(window.innerHeight - rect.top + 6)}px`
  } else {
    style.top = `${Math.round(rect.bottom + 6)}px`
    style.bottom = 'auto'
  }
  menuStyle.value = style
}

function openMenu(): void {
  if (props.disabled) {
    return
  }
  syncMenuTheme()
  updateMenuPosition()
  open.value = true
  activeIndex.value = selectedIndex.value >= 0 ? selectedIndex.value : 0
  void nextTick(() => {
    updateMenuPosition()
    scrollActiveIntoView()
  })
}

function closeMenu(restoreFocus = false): void {
  if (!open.value) {
    return
  }
  open.value = false
  if (restoreFocus) {
    trigger.value?.focus({ preventScroll: true })
  }
}

function toggle(): void {
  if (open.value) {
    closeMenu()
  } else {
    openMenu()
  }
}

function choose(value: string, focus = false): void {
  emit('update:modelValue', value)
  closeMenu()
  if (focus) {
    trigger.value?.focus({ preventScroll: true })
  }
}

function moveActive(step: number): void {
  const total = props.options.length
  if (total === 0) {
    return
  }
  activeIndex.value = (activeIndex.value + step + total) % total
  void nextTick(() => {
    scrollActiveIntoView()
  })
}

function scrollActiveIntoView(): void {
  if (!list.value || activeIndex.value < 0) {
    return
  }
  const element = list.value.querySelector<HTMLElement>(`#${CSS.escape(optionId(activeIndex.value))}`)
  element?.scrollIntoView({ block: 'nearest' })
}

function onKeydown(event: KeyboardEvent): void {
  if (props.disabled) {
    return
  }
  if (!open.value) {
    if (event.key === 'ArrowDown' || event.key === 'ArrowUp' || event.key === 'Enter' || event.key === ' ') {
      event.preventDefault()
      openMenu()
    }
    return
  }
  if (event.key === 'ArrowDown') {
    event.preventDefault()
    moveActive(1)
  } else if (event.key === 'ArrowUp') {
    event.preventDefault()
    moveActive(-1)
  } else if (event.key === 'Home') {
    event.preventDefault()
    activeIndex.value = 0
    void nextTick(scrollActiveIntoView)
  } else if (event.key === 'End') {
    event.preventDefault()
    activeIndex.value = props.options.length - 1
    void nextTick(scrollActiveIntoView)
  } else if (event.key === 'Enter' || event.key === ' ') {
    event.preventDefault()
    const option = props.options[activeIndex.value]
    if (option) {
      choose(option.value, true)
    }
  } else if (event.key === 'Escape') {
    event.preventDefault()
    closeMenu(true)
  } else if (event.key === 'Tab') {
    closeMenu()
  }
}

function onDocumentPointerDown(event: PointerEvent): void {
  if (!open.value) {
    return
  }
  const target = event.target as Node | null
  if (!target) {
    return
  }
  if (root.value?.contains(target) || list.value?.contains(target)) {
    return
  }
  closeMenu()
}

function bindMenuListeners(): void {
  document.addEventListener('pointerdown', onDocumentPointerDown, true)
  window.addEventListener('resize', updateMenuPosition)
  window.addEventListener('scroll', updateMenuPosition, true)
}

function unbindMenuListeners(): void {
  document.removeEventListener('pointerdown', onDocumentPointerDown, true)
  window.removeEventListener('resize', updateMenuPosition)
  window.removeEventListener('scroll', updateMenuPosition, true)
}

watch(
  () => props.disabled,
  (disabled) => {
    if (disabled) {
      closeMenu()
    }
  },
)

watch(open, (isOpen) => {
  if (isOpen) {
    bindMenuListeners()
  } else {
    unbindMenuListeners()
  }
})

onBeforeUnmount(() => {
  unbindMenuListeners()
})
</script>

<template>
  <div
    ref="root"
    v-bind="$attrs"
    class="acl-select"
    :class="{ 'is-open': open, 'is-disabled': disabled, 'is-auto': auto }"
    @keydown="onKeydown"
    @focusout="(event) => { if (!root?.contains(event.relatedTarget as Node | null)) closeMenu() }"
  >
    <button
      :id="triggerId"
      ref="trigger"
      class="acl-select__trigger"
      type="button"
      role="combobox"
      aria-haspopup="listbox"
      :aria-expanded="open"
      :aria-controls="listId"
      :aria-label="label || undefined"
      aria-autocomplete="none"
      :aria-activedescendant="open && activeIndex >= 0 ? optionId(activeIndex) : undefined"
      :disabled="disabled"
      @click="toggle"
    >
      <span class="acl-select__copy">
        <span v-if="prefix" class="acl-select__prefix">{{ prefix }}</span>
        <span class="acl-select__value">{{ selectedLabel }}</span>
      </span>
      <AclIcon class="acl-select__chevron" name="chevron_down_20_regular" :size="12" />
    </button>
    <Teleport to="body">
      <Transition name="acl-select-menu">
        <ul
          v-if="open"
          :id="listId"
          ref="list"
          class="acl-select__menu"
          role="listbox"
          :data-theme="menuTheme"
          :style="menuStyle"
          :aria-label="label || undefined"
        >
          <li
            v-for="(option, index) in options"
            :key="option.value"
            :id="optionId(index)"
            class="acl-select__option"
            :class="{ 'is-active': index === activeIndex, 'is-selected': option.value === modelValue }"
            role="option"
            :aria-selected="option.value === modelValue"
            @mouseenter="activeIndex = index"
            @mousedown.prevent
            @click="choose(option.value, true)"
          >
            <span class="acl-select__option-copy">
              <span class="acl-select__option-label">{{ option.label }}</span>
              <span v-if="option.hint" class="acl-select__option-hint">{{ option.hint }}</span>
            </span>
            <AclIcon v-if="option.value === modelValue" name="checkmark_16_regular" :size="12" />
          </li>
        </ul>
      </Transition>
    </Teleport>
  </div>
</template>

<style scoped>
.acl-select {
  position: relative;
  width: 100%;
  min-width: 0;
}

.acl-select.is-auto {
  width: auto;
}

.acl-select__trigger {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 8px;
  width: 100%;
  height: 34px;
  padding: 0 10px 0 11px;
  border: 1px solid var(--border);
  border-radius: 10px;
  background: var(--surface);
  color: var(--text);
  font-family: var(--font-sans);
  font-size: 12px;
  font-weight: 600;
  text-align: left;
  box-shadow: 0 10px 24px -24px var(--shadow);
  transition:
    border-color 140ms ease,
    background 140ms ease,
    box-shadow 140ms ease;
}

.acl-select.is-auto .acl-select__trigger {
  width: auto;
  min-width: 132px;
}

.acl-select__trigger:hover:not(:disabled) {
  border-color: color-mix(in srgb, var(--accent) 34%, var(--border));
  background: var(--surface-2);
}

.acl-select__trigger:focus-visible,
.acl-select.is-open .acl-select__trigger {
  border-color: color-mix(in srgb, var(--accent) 46%, var(--border));
  outline: none;
  box-shadow: 0 0 0 3px var(--accent-soft);
}

.acl-select__trigger:disabled {
  cursor: default;
  opacity: 0.55;
}

.acl-select__copy {
  display: flex;
  align-items: center;
  gap: 8px;
  flex: 1;
  min-width: 0;
}

.acl-select__prefix {
  flex: 0 0 auto;
  color: var(--text-3);
  font-size: 11px;
  font-weight: 650;
}

.acl-select__value {
  min-width: 0;
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.acl-select__chevron {
  flex: 0 0 auto;
  color: var(--text-3);
  transition: transform 160ms var(--ease-out);
}

.acl-select.is-open .acl-select__chevron {
  transform: rotate(180deg);
}

.acl-select__menu {
  position: fixed;
  z-index: 1100;
  min-width: 132px;
  margin: 0;
  padding: 5px;
  overflow-y: auto;
  overscroll-behavior: contain;
  border: 1px solid var(--border-strong);
  border-radius: 12px;
  background: var(--surface-overlay);
  box-shadow: 0 18px 38px -22px var(--shadow);
  list-style: none;
  transform-origin: top center;
  scrollbar-width: thin;
}

.acl-select__option {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 8px;
  min-height: 32px;
  padding: 6px 8px;
  border-radius: 8px;
  color: var(--text-2);
  font-family: var(--font-sans);
  font-size: 12px;
  font-weight: 580;
  cursor: pointer;
}

.acl-select__option.is-active {
  background: var(--surface-2);
  color: var(--text);
}

.acl-select__option.is-selected {
  background: var(--accent-soft);
  color: var(--accent-strong);
  font-weight: 700;
}

.acl-select__option-copy {
  display: flex;
  flex-direction: column;
  gap: 1px;
  min-width: 0;
}

.acl-select__option-label {
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.acl-select__option-hint {
  color: var(--text-3);
  font-size: 10px;
  font-weight: 500;
}

.acl-select-menu-enter-active,
.acl-select-menu-leave-active {
  transition:
    opacity 130ms ease,
    transform 150ms var(--ease-out);
}

.acl-select-menu-enter-from,
.acl-select-menu-leave-to {
  opacity: 0;
  transform: translateY(-4px) scale(0.98);
}
</style>