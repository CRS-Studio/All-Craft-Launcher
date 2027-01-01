<script setup lang="ts">
import LaunchPanel from '../components/LaunchPanel.vue'
import UserPanel from '../components/UserPanel.vue'
</script>

<template>
  <section class="home-grid" aria-label="启动主页">
    <UserPanel class="home-grid__user" />
    <div class="home-grid__stage" aria-hidden="true" />
    <LaunchPanel class="home-grid__launch" />
  </section>
</template>

<style scoped>
.home-grid {
  display: grid;
  grid-template-columns: clamp(236px, 24vw, 286px) minmax(220px, 1fr) clamp(286px, 26vw, 310px);
  column-gap: clamp(16px, 3vw, 42px);
  align-items: stretch;
  width: 100%;
  height: 100%;
  padding: 14px clamp(24px, 4vw, 54px) 2px;
}

.home-grid__user {
  align-self: start;
}

.home-grid__stage {
  align-self: center;
}

.home-grid__launch {
  align-self: end;
  margin-bottom: 2px;
}

@media (max-width: 1020px) {
  .home-grid {
    grid-template-columns: 222px minmax(206px, 1fr) 286px;
    column-gap: 14px;
    padding-inline: 20px;
  }
}

@media (max-width: 820px) {
  .home-grid {
    grid-template-columns: 186px minmax(0, 1fr);
    column-gap: 12px;
    align-items: start;
    padding: 10px 16px 16px;
    overflow-y: auto;
  }

  .home-grid__stage {
    display: none;
  }

  .home-grid__user {
    max-width: none;
  }

  .home-grid__launch {
    align-self: start;
  }
}

@media (max-width: 620px) {
  .home-grid {
    grid-template-columns: 176px minmax(0, 1fr);
    padding-inline: 12px;
  }
}

@media (max-height: 700px) {
  .home-grid {
    padding-top: 8px;
  }

  .home-grid__launch {
    margin-bottom: 0;
  }
}
</style>
