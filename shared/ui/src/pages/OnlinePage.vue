<script setup lang="ts">
import { onBeforeUnmount, ref, watch } from 'vue'
import AclDialog from '../components/AclDialog.vue'
import AclIcon from '../components/AclIcon.vue'
import { useAclClient } from '../composables/useAclClient'

const client = useAclClient()
const noticeOpen = ref(false)
let closeTimer = 0

function scheduleNotice(): void {
  window.clearTimeout(closeTimer)
  noticeOpen.value = false
  if (client.activeNav.value !== 'online') {
    return
  }
  closeTimer = window.setTimeout(() => {
    noticeOpen.value = true
  }, 60)
}

watch(
  () => client.activeNav.value,
  (nav) => {
    scheduleNotice()
    if (nav === 'online') {
      noticeOpen.value = true
    }
  },
  { immediate: true },
)

onBeforeUnmount(() => {
  window.clearTimeout(closeTimer)
})
</script>

<template>
  <section class="online-placeholder" data-page="online">
    <div class="online-placeholder__card">
      <span class="online-placeholder__icon"><AclIcon name="globe_20_regular" :size="28" /></span>
      <h1>联机</h1>
      <p>联机服务未开源</p>
      <button type="button" class="online-placeholder__button" @click="noticeOpen = true">查看说明</button>
    </div>
    <AclDialog
      :open="noticeOpen"
      title="联机服务未开源"
      width="440px"
      @close="noticeOpen = false"
    >
      <div class="online-notice">
        <span class="online-notice__icon"><AclIcon name="globe_20_regular" :size="22" /></span>
        <div>
          <p class="online-notice__lead">联机服务未开源</p>
          <p>当前开源版本仅提供本地启动、版本管理、资源下载与账户功能，联机服务相关代码与后端不在开源范围内。</p>
        </div>
      </div>
      <template #footer>
        <button type="button" class="online-notice__confirm" data-autofocus @click="noticeOpen = false">知道了</button>
      </template>
    </AclDialog>
  </section>
</template>

<style scoped>
.online-placeholder {
  display: flex;
  align-items: center;
  justify-content: center;
  height: 100%;
  padding: 24px;
}

.online-placeholder__card {
  display: flex;
  flex-direction: column;
  align-items: center;
  gap: 10px;
  max-width: 360px;
  padding: 34px 32px;
  border: 1px solid var(--border);
  border-radius: 20px;
  background: var(--surface);
  box-shadow: 0 18px 42px -30px var(--shadow);
  text-align: center;
}

.online-placeholder__icon {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  width: 58px;
  height: 58px;
  border-radius: 18px;
  background: var(--accent-soft);
  color: var(--accent-strong);
}

.online-placeholder__card h1 {
  margin: 4px 0 0;
  font-size: 21px;
  font-weight: 700;
}

.online-placeholder__card p {
  margin: 0;
  color: var(--text-2);
  font-size: 13.5px;
}

.online-placeholder__button {
  margin-top: 8px;
  padding: 8px 16px;
  border: 1px solid var(--border);
  border-radius: 10px;
  background: var(--surface-2);
  color: var(--text);
  font-size: 13px;
  font-weight: 600;
}

.online-notice {
  display: flex;
  gap: 14px;
  align-items: flex-start;
  padding: 4px 0 8px;
}

.online-notice__icon {
  display: inline-flex;
  flex: 0 0 auto;
  align-items: center;
  justify-content: center;
  width: 42px;
  height: 42px;
  border-radius: 13px;
  background: var(--accent-soft);
  color: var(--accent-strong);
}

.online-notice__lead {
  margin: 0 0 6px;
  color: var(--text);
  font-size: 15px;
  font-weight: 700;
}

.online-notice p {
  margin: 0;
  color: var(--text-2);
  font-size: 13px;
  line-height: 1.65;
}

.online-notice__confirm {
  min-width: 86px;
  padding: 8px 18px;
  border: 0;
  border-radius: 10px;
  background: var(--accent);
  color: #fff;
  font-size: 13px;
  font-weight: 650;
}
</style>
