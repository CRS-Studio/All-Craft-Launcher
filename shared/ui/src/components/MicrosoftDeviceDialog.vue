<script setup lang="ts">
import { computed } from 'vue'
import AclIcon from './AclIcon.vue'
import { MICROSOFT_DEVICE_VERIFICATION_URL } from '../composables/useMicrosoftDeviceLogin'
import type { DeviceCodeInfo } from '../composables/useAclClient'

const props = defineProps<{
  open: boolean
  device: DeviceCodeInfo | null
  waiting?: boolean
  error?: string
  copied?: boolean
  openingBrowser?: boolean
}>()

const emit = defineEmits<{
  (event: 'copy'): void
  (event: 'reopen'): void
  (event: 'cancel'): void
  (event: 'retry'): void
}>()

const code = computed(() => props.device?.userCode ?? '')
const canRetry = computed(() => Boolean(props.error) && !props.waiting)
</script>

<template>
  <Teleport to="body">
    <Transition name="device-dialog">
      <div v-if="open" class="device-mask" data-microsoft-device-dialog @click.self="emit('cancel')">
        <section class="device-dialog" role="dialog" aria-modal="true" aria-label="登录 Minecraft">
          <header class="device-dialog__head">
            <h2>登录 Minecraft</h2>
          </header>
          <div class="device-dialog__body">
            <p class="device-dialog__primary">
              登录网页将自动开启，请在网页中输入
              <strong class="device-dialog__code" data-microsoft-device-code>{{ code }}</strong>
              <span class="device-dialog__copied">{{ copied ? '（已自动复制）' : '（复制后粘贴到网页）' }}</span>
            </p>
            <p class="device-dialog__hint">
              如果网络环境不佳，网页可能一直加载不出来，届时请使用加速器或 VPN 改善网络环境。你也可以用其他设备打开
              <a :href="MICROSOFT_DEVICE_VERIFICATION_URL" target="_blank" rel="noreferrer" @click.prevent="emit('reopen')">{{ MICROSOFT_DEVICE_VERIFICATION_URL }}</a>
              并输入上述代码。
            </p>
            <div v-if="waiting" class="device-dialog__status" role="status">
              <span class="device-dialog__spinner" aria-hidden="true" />
              <span>等待在浏览器中完成登录，完成后会自动登录启动器</span>
            </div>
            <p v-if="error" class="device-dialog__error" role="alert">{{ error }}</p>
          </div>
          <footer class="device-dialog__actions">
            <button class="device-button" type="button" :disabled="openingBrowser" @click="emit('reopen')">
              <AclIcon name="globe_20_regular" :size="13" />
              <span>重新打开网页</span>
            </button>
            <button class="device-button" type="button" @click="emit('copy')">
              <AclIcon name="square_multiple_16_regular" :size="13" />
              <span>{{ copied ? '已复制' : '复制代码' }}</span>
            </button>
            <button v-if="canRetry" class="device-button device-button--primary" type="button" @click="emit('retry')">
              重新获取代码
            </button>
            <button class="device-button device-button--quiet" type="button" @click="emit('cancel')">取消</button>
          </footer>
        </section>
      </div>
    </Transition>
  </Teleport>
</template>

<style scoped>
.device-mask {
  position: fixed;
  inset: 0;
  z-index: 1040;
  display: flex;
  align-items: center;
  justify-content: center;
  padding: 24px;
  background: rgba(15, 23, 42, 0.32);
  backdrop-filter: blur(4px);
}

.device-dialog {
  width: min(480px, calc(100vw - 40px));
  overflow: hidden;
  border: 1px solid var(--border);
  border-radius: 16px;
  background: var(--surface);
  color: var(--text);
  box-shadow: 0 28px 70px -28px rgba(15, 23, 42, 0.5);
}

.device-dialog__head {
  padding: 20px 24px 14px;
  border-bottom: 1px solid var(--border);
}

.device-dialog__head h2 {
  margin: 0;
  color: #1f5fbf;
  font-family: var(--font-display);
  font-size: 19px;
  font-weight: 700;
  letter-spacing: -0.01em;
}

.device-dialog__body {
  padding: 18px 24px 4px;
}

.device-dialog__primary {
  margin: 0;
  color: var(--text);
  font-size: 13.5px;
  line-height: 1.85;
}

.device-dialog__code {
  display: inline-block;
  margin: 0 2px;
  padding: 1px 8px;
  border-radius: 6px;
  background: var(--surface-2, var(--surface-inset));
  color: var(--text);
  font-family: var(--font-mono, ui-monospace, monospace);
  font-size: 14px;
  font-weight: 750;
  letter-spacing: 0.08em;
  user-select: all;
}

.device-dialog__copied {
  color: var(--text-2);
}

.device-dialog__hint {
  margin: 12px 0 0;
  color: var(--text-2);
  font-size: 12.5px;
  line-height: 1.75;
}

.device-dialog__hint a {
  color: #1f5fbf;
  text-decoration: underline;
  text-underline-offset: 2px;
  word-break: break-all;
}

.device-dialog__status {
  display: flex;
  align-items: center;
  gap: 8px;
  margin-top: 14px;
  color: var(--text-2);
  font-size: 12px;
}

.device-dialog__spinner {
  width: 13px;
  height: 13px;
  flex: 0 0 auto;
  border: 2px solid color-mix(in srgb, #1f5fbf 24%, transparent);
  border-top-color: #1f5fbf;
  border-radius: 50%;
  animation: device-spin 0.9s linear infinite;
}

.device-dialog__error {
  margin: 12px 0 0;
  padding: 8px 10px;
  border-radius: 8px;
  background: color-mix(in srgb, var(--danger) 9%, transparent);
  color: var(--danger);
  font-size: 12px;
  line-height: 1.55;
}

.device-dialog__actions {
  display: flex;
  align-items: center;
  justify-content: flex-end;
  flex-wrap: wrap;
  gap: 8px;
  padding: 16px 24px 20px;
}

.device-button {
  display: inline-flex;
  height: 32px;
  align-items: center;
  justify-content: center;
  gap: 5px;
  padding: 0 12px;
  border: 1px solid var(--border);
  border-radius: 8px;
  background: var(--surface);
  color: var(--text);
  font-size: 12px;
  font-weight: 600;
  transition: background 120ms ease, border-color 120ms ease;
}

.device-button:hover:not(:disabled) {
  background: var(--surface-2, var(--surface-inset));
}

.device-button:disabled {
  opacity: 0.55;
}

.device-button--primary {
  border-color: #1f5fbf;
  background: #1f5fbf;
  color: #fff;
}

.device-button--primary:hover:not(:disabled) {
  background: #184e9e;
}

.device-button--quiet {
  color: var(--text-2);
}

.device-dialog-enter-active,
.device-dialog-leave-active {
  transition: opacity 160ms ease;
}

.device-dialog-enter-active .device-dialog,
.device-dialog-leave-active .device-dialog {
  transition: transform 180ms ease, opacity 160ms ease;
}

.device-dialog-enter-from,
.device-dialog-leave-to {
  opacity: 0;
}

.device-dialog-enter-from .device-dialog,
.device-dialog-leave-to .device-dialog {
  opacity: 0;
  transform: translateY(8px) scale(0.985);
}

@keyframes device-spin {
  to { transform: rotate(360deg); }
}
</style>
