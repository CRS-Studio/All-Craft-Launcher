<script setup lang="ts">
import { computed, nextTick, onBeforeUnmount, reactive, ref, useId, watch } from 'vue'
import AclIcon from './AclIcon.vue'
import { launcherLanguage } from '../i18n'
import {
  acceptOnlineAgreement,
  onlineAgreementStrings,
  type AgreementDocId,
} from '../onlineAgreement'

const props = defineProps<{
  open: boolean
  accountId: string
}>()

const emit = defineEmits<{
  accepted: []
}>()

const panel = ref<HTMLElement | null>(null)
const article = ref<HTMLElement | null>(null)
const headingId = useId()
const activeDoc = ref<AgreementDocId | null>(null)
const direction = ref<'forward' | 'back'>('forward')
const readState = reactive<Record<AgreementDocId, boolean>>({ terms: false, privacy: false })
let previousFocus: HTMLElement | null = null

const strings = computed(() => onlineAgreementStrings[launcherLanguage.value])
const documents = computed(() => [
  { id: 'terms' as const, title: strings.value.termsTitle },
  { id: 'privacy' as const, title: strings.value.privacyTitle },
])
const currentDoc = computed(() => (activeDoc.value ? strings.value.docs[activeDoc.value] : null))
const readCount = computed(() => Number(readState.terms) + Number(readState.privacy))
const canContinue = computed(() => readState.terms && readState.privacy)
const viewName = computed(() => (activeDoc.value ? `doc-${activeDoc.value}` : 'main'))

function focusableElements(): HTMLElement[] {
  if (!panel.value) return []
  return Array.from(
    panel.value.querySelectorAll<HTMLElement>(
      'button:not([disabled]), [href], input:not([disabled]), [tabindex]:not([tabindex="-1"])',
    ),
  ).filter((element) => element.offsetParent !== null)
}

function openDoc(id: AgreementDocId): void {
  direction.value = 'forward'
  activeDoc.value = id
  void nextTick(() => {
    if (article.value) {
      article.value.scrollTop = 0
    }
    panel.value?.focus({ preventScroll: true })
  })
}

function backToMain(): void {
  if (!activeDoc.value) return
  readState[activeDoc.value] = true
  direction.value = 'back'
  activeDoc.value = null
  void nextTick(() => {
    panel.value?.focus({ preventScroll: true })
  })
}

function accept(): void {
  if (!canContinue.value || !props.accountId) return
  acceptOnlineAgreement(props.accountId)
  emit('accepted')
}

function onKeydown(event: KeyboardEvent): void {
  if (event.key === 'Escape') {
    event.preventDefault()
    event.stopPropagation()
    if (activeDoc.value) {
      backToMain()
    }
    return
  }
  if (event.key !== 'Tab') return
  const items = focusableElements()
  if (items.length === 0) {
    event.preventDefault()
    panel.value?.focus()
    return
  }
  const first = items[0]
  const last = items[items.length - 1]
  if (event.shiftKey && (document.activeElement === first || document.activeElement === panel.value)) {
    event.preventDefault()
    last.focus()
  } else if (!event.shiftKey && document.activeElement === last) {
    event.preventDefault()
    first.focus()
  }
}

function restoreFocus(): void {
  if (previousFocus && document.contains(previousFocus)) {
    previousFocus.focus({ preventScroll: true })
  }
  previousFocus = null
}

function resetState(): void {
  activeDoc.value = null
  direction.value = 'forward'
  readState.terms = false
  readState.privacy = false
}

watch(
  () => props.open,
  async (open) => {
    if (open) {
      resetState()
      previousFocus = document.activeElement instanceof HTMLElement ? document.activeElement : null
      await nextTick()
      panel.value?.focus({ preventScroll: true })
      return
    }
    restoreFocus()
  },
)

watch(
  () => props.accountId,
  () => {
    if (props.open) {
      resetState()
    }
  },
)

onBeforeUnmount(() => {
  restoreFocus()
})
</script>

<template>
  <Teleport to="body">
    <Transition name="agreement-mask">
      <div v-if="open" class="agreement" @mousedown.self.prevent>
        <section
          ref="panel"
          class="agreement__panel"
          :class="{ 'agreement__panel--reader': activeDoc }"
          role="dialog"
          aria-modal="true"
          :aria-labelledby="headingId"
          tabindex="-1"
          data-online-agreement
          @keydown="onKeydown"
        >
          <Transition :name="direction === 'forward' ? 'agreement-forward' : 'agreement-back'" mode="out-in">
            <div v-if="!activeDoc" :key="viewName" class="agreement__view agreement__view--main">
              <header class="agreement__head">
                <h2 :id="headingId" class="agreement__title">{{ strings.mainTitle }}</h2>
              </header>
              <div class="agreement__body agreement__body--main">
                <button
                  v-for="item in documents"
                  :key="item.id"
                  class="agreement-doc"
                  :class="{ 'is-read': readState[item.id] }"
                  type="button"
                  :data-agreement-doc="item.id"
                  @click="openDoc(item.id)"
                >
                  <span class="agreement-doc__copy">
                    <strong>{{ item.title }}</strong>
                  </span>
                  <span class="agreement-doc__state">
                    <AclIcon v-if="readState[item.id]" name="checkmark_16_regular" :size="13" />
                    <span>{{ readState[item.id] ? strings.read : strings.unread }}</span>
                  </span>
                  <AclIcon class="agreement-doc__chevron" name="chevron_right_24_regular" :size="15" />
                </button>
              </div>
              <footer class="agreement__foot">
                <div class="agreement__foot-copy">
                  <span class="agreement__progress">{{ strings.progress }} {{ readCount }}</span>
                  <span class="agreement__consent">{{ strings.consentHint }}</span>
                </div>
                <button
                  class="agreement__continue"
                  type="button"
                  data-agreement-continue
                  :disabled="!canContinue"
                  @click="accept"
                >
                  {{ strings.continueLabel }}
                </button>
              </footer>
            </div>

            <div v-else :key="viewName" class="agreement__view agreement__view--reader" :data-agreement-reader="activeDoc">
              <header class="agreement__reader-head">
                <button
                  class="agreement__back"
                  type="button"
                  :aria-label="strings.backLabel"
                  :title="strings.backLabel"
                  data-agreement-back
                  @click="backToMain"
                >
                  <AclIcon name="arrow_left_20_regular" :size="16" />
                </button>
                <h2 :id="headingId" class="agreement__title">{{ currentDoc?.title }}</h2>
              </header>
              <div ref="article" class="agreement__body agreement__body--reader">
                <template v-if="currentDoc">
                  <p class="agreement__updated">{{ strings.updatedLabel }} {{ currentDoc.updated }}</p>
                  <p class="agreement__intro">{{ currentDoc.intro }}</p>
                  <section v-for="section in currentDoc.sections" :key="section.heading" class="agreement-section">
                    <h3>{{ section.heading }}</h3>
                    <p v-for="(paragraph, index) in section.body" :key="index">{{ paragraph }}</p>
                  </section>
                </template>
              </div>
            </div>
          </Transition>
        </section>
      </div>
    </Transition>
  </Teleport>
</template>

<style scoped>
.agreement {
  position: fixed;
  inset: 0;
  z-index: 96;
  display: flex;
  align-items: center;
  justify-content: center;
  padding: 32px 20px;
  background: color-mix(in srgb, #0b130d 52%, transparent);
}

.agreement__panel {
  display: flex;
  width: min(620px, calc(100vw - 40px));
  height: auto;
  max-height: min(620px, calc(100vh - 96px));
  border: 1px solid var(--border-strong);
  border-radius: var(--radius-lg);
  background: var(--surface-overlay);
  box-shadow: 0 30px 76px -34px rgba(5, 12, 7, 0.6);
  outline: none;
  overflow: hidden;
}

.agreement__view {
  display: flex;
  flex: 1;
  flex-direction: column;
  min-width: 0;
  min-height: 0;
}

.agreement__head,
.agreement__reader-head {
  display: flex;
  flex: 0 0 auto;
  align-items: center;
  gap: 10px;
  min-height: 58px;
  padding: 12px 22px;
  border-bottom: 1px solid var(--border);
}

.agreement__reader-head {
  padding-left: 14px;
}

.agreement__title {
  margin: 0;
  color: var(--text);
  font-family: var(--font-display);
  font-size: 17px;
  font-weight: 730;
  line-height: 1.3;
  letter-spacing: -0.02em;
}

.agreement__panel--reader {
  height: min(620px, calc(100vh - 96px));
}

.agreement__back {
  display: inline-flex;
  flex: 0 0 auto;
  align-items: center;
  justify-content: center;
  width: 30px;
  height: 30px;
  border-radius: 9px;
  color: var(--text-2);
  transition:
    background 120ms ease,
    color 120ms ease,
    transform 120ms var(--ease-out);
}

.agreement__back:hover {
  background: var(--surface-2);
  color: var(--text);
}

.agreement__back:active {
  transform: scale(0.92);
}

.agreement__body {
  flex: 1;
  min-height: 0;
  overflow: auto;
  user-select: text;
}

.agreement__body--main {
  display: flex;
  flex-direction: column;
  justify-content: flex-start;
  gap: 10px;
  padding: 20px 22px 24px;
}

.agreement-doc {
  display: flex;
  align-items: center;
  gap: 12px;
  width: 100%;
  padding: 18px 16px 18px 18px;
  border: 1px solid var(--border);
  border-radius: 12px;
  background: var(--surface);
  color: var(--text);
  text-align: left;
  transition:
    border-color 140ms ease,
    background 140ms ease,
    transform 160ms var(--ease-out);
}

.agreement-doc:hover {
  border-color: color-mix(in srgb, var(--accent) 42%, var(--border));
  background: var(--surface-2);
}

.agreement-doc:active {
  transform: scale(0.992);
}

.agreement-doc__copy {
  display: flex;
  flex: 1;
  flex-direction: column;
  gap: 4px;
  min-width: 0;
}

.agreement-doc__copy strong {
  font-size: 14px;
  font-weight: 670;
  letter-spacing: -0.01em;
}

.agreement-doc__state {
  display: inline-flex;
  align-items: center;
  gap: 4px;
  flex: 0 0 auto;
  color: var(--text-3);
  font-size: 11.5px;
  font-weight: 600;
  transition: color 140ms ease;
}

.agreement-doc.is-read .agreement-doc__state {
  color: var(--accent-strong);
}

.agreement-doc__chevron {
  flex: 0 0 auto;
  color: var(--text-3);
}

.agreement__foot {
  display: flex;
  flex: 0 0 auto;
  align-items: center;
  justify-content: space-between;
  gap: 16px;
  padding: 12px 22px;
  border-top: 1px solid var(--border);
  background: var(--surface-2);
}

.agreement__foot-copy {
  display: flex;
  flex-direction: column;
  gap: 2px;
  min-width: 0;
}

.agreement__progress {
  color: var(--text-3);
  font-size: 12px;
  font-weight: 600;
}

.agreement__consent {
  color: var(--text-3);
  font-size: 10.5px;
  line-height: 1.4;
}

.agreement__continue {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  min-width: 96px;
  height: 34px;
  padding: 0 20px;
  border-radius: 10px;
  background: var(--accent);
  color: var(--accent-contrast);
  font-size: 13px;
  font-weight: 680;
  transition:
    opacity 160ms ease,
    background 160ms ease,
    transform 120ms var(--ease-out);
}

.agreement__continue:hover:not(:disabled) {
  background: var(--accent-strong);
}

.agreement__continue:active:not(:disabled) {
  transform: scale(0.96);
}

.agreement__continue:disabled {
  background: color-mix(in srgb, var(--text-3) 26%, var(--surface));
  color: var(--text-3);
  cursor: default;
}

.agreement__body--reader {
  padding: 18px 24px 28px;
  line-height: 1.78;
}

.agreement__updated {
  margin: 0 0 12px;
  color: var(--text-3);
  font-size: 11.5px;
  font-weight: 600;
}

.agreement__intro {
  margin: 0 0 18px;
  color: var(--text);
  font-size: 13px;
}

.agreement-section + .agreement-section {
  margin-top: 20px;
}

.agreement-section h3 {
  margin: 0 0 8px;
  color: var(--text);
  font-size: 13px;
  font-weight: 700;
}

.agreement-section p {
  margin: 0;
  color: var(--text-2);
  font-size: 12.5px;
  line-height: 1.78;
}

.agreement-section p + p {
  margin-top: 6px;
}

.agreement-mask-enter-active,
.agreement-mask-leave-active {
  transition: opacity 170ms ease;
}

.agreement-mask-enter-from,
.agreement-mask-leave-to {
  opacity: 0;
}

.agreement-mask-enter-active .agreement__panel {
  transition: transform 210ms var(--ease-out);
}

.agreement-mask-enter-from .agreement__panel {
  transform: translateY(8px) scale(0.985);
}

.agreement-forward-enter-active,
.agreement-forward-leave-active,
.agreement-back-enter-active,
.agreement-back-leave-active {
  transition:
    opacity 150ms ease,
    transform 180ms var(--ease-out);
}

.agreement-forward-enter-from {
  opacity: 0;
  transform: translateX(16px);
}

.agreement-forward-leave-to {
  opacity: 0;
  transform: translateX(-12px);
}

.agreement-back-enter-from {
  opacity: 0;
  transform: translateX(-16px);
}

.agreement-back-leave-to {
  opacity: 0;
  transform: translateX(12px);
}

@media (prefers-reduced-motion: reduce) {
  .agreement-mask-enter-active,
  .agreement-mask-leave-active,
  .agreement-mask-enter-active .agreement__panel,
  .agreement-forward-enter-active,
  .agreement-forward-leave-active,
  .agreement-back-enter-active,
  .agreement-back-leave-active {
    transition: none;
  }
}
</style>