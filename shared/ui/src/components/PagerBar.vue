<script setup lang="ts">
import { computed, ref, watch } from 'vue'
import AclIcon from './AclIcon.vue'

const props = defineProps<{
  page: number
  pages: number
  disabled?: boolean
}>()

const emit = defineEmits<{
  'update:page': [page: number]
}>()

const jumpValue = ref('')

const safePages = computed(() => Math.max(1, Math.floor(Number(props.pages) || 1)))
const safePage = computed(() => Math.min(safePages.value, Math.max(1, Math.floor(Number(props.page) || 1))))

const pageItems = computed<Array<number | 'ellipsis-left' | 'ellipsis-right'>>(() => {
  const total = safePages.value
  const current = safePage.value
  if (total <= 7) {
    return Array.from({ length: total }, (_, index) => index + 1)
  }
  if (current <= 4) {
    return [1, 2, 3, 4, 5, 'ellipsis-right', total]
  }
  if (current >= total - 3) {
    return [1, 'ellipsis-left', total - 4, total - 3, total - 2, total - 1, total]
  }
  return [1, 'ellipsis-left', current - 1, current, current + 1, 'ellipsis-right', total]
})

function goTo(target: number): void {
  if (props.disabled) {
    return
  }
  const next = Math.min(safePages.value, Math.max(1, Math.floor(target)))
  if (next !== safePage.value) {
    emit('update:page', next)
  }
}

function submitJump(): void {
  const parsed = Number(jumpValue.value)
  if (!Number.isFinite(parsed) || parsed < 1) {
    jumpValue.value = ''
    return
  }
  goTo(parsed)
  jumpValue.value = ''
}

watch(
  () => [props.page, props.pages],
  () => {
    jumpValue.value = ''
  },
)
</script>

<template>
  <nav v-if="safePages > 1" class="pager-bar" aria-label="分页">
    <button type="button" class="pager-bar__arrow" :disabled="disabled || safePage <= 1" aria-label="上一页" @click="goTo(safePage - 1)">
      <AclIcon name="arrow_left_20_regular" :size="13" />
      <span>上一页</span>
    </button>
    <div class="pager-bar__pages">
      <template v-for="item in pageItems" :key="item">
        <span v-if="typeof item === 'string'" class="pager-bar__ellipsis" aria-hidden="true">…</span>
        <button
          v-else
          type="button"
          class="pager-bar__page"
          :class="{ 'is-active': item === safePage }"
          :aria-current="item === safePage ? 'page' : undefined"
          :disabled="disabled"
          @click="goTo(item)"
        >
          {{ item }}
        </button>
      </template>
    </div>
    <button type="button" class="pager-bar__arrow" :disabled="disabled || safePage >= safePages" aria-label="下一页" @click="goTo(safePage + 1)">
      <span>下一页</span>
      <AclIcon name="chevron_right_24_regular" :size="13" />
    </button>
    <form class="pager-bar__jump" @submit.prevent="submitJump">
      <input
        v-model="jumpValue"
        type="number"
        min="1"
        :max="safePages"
        inputmode="numeric"
        aria-label="跳转页码"
        placeholder="页码"
        :disabled="disabled"
      />
      <button type="submit" :disabled="disabled || !jumpValue">跳转</button>
    </form>
  </nav>
</template>

<style scoped>
.pager-bar {
  display: flex;
  flex-wrap: wrap;
  align-items: center;
  justify-content: center;
  gap: 6px;
  padding: 6px 2px;
  color: var(--text-2);
  font-size: 11px;
}

.pager-bar button {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  gap: 2px;
  min-width: 28px;
  height: 28px;
  padding: 0 8px;
  border: 1px solid var(--border);
  border-radius: 8px;
  background: var(--surface);
  color: var(--text-2);
  font-size: 11px;
  font-weight: 600;
  transition: background 130ms ease, border-color 130ms ease, color 130ms ease, transform 130ms ease;
}

.pager-bar button:hover:not(:disabled) {
  border-color: var(--border-strong);
  background: var(--surface-2);
  color: var(--text);
  transform: translateY(-1px);
}

.pager-bar button:disabled {
  opacity: 0.45;
  cursor: default;
}

.pager-bar__pages {
  display: inline-flex;
  align-items: center;
  gap: 4px;
}

.pager-bar__page {
  padding: 0 7px !important;
  font-variant-numeric: tabular-nums;
}

.pager-bar__page.is-active {
  border-color: transparent;
  background: var(--accent);
  color: #fff;
  box-shadow: 0 2px 6px color-mix(in srgb, var(--accent) 28%, transparent);
}

.pager-bar__ellipsis {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  width: 18px;
  color: var(--text-3);
}

.pager-bar__jump {
  display: inline-flex;
  align-items: center;
  gap: 4px;
  margin-left: 4px;
}

.pager-bar__jump input {
  width: 54px;
  height: 28px;
  padding: 0 6px;
  border: 1px solid var(--border);
  border-radius: 8px;
  background: var(--surface);
  color: var(--text);
  font-size: 11px;
  text-align: center;
  font-variant-numeric: tabular-nums;
}

.pager-bar__jump input::-webkit-outer-spin-button,
.pager-bar__jump input::-webkit-inner-spin-button {
  margin: 0;
  -webkit-appearance: none;
}

.pager-bar__jump input {
  -moz-appearance: textfield;
  appearance: textfield;
}

.pager-bar__jump input:focus {
  outline: none;
  border-color: var(--accent);
}

@media (max-width: 560px) {
  .pager-bar__pages {
    display: none;
  }
  .pager-bar__jump {
    margin-left: 0;
  }
}
</style>