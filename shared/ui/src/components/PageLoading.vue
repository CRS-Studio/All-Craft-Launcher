<script setup lang="ts">
withDefaults(defineProps<{ label?: string }>(), { label: '正在加载' })
</script>

<template>
  <div class="page-loading" role="status" aria-live="polite">
    <span class="page-loading__spinner" aria-hidden="true" />
    <span>{{ label }}</span>
  </div>
</template>

<style scoped>
.page-loading {
  display: flex;
  flex: 1;
  align-items: center;
  justify-content: center;
  gap: 9px;
  width: 100%;
  min-height: 220px;
  color: var(--text-3);
  font-size: 12.5px;
  font-weight: 600;
  letter-spacing: 0.02em;
}

.page-loading__spinner {
  width: 14px;
  height: 14px;
  border: 1.5px solid color-mix(in srgb, var(--text-3) 28%, transparent);
  border-top-color: var(--accent);
  border-radius: 50%;
  animation: page-loading-spin 850ms linear infinite;
}

:global(.app-shell[data-motion='off']) .page-loading__spinner {
  animation: none;
}

@keyframes page-loading-spin {
  to {
    transform: rotate(360deg);
  }
}
</style>
