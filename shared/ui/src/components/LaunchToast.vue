<script setup lang="ts">
withDefaults(
  defineProps<{
    show: boolean
    text?: string
  }>(),
  {
    text: '游戏已启动',
  },
)
</script>

<template>
  <Transition name="launch-toast">
    <div v-if="show" :key="text" class="launch-toast" role="status" aria-live="polite">
      <img class="launch-toast__logo" src="/logo/acl-logo-128.png" alt="" draggable="false" />
      <strong class="launch-toast__text">{{ text }}</strong>
      <span class="launch-toast__timer" aria-hidden="true" />
    </div>
  </Transition>
</template>

<style scoped>
.launch-toast {
  position: fixed;
  top: 48px;
  right: 24px;
  z-index: 70;
  display: flex;
  align-items: center;
  gap: 12px;
  width: 252px;
  height: 70px;
  padding: 0 18px 3px;
  overflow: hidden;
  border: 1px solid color-mix(in srgb, var(--border-strong) 75%, transparent);
  border-radius: 12px;
  background: var(--surface-overlay);
  color: var(--text);
  box-shadow: 0 14px 36px -12px var(--shadow), 0 3px 10px -4px var(--shadow-soft);
  pointer-events: none;
}

.launch-toast__logo {
  width: 36px;
  height: 36px;
  flex: 0 0 auto;
  border-radius: 8px;
  object-fit: contain;
}

.launch-toast__text {
  font-size: 15px;
  font-weight: 680;
  letter-spacing: 0.01em;
  line-height: 1.2;
}

.launch-toast__timer {
  position: absolute;
  right: 0;
  bottom: 0;
  left: 0;
  height: 3px;
  background: var(--accent);
  transform-origin: left center;
  animation: toast-timer 3s linear forwards;
}

.launch-toast-enter-active,
.launch-toast-leave-active {
  transition: opacity 160ms var(--ease-out), transform 200ms var(--ease-out);
}

.launch-toast-enter-from,
.launch-toast-leave-to {
  opacity: 0;
  transform: translateY(-8px) scale(0.98);
}

@keyframes toast-timer {
  from {
    transform: scaleX(1);
  }

  to {
    transform: scaleX(0);
  }
}

@media (prefers-reduced-motion: reduce) {
  .launch-toast-enter-active,
  .launch-toast-leave-active {
    transition: none;
  }

  .launch-toast__timer {
    animation: none;
  }
}
</style>
